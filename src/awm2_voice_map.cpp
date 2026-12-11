#include "cs1x/awm2_voice_map.hpp"
#include "cs1x/swp00.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {
namespace {

Awm2VoiceMapStatus fail(std::string* error,
                        Awm2VoiceMapStatus status,
                        const char* message) {
    if (error) *error = message;
    return status;
}

bool rangesOverlap(std::uint8_t aLow, std::uint8_t aHigh,
                   std::uint8_t bLow, std::uint8_t bHigh) noexcept {
    return aLow <= bHigh && bLow <= aHigh;
}

Awm2VoiceMapResult result(
    Awm2VoiceMapStatus status, std::string_view message) {
    Awm2VoiceMapResult out;
    out.status = status;
    out.message = message;
    return out;
}

} // namespace

Awm2VoiceMapStatus Awm2VoiceMap::addZone(const Awm2VoiceZone& zone,
                                         std::string* error) {
    if (error) error->clear();
    const bool validZoneKind =
        (zone.kind == Awm2VoiceZoneKind::Melodic && zone.drumSetupIndex == 0xff) ||
        (zone.kind == Awm2VoiceZoneKind::DrumSetup && zone.drumSetupIndex < 2);
    if (!validZoneKind ||
        zone.id.empty() || zone.sampleId.empty() || zone.sourceNote.empty() ||
        zone.id.size() > FixedString<96>::capacity() ||
        zone.sampleId.size() > FixedString<255>::capacity() ||
        zone.programNumber < 1 || zone.programNumber > 128 ||
        zone.elementIndex >= kMaxAwm2ElementsPerVoice ||
        zone.keyLow > zone.keyHigh || zone.velocityLow > zone.velocityHigh ||
        zone.rootKey > 127 || zone.rootPitchWord == 0 ||
        zone.bankMsb > 127 || zone.bankLsb > 127 ||
        (zone.swp00Controls &&
         (zone.swp00Controls->sourceNote.empty() ||
          zone.swp00Controls->sourceNote.overflowed()))) {
        return fail(error, Awm2VoiceMapStatus::InvalidZone,
                    "Voice zone has an invalid ID, source, selector, key/velocity range or missing root pitch word");
    }

    for (const auto& existing : zones_) {
        if (existing.id == zone.id)
            return fail(error, Awm2VoiceMapStatus::DuplicateZoneId,
                        "Voice zone ID already exists");
        const bool sameProgram =
            existing.kind == zone.kind &&
            (zone.kind != Awm2VoiceZoneKind::DrumSetup ||
             existing.drumSetupIndex == zone.drumSetupIndex) &&
            existing.bankMsb == zone.bankMsb &&
            existing.bankLsb == zone.bankLsb &&
            existing.programNumber == zone.programNumber;
        const bool keyOverlap =
            rangesOverlap(existing.keyLow, existing.keyHigh, zone.keyLow, zone.keyHigh);
        const bool velocityOverlap =
            rangesOverlap(existing.velocityLow, existing.velocityHigh,
                          zone.velocityLow, zone.velocityHigh);
        if (sameProgram && existing.elementIndex == zone.elementIndex &&
            keyOverlap && velocityOverlap)
            return fail(error, Awm2VoiceMapStatus::OverlappingZones,
                        "Voice zones overlap within the same AWM2 element");
    }

    zones_.push_back(zone);
    return Awm2VoiceMapStatus::Prepared;
}

Awm2VoiceMapResult Awm2VoiceMap::prepareLayerNote(
    const LayerNoteRequest& request,
    std::uint8_t channel,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    bool allowHypothesis) const {
    return prepareNote(request, channel, samples, busMap,
                       Awm2VoiceZoneKind::Melodic, 0xff, allowHypothesis);
}

Awm2VoiceMapResult Awm2VoiceMap::prepareDrumNote(
    const LayerNoteRequest& request,
    std::uint8_t drumSetupIndex,
    std::uint8_t channel,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    bool allowHypothesis) const {
    if (drumSetupIndex >= 2)
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Drum Setup index must be 0 or 1");
    return prepareNote(request, channel, samples, busMap,
                       Awm2VoiceZoneKind::DrumSetup,
                       drumSetupIndex, allowHypothesis);
}

Awm2VoiceMapMultiResult Awm2VoiceMap::prepareLayerNotes(
    const LayerNoteRequest& request,
    const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
    std::uint8_t channelCount,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    bool allowHypothesis) const {
    return prepareNotes(request, channels, channelCount, samples, busMap,
                        Awm2VoiceZoneKind::Melodic, 0xff, allowHypothesis);
}

Awm2VoiceMapMultiResult Awm2VoiceMap::prepareDrumNotes(
    const LayerNoteRequest& request,
    std::uint8_t drumSetupIndex,
    const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
    std::uint8_t channelCount,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    bool allowHypothesis) const {
    if (drumSetupIndex >= 2) {
        Awm2VoiceMapMultiResult out;
        out.status = Awm2VoiceMapStatus::InvalidRequest;
        out.message = "Drum Setup index must be 0 or 1";
        return out;
    }
    return prepareNotes(request, channels, channelCount, samples, busMap,
                        Awm2VoiceZoneKind::DrumSetup, drumSetupIndex,
                        allowHypothesis);
}

Awm2VoiceMapMultiResult Awm2VoiceMap::prepareNotes(
    const LayerNoteRequest& request,
    const std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
    std::uint8_t channelCount,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    Awm2VoiceZoneKind kind,
    std::uint8_t drumSetupIndex,
    bool allowHypothesis) const {
    Awm2VoiceMapMultiResult out;
    const auto failMulti = [&out](Awm2VoiceMapStatus status,
                                  std::string_view message) {
        out.plans.clear();
        out.status = status;
        out.message = message;
        return out;
    };

    if (channelCount == 0 || channelCount > kMaxAwm2ElementsPerVoice)
        return failMulti(Awm2VoiceMapStatus::InvalidRequest,
                         "Element channel count must be between 1 and 4");
    for (std::uint8_t i = 0; i < channelCount; ++i) {
        if (channels[i] >= 32)
            return failMulti(Awm2VoiceMapStatus::InvalidRequest,
                             "Element channel is outside SWP00 range 0..31");
        for (std::uint8_t j = 0; j < i; ++j) {
            if (channels[i] == channels[j])
                return failMulti(Awm2VoiceMapStatus::InvalidRequest,
                                 "Element channels must be unique");
        }
    }

    std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> matchingElements{};
    std::uint8_t matchingCount = 0;
    for (const auto& zone : zones_) {
        if (zone.kind != kind ||
            (kind == Awm2VoiceZoneKind::DrumSetup &&
             zone.drumSetupIndex != drumSetupIndex) ||
            zone.bankMsb != request.voiceBankMsb ||
            zone.bankLsb != request.voiceBankLsb ||
            zone.programNumber != request.voiceNumber ||
            request.outputNote < zone.keyLow ||
            request.outputNote > zone.keyHigh ||
            request.inputVelocity < zone.velocityLow ||
            request.inputVelocity > zone.velocityHigh)
            continue;

        bool seen = false;
        for (std::uint8_t i = 0; i < matchingCount; ++i)
            seen = seen || matchingElements[i] == zone.elementIndex;
        if (seen) {
            return failMulti(Awm2VoiceMapStatus::OverlappingZones,
                             "More than one zone for the same element matches this key/velocity");
        }
        if (matchingCount >= kMaxAwm2ElementsPerVoice)
            return failMulti(Awm2VoiceMapStatus::TooManyElements,
                             "Voice maps more than four simultaneous AWM2 elements");
        matchingElements[matchingCount++] = zone.elementIndex;
    }

    if (matchingCount == 0)
        return failMulti(Awm2VoiceMapStatus::NoMatchingZone,
                         "No voice zone matches this bank/program/key/velocity combination");
    if (matchingCount > channelCount)
        return failMulti(Awm2VoiceMapStatus::InsufficientChannels,
                         "Not enough distinct SWP00 channels were supplied for all matching elements");

    // Use an ascending element order so bundle file ordering cannot change
    // playback/channel allocation or regression-test results. Keep the loops
    // explicitly bounded by the fixed array size for static analyzers.
    for (std::size_t i = 1; i < matchingElements.size(); ++i) {
        if (i >= matchingCount)
            break;
        const auto value = matchingElements[i];
        auto position = i;
        while (position > 0 &&
               matchingElements[position - 1] > value) {
            matchingElements[position] = matchingElements[position - 1];
            --position;
        }
        matchingElements[position] = value;
    }
    for (std::uint8_t i = 0; i < matchingCount; ++i) {
        const auto prepared = prepareNote(
            request, channels[i], samples, busMap, kind, drumSetupIndex,
            allowHypothesis, matchingElements[i]);
        if (!prepared.prepared())
            return failMulti(prepared.status, prepared.message.view());
        out.plans.push_back(prepared.plan);
    }
    out.status = Awm2VoiceMapStatus::Prepared;
    return out;
}

Awm2VoiceMapResult Awm2VoiceMap::prepareNote(
    const LayerNoteRequest& request,
    std::uint8_t channel,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap,
    Awm2VoiceZoneKind kind,
    std::uint8_t drumSetupIndex,
    bool allowHypothesis,
    std::uint8_t requestedElementIndex) const {
    if (channel >= 32 || request.voiceNumber < 1 || request.voiceNumber > 128 ||
        request.inputNote > 127 || request.outputNote > 127 ||
        request.inputVelocity == 0 || request.inputVelocity > 127 ||
        request.voiceBankMsb > 127 || request.voiceBankLsb > 127) {
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Layer note contains an invalid channel, bank, program, note or velocity");
    }

    if (request.detuneTenthsHz != decodeCs1xDetuneTenthsHz(request.detuneRaw)) {
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Layer note Detune value does not match its original two SysEx bytes");
    }


    const Awm2VoiceZone* selected = nullptr;
    for (const auto& zone : zones_) {
        if (zone.kind != kind ||
            (kind == Awm2VoiceZoneKind::DrumSetup &&
             zone.drumSetupIndex != drumSetupIndex) ||
            (requestedElementIndex != 0xff &&
             zone.elementIndex != requestedElementIndex) ||
            zone.bankMsb != request.voiceBankMsb ||
            zone.bankLsb != request.voiceBankLsb ||
            zone.programNumber != request.voiceNumber)
            continue;
        if (request.outputNote < zone.keyLow || request.outputNote > zone.keyHigh ||
            request.inputVelocity < zone.velocityLow ||
            request.inputVelocity > zone.velocityHigh)
            continue;
        if (selected) {
            return result(
                Awm2VoiceMapStatus::MultipleMatchingElements,
                "More than one AWM2 element matches this note; grouped multi-channel dispatch is required");
        }
        selected = &zone;
    }

    if (!selected)
        return result(Awm2VoiceMapStatus::NoMatchingZone,
                      "No voice zone matches this bank/program/key/velocity combination");

    if (selected->evidence == WaveMapEvidence::Hypothesis && !allowHypothesis)
        return result(Awm2VoiceMapStatus::EvidenceNotVerified,
                      "Selected voice zone is hypothesis-only");

    const auto* sample = samples.find(selected->sampleId);
    if (!sample)
        return result(Awm2VoiceMapStatus::MissingSample,
                      "Selected voice zone references a missing AWM2 sample record");

    Awm2SampleMap validator;
    const auto validation = validator.validate(*sample, busMap, allowHypothesis);
    if (!validation.valid()) {
        const auto status = validation.status == SampleMapStatus::EvidenceNotVerified
            ? Awm2VoiceMapStatus::EvidenceNotVerified
            : Awm2VoiceMapStatus::InvalidSample;
        return result(status, validation.message.view());
    }

    Awm2VoicePlaybackPlan plan;
    plan.zoneId = selected->id;
    plan.sampleId = selected->sampleId;
    plan.kind = selected->kind;
    plan.drumSetupIndex = selected->drumSetupIndex;
    plan.channel = channel;
    plan.layerIndex = request.layerIndex;
    plan.bankMsb = request.voiceBankMsb;
    plan.bankLsb = request.voiceBankLsb;
    plan.programNumber = request.voiceNumber;
    plan.elementIndex = selected->elementIndex;
    plan.inputNote = request.inputNote;
    plan.outputNote = request.outputNote;
    plan.velocity = request.inputVelocity;
    plan.rootKey = selected->rootKey;
    plan.semitoneOffset =
        static_cast<std::int16_t>(static_cast<int>(request.outputNote) -
                                  static_cast<int>(selected->rootKey));
    plan.fineTuneCents = selected->fineTuneCents;
    plan.rootPitchWord = selected->rootPitchWord;
    const auto basePitchWord = transposeSwp00PitchWord(
        selected->rootPitchWord, plan.semitoneOffset, selected->fineTuneCents);
    if (!basePitchWord)
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Root pitch cannot be represented by the SWP00 pitch register");
    const auto pitchBaseWord = offsetSwp00PitchWordByDetuneTenthsHz(
        *basePitchWord, request.outputNote, selected->fineTuneCents,
        request.detuneTenthsHz);
    if (!pitchBaseWord)
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "CS1x Detune would produce a non-positive or unrepresentable SWP00 pitch");
    plan.pitchBaseRegisterWord = *pitchBaseWord;
    plan.pitchModulationCents = request.pitchModulationCents;
    plan.rpnFineTuneDelta = request.rpnFineTuneDelta;
    plan.rpnCoarseTuneSemitones = request.rpnCoarseTuneSemitones;
    const auto pitchWord = transposeSwp00PitchWordWithRpnTuning(
        *pitchBaseWord, request.rpnCoarseTuneSemitones,
        request.rpnFineTuneDelta, request.pitchModulationCents);
    if (!pitchWord)
        return result(Awm2VoiceMapStatus::InvalidRequest,
                      "Live Pitch Bend/Aftertouch would produce an unrepresentable SWP00 pitch");
    plan.pitchRegisterWord = *pitchWord;
    plan.sampleAddress = sample->loopAnchorAddress;
    plan.preLoopSamples = static_cast<std::uint16_t>(sample->preLoopSamples);
    plan.loopSamples = static_cast<std::uint16_t>(sample->loopSamples);
    plan.sampleFormatControl = sample->formatControl;
    plan.volume = request.volume;
    plan.panRaw = request.panRaw;
    plan.chorusSend = request.chorusSend;
    plan.reverbSend = request.reverbSend;
    plan.variationSend = request.variationSend;
    plan.detuneRaw = request.detuneRaw;
    plan.detuneTenthsHz = request.detuneTenthsHz;
    plan.rawLayerParameterBytes = request.rawLayerParameterBytes;
    plan.effectiveLayerParameterBytes = request.effectiveLayerParameterBytes;
    plan.effectiveMultiPartParameterBytes = request.effectiveMultiPartParameterBytes;
    plan.controlOffsets = request.controlOffsets;
    plan.commonParameters = request.commonParameters;
    plan.swp00Controls = selected->swp00Controls;

    FixedString<255> error;
    if (!encodeSwp00SampleRegisterWrites(*sample, channel, busMap,
                                         plan.sampleRegisterWrites,
                                         allowHypothesis, &error))
        return result(Awm2VoiceMapStatus::InvalidSample, error.view());

    Awm2VoiceMapResult out;
    out.status = Awm2VoiceMapStatus::Prepared;
    out.plan = std::move(plan);
    return out;
}

bool applySwp00SampleRegisterWrites(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    std::string* error) {
    if (error) error->clear();
    if (plan.channel >= 32) {
        if (error) *error = "Prepared sample plan has an invalid SWP00 channel";
        return false;
    }
    if (plan.sampleAddress >= Swp00WaveBusMap::addressSpaceBytes) {
        if (error) *error = "Prepared sample plan address exceeds the SWP00 24-bit bus";
        return false;
    }

    constexpr std::array<std::uint8_t, 8> kRegisters{{
        0x0a, 0x0b, 0x30, 0x31, 0x32, 0x33, 0x36, 0x37
    }};
    const auto channelRegister = [channel = plan.channel](std::uint8_t reg) {
        return static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
    };

    // Validate the whole write sequence before touching the DSP so a stale or
    // modified playback plan cannot partially program another channel/block.
    const std::array<std::uint8_t, 8> expectedValues{{
        static_cast<std::uint8_t>(plan.preLoopSamples >> 8),
        static_cast<std::uint8_t>(plan.preLoopSamples),
        plan.sampleFormatControl,
        static_cast<std::uint8_t>(plan.sampleAddress >> 16),
        static_cast<std::uint8_t>(plan.sampleAddress >> 8),
        static_cast<std::uint8_t>(plan.sampleAddress),
        static_cast<std::uint8_t>(plan.loopSamples >> 8),
        static_cast<std::uint8_t>(plan.loopSamples)
    }};

    for (std::size_t i = 0; i < kRegisters.size(); ++i) {
        if (plan.sampleRegisterWrites[i].address != channelRegister(kRegisters[i])) {
            if (error) *error = "Prepared sample plan contains an unexpected SWP00 register address";
            return false;
        }
        if (plan.sampleRegisterWrites[i].value != expectedValues[i]) {
            if (error) *error = "Prepared sample plan register value does not match its canonical sample fields";
            return false;
        }
    }

    for (const auto& write : plan.sampleRegisterWrites)
        swp.write_register(write.address, write.value);

    return true;
}

bool applySwp00PitchRegisterWrite(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    std::string* error) {
    if (error) error->clear();
    if (plan.channel >= 32) {
        if (error) *error = "Prepared pitch plan has an invalid SWP00 channel";
        return false;
    }
    if (plan.detuneTenthsHz != decodeCs1xDetuneTenthsHz(plan.detuneRaw)) {
        if (error) *error = "Prepared Detune value does not match its original two SysEx bytes";
        return false;
    }
    const auto basePitch = transposeSwp00PitchWord(
        plan.rootPitchWord, plan.semitoneOffset, plan.fineTuneCents);
    std::optional<std::uint16_t> expectedBase;
    if (basePitch) {
        expectedBase = offsetSwp00PitchWordByDetuneTenthsHz(
            *basePitch, plan.outputNote, plan.fineTuneCents, plan.detuneTenthsHz);
    }
    const auto combinedModulationCents = static_cast<std::int16_t>(
        std::clamp(
            static_cast<int>(plan.pitchModulationCents) +
                static_cast<int>(plan.pitchBendCents),
            -7200, 7200));
    const auto expected = expectedBase
        ? transposeSwp00PitchWordWithRpnTuning(
              *expectedBase, plan.rpnCoarseTuneSemitones,
              plan.rpnFineTuneDelta, combinedModulationCents)
        : std::nullopt;
    if (!expectedBase || *expectedBase != plan.pitchBaseRegisterWord ||
        !expected || *expected != plan.pitchRegisterWord) {
        if (error) *error = "Prepared pitch word does not match canonical root pitch, Detune and live modulation";
        return false;
    }

    const auto channelRegister = [channel = plan.channel](std::uint8_t reg) {
        return static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
    };
    swp.write_register(channelRegister(0x34),
                       static_cast<std::uint8_t>(plan.pitchRegisterWord >> 8));
    swp.write_register(channelRegister(0x35),
                       static_cast<std::uint8_t>(plan.pitchRegisterWord));
    return true;
}

template <typename ErrorString>
bool applySwp00PlaybackRegistersImpl(
    Swp00& swp,
    const Awm2VoicePlaybackPlan& plan,
    ErrorString* error) {
    if (error) error->clear();
    if (plan.channel >= 32) {
        if (error) *error = "Prepared playback plan has an invalid SWP00 channel";
        return false;
    }
    if (plan.sampleAddress >= Swp00WaveBusMap::addressSpaceBytes) {
        if (error) *error = "Prepared playback plan sample address exceeds the SWP00 24-bit bus";
        return false;
    }

    constexpr std::array<std::uint8_t, 8> kSampleRegisters{{
        0x0a, 0x0b, 0x30, 0x31, 0x32, 0x33, 0x36, 0x37
    }};
    const auto channelRegister = [channel = plan.channel](std::uint8_t reg) {
        return static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
    };
    const std::array<std::uint8_t, 8> expectedSampleValues{{
        static_cast<std::uint8_t>(plan.preLoopSamples >> 8),
        static_cast<std::uint8_t>(plan.preLoopSamples),
        plan.sampleFormatControl,
        static_cast<std::uint8_t>(plan.sampleAddress >> 16),
        static_cast<std::uint8_t>(plan.sampleAddress >> 8),
        static_cast<std::uint8_t>(plan.sampleAddress),
        static_cast<std::uint8_t>(plan.loopSamples >> 8),
        static_cast<std::uint8_t>(plan.loopSamples)
    }};

    for (std::size_t i = 0; i < kSampleRegisters.size(); ++i) {
        if (plan.sampleRegisterWrites[i].address != channelRegister(kSampleRegisters[i]) ||
            plan.sampleRegisterWrites[i].value != expectedSampleValues[i]) {
            if (error) *error = "Prepared sample writes do not match the canonical playback plan";
            return false;
        }
    }

    if (plan.detuneTenthsHz != decodeCs1xDetuneTenthsHz(plan.detuneRaw)) {
        if (error) *error = "Prepared Detune value does not match its original two SysEx bytes";
        return false;
    }
    const auto basePitch = transposeSwp00PitchWord(
        plan.rootPitchWord, plan.semitoneOffset, plan.fineTuneCents);
    std::optional<std::uint16_t> expectedBase;
    if (basePitch) {
        expectedBase = offsetSwp00PitchWordByDetuneTenthsHz(
            *basePitch, plan.outputNote, plan.fineTuneCents, plan.detuneTenthsHz);
    }
    const auto combinedModulationCents = static_cast<std::int16_t>(
        std::clamp(
            static_cast<int>(plan.pitchModulationCents) +
                static_cast<int>(plan.pitchBendCents),
            -7200, 7200));
    const auto expected = expectedBase
        ? transposeSwp00PitchWordWithRpnTuning(
              *expectedBase, plan.rpnCoarseTuneSemitones,
              plan.rpnFineTuneDelta, combinedModulationCents)
        : std::nullopt;
    if (!expectedBase || *expectedBase != plan.pitchBaseRegisterWord ||
        !expected || *expected != plan.pitchRegisterWord) {
        if (error) *error = "Prepared pitch word does not match canonical root pitch, Detune and live modulation";
        return false;
    }

    // No writes are performed until both the entire sample block and pitch
    // pair have passed validation.
    for (const auto& write : plan.sampleRegisterWrites)
        swp.write_register(write.address, write.value);
    swp.write_register(channelRegister(0x34),
                       static_cast<std::uint8_t>(plan.pitchRegisterWord >> 8));
    swp.write_register(channelRegister(0x35),
                       static_cast<std::uint8_t>(plan.pitchRegisterWord));
    return true;

}

bool applySwp00PlaybackRegisters(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan, std::string* error) {
    return applySwp00PlaybackRegistersImpl(swp, plan, error);
}

bool applySwp00PlaybackRegisters(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan, FixedString<255>* error) {
    return applySwp00PlaybackRegistersImpl(swp, plan, error);
}


std::optional<Swp00KeyOnCommand> swp00KeyOnCommand(std::uint8_t channel) noexcept {
    if (channel >= 32)
        return std::nullopt;
    return Swp00KeyOnCommand{
        static_cast<std::uint16_t>(0x0bU - (channel >> 3U)),
        static_cast<std::uint8_t>(1U << (channel & 0x07U))
    };
}

template <typename ErrorString>
bool triggerSwp00VoiceKeyOnImpl(
    Swp00& swp, std::uint8_t channel, ErrorString* error) {
    if (error) error->clear();
    const auto command = swp00KeyOnCommand(channel);
    if (!command) {
        if (error) *error = "SWP00 Key On channel must be in the range 0..31";
        return false;
    }
    swp.write_register(command->registerAddress, command->voiceMask);
    return true;

}

bool triggerSwp00VoiceKeyOn(
    Swp00& swp, std::uint8_t channel, std::string* error) {
    return triggerSwp00VoiceKeyOnImpl(swp, channel, error);
}

bool triggerSwp00VoiceKeyOn(
    Swp00& swp, std::uint8_t channel, FixedString<255>* error) {
    return triggerSwp00VoiceKeyOnImpl(swp, channel, error);
}


template <typename ErrorString>
bool readSwp00VoiceEnvelopeStatusImpl(
    Swp00& swp, std::uint8_t channel, Swp00EnvelopeStatus& status,
    ErrorString* error) {
    if (error) error->clear();
    if (channel >= 32) {
        if (error) *error = "SWP00 envelope-status channel must be in the range 0..31";
        return false;
    }

    // State selector 2 (0x40..0x5F) returns the per-channel envelope status.
    swp.write_register(0x01, static_cast<std::uint8_t>(0x40U | channel));
    const auto raw = swp.read_register(0x01);
    status.mode = static_cast<std::uint8_t>(raw >> 6U);
    status.levelCode = static_cast<std::uint8_t>(raw & 0x3fU);
    // Mirrors SWP00 envelope_block::active(): DECAY_DONE is mode 3, and
    // attenuation at or above 0x800 is encoded by levelCode >= 0x20.
    status.active = status.mode != 3U || status.levelCode < 0x20U;
    return true;

}

bool readSwp00VoiceEnvelopeStatus(
    Swp00& swp, std::uint8_t channel, Swp00EnvelopeStatus& status,
    std::string* error) {
    return readSwp00VoiceEnvelopeStatusImpl(swp, channel, status, error);
}

bool readSwp00VoiceEnvelopeStatus(
    Swp00& swp, std::uint8_t channel, Swp00EnvelopeStatus& status,
    FixedString<255>* error) {
    return readSwp00VoiceEnvelopeStatusImpl(swp, channel, status, error);
}

template <typename ErrorString>
std::optional<std::uint8_t> findFirstInactiveSwp00VoiceImpl(
    Swp00& swp, ErrorString* error) {
    if (error) error->clear();
    for (std::uint8_t channel = 0; channel < 32; ++channel) {
        Swp00EnvelopeStatus status{};
        if (!readSwp00VoiceEnvelopeStatus(swp, channel, status, error))
            return std::nullopt;
        if (!status.active)
            return channel;
    }
    return std::nullopt;

}

std::optional<std::uint8_t> findFirstInactiveSwp00Voice(
    Swp00& swp, std::string* error) {
    return findFirstInactiveSwp00VoiceImpl(swp, error);
}

std::optional<std::uint8_t> findFirstInactiveSwp00Voice(
    Swp00& swp, FixedString<255>* error) {
    return findFirstInactiveSwp00VoiceImpl(swp, error);
}

template <typename ErrorString>
bool triggerSwp00VoiceReleaseImpl(
    Swp00& swp, std::uint8_t channel, std::uint8_t releaseSpeed,
    ErrorString* error) {
    if (error) error->clear();
    if (channel >= 32) {
        if (error) *error = "SWP00 release channel must be in the range 0..31";
        return false;
    }
    if (releaseSpeed > 0x7f) {
        if (error) *error = "SWP00 release speed must be a 7-bit value";
        return false;
    }

    const auto channelRegister = [channel](std::uint8_t reg) {
        return static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5) | (reg & 1U) | ((channel & 0x1fU) << 1));
    };
    // The SWP00 envelope reaches silence by moving to the maximum attenuation.
    // Set the target first; setting bit 7 on Decay Speed then enters release.
    swp.write_register(channelRegister(0x29), 0xff);
    swp.write_register(channelRegister(0x28),
                       static_cast<std::uint8_t>(0x80U | releaseSpeed));
    return true;

}

bool triggerSwp00VoiceRelease(
    Swp00& swp, std::uint8_t channel, std::uint8_t releaseSpeed,
    std::string* error) {
    return triggerSwp00VoiceReleaseImpl(swp, channel, releaseSpeed, error);
}

bool triggerSwp00VoiceRelease(
    Swp00& swp, std::uint8_t channel, std::uint8_t releaseSpeed,
    FixedString<255>* error) {
    return triggerSwp00VoiceReleaseImpl(swp, channel, releaseSpeed, error);
}

bool applySwp00PlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan, std::string* error) {
    if (!applySwp00PlaybackRegistersImpl(swp, plan, error))
        return false;
    return triggerSwp00VoiceKeyOnImpl(swp, plan.channel, error);
}

namespace {
template <typename ErrorString>
bool validateVoiceControlBlockImpl(
    const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis,
    ErrorString* error) {
    if (plan.channel >= 32) {
        if (error) *error = "Prepared voice-control plan has an invalid SWP00 channel";
        return false;
    }
    if (!plan.swp00Controls) {
        if (error) *error = "AWM2 zone has no explicit SWP00 voice-control register profile";
        return false;
    }
    if (plan.swp00Controls->sourceNote.empty()) {
        if (error) *error = "SWP00 voice-control profile has no provenance note";
        return false;
    }
    if (plan.swp00Controls->evidence == WaveMapEvidence::Hypothesis && !allowHypothesis) {
        if (error) *error = "SWP00 voice-control profile is hypothesis-only";
        return false;
    }
    if (plan.swp00Controls->registers[8] & 0x80U) {
        if (error) *error = "SWP00 Decay Speed profile has the release-trigger bit set; it cannot be used as a normal Key On profile";
        return false;
    }
    return true;

}
} // namespace

bool applySwp00VoiceControlRegisters(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis, std::string* error) {
    if (error) error->clear();
    if (!validateVoiceControlBlockImpl(plan, allowHypothesis, error))
        return false;

    for (std::uint8_t i = 0; i < 16; ++i) {
        const auto reg = static_cast<std::uint8_t>(0x20U + i);
        const auto address = static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5U) | (reg & 1U) | ((plan.channel & 0x1fU) << 1U));
        swp.write_register(address, plan.swp00Controls->registers[i]);
    }
    return true;
}

template <typename ErrorString>
bool applySwp00CompletePlaybackAndKeyOnImpl(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis, ErrorString* error) {
    if (error) error->clear();
    if (!validateVoiceControlBlockImpl(plan, allowHypothesis, error))
        return false;
    if (!applySwp00PlaybackRegistersImpl(swp, plan, error))
        return false;

    for (std::uint8_t i = 0; i < 16; ++i) {
        const auto reg = static_cast<std::uint8_t>(0x20U + i);
        const auto address = static_cast<std::uint16_t>(
            ((reg & 0x3eU) << 5U) | (reg & 1U) | ((plan.channel & 0x1fU) << 1U));
        swp.write_register(address, plan.swp00Controls->registers[i]);
    }
    return triggerSwp00VoiceKeyOnImpl(swp, plan.channel, error);

}

bool applySwp00CompletePlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis, std::string* error) {
    return applySwp00CompletePlaybackAndKeyOnImpl(swp, plan, allowHypothesis, error);
}

bool applySwp00CompletePlaybackAndKeyOn(
    Swp00& swp, const Awm2VoicePlaybackPlan& plan,
    bool allowHypothesis, FixedString<255>* error) {
    return applySwp00CompletePlaybackAndKeyOnImpl(swp, plan, allowHypothesis, error);
}

std::string_view awm2VoiceMapStatusName(Awm2VoiceMapStatus status) noexcept {
    switch (status) {
    case Awm2VoiceMapStatus::Prepared: return "prepared";
    case Awm2VoiceMapStatus::InvalidRequest: return "invalid-request";
    case Awm2VoiceMapStatus::InvalidZone: return "invalid-zone";
    case Awm2VoiceMapStatus::DuplicateZoneId: return "duplicate-zone-id";
    case Awm2VoiceMapStatus::OverlappingZones: return "overlapping-zones";
    case Awm2VoiceMapStatus::MultipleMatchingElements: return "multiple-matching-elements";
    case Awm2VoiceMapStatus::NoMatchingZone: return "no-matching-zone";
    case Awm2VoiceMapStatus::MissingSample: return "missing-sample";
    case Awm2VoiceMapStatus::InvalidSample: return "invalid-sample";
    case Awm2VoiceMapStatus::EvidenceNotVerified: return "evidence-not-verified";
    case Awm2VoiceMapStatus::MissingVoiceControlProfile: return "missing-voice-control-profile";
    case Awm2VoiceMapStatus::TooManyElements: return "too-many-elements";
    case Awm2VoiceMapStatus::InsufficientChannels: return "insufficient-channels";
    }
    return "unknown";
}

} // namespace cs1x

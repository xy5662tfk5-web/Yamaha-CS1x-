#include "cs1x/swp00_voice_dispatcher.hpp"

#include <iterator>
#include "cs1x/swp00.hpp"

#include <algorithm>
#include <utility>

namespace cs1x {
namespace {
int performanceBendCents(
    std::uint8_t rangeRaw, std::uint16_t wheelValue) noexcept {
    if (rangeRaw < 0x28 || rangeRaw > 0x58 || wheelValue > 0x3fff)
        return 0;
    const int rangeSemitones = static_cast<int>(rangeRaw) - 0x40;
    const int delta = static_cast<int>(wheelValue) - 8192;
    if (delta == 0 || rangeSemitones == 0)
        return 0;

    const int denominator = delta < 0 ? 8192 : 8191;
    const int numerator = delta * rangeSemitones * 100;
    return numerator >= 0
        ? (numerator + denominator / 2) / denominator
        : (numerator - denominator / 2) / denominator;
}

std::uint16_t channelRegister(std::uint8_t reg, std::uint8_t channel) noexcept {
    return static_cast<std::uint16_t>(
        ((reg & 0x3eU) << 5U) | (reg & 1U) | ((channel & 0x1fU) << 1U));
}

LayerNoteRequest makeMultiPartLayerRequest(
    const MultiPartNoteRequest& part) noexcept {
    LayerNoteRequest request;
    request.layerIndex = part.partIndex;
    request.voiceBankMsb = part.bankMsb;
    request.voiceBankLsb = part.bankLsb;
    request.voiceNumberRaw = part.programNumberRaw;
    request.voiceNumber = static_cast<std::uint8_t>(part.programNumberOneBased);
    request.inputNote = part.inputNote;
    request.outputNote = part.outputNote;
    request.inputVelocity = part.outputVelocity;
    request.pitchModulationCents = part.pitchModulationCents;
    request.rpnFineTuneDelta = part.rpnFineTuneDelta;
    request.rpnCoarseTuneSemitones = part.rpnCoarseTuneSemitones;
    request.volume = part.volume;
    request.panRaw = part.panRaw;
    request.velocitySensitivityDepth = part.rawParameters[0x0c];
    request.velocitySensitivityOffsetRaw = part.rawParameters[0x0d];
    request.chorusSend = part.rawParameters[0x12];
    request.reverbSend = part.rawParameters[0x13];
    request.variationSend = part.rawParameters[0x14];
    request.detuneRaw = part.detuneRaw;
    request.detuneTenthsHz = part.detuneTenthsHz;
    request.rawLayerParameterBytes = part.rawParameters;
    request.effectiveMultiPartParameterBytes = part.rawParameters;
    return request;
}
} // namespace

Swp00VoiceDispatcher::Swp00VoiceDispatcher(
    Swp00& swp,
    const Awm2VoiceMap& voices,
    const Awm2SampleMap& samples,
    const Swp00WaveBusMap& busMap) noexcept
    : swp_(swp), voices_(voices), samples_(samples), busMap_(busMap) {
    performancePitchBend_.fill(8192);
}

bool Swp00VoiceDispatcher::prepareRealtimeCapacity(
    std::size_t maxHeldNoteGroups,
    std::size_t maxVoicesPerGroup) noexcept {
    // Keep setup-time reservations finite; repeated Note Ons may create
    // multiple held groups for the same MIDI channel/key pair.
    // The shared SWP00 pool itself has only 32 physical voice channels.
    if (maxHeldNoteGroups == 0 || maxHeldNoteGroups > 16U * 128U ||
        maxVoicesPerGroup == 0 || maxVoicesPerGroup > 32U ||
        heldNotes_.size() > maxHeldNoteGroups)
        return false;

    if (preparedHeldNoteGroups_ != 0 &&
        (maxHeldNoteGroups < preparedHeldNoteGroups_ ||
         maxVoicesPerGroup < preparedVoicesPerGroup_))
        return false;

    try {
        heldNotes_.reserve(maxHeldNoteGroups);
        freeHeldNoteSlots_.reserve(maxHeldNoteGroups + 1U);

        for (auto& held : heldNotes_) {
            if (held.voices.size() > maxVoicesPerGroup ||
                held.monoPartVoices.size() > maxVoicesPerGroup)
                return false;
            held.voices.reserve(maxVoicesPerGroup);
            held.monoPartVoices.reserve(maxVoicesPerGroup);
        }

        for (auto& slot : freeHeldNoteSlots_) {
            slot.voices.reserve(maxVoicesPerGroup);
            slot.monoPartVoices.reserve(maxVoicesPerGroup);
        }

        const auto availableSlots = maxHeldNoteGroups + 1U - heldNotes_.size();
        while (freeHeldNoteSlots_.size() < availableSlots) {
            HeldNote slot;
            slot.voices.reserve(maxVoicesPerGroup);
            slot.monoPartVoices.reserve(maxVoicesPerGroup);
            freeHeldNoteSlots_.push_back(std::move(slot));
        }
    } catch (...) {
        return false;
    }

    preparedHeldNoteGroups_ = maxHeldNoteGroups;
    preparedVoicesPerGroup_ = maxVoicesPerGroup;
    return freeHeldNoteSlots_.size() + heldNotes_.size() == preparedHeldNoteGroups_ + 1U;
}

void Swp00VoiceDispatcher::resetForRuntimeReplacement() noexcept {
    // The caller has stopped all producers and the audio callback. Return
    // active HeldNote storage to its prepared pool before clearing the
    // hardware/software ownership tables.
    for (auto& held : heldNotes_)
        recycleUnusedHeldNote(std::move(held));
    heldNotes_.clear();

    voiceOwners_.fill(VoiceOwner{});
    envelopeBaselines_.fill(EnvelopeBaseline{});
    sustainPedalDown_.fill(false);
    performancePitchBend_.fill(8192);
    nextReleaseOrder_ = 1;
    stolenReleaseTailCount_.store(0, std::memory_order_relaxed);
}

bool Swp00VoiceDispatcher::canAddHeldNoteGroup(
    std::size_t voiceCount) const noexcept {
    if (!hasPreparedRealtimeCapacity())
        return true;
    return heldNotes_.size() < preparedHeldNoteGroups_ &&
           !freeHeldNoteSlots_.empty() &&
           voiceCount <= preparedVoicesPerGroup_;
}

bool Swp00VoiceDispatcher::canAppendToLastHeldNoteGroup(
    std::size_t additionalVoiceCount) const noexcept {
    if (!hasPreparedRealtimeCapacity())
        return true;
    if (heldNotes_.empty() ||
        heldNotes_.back().voices.size() > preparedVoicesPerGroup_)
        return false;
    return additionalVoiceCount <=
           preparedVoicesPerGroup_ - heldNotes_.back().voices.size();
}

void Swp00VoiceDispatcher::reserveHeldNoteStorage(
    HeldNote& held, std::size_t minimumVoices) {
    const auto target = hasPreparedRealtimeCapacity()
        ? preparedVoicesPerGroup_ : minimumVoices;
    held.voices.reserve(target);
    held.monoPartVoices.reserve(target);
}

bool Swp00VoiceDispatcher::acquireHeldNoteStorage(
    HeldNote& held, std::size_t minimumVoices) {
    if (!hasPreparedRealtimeCapacity()) {
        reserveHeldNoteStorage(held, minimumVoices);
        return true;
    }
    if (freeHeldNoteSlots_.empty() ||
        minimumVoices > preparedVoicesPerGroup_)
        return false;

    held = std::move(freeHeldNoteSlots_.back());
    freeHeldNoteSlots_.pop_back();

    // Clear only the elements; vector buffers stay attached to this slot.
    held.voices.clear();
    held.monoPartVoices.clear();
    held.midiChannel = 0;
    held.note = 0;
    held.multiPart = false;
    held.pendingRelease = false;
    held.releaseSpeedByOwner.fill(0);
    const bool capacityReady =
        held.voices.capacity() >= preparedVoicesPerGroup_ &&
        held.monoPartVoices.capacity() >= preparedVoicesPerGroup_;
    if (!capacityReady)
        recycleUnusedHeldNote(std::move(held));
    return capacityReady;
}

void Swp00VoiceDispatcher::recycleUnusedHeldNote(HeldNote&& held) noexcept {
    if (!hasPreparedRealtimeCapacity() ||
        freeHeldNoteSlots_.size() >= preparedHeldNoteGroups_ + 1U)
        return;
    held.voices.clear();
    held.monoPartVoices.clear();
    held.midiChannel = 0;
    held.note = 0;
    held.multiPart = false;
    held.pendingRelease = false;
    held.releaseSpeedByOwner.fill(0);
    freeHeldNoteSlots_.push_back(std::move(held));
}

void Swp00VoiceDispatcher::recycleAndEraseHeldNote(
    std::vector<HeldNote>::iterator held) {
    if (held == heldNotes_.end())
        return;
    if (hasPreparedRealtimeCapacity() &&
        freeHeldNoteSlots_.size() < preparedHeldNoteGroups_ + 1U) {
        held->voices.clear();
        held->monoPartVoices.clear();
        held->midiChannel = 0;
        held->note = 0;
        held->multiPart = false;
        held->pendingRelease = false;
        held->releaseSpeedByOwner.fill(0);
        freeHeldNoteSlots_.push_back(std::move(*held));
    }
    heldNotes_.erase(held);
}

std::uint8_t Swp00VoiceDispatcher::findInactiveVoiceForMultiPart(
    const MultiModeState& multi, std::uint8_t requestedPart,
    FixedString<255>& error, bool& blockedByElementReserve) {
    blockedByElementReserve = false;
    if (requestedPart >= MultiModeState::partCount) {
        error = "Multi Part index is outside 0..15";
        return 0xff;
    }

    std::array<std::uint8_t, 32> idleChannels{};
    std::size_t idleCount = 0;
    std::array<std::size_t, MultiModeState::partCount> activePartElements{};

    for (std::size_t channel = 0; channel < voiceOwners_.size(); ++channel) {
        Swp00EnvelopeStatus envelope{};
        if (!readSwp00VoiceEnvelopeStatus(
                swp_, static_cast<std::uint8_t>(channel), envelope, &error))
            return 0xff;

        if (!envelope.active) {
            // A one-shot may have ended naturally while its MIDI key remains
            // held. The released tone-generator element is now genuinely free.
            voiceOwners_[channel] = {};
            idleChannels[idleCount++] = static_cast<std::uint8_t>(channel);
            continue;
        }

        const auto& owner = voiceOwners_[channel];
        if (owner.kind == VoiceOwnerKind::MultiPart &&
            owner.partIndex < MultiModeState::partCount)
            ++activePartElements[owner.partIndex];
    }

    // Each Part's reserve protects that many tone-generator elements, not
    // MIDI notes. A mapped note currently consumes one SWP00 element/channel.
    // Keep enough idle elements for every other Part to reach its reservation.
    std::size_t elementsStillReservedForOthers = 0;
    for (std::size_t partIndex = 0;
         partIndex < MultiModeState::partCount; ++partIndex) {
        if (partIndex == requestedPart)
            continue;
        const auto* part = multi.findPart(partIndex);
        if (!part)
            continue;
        const auto reserve = static_cast<std::size_t>(part->elementReserve());
        if (activePartElements[partIndex] < reserve)
            elementsStillReservedForOthers +=
                reserve - activePartElements[partIndex];
    }

    if (idleCount == 0)
        return 0xff;
    if (idleCount <= elementsStillReservedForOthers) {
        blockedByElementReserve = true;
        return 0xff;
    }
    return idleChannels[0];
}

std::size_t Swp00VoiceDispatcher::findInactiveVoiceChannelsForMultiPart(
    const MultiModeState& multi,
    std::uint8_t requestedPart,
    std::uint8_t requiredCount,
    std::array<std::uint8_t, kMaxAwm2ElementsPerVoice>& channels,
    FixedString<255>& error,
    bool& blockedByElementReserve) {
    blockedByElementReserve = false;
    channels.fill(0xff);
    if (requestedPart >= MultiModeState::partCount ||
        requiredCount == 0 || requiredCount > kMaxAwm2ElementsPerVoice) {
        error = "Multi Part element allocation request is outside the supported range";
        return 0;
    }

    std::array<std::uint8_t, 32> idleChannels{};
    std::size_t idleCount = 0;
    std::array<std::size_t, MultiModeState::partCount> activePartElements{};

    for (std::size_t channel = 0; channel < voiceOwners_.size(); ++channel) {
        Swp00EnvelopeStatus envelope{};
        if (!readSwp00VoiceEnvelopeStatus(
                swp_, static_cast<std::uint8_t>(channel), envelope, &error))
            return 0;

        if (!envelope.active) {
            voiceOwners_[channel] = {};
            idleChannels[idleCount++] = static_cast<std::uint8_t>(channel);
            continue;
        }

        const auto& owner = voiceOwners_[channel];
        if (owner.kind == VoiceOwnerKind::MultiPart &&
            owner.partIndex < MultiModeState::partCount)
            ++activePartElements[owner.partIndex];
    }

    std::size_t elementsStillReservedForOthers = 0;
    for (std::size_t partIndex = 0;
         partIndex < MultiModeState::partCount; ++partIndex) {
        if (partIndex == requestedPart)
            continue;
        const auto* part = multi.findPart(partIndex);
        if (!part)
            continue;
        const auto reserve = static_cast<std::size_t>(part->elementReserve());
        if (activePartElements[partIndex] < reserve)
            elementsStillReservedForOthers +=
                reserve - activePartElements[partIndex];
    }

    if (idleCount <= elementsStillReservedForOthers ||
        idleCount - elementsStillReservedForOthers < requiredCount) {
        blockedByElementReserve = elementsStillReservedForOthers != 0;
        return 0;
    }

    for (std::size_t i = 0; i < requiredCount; ++i)
        channels[i] = idleChannels[i];
    return requiredCount;
}

Swp00NoteOnResult Swp00VoiceDispatcher::noteOn(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    bool allowHypothesis) {
    Swp00NoteOnResult result;
    noteOnInto(performance, midiChannel, note, velocity, result, allowHypothesis);
    return result;
}

void Swp00VoiceDispatcher::noteOnInto(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    Swp00NoteOnResult& result,
    bool allowHypothesis) {
    result.status = Swp00NoteOnStatus::NoVoiceStarted;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;
    result.startedVoiceCount = 0;
    result.skippedUnsupportedParts = 0;
    result.shiftedOutOfRangeParts = 0;
    result.reserveBlockedPartCount = 0;
    result.layers.clear();

    if (midiChannel > 15) {
        result.status = Swp00NoteOnStatus::InvalidMidiChannel;
        return;
    }
    if (note > 127) {
        result.status = Swp00NoteOnStatus::InvalidNote;
        return;
    }
    if (velocity == 0 || velocity > 127) {
        result.status = Swp00NoteOnStatus::InvalidVelocity;
        return;
    }

    FixedCapacityVector<LayerNoteRequest, 4> requests;
    routePerformanceNoteOnInto(performance, note, velocity, requests);
    if (requests.empty()) {
        result.status = Swp00NoteOnStatus::NoMatchingLayers;
        return;
    }

    // Probe each Performance layer before allocating any live channels. This
    // gives the held-note group its true physical voice count, including every
    // simultaneous AWM2 element rather than just the number of MIDI layers.
    constexpr std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> probeChannels{{
        0, 1, 2, 3
    }};
    std::array<Awm2VoiceMapMultiResult, 4> probes{};
    std::array<std::size_t, 4> voiceCounts{};
    std::size_t expectedVoiceCount = 0;
    for (std::size_t index = 0; index < requests.size(); ++index) {
        probes[index] = voices_.prepareLayerNotes(
            requests[index], probeChannels,
            static_cast<std::uint8_t>(probeChannels.size()),
            samples_, busMap_, allowHypothesis);
        if (probes[index].prepared()) {
            voiceCounts[index] = probes[index].plans.size();
            expectedVoiceCount += voiceCounts[index];
        }
    }

    result.layers.reserve(requests.size());
    if (expectedVoiceCount == 0) {
        for (std::size_t index = 0; index < requests.size(); ++index) {
            Swp00LayerDispatchResult layerResult;
            layerResult.layerIndex = requests[index].layerIndex;
            layerResult.receivedVelocity = requests[index].inputVelocity;
            layerResult.appliedVelocity = requests[index].inputVelocity;
            layerResult.voiceMapStatus = probes[index].status;
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = probes[index].message.view();
            result.layers.push_back(std::move(layerResult));
        }
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        return;
    }

    if (!canAddHeldNoteGroup(expectedVoiceCount)) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }

    HeldNote held;
    if (!acquireHeldNoteStorage(held, expectedVoiceCount)) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }
    held.midiChannel = midiChannel;
    held.note = note;

    std::size_t completedLayerCount = 0;
    for (std::size_t requestIndex = 0;
         requestIndex < requests.size(); ++requestIndex) {
        const auto& request = requests[requestIndex];
        Swp00LayerDispatchResult layerResult;
        layerResult.layerIndex = request.layerIndex;
        layerResult.receivedVelocity = request.inputVelocity;
        layerResult.appliedVelocity = request.inputVelocity;

        const auto& probe = probes[requestIndex];
        layerResult.voiceMapStatus = probe.status;
        if (!probe.prepared()) {
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = probe.message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        const auto requiredChannels = voiceCounts[requestIndex];
        std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> assignedChannels{{
            0xff, 0xff, 0xff, 0xff
        }};
        std::array<std::uint8_t, 32> releasedTailChannels{};
        std::size_t releasedTailCount = 0;
        std::size_t foundChannels = 0;
        FixedString<255> error;
        for (std::size_t channelIndex = 0;
             channelIndex < voiceOwners_.size(); ++channelIndex) {
            Swp00EnvelopeStatus envelope{};
            if (!readSwp00VoiceEnvelopeStatus(
                    swp_, static_cast<std::uint8_t>(channelIndex),
                    envelope, &error))
                break;
            if (!envelope.active) {
                // A one-shot may have ended naturally while its MIDI key
                // remains held. The channel is physically free and can be
                // assigned again; detach its stale note-group lease below.
                voiceOwners_[channelIndex] = {};
                if (foundChannels < requiredChannels)
                    assignedChannels[foundChannels++] =
                        static_cast<std::uint8_t>(channelIndex);
                continue;
            }

            // A Note-Off release tail is eligible for reclamation; a voice
            // still held by the performer is never stolen by this policy.
            const auto& owner = voiceOwners_[channelIndex];
            if (owner.kind != VoiceOwnerKind::None && owner.releaseTail &&
                releasedTailCount < releasedTailChannels.size())
                releasedTailChannels[releasedTailCount++] =
                    static_cast<std::uint8_t>(channelIndex);
        }

        if (!error.empty()) {
            layerResult.status = Swp00LayerDispatchStatus::RegisterReadFailed;
            layerResult.message = error.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        const auto additionalChannels = requiredChannels - foundChannels;
        if (additionalChannels != 0 &&
            releasedTailCount >= additionalChannels) {
            // Reclaim the oldest release tails first. These note groups have
            // already received Note-Off and have no remaining HeldNote key
            // bookkeeping, so a later MIDI Note-Off cannot terminate a new key.
            std::sort(releasedTailChannels.begin(),
                      releasedTailChannels.begin() +
                          static_cast<std::ptrdiff_t>(releasedTailCount),
                      [this](std::uint8_t left, std::uint8_t right) {
                          return voiceOwners_[left].releaseOrder <
                                 voiceOwners_[right].releaseOrder;
                      });

            for (std::size_t tail = 0;
                 tail < releasedTailCount &&
                     foundChannels < requiredChannels; ++tail) {
                const auto channel = releasedTailChannels[tail];
                if (!voiceOwners_[channel].releaseTail)
                    continue;
                if (!swp_.silence_voice_immediately(channel)) {
                    error = "SWP00 failed to reclaim an already released voice tail";
                    break;
                }
                voiceOwners_[channel] = {};
                assignedChannels[foundChannels++] = channel;
                stolenReleaseTailCount_.fetch_add(
                    1, std::memory_order_relaxed);
            }
        }

        if (!error.empty()) {
            layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
            layerResult.message = error.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }
        if (foundChannels < requiredChannels) {
            layerResult.status = Swp00LayerDispatchStatus::NoIdleVoice;
            layerResult.message =
                "SWP00 has no free channels or reclaimable Note-Off release tails for every AWM2 element";
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        // Detach old held-note references before reusing naturally completed
        // one-shots. Their later Note Off must not release a newer element.
        for (auto& previousNote : heldNotes_) {
            auto& leases = previousNote.voices;
            leases.erase(
                std::remove_if(
                    leases.begin(), leases.end(),
                    [&assignedChannels, requiredChannels](const VoiceLease& lease) {
                        for (std::size_t i = 0; i < requiredChannels; ++i)
                            if (lease.channel == assignedChannels[i])
                                return true;
                        return false;
                    }),
                leases.end());
        }

        // A prior Note Off leaves the release-trigger bit in Decay Speed.
        // Restore each channel's baseline before preparing/restarting it.
        for (std::size_t i = 0; i < requiredChannels; ++i) {
            const auto channel = assignedChannels[i];
            auto& baseline = envelopeBaselines_[channel];
            if (!baseline.valid)
                continue;
            swp_.write_register(channelRegister(0x29, channel),
                                baseline.decayLevel);
            swp_.write_register(channelRegister(0x28, channel),
                                baseline.decaySpeed);
            baseline.valid = false;
        }

        const auto prepared = voices_.prepareLayerNotes(
            request, assignedChannels,
            static_cast<std::uint8_t>(requiredChannels),
            samples_, busMap_, allowHypothesis);
        layerResult.voiceMapStatus = prepared.status;
        if (!prepared.prepared()) {
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = prepared.message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        // Validate every element's control block and pitch before the first
        // Key On. A two-element voice must not start as a one-element voice
        // merely because its second profile is missing or malformed.
        std::array<Awm2VoicePlaybackPlan, kMaxAwm2ElementsPerVoice> plans{};
        bool plansValid = true;
        for (std::size_t i = 0; i < prepared.plans.size(); ++i) {
            plans[i] = prepared.plans[i];
            auto& playbackPlan = plans[i];
            if (!playbackPlan.swp00Controls) {
                layerResult.status =
                    Swp00LayerDispatchStatus::MissingVoiceControlProfile;
                layerResult.message =
                    "An AWM2 element has no explicit SWP00 0x20..0x2F control-register profile";
                plansValid = false;
                break;
            }

            const auto bendCents = performanceBendCents(
                performance.common.pitchBendControl,
                performancePitchBend_[midiChannel]);
            playbackPlan.pitchBendCents =
                static_cast<std::int16_t>(bendCents);
            if (bendCents != 0) {
                const auto pitchWord = transposeSwp00PitchWordWithRpnTuning(
                    playbackPlan.pitchBaseRegisterWord,
                    playbackPlan.rpnCoarseTuneSemitones,
                    playbackPlan.rpnFineTuneDelta,
                    static_cast<std::int16_t>(std::clamp(
                        static_cast<int>(playbackPlan.pitchModulationCents) +
                            static_cast<int>(playbackPlan.pitchBendCents),
                        -7200, 7200)));
                if (!pitchWord) {
                    layerResult.status =
                        Swp00LayerDispatchStatus::VoiceMapRejected;
                    layerResult.message =
                        "Performance Pitch Bend exceeds the SWP00 pitch range for an AWM2 element";
                    plansValid = false;
                    break;
                }
                playbackPlan.pitchRegisterWord = *pitchWord;
            }

            if (performanceControlCalibration_) {
                layerResult.calibratedPerformanceControlRegisterCount =
                    static_cast<std::uint8_t>(
                        layerResult.calibratedPerformanceControlRegisterCount +
                        performanceControlCalibration_->apply(
                            playbackPlan.effectiveLayerParameterBytes,
                            playbackPlan.swp00Controls->registers));
            }
        }
        if (!plansValid) {
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        layerResult.elementCount =
            static_cast<std::uint8_t>(prepared.plans.size());
        std::uint8_t startedElementsInLayer = 0;
        bool allElementsStarted = true;
        for (std::size_t i = 0; i < prepared.plans.size(); ++i) {
            auto& playbackPlan = plans[i];
            const auto channel = playbackPlan.channel;
            if (!applySwp00CompletePlaybackAndKeyOn(
                    swp_, playbackPlan, allowHypothesis, &error)) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = error.view();
                allElementsStarted = false;
                break;
            }

            layerResult.elementChannels[i] = channel;
            layerResult.elementZoneIds[i] = playbackPlan.zoneId;
            if (i == 0) {
                layerResult.channel = channel;
                layerResult.voiceZoneId = playbackPlan.zoneId;
            }

            voiceOwners_[channel] = {
                VoiceOwnerKind::Performance, 0xff, midiChannel
            };
            VoiceLease lease;
            lease.layerIndex = request.layerIndex;
            lease.channel = channel;
            lease.pitchBaseRegisterWord = playbackPlan.pitchBaseRegisterWord;
            lease.performancePlaybackPlan = playbackPlan;
            lease.hasPerformancePlaybackPlan = true;
            held.voices.push_back(std::move(lease));
            ++result.startedVoiceCount;
            ++startedElementsInLayer;
        }

        if (allElementsStarted) {
            layerResult.status = Swp00LayerDispatchStatus::Started;
            ++completedLayerCount;
        } else {
            layerResult.elementCount = startedElementsInLayer;
        }
        result.layers.push_back(std::move(layerResult));
    }

    if (held.voices.empty()) {
        recycleUnusedHeldNote(std::move(held));
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        return;
    }

    heldNotes_.push_back(std::move(held));
    result.status = completedLayerCount == requests.size()
        ? Swp00NoteOnStatus::Started
        : Swp00NoteOnStatus::PartiallyStarted;
    return;
}

Swp00PerformancePitchUpdateResult
Swp00VoiceDispatcher::dispatchPerformancePitchBend(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t lsb,
    std::uint8_t msb) noexcept {
    Swp00PerformancePitchUpdateResult result;
    if (midiChannel > 15 || lsb > 127 || msb > 127 ||
        performance.common.pitchBendControl < 0x28 ||
        performance.common.pitchBendControl > 0x58)
        return result;

    const auto wheelValue = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(msb) << 7U) | lsb);
    performancePitchBend_[midiChannel] = wheelValue;
    result.bendCents = performanceBendCents(
        performance.common.pitchBendControl, wheelValue);
    result.accepted = true;

    for (auto& held : heldNotes_) {
        if (held.multiPart || held.midiChannel != midiChannel)
            continue;
        for (auto& lease : held.voices) {
            if (!lease.hasPerformancePlaybackPlan ||
                lease.channel >= 32 ||
                lease.pitchBaseRegisterWord == 0)
                continue;

            auto& plan = lease.performancePlaybackPlan;
            const int totalModulation = std::clamp(
                static_cast<int>(plan.pitchModulationCents) +
                    result.bendCents,
                -7200, 7200);
            const auto pitchWord = transposeSwp00PitchWordWithRpnTuning(
                lease.pitchBaseRegisterWord,
                plan.rpnCoarseTuneSemitones,
                plan.rpnFineTuneDelta,
                static_cast<std::int16_t>(totalModulation));
            if (!pitchWord) {
                ++result.failedVoiceCount;
                continue;
            }

            swp_.write_register(channelRegister(0x34, lease.channel),
                                static_cast<std::uint8_t>(*pitchWord >> 8U));
            swp_.write_register(channelRegister(0x35, lease.channel),
                                static_cast<std::uint8_t>(*pitchWord));
            plan.pitchBendCents = static_cast<std::int16_t>(result.bendCents);
            plan.pitchRegisterWord = *pitchWord;
            ++result.updatedVoiceCount;
        }
    }
    return result;
}

void Swp00VoiceDispatcher::setMultiPartMixerCalibration(
    const Swp00MultiPartMixerCalibration* calibration) noexcept {
    mixerCalibration_ = calibration;
}

void Swp00VoiceDispatcher::setPerformanceControlCalibration(
    const Swp00PerformanceControlCalibration* calibration) noexcept {
    performanceControlCalibration_ = calibration;
}

void Swp00VoiceDispatcher::setMultiPartControlCalibration(
    const Swp00MultiPartControlCalibration* calibration) noexcept {
    multiPartControlCalibration_ = calibration;
}

Swp00PerformanceControlUpdateResult
Swp00VoiceDispatcher::refreshHeldPerformanceControls(
    const DecodedPerformance& performance) noexcept {
    Swp00PerformanceControlUpdateResult result;
    if (!performanceControlCalibration_)
        return result;

    for (auto& held : heldNotes_) {
        if (held.multiPart)
            continue;

        for (auto& lease : held.voices) {
            if (!lease.hasPerformancePlaybackPlan ||
                lease.layerIndex >= performance.layers.size())
                continue;

            auto& plan = lease.performancePlaybackPlan;
            if (!plan.swp00Controls)
                continue;

            const auto& layer = performance.layers[lease.layerIndex];
            plan.rawLayerParameterBytes = layer.raw;
            plan.effectiveLayerParameterBytes = layer.effectiveParameterBytes();
            plan.controlOffsets = layer.controlOffsets();
            plan.commonParameters = performance.common;

            const auto previous = plan.swp00Controls->registers;
            performanceControlCalibration_->apply(
                plan.effectiveLayerParameterBytes,
                plan.swp00Controls->registers);

            bool voiceChanged = false;
            for (std::uint8_t parameter = 0;
                 parameter < Swp00PerformanceControlCalibration::parameterCount;
                 ++parameter) {
                if (!performanceControlCalibration_->hasCurve(parameter))
                    continue;

                const auto target =
                    performanceControlCalibration_->targetRegister(parameter);
                if (target >= plan.swp00Controls->registers.size() ||
                    previous[target] == plan.swp00Controls->registers[target])
                    continue;

                swp_.write_register(
                    channelRegister(static_cast<std::uint8_t>(0x20U + target),
                                    lease.channel),
                    plan.swp00Controls->registers[target]);
                ++result.updatedRegisterCount;
                voiceChanged = true;
            }
            if (voiceChanged)
                ++result.updatedVoiceCount;
        }
    }
    return result;
}

Swp00PerformanceControlUpdateResult
Swp00VoiceDispatcher::refreshHeldMultiPartToneControls(
    const MultiModeState& multi, std::uint8_t midiChannel) noexcept {
    Swp00PerformanceControlUpdateResult result;
    if (midiChannel > 15 || !multiPartControlCalibration_)
        return result;

    const auto updatePlan = [&](Awm2VoicePlaybackPlan& plan,
                                const MultiPartState& part) {
        if (!plan.swp00Controls)
            return;
        plan.rawLayerParameterBytes = part.raw();
        plan.effectiveMultiPartParameterBytes = part.raw();
        multiPartControlCalibration_->apply(
            plan.effectiveMultiPartParameterBytes,
            plan.swp00Controls->registers);
    };

    for (auto& held : heldNotes_) {
        if (!held.multiPart || held.midiChannel != midiChannel)
            continue;

        // Keep the destination image in sync for Mono/Same-Note fallback.
        // These snapshots are not currently sounding, so do not write them.
        for (auto& snapshot : held.monoPartVoices) {
            const auto* part = multi.findPart(snapshot.partIndex);
            if (!part)
                continue;
            updatePlan(snapshot.plan, *part);
            snapshot.lease.multiPartPlaybackPlan = snapshot.plan;
            snapshot.lease.hasMultiPartPlaybackPlan =
                snapshot.plan.swp00Controls.has_value();
        }

        for (auto& lease : held.voices) {
            if (!lease.hasMultiPartPlaybackPlan)
                continue;
            const auto* part = multi.findPart(lease.layerIndex);
            if (!part)
                continue;

            Swp00EnvelopeStatus envelope{};
            FixedString<255> error;
            if (!readSwp00VoiceEnvelopeStatus(
                    swp_, lease.channel, envelope, &error) || !envelope.active)
                continue;

            auto& plan = lease.multiPartPlaybackPlan;
            if (!plan.swp00Controls)
                continue;
            const auto previous = plan.swp00Controls->registers;
            updatePlan(plan, *part);

            bool voiceChanged = false;
            for (std::uint8_t parameter = 0;
                 parameter < Swp00MultiPartControlCalibration::parameterCount;
                 ++parameter) {
                if (!multiPartControlCalibration_->hasCurve(parameter))
                    continue;
                const auto target =
                    multiPartControlCalibration_->targetRegister(parameter);
                if (target >= plan.swp00Controls->registers.size() ||
                    previous[target] == plan.swp00Controls->registers[target])
                    continue;

                swp_.write_register(
                    channelRegister(static_cast<std::uint8_t>(0x20U + target),
                                    lease.channel),
                    plan.swp00Controls->registers[target]);
                ++result.updatedRegisterCount;
                voiceChanged = true;
            }
            if (voiceChanged)
                ++result.updatedVoiceCount;
        }
    }
    return result;
}

void Swp00VoiceDispatcher::setPortamentoCalibration(
    const Swp00PortamentoCalibration* calibration) noexcept {
    portamentoCalibration_ = calibration;
}

bool Swp00VoiceDispatcher::hasActiveMultiPartPortamento() const noexcept {
    for (const auto& held : heldNotes_) {
        if (!held.multiPart)
            continue;
        for (const auto& lease : held.voices) {
            if (lease.portamento.active &&
                lease.portamento.elapsedFrames < lease.portamento.totalFrames)
                return true;
        }
    }
    return false;
}

std::size_t Swp00VoiceDispatcher::advanceMultiPartPortamentoFrames(
    std::uint32_t frames) noexcept {
    if (frames == 0)
        return 0;
    std::size_t updated = 0;
    for (auto& held : heldNotes_) {
        if (!held.multiPart)
            continue;
        for (auto& lease : held.voices) {
            auto& ramp = lease.portamento;
            if (!ramp.active || ramp.totalFrames == 0)
                continue;
            const auto remaining = ramp.totalFrames - ramp.elapsedFrames;
            ramp.elapsedFrames += frames < remaining ? frames : remaining;
            const auto pitch = interpolateSwp00PitchWord(
                ramp.startPitchWord, ramp.targetPitchWord,
                ramp.elapsedFrames, ramp.totalFrames);
            if (!pitch)
                continue;
            swp_.write_register(channelRegister(0x34, lease.channel),
                                static_cast<std::uint8_t>(*pitch >> 8U));
            swp_.write_register(channelRegister(0x35, lease.channel),
                                static_cast<std::uint8_t>(*pitch));
            if (ramp.elapsedFrames >= ramp.totalFrames)
                ramp.active = false;
            ++updated;
        }
    }
    return updated;
}

bool Swp00VoiceDispatcher::applyMultiPartSystemEffect1(
    const MultiModeState& multi,
    const Swp00MegEffectCalibration& calibration,
    std::string* error) {
    return calibration.apply(multi.effect1(), swp_, error);
}

bool Swp00VoiceDispatcher::applyMultiPartSystemEffect1(
    const MultiModeState& multi,
    const Swp00MegEffectCalibration& calibration,
    FixedString<255>* error) {
    return calibration.apply(multi.effect1(), swp_, error);
}

std::size_t Swp00VoiceDispatcher::applyMultiPartMixerValues(
    const MultiPartNoteRequest& part,
    std::array<std::uint8_t, 16>& controlRegisters) const noexcept {
    if (!mixerCalibration_)
        return 0;

    std::size_t writes = 0;
    const auto apply = [&](Swp00MixerParameter parameter,
                           std::uint8_t xgValue,
                           std::uint8_t registerAddress) {
        const auto raw = mixerCalibration_->map(parameter, xgValue);
        if (!raw)
            return;
        controlRegisters[registerAddress - 0x20] = *raw;
        ++writes;
    };

    apply(Swp00MixerParameter::Volume, part.volume, 0x2e);
    apply(Swp00MixerParameter::Pan, part.panRaw, 0x2f);
    apply(Swp00MixerParameter::DryLevel, part.rawParameters[0x11], 0x2b);
    apply(Swp00MixerParameter::ChorusSend, part.rawParameters[0x12], 0x2c);
    apply(Swp00MixerParameter::ReverbSend, part.rawParameters[0x13], 0x2a);
    apply(Swp00MixerParameter::VariationSend, part.rawParameters[0x14], 0x2d);
    return writes;
}

std::size_t Swp00VoiceDispatcher::applyMultiPartMixerValues(
    const MultiPartState& part, std::uint8_t channel) noexcept {
    if (!mixerCalibration_)
        return 0;

    std::size_t writes = 0;
    const auto apply = [&](Swp00MixerParameter parameter,
                           std::uint8_t xgValue,
                           std::uint8_t registerAddress) {
        const auto raw = mixerCalibration_->map(parameter, xgValue);
        if (!raw)
            return;
        swp_.write_register(channelRegister(registerAddress, channel), *raw);
        ++writes;
    };

    apply(Swp00MixerParameter::Volume, part.volume(), 0x2e);
    apply(Swp00MixerParameter::Pan, part.panRaw(), 0x2f);
    apply(Swp00MixerParameter::DryLevel, part.raw()[0x11], 0x2b);
    apply(Swp00MixerParameter::ChorusSend, part.raw()[0x12], 0x2c);
    apply(Swp00MixerParameter::ReverbSend, part.raw()[0x13], 0x2a);
    apply(Swp00MixerParameter::VariationSend, part.raw()[0x14], 0x2d);
    return writes;
}

std::size_t Swp00VoiceDispatcher::applyMultiPartMixerValues(
    const MultiPartState& part, const XgDrumSetupState& drumSetups,
    std::uint8_t setupIndex, std::uint8_t note,
    std::uint8_t channel) noexcept {
    if (!mixerCalibration_ ||
        setupIndex >= XgDrumSetupState::setupCount ||
        note < XgDrumSetupState::minNoteNumber ||
        note > XgDrumSetupState::maxNoteNumber)
        return 0;

    const auto perKeyOrPart = [&](std::uint8_t offset,
                                  std::uint8_t fallback) {
        return drumSetups.hasValue(setupIndex, note, offset)
            ? drumSetups.value(setupIndex, note, offset)
            : fallback;
    };

    std::size_t writes = 0;
    const auto apply = [&](Swp00MixerParameter parameter,
                           std::uint8_t xgValue,
                           std::uint8_t registerAddress) {
        const auto raw = mixerCalibration_->map(parameter, xgValue);
        if (!raw)
            return;
        swp_.write_register(channelRegister(registerAddress, channel), *raw);
        ++writes;
    };

    // Drum Setup has per-key Level/Pan/FX overrides but no per-key Dry
    // control. Absent per-key values fall back to the owning Part value.
    apply(Swp00MixerParameter::Volume,
          perKeyOrPart(0x02, part.volume()), 0x2e);
    apply(Swp00MixerParameter::Pan,
          perKeyOrPart(0x04, part.panRaw()), 0x2f);
    apply(Swp00MixerParameter::DryLevel, part.raw()[0x11], 0x2b);
    apply(Swp00MixerParameter::ChorusSend,
          perKeyOrPart(0x06, part.raw()[0x12]), 0x2c);
    apply(Swp00MixerParameter::ReverbSend,
          perKeyOrPart(0x05, part.raw()[0x13]), 0x2a);
    apply(Swp00MixerParameter::VariationSend,
          perKeyOrPart(0x07, part.raw()[0x14]), 0x2d);
    return writes;
}

Swp00MultiPartMixerUpdateResult Swp00VoiceDispatcher::refreshMultiPartMixer(
    const MultiModeState& multi, std::uint8_t midiChannel) {
    Swp00MultiPartMixerUpdateResult result;
    if (midiChannel > 15) {
        result.message = "MIDI channel must be in the range 0..15";
        return result;
    }
    if (!mixerCalibration_) {
        result.message = "No dump/firmware-verified XG-to-SWP00 mixer calibration is installed";
        return result;
    }

    for (auto& held : heldNotes_) {
        if (!held.multiPart || held.midiChannel != midiChannel)
            continue;
        for (auto& snapshot : held.monoPartVoices) {
            const auto* part = multi.findPart(snapshot.partIndex);
            if (!part || !snapshot.plan.swp00Controls)
                continue;
            MultiPartNoteRequest mixerRequest;
            mixerRequest.volume = part->volume();
            mixerRequest.panRaw = part->panRaw();
            mixerRequest.rawParameters = part->raw();
            applyMultiPartMixerValues(
                mixerRequest, snapshot.plan.swp00Controls->registers);
        }
        for (auto& lease : held.voices) {
            const auto* part = multi.findPart(lease.layerIndex);
            if (!part) {
                ++result.failedVoiceCount;
                result.message = "Held Multi Part mixer lease has no matching Part state";
                continue;
            }

            Swp00EnvelopeStatus envelope{};
            FixedString<255> error;
            if (!readSwp00VoiceEnvelopeStatus(swp_, lease.channel, envelope, &error)) {
                ++result.failedVoiceCount;
                result.message = error.view();
                continue;
            }
            if (!envelope.active)
                continue;

            const auto writes = lease.drumSetupVoice
                ? applyMultiPartMixerValues(
                      *part, multi.drumSetups(), lease.drumSetupIndex,
                      held.note, lease.channel)
                : applyMultiPartMixerValues(*part, lease.channel);
            if (writes != 0) {
                ++result.updatedVoiceCount;
                result.updatedRegisterCount += writes;
            }
        }
    }
    return result;
}

Swp00NoteOnResult Swp00VoiceDispatcher::noteOnDrumSetup(
    const MultiModeState& multi,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    bool allowHypothesis,
    bool mergeWithPreviousGroup) {
    Swp00NoteOnResult result;
    noteOnDrumSetupInto(multi, midiChannel, note, velocity, result,
                        allowHypothesis, mergeWithPreviousGroup);
    return result;
}

void Swp00VoiceDispatcher::noteOnDrumSetupInto(
    const MultiModeState& multi,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    Swp00NoteOnResult& result,
    bool allowHypothesis,
    bool mergeWithPreviousGroup) {
    result.status = Swp00NoteOnStatus::NoVoiceStarted;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;
    result.startedVoiceCount = 0;
    result.skippedUnsupportedParts = 0;
    result.shiftedOutOfRangeParts = 0;
    result.reserveBlockedPartCount = 0;
    result.layers.clear();

    const auto routed = multi.routeDrumNoteOn(midiChannel, note, velocity);
    result.skippedUnsupportedParts = routed.skippedNonDrumParts;
    switch (routed.status) {
    case XgDrumNoteRouteStatus::InvalidMidiChannel:
        result.status = Swp00NoteOnStatus::InvalidMidiChannel;
        return;
    case XgDrumNoteRouteStatus::InvalidNote:
        result.status = Swp00NoteOnStatus::InvalidNote;
        return;
    case XgDrumNoteRouteStatus::InvalidVelocity:
        result.status = Swp00NoteOnStatus::InvalidVelocity;
        return;
    case XgDrumNoteRouteStatus::NoMatchingParts:
        result.status = Swp00NoteOnStatus::NoMatchingLayers;
        return;
    case XgDrumNoteRouteStatus::Routed:
        break;
    }

    constexpr std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> probeChannels{{
        0, 1, 2, 3
    }};
    std::array<LayerNoteRequest, MultiModeState::partCount> requests{};
    std::array<MultiPartNoteRequest, MultiModeState::partCount> mixerRequests{};
    std::array<Awm2VoiceMapMultiResult, MultiModeState::partCount> probes{};
    std::array<std::uint8_t, MultiModeState::partCount> elementCounts{};
    std::size_t expectedVoiceCount = 0;
    std::size_t rejectedPartCount = 0;

    for (std::size_t i = 0; i < routed.requestCount; ++i) {
        const auto& drum = routed.requests[i];
        const auto* part = multi.findPart(drum.partIndex);
        if (!part) {
            ++rejectedPartCount;
            continue;
        }

        auto& request = requests[i];
        request.layerIndex = drum.partIndex;
        request.voiceBankMsb = part->bankMsb();
        request.voiceBankLsb = part->bankLsb();
        request.voiceNumberRaw = part->programNumberRaw();
        request.voiceNumber =
            static_cast<std::uint8_t>(part->programNumberOneBased());
        request.inputNote = drum.inputNote;
        request.outputNote = drum.inputNote;
        request.inputVelocity = drum.outputVelocity;
        request.pitchModulationCents =
            part->pitchModulationCentsForNote(note);
        request.rpnFineTuneDelta = part->rpnFineTuneDelta();
        request.rpnCoarseTuneSemitones = part->rpnCoarseTuneSemitones();

        // Drum Setup Pitch Coarse/Fine are optional per-key overrides.
        if (drum.parameterPresent[0x00])
            request.pitchModulationCents +=
                (static_cast<int>(drum.parameterOverrides[0x00]) - 0x40) * 100;
        if (drum.parameterPresent[0x01])
            request.pitchModulationCents +=
                static_cast<int>(drum.parameterOverrides[0x01]) - 0x40;

        request.volume = drum.parameterPresent[0x02]
            ? drum.parameterOverrides[0x02] : part->volume();
        request.panRaw = drum.parameterPresent[0x04]
            ? drum.parameterOverrides[0x04] : part->panRaw();
        request.velocitySensitivityDepth = part->raw()[0x0c];
        request.velocitySensitivityOffsetRaw = part->raw()[0x0d];
        request.chorusSend = drum.parameterPresent[0x06]
            ? drum.parameterOverrides[0x06] : part->raw()[0x12];
        request.reverbSend = drum.parameterPresent[0x05]
            ? drum.parameterOverrides[0x05] : part->raw()[0x13];
        request.variationSend = drum.parameterPresent[0x07]
            ? drum.parameterOverrides[0x07] : part->raw()[0x14];
        request.detuneRaw = {{part->raw()[0x09], part->raw()[0x0a]}};
        request.detuneTenthsHz = static_cast<std::int16_t>(
            decodeCs1xDetuneTenthsHz(request.detuneRaw));
        request.rawLayerParameterBytes = part->raw();
        request.effectiveMultiPartParameterBytes = part->raw();

        auto& mixerRequest = mixerRequests[i];
        mixerRequest.volume = request.volume;
        mixerRequest.panRaw = request.panRaw;
        mixerRequest.rawParameters = part->raw();
        mixerRequest.rawParameters[0x12] = request.chorusSend;
        mixerRequest.rawParameters[0x13] = request.reverbSend;
        mixerRequest.rawParameters[0x14] = request.variationSend;

        probes[i] = voices_.prepareDrumNotes(
            request, drum.setupIndex, probeChannels,
            static_cast<std::uint8_t>(probeChannels.size()),
            samples_, busMap_, allowHypothesis);
        if (probes[i].prepared()) {
            elementCounts[i] =
                static_cast<std::uint8_t>(probes[i].plans.size());
            expectedVoiceCount += elementCounts[i];
        } else {
            ++rejectedPartCount;
        }
    }

    if (expectedVoiceCount > 32) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }

    if (expectedVoiceCount == 0) {
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        result.layers.reserve(routed.requestCount);
        for (std::size_t i = 0; i < routed.requestCount; ++i) {
            Swp00LayerDispatchResult layerResult;
            layerResult.layerIndex = routed.requests[i].partIndex;
            layerResult.receivedVelocity = routed.requests[i].receivedVelocity;
            layerResult.appliedVelocity = routed.requests[i].outputVelocity;
            layerResult.drumSetupIndex = routed.requests[i].setupIndex;
            layerResult.voiceMapStatus = probes[i].status;
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = probes[i].message.view();
            result.layers.push_back(std::move(layerResult));
        }
        return;
    }

    const bool mergeCandidate =
        mergeWithPreviousGroup && !heldNotes_.empty() &&
        heldNotes_.back().multiPart && !heldNotes_.back().pendingRelease &&
        heldNotes_.back().midiChannel == midiChannel &&
        heldNotes_.back().note == note;
    const bool hasCapacity = mergeCandidate
        ? canAppendToLastHeldNoteGroup(expectedVoiceCount)
        : canAddHeldNoteGroup(expectedVoiceCount);
    if (!hasCapacity) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }

    HeldNote held;
    if (!acquireHeldNoteStorage(held, expectedVoiceCount)) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }
    held.midiChannel = midiChannel;
    held.note = note;
    held.multiPart = true;
    result.layers.reserve(routed.requestCount);

    for (std::size_t i = 0; i < routed.requestCount; ++i) {
        const auto& drum = routed.requests[i];
        const auto* part = multi.findPart(drum.partIndex);
        Swp00LayerDispatchResult layerResult;
        layerResult.layerIndex = drum.partIndex;
        layerResult.receivedVelocity = drum.receivedVelocity;
        layerResult.appliedVelocity = drum.outputVelocity;
        layerResult.drumSetupIndex = drum.setupIndex;

        if (!part || !probes[i].prepared()) {
            layerResult.voiceMapStatus = probes[i].status;
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = probes[i].message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        const auto requiredChannels = elementCounts[i];
        std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> assignedChannels{{
            0xff, 0xff, 0xff, 0xff
        }};
        FixedString<255> error;
        bool blockedByElementReserve = false;
        const auto foundChannels = findInactiveVoiceChannelsForMultiPart(
            multi, drum.partIndex, requiredChannels,
            assignedChannels, error, blockedByElementReserve);
        if (foundChannels != requiredChannels) {
            if (!error.empty()) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = error.view();
            } else if (blockedByElementReserve) {
                layerResult.status = Swp00LayerDispatchStatus::NoVoiceDueToElementReserve;
                layerResult.message =
                    "Idle SWP00 elements are protected by other Multi Parts' Element Reserve";
                ++result.reserveBlockedPartCount;
            } else {
                layerResult.status = Swp00LayerDispatchStatus::NoIdleVoice;
                layerResult.message =
                    "Not enough idle SWP00 channels for every matching Drum Setup element";
            }
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        for (std::size_t element = 0; element < requiredChannels; ++element) {
            const auto channel = assignedChannels[element];
            auto& baseline = envelopeBaselines_[channel];
            if (baseline.valid) {
                swp_.write_register(channelRegister(0x29, channel), baseline.decayLevel);
                swp_.write_register(channelRegister(0x28, channel), baseline.decaySpeed);
                baseline.valid = false;
            }
        }

        auto prepared = voices_.prepareDrumNotes(
            requests[i], drum.setupIndex, assignedChannels,
            requiredChannels, samples_, busMap_, allowHypothesis);
        layerResult.voiceMapStatus = prepared.status;
        if (!prepared.prepared()) {
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = prepared.message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        std::array<Awm2VoicePlaybackPlan, kMaxAwm2ElementsPerVoice> plans{};
        bool controlsValid = true;
        for (std::size_t element = 0; element < prepared.plans.size(); ++element) {
            plans[element] = prepared.plans[element];
            auto& plan = plans[element];
            if (!plan.swp00Controls) {
                layerResult.status =
                    Swp00LayerDispatchStatus::MissingVoiceControlProfile;
                layerResult.message =
                    "A Drum Setup AWM2 element has no explicit SWP00 0x20..0x2F control-register profile";
                controlsValid = false;
                break;
            }
            layerResult.calibratedMixerRegisterCount =
                static_cast<std::uint8_t>(
                    layerResult.calibratedMixerRegisterCount +
                    applyMultiPartMixerValues(
                        mixerRequests[i], plan.swp00Controls->registers));
            if (multiPartControlCalibration_) {
                layerResult.calibratedMultiPartControlRegisterCount =
                    static_cast<std::uint8_t>(
                        layerResult.calibratedMultiPartControlRegisterCount +
                        multiPartControlCalibration_->apply(
                            plan.effectiveMultiPartParameterBytes,
                            plan.swp00Controls->registers));
            }
        }
        if (!controlsValid) {
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        layerResult.elementCount = requiredChannels;
        std::uint8_t startedElements = 0;
        for (std::size_t element = 0; element < prepared.plans.size(); ++element) {
            auto& plan = plans[element];
            const auto channel = plan.channel;
            if (!applySwp00CompletePlaybackAndKeyOn(
                    swp_, plan, allowHypothesis, &error)) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = error.view();
                break;
            }

            layerResult.elementChannels[element] = channel;
            layerResult.elementZoneIds[element] = plan.zoneId;
            if (element == 0) {
                layerResult.channel = channel;
                layerResult.voiceZoneId = plan.zoneId;
            }

            // A previous one-shot may have ended while its MIDI key remained
            // held. Remove its stale lease only after this channel is reused.
            for (auto& previousNote : heldNotes_) {
                auto& leases = previousNote.voices;
                leases.erase(
                    std::remove_if(leases.begin(), leases.end(),
                                   [channel](const VoiceLease& lease) {
                                       return lease.channel == channel;
                                   }),
                    leases.end());
            }

            voiceOwners_[channel] = {
                VoiceOwnerKind::MultiPart, drum.partIndex, midiChannel
            };
            VoiceLease drumLease;
            drumLease.layerIndex = drum.partIndex;
            drumLease.channel = channel;
            drumLease.pitchBaseRegisterWord = plan.pitchBaseRegisterWord;
            drumLease.receivesHold1 = part->receivesHold1();
            drumLease.hold1Down =
                part->receivesHold1() && part->liveControllers().hold1 >= 64;
            drumLease.drumSetupVoice = true;
            drumLease.receivesDrumNoteOff = drum.receivesNoteOff();
            drumLease.drumSetupIndex = drum.setupIndex;
            drumLease.keyAssignEnabled = drum.keyAssignEnabled();
            drumLease.alternateGroup =
                drum.parameterPresent[0x03] ? drum.parameterOverrides[0x03] : 0;
            drumLease.multiPartPlaybackPlan = plan;
            drumLease.hasMultiPartPlaybackPlan = true;
            held.voices.push_back(std::move(drumLease));
            ++startedElements;
            ++result.startedVoiceCount;
        }

        if (startedElements == requiredChannels) {
            layerResult.status = Swp00LayerDispatchStatus::Started;
        } else {
            layerResult.elementCount = startedElements;
        }
        result.layers.push_back(std::move(layerResult));
    }

    if (held.voices.empty()) {
        recycleUnusedHeldNote(std::move(held));
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        return;
    }

    bool mergedWithMelodicGroup = false;
    if (mergeCandidate && !heldNotes_.empty()) {
        auto& previous = heldNotes_.back();
        if (previous.multiPart && !previous.pendingRelease &&
            previous.midiChannel == midiChannel && previous.note == note) {
            previous.voices.insert(
                previous.voices.end(),
                std::make_move_iterator(held.voices.begin()),
                std::make_move_iterator(held.voices.end()));
            mergedWithMelodicGroup = true;
        }
    }
    if (!mergedWithMelodicGroup)
        heldNotes_.push_back(std::move(held));
    else
        recycleUnusedHeldNote(std::move(held));

    result.status = result.startedVoiceCount == expectedVoiceCount &&
                    rejectedPartCount == 0
        ? Swp00NoteOnStatus::Started
        : Swp00NoteOnStatus::PartiallyStarted;
    return;
}

Swp00NoteOnResult Swp00VoiceDispatcher::noteOnMultiPart(
    const MultiModeState& multi,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    bool allowHypothesis) {
    Swp00NoteOnResult result;
    noteOnMultiPartInto(multi, midiChannel, note, velocity, result, allowHypothesis);
    return result;
}

void Swp00VoiceDispatcher::noteOnMultiPartInto(
    const MultiModeState& multi,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    Swp00NoteOnResult& result,
    bool allowHypothesis) {
    result.status = Swp00NoteOnStatus::NoVoiceStarted;
    result.midiChannel = midiChannel;
    result.note = note;
    result.velocity = velocity;
    result.startedVoiceCount = 0;
    result.skippedUnsupportedParts = 0;
    result.shiftedOutOfRangeParts = 0;
    result.reserveBlockedPartCount = 0;
    result.layers.clear();


    const auto routed = multi.routeNoteOn(midiChannel, note, velocity);
    result.skippedUnsupportedParts = routed.unsupportedPartModeCount;
    result.shiftedOutOfRangeParts = routed.shiftedOutOfRangeCount;
    switch (routed.status) {
    case MultiPartNoteRouteStatus::InvalidMidiChannel:
        result.status = Swp00NoteOnStatus::InvalidMidiChannel;
        return;
    case MultiPartNoteRouteStatus::InvalidNote:
        result.status = Swp00NoteOnStatus::InvalidNote;
        return;
    case MultiPartNoteRouteStatus::InvalidVelocity:
        result.status = Swp00NoteOnStatus::InvalidVelocity;
        return;
    case MultiPartNoteRouteStatus::NoMatchingParts:
        result.status = Swp00NoteOnStatus::NoMatchingLayers;
        return;
    case MultiPartNoteRouteStatus::Routed:
        break;
    }

    constexpr std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> probeChannels{{
        0, 1, 2, 3
    }};
    std::array<LayerNoteRequest, MultiModeState::partCount> partRequests{};
    std::array<Awm2VoiceMapMultiResult, MultiModeState::partCount> partProbes{};
    std::array<std::uint8_t, MultiModeState::partCount> elementCounts{};
    std::size_t expectedVoiceCount = 0;
    std::size_t rejectedPartCount = 0;
    for (std::size_t i = 0; i < routed.requestCount; ++i) {
        partRequests[i] = makeMultiPartLayerRequest(routed.requests[i]);
        partProbes[i] = voices_.prepareLayerNotes(
            partRequests[i], probeChannels,
            static_cast<std::uint8_t>(probeChannels.size()),
            samples_, busMap_, allowHypothesis);
        if (partProbes[i].prepared()) {
            elementCounts[i] =
                static_cast<std::uint8_t>(partProbes[i].plans.size());
            expectedVoiceCount += elementCounts[i];
        } else {
            ++rejectedPartCount;
        }
    }

    // The sound generator has only 32 physical channels, regardless of how
    // many Parts and elements request simultaneous allocation.
    if (expectedVoiceCount > 32) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }

    if (expectedVoiceCount == 0) {
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        for (std::size_t i = 0; i < routed.requestCount; ++i) {
            Swp00LayerDispatchResult layerResult;
            layerResult.layerIndex = routed.requests[i].partIndex;
            layerResult.receivedVelocity = routed.requests[i].velocity;
            layerResult.appliedVelocity = routed.requests[i].outputVelocity;
            layerResult.voiceMapStatus = partProbes[i].status;
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = partProbes[i].message.view();
            result.layers.push_back(std::move(layerResult));
        }
        return;
    }

    if (!canAddHeldNoteGroup(expectedVoiceCount)) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }

    HeldNote held;
    if (!acquireHeldNoteStorage(held, expectedVoiceCount)) {
        result.status = Swp00NoteOnStatus::CapacityExceeded;
        return;
    }
    held.midiChannel = midiChannel;
    held.note = note;
    held.multiPart = true;
    result.layers.reserve(routed.requestCount);

    for (std::size_t i = 0; i < routed.requestCount; ++i) {
        const auto& part = routed.requests[i];
        const auto& request = partRequests[i];
        Swp00LayerDispatchResult layerResult;
        layerResult.layerIndex = part.partIndex;
        layerResult.receivedVelocity = part.velocity;
        layerResult.appliedVelocity = part.outputVelocity;

        FixedString<255> error;
        bool blockedByElementReserve = false;
        const bool monoPart = part.rawParameters[0x05] == 0x00;
        const bool sameNoteSingleVoice = part.rawParameters[0x06] == 0x00;
        const bool prioritySingleVoice = monoPart || sameNoteSingleVoice;
        const auto requiredChannels = elementCounts[i];

        if (!partProbes[i].prepared()) {
            layerResult.voiceMapStatus = partProbes[i].status;
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = partProbes[i].message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        if (requiredChannels > 1) {
            layerResult.voiceMapStatus = partProbes[i].status;
            std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> assignedChannels{{
                0xff, 0xff, 0xff, 0xff
            }};
            std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> startedChannels{{
                0xff, 0xff, 0xff, 0xff
            }};
            std::array<std::uint8_t, 32> monoSupersededChannels{};
            std::array<bool, 32> monoSupersededSilenced{};
            std::size_t monoSupersededCount = 0;
            FixedString<255> error;

            // For Mono and Same-Note Single, retain one live channel per
            // element index. Never map element N onto another element's
            // channel merely to make a grouped voice fit.
            if (prioritySingleVoice) {
                for (std::size_t element = 0;
                     element < requiredChannels; ++element) {
                    const auto elementIndex =
                        partProbes[i].plans[element].elementIndex;
                    for (auto previous = heldNotes_.rbegin();
                         previous != heldNotes_.rend(); ++previous) {
                        if (!previous->multiPart ||
                            previous->midiChannel != midiChannel ||
                            (!monoPart && previous->note != note))
                            continue;

                        for (auto lease = previous->voices.rbegin();
                             lease != previous->voices.rend(); ++lease) {
                            if (lease->layerIndex != part.partIndex ||
                                lease->drumSetupVoice ||
                                !lease->hasMultiPartPlaybackPlan ||
                                lease->multiPartPlaybackPlan.elementIndex != elementIndex)
                                continue;

                            Swp00EnvelopeStatus envelope{};
                            if (!readSwp00VoiceEnvelopeStatus(
                                    swp_, lease->channel, envelope, &error))
                                break;
                            if (envelope.active) {
                                assignedChannels[element] = lease->channel;
                                break;
                            }
                            voiceOwners_[lease->channel] = {};
                        }
                        if (assignedChannels[element] != 0xff || !error.empty())
                            break;
                    }
                    if (!error.empty())
                        break;
                }

                if (error.empty()) {
                    // Any older key in this Part's priority domain that is
                    // not reused by the incoming element set is superseded.
                    for (const auto& previous : heldNotes_) {
                        if (!previous.multiPart ||
                            previous.midiChannel != midiChannel ||
                            (!monoPart && previous.note != note))
                            continue;
                        for (const auto& lease : previous.voices) {
                            if (lease.layerIndex != part.partIndex ||
                                lease.drumSetupVoice)
                                continue;
                            bool reused = false;
                            for (std::size_t element = 0;
                                 element < requiredChannels; ++element)
                                reused = reused ||
                                    assignedChannels[element] == lease.channel;
                            if (reused)
                                continue;

                            const auto victimsEnd = monoSupersededChannels.begin() +
                                static_cast<std::ptrdiff_t>(monoSupersededCount);
                            if (std::find(monoSupersededChannels.begin(),
                                          victimsEnd, lease.channel) == victimsEnd &&
                                monoSupersededCount < monoSupersededChannels.size()) {
                                monoSupersededChannels[monoSupersededCount++] =
                                    lease.channel;
                            }
                        }
                    }
                }
            }

            if (!error.empty()) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = error.view();
                result.layers.push_back(std::move(layerResult));
                continue;
            }

            std::uint8_t missingChannels = 0;
            for (std::size_t element = 0;
                 element < requiredChannels; ++element)
                if (assignedChannels[element] == 0xff)
                    ++missingChannels;

            if (missingChannels != 0) {
                std::array<std::uint8_t, kMaxAwm2ElementsPerVoice> idleChannels{{
                    0xff, 0xff, 0xff, 0xff
                }};
                bool blockedByElementReserve = false;
                const auto foundIdle = findInactiveVoiceChannelsForMultiPart(
                    multi, part.partIndex, missingChannels,
                    idleChannels, error, blockedByElementReserve);
                if (foundIdle != missingChannels) {
                    if (!error.empty()) {
                        layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                        layerResult.message = error.view();
                    } else if (blockedByElementReserve) {
                        layerResult.status = Swp00LayerDispatchStatus::NoVoiceDueToElementReserve;
                        layerResult.message =
                            "Idle SWP00 elements are protected by other Multi Parts' Element Reserve";
                        ++result.reserveBlockedPartCount;
                    } else {
                        layerResult.status = Swp00LayerDispatchStatus::NoIdleVoice;
                        layerResult.message =
                            "Not enough idle SWP00 channels for every matching AWM2 element";
                    }
                    result.layers.push_back(std::move(layerResult));
                    continue;
                }

                std::size_t idleIndex = 0;
                for (std::size_t element = 0;
                     element < requiredChannels; ++element)
                    if (assignedChannels[element] == 0xff)
                        assignedChannels[element] = idleChannels[idleIndex++];
            }

            for (std::size_t element = 0;
                 element < requiredChannels; ++element) {
                const auto channel = assignedChannels[element];
                auto& baseline = envelopeBaselines_[channel];
                if (!baseline.valid)
                    continue;
                swp_.write_register(channelRegister(0x29, channel),
                                    baseline.decayLevel);
                swp_.write_register(channelRegister(0x28, channel),
                                    baseline.decaySpeed);
                baseline.valid = false;
            }

            auto prepared = voices_.prepareLayerNotes(
                request, assignedChannels, requiredChannels,
                samples_, busMap_, allowHypothesis);
            layerResult.voiceMapStatus = prepared.status;
            if (!prepared.prepared()) {
                layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
                layerResult.message = prepared.message.view();
                result.layers.push_back(std::move(layerResult));
                continue;
            }

            std::array<Awm2VoicePlaybackPlan, kMaxAwm2ElementsPerVoice> plans{};
            std::array<PortamentoRamp, kMaxAwm2ElementsPerVoice> ramps{};
            std::array<std::uint16_t, kMaxAwm2ElementsPerVoice> rampStartWords{};
            bool controlsValid = true;
            for (std::size_t element = 0;
                 element < prepared.plans.size(); ++element) {
                plans[element] = prepared.plans[element];
                auto& playbackPlan = plans[element];
                if (!playbackPlan.swp00Controls) {
                    layerResult.status =
                        Swp00LayerDispatchStatus::MissingVoiceControlProfile;
                    layerResult.message =
                        "An AWM2 element has no explicit SWP00 0x20..0x2F control-register profile";
                    controlsValid = false;
                    break;
                }

                layerResult.calibratedMixerRegisterCount =
                    static_cast<std::uint8_t>(
                        layerResult.calibratedMixerRegisterCount +
                        applyMultiPartMixerValues(
                            part, playbackPlan.swp00Controls->registers));
                if (multiPartControlCalibration_) {
                    layerResult.calibratedMultiPartControlRegisterCount =
                        static_cast<std::uint8_t>(
                            layerResult.calibratedMultiPartControlRegisterCount +
                            multiPartControlCalibration_->apply(
                                playbackPlan.effectiveMultiPartParameterBytes,
                                playbackPlan.swp00Controls->registers));
                }

                if (!part.portamentoEnabled || !portamentoCalibration_)
                    continue;
                const auto duration = portamentoCalibration_->framesForTime(
                    part.portamentoTime);
                if (!duration || *duration == 0)
                    continue;

                const auto wantedSource = part.portamentoSourceNote;
                for (auto previous = heldNotes_.rbegin();
                     previous != heldNotes_.rend(); ++previous) {
                    if (!previous->multiPart ||
                        previous->midiChannel != midiChannel ||
                        previous->note == note ||
                        (wantedSource != 0xff && previous->note != wantedSource))
                        continue;
                    const auto sourceLease = std::find_if(
                        previous->voices.rbegin(), previous->voices.rend(),
                        [&](const VoiceLease& lease) {
                            return lease.layerIndex == part.partIndex &&
                                   !lease.drumSetupVoice &&
                                   lease.hasMultiPartPlaybackPlan &&
                                   lease.multiPartPlaybackPlan.elementIndex ==
                                       playbackPlan.elementIndex;
                        });
                    if (sourceLease == previous->voices.rend())
                        continue;
                    Swp00EnvelopeStatus sourceEnvelope{};
                    if (!readSwp00VoiceEnvelopeStatus(
                            swp_, sourceLease->channel, sourceEnvelope, &error) ||
                        !sourceEnvelope.active)
                        continue;
                    const auto sourcePitchWord = static_cast<std::uint16_t>(
                        (static_cast<std::uint16_t>(swp_.read_register(
                            channelRegister(0x34, sourceLease->channel))) << 8U) |
                        swp_.read_register(channelRegister(0x35, sourceLease->channel)));
                    if (decodeSwp00PitchStep(sourcePitchWord) == 0 ||
                        sourcePitchWord == playbackPlan.pitchRegisterWord)
                        break;

                    rampStartWords[element] = sourcePitchWord;
                    ramps[element].startPitchWord = sourcePitchWord;
                    ramps[element].targetPitchWord = playbackPlan.pitchRegisterWord;
                    ramps[element].totalFrames = *duration;
                    ramps[element].elapsedFrames = 0;
                    ramps[element].active = true;
                    break;
                }
            }
            if (!controlsValid || !error.empty()) {
                if (!error.empty()) {
                    layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                    layerResult.message = error.view();
                }
                result.layers.push_back(std::move(layerResult));
                continue;
            }

            layerResult.elementCount = requiredChannels;
            std::uint8_t startedElementsInPart = 0;
            bool allElementsStarted = true;
            for (std::size_t element = 0;
                 element < prepared.plans.size(); ++element) {
                auto& playbackPlan = plans[element];
                const auto channel = playbackPlan.channel;
                if (!applySwp00CompletePlaybackAndKeyOn(
                        swp_, playbackPlan, allowHypothesis, &error)) {
                    layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                    layerResult.message = error.view();
                    allElementsStarted = false;
                    break;
                }
                if (ramps[element].active && rampStartWords[element] != 0) {
                    swp_.write_register(channelRegister(0x34, channel),
                        static_cast<std::uint8_t>(rampStartWords[element] >> 8U));
                    swp_.write_register(channelRegister(0x35, channel),
                        static_cast<std::uint8_t>(rampStartWords[element]));
                }

                startedChannels[startedElementsInPart] = channel;
                layerResult.elementChannels[element] = channel;
                layerResult.elementZoneIds[element] = playbackPlan.zoneId;
                if (element == 0) {
                    layerResult.channel = channel;
                    layerResult.voiceZoneId = playbackPlan.zoneId;
                }

                voiceOwners_[channel] = {
                    VoiceOwnerKind::MultiPart, part.partIndex, midiChannel
                };
                VoiceLease lease;
                lease.layerIndex = part.partIndex;
                lease.channel = channel;
                lease.pitchBaseRegisterWord = playbackPlan.pitchBaseRegisterWord;
                lease.receivesHold1 = part.receivesHold1;
                lease.hold1Down = part.hold1Down;
                lease.monophonicPartVoice = monoPart;
                lease.sameNoteSingleVoice = sameNoteSingleVoice;
                lease.portamento = ramps[element];
                lease.multiPartPlaybackPlan = playbackPlan;
                lease.hasMultiPartPlaybackPlan = true;
                held.voices.push_back(lease);

                auto fallbackPlan = playbackPlan;
                held.monoPartVoices.push_back({
                    part.partIndex, lease, fallbackPlan, allowHypothesis
                });
                ++result.startedVoiceCount;
                ++startedElementsInPart;
            }

            // Do not silence superseded voices until the complete replacement
            // element set has started. This avoids turning a failed partial
            // replacement into silence for an otherwise playable older note.
            if (prioritySingleVoice && allElementsStarted) {
                for (std::size_t victimIndex = 0;
                     victimIndex < monoSupersededCount; ++victimIndex) {
                    const auto victim = monoSupersededChannels[victimIndex];
                    Swp00EnvelopeStatus envelope{};
                    FixedString<255> silenceError;
                    if (!readSwp00VoiceEnvelopeStatus(
                            swp_, victim, envelope, &silenceError)) {
                        layerResult.message =
                            "Grouped Mono Part started, but an older voice status could not be read";
                        continue;
                    }
                    if (!envelope.active) {
                        voiceOwners_[victim] = {};
                        monoSupersededSilenced[victimIndex] = true;
                        continue;
                    }
                    if (!swp_.silence_voice_immediately(victim)) {
                        layerResult.message =
                            "Grouped Mono Part started, but an older voice could not be silenced";
                    } else {
                        voiceOwners_[victim] = {};
                        monoSupersededSilenced[victimIndex] = true;
                    }
                }
            }

            // Every successfully overwritten channel must be detached from
            // its former key group. Other superseded channels are detached
            // only if their immediate silence operation succeeded.
            for (auto& previous : heldNotes_) {
                auto& leases = previous.voices;
                leases.erase(
                    std::remove_if(leases.begin(), leases.end(),
                        [&](const VoiceLease& lease) {
                            for (std::size_t started = 0;
                                 started < startedElementsInPart; ++started)
                                if (startedChannels[started] == lease.channel)
                                    return true;
                            if (prioritySingleVoice && allElementsStarted) {
                                for (std::size_t victim = 0;
                                     victim < monoSupersededCount; ++victim)
                                    if (monoSupersededChannels[victim] == lease.channel &&
                                        monoSupersededSilenced[victim])
                                        return true;
                            }
                            return false;
                        }),
                    leases.end());
            }

            if (allElementsStarted) {
                layerResult.status = Swp00LayerDispatchStatus::Started;
            } else {
                layerResult.elementCount = startedElementsInPart;
            }
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        std::uint8_t channel = 0xff;
        std::array<std::uint8_t, 32> monoSupersededChannels{};
        std::array<bool, 32> monoSupersededSilenced{};
        std::size_t monoSupersededCount = 0;

        // Mono takes over the Part's most recent active voice for any key.
        // In Poly mode, Same Note Key On Assign=Single takes over only an
        // active voice with the same incoming MIDI note. Multi assignment
        // leaves duplicate-key voices independent.
        if (prioritySingleVoice) {
            for (auto noteGroup = heldNotes_.rbegin();
                 noteGroup != heldNotes_.rend() && channel == 0xff;
                 ++noteGroup) {
                if (!noteGroup->multiPart ||
                    noteGroup->midiChannel != midiChannel ||
                    (!monoPart && noteGroup->note != note))
                    continue;
                for (auto lease = noteGroup->voices.rbegin();
                     lease != noteGroup->voices.rend(); ++lease) {
                    if (lease->layerIndex != part.partIndex ||
                        lease->drumSetupVoice)
                        continue;
                    Swp00EnvelopeStatus envelope{};
                    if (!readSwp00VoiceEnvelopeStatus(
                            swp_, lease->channel, envelope, &error))
                        break;
                    if (envelope.active)
                        channel = lease->channel;
                    break;
                }
            }

            if (channel != 0xff) {
                // If mode/assignment changed while multiple matching voices
                // were active, retain the most recent and silence only voices
                // in the affected key domain after the replacement is ready.
                for (const auto& previousNote : heldNotes_) {
                    if (!previousNote.multiPart ||
                        previousNote.midiChannel != midiChannel ||
                        (!monoPart && previousNote.note != note))
                        continue;
                    for (const auto& lease : previousNote.voices) {
                        if (lease.layerIndex != part.partIndex ||
                            lease.drumSetupVoice || lease.channel == channel)
                            continue;
                        if (std::find(monoSupersededChannels.begin(),
                                      monoSupersededChannels.begin() +
                                          static_cast<std::ptrdiff_t>(monoSupersededCount),
                                      lease.channel) ==
                            monoSupersededChannels.begin() +
                                static_cast<std::ptrdiff_t>(monoSupersededCount)) {
                            monoSupersededChannels[monoSupersededCount++] =
                                lease.channel;
                        }
                    }
                }
            }
        }
        if (channel == 0xff && error.empty()) {
            channel = findInactiveVoiceForMultiPart(
                multi, part.partIndex, error, blockedByElementReserve);
        }
        if (channel == 0xff) {
            if (!error.empty()) {
                layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
                layerResult.message = error.view();
            } else if (blockedByElementReserve) {
                layerResult.status = Swp00LayerDispatchStatus::NoVoiceDueToElementReserve;
                layerResult.message = "Idle SWP00 elements are protected by other Multi Parts' Element Reserve";
                ++result.reserveBlockedPartCount;
            } else {
                layerResult.status = Swp00LayerDispatchStatus::NoIdleVoice;
                layerResult.message = "All 32 SWP00 envelope channels are active";
            }
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        auto& baseline = envelopeBaselines_[channel];
        if (baseline.valid) {
            swp_.write_register(channelRegister(0x29, channel), baseline.decayLevel);
            swp_.write_register(channelRegister(0x28, channel), baseline.decaySpeed);
            baseline.valid = false;
        }

        auto prepared = voices_.prepareLayerNote(
            request, channel, samples_, busMap_, allowHypothesis);
        layerResult.voiceMapStatus = prepared.status;
        if (!prepared.prepared()) {
            layerResult.status = Swp00LayerDispatchStatus::VoiceMapRejected;
            layerResult.message = prepared.message.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        layerResult.voiceZoneId = prepared.plan.zoneId.view();
        if (!prepared.plan.swp00Controls) {
            layerResult.status = Swp00LayerDispatchStatus::MissingVoiceControlProfile;
            layerResult.message = "The selected AWM2 zone has no explicit SWP00 0x20..0x2F control-register profile";
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        layerResult.calibratedMixerRegisterCount = static_cast<std::uint8_t>(
            applyMultiPartMixerValues(part, prepared.plan.swp00Controls->registers));
        if (multiPartControlCalibration_) {
            layerResult.calibratedMultiPartControlRegisterCount =
                static_cast<std::uint8_t>(multiPartControlCalibration_->apply(
                    prepared.plan.effectiveMultiPartParameterBytes,
                    prepared.plan.swp00Controls->registers));
        }

        const auto targetPitchWord = prepared.plan.pitchRegisterWord;
        std::uint16_t portamentoStartPitchWord = 0;
        PortamentoRamp portamentoRamp{};
        if (part.portamentoEnabled && portamentoCalibration_) {
            const auto duration = portamentoCalibration_->framesForTime(
                part.portamentoTime);
            if (duration && *duration != 0) {
                const auto wantedSource = part.portamentoSourceNote;
                for (auto previous = heldNotes_.rbegin();
                     previous != heldNotes_.rend(); ++previous) {
                    if (!previous->multiPart ||
                        previous->midiChannel != midiChannel ||
                        previous->note == note ||
                        (wantedSource != 0xff && previous->note != wantedSource))
                        continue;
                    const auto sourceLease = std::find_if(
                        previous->voices.rbegin(), previous->voices.rend(),
                        [&](const VoiceLease& lease) {
                            return lease.layerIndex == part.partIndex &&
                                   !lease.drumSetupVoice;
                        });
                    if (sourceLease == previous->voices.rend())
                        continue;
                    Swp00EnvelopeStatus sourceEnvelope{};
                    if (!readSwp00VoiceEnvelopeStatus(
                            swp_, sourceLease->channel, sourceEnvelope, &error) ||
                        !sourceEnvelope.active)
                        continue;
                    const auto sourcePitchWord = static_cast<std::uint16_t>(
                        (static_cast<std::uint16_t>(swp_.read_register(
                            channelRegister(0x34, sourceLease->channel))) << 8U) |
                        swp_.read_register(channelRegister(0x35, sourceLease->channel)));
                    if (decodeSwp00PitchStep(sourcePitchWord) == 0 ||
                        sourcePitchWord == targetPitchWord)
                        break;

                    portamentoStartPitchWord = sourcePitchWord;
                    portamentoRamp.startPitchWord = sourcePitchWord;
                    portamentoRamp.targetPitchWord = targetPitchWord;
                    portamentoRamp.totalFrames = *duration;
                    portamentoRamp.elapsedFrames = 0;
                    portamentoRamp.active = true;
                    break;
                }
            }
        }

        if (!applySwp00CompletePlaybackAndKeyOn(
                swp_, prepared.plan, allowHypothesis, &error)) {
            layerResult.status = Swp00LayerDispatchStatus::RegisterWriteFailed;
            layerResult.message = error.view();
            result.layers.push_back(std::move(layerResult));
            continue;
        }

        // The destination plan has passed validation and Key On. Immediately
        // set the source pitch before the next output frame begins the glide.
        if (portamentoRamp.active && portamentoStartPitchWord != 0) {
            swp_.write_register(channelRegister(0x34, channel),
                                static_cast<std::uint8_t>(portamentoStartPitchWord >> 8U));
            swp_.write_register(channelRegister(0x35, channel),
                                static_cast<std::uint8_t>(portamentoStartPitchWord));
        }

        layerResult.status = Swp00LayerDispatchStatus::Started;
        layerResult.channel = channel;
        result.layers.push_back(std::move(layerResult));

        // Detach old key-group leases only after the new playback image and
        // Key On succeeded. For a Poly->Mono transition, terminate the other
        // active Part voices so the Mono Part truly owns only one element.
        for (std::size_t victimIndex = 0;
             victimIndex < monoSupersededCount; ++victimIndex) {
            const auto victim = monoSupersededChannels[victimIndex];
            Swp00EnvelopeStatus envelope{};
            FixedString<255> silenceError;
            if (!readSwp00VoiceEnvelopeStatus(
                    swp_, victim, envelope, &silenceError)) {
                layerResult.message =
                    "Mono Part started, but an older Poly voice status could not be read";
                continue;
            }
            if (!envelope.active) {
                voiceOwners_[victim] = {};
                monoSupersededSilenced[victimIndex] = true;
                continue;
            }
            if (!swp_.silence_voice_immediately(victim)) {
                layerResult.message =
                    "Mono Part started, but an older Poly voice could not be silenced";
            } else {
                voiceOwners_[victim] = {};
                monoSupersededSilenced[victimIndex] = true;
            }
        }
        for (auto& previousNote : heldNotes_) {
            auto& leases = previousNote.voices;
            leases.erase(
                std::remove_if(leases.begin(), leases.end(),
                               [&](const VoiceLease& lease) {
                                   if (lease.channel == channel)
                                       return true;
                                   for (std::size_t victimIndex = 0;
                                        victimIndex < monoSupersededCount;
                                        ++victimIndex) {
                                       if (monoSupersededChannels[victimIndex] ==
                                               lease.channel &&
                                           monoSupersededSilenced[victimIndex])
                                           return true;
                                   }
                                   return false;
                               }),
                leases.end());
        }

        voiceOwners_[channel] = {
            VoiceOwnerKind::MultiPart, part.partIndex, midiChannel
        };
        VoiceLease lease;
        lease.layerIndex = part.partIndex;
        lease.channel = channel;
        lease.pitchBaseRegisterWord = prepared.plan.pitchBaseRegisterWord;
        lease.receivesHold1 = part.receivesHold1;
        lease.hold1Down = part.hold1Down;
        lease.monophonicPartVoice = monoPart;
        lease.sameNoteSingleVoice = sameNoteSingleVoice;
        lease.portamento = portamentoRamp;
        lease.multiPartPlaybackPlan = prepared.plan;
        lease.hasMultiPartPlaybackPlan = true;
        held.voices.push_back(lease);
        // The fallback image represents the destination note, not the
        // transient source pitch used to begin its Portamento ramp.
        auto fallbackPlan = prepared.plan;
        fallbackPlan.pitchRegisterWord = targetPitchWord;
        held.monoPartVoices.push_back({
            part.partIndex, lease, fallbackPlan, allowHypothesis
        });
        ++result.startedVoiceCount;
    }

    if (held.voices.empty()) {
        recycleUnusedHeldNote(std::move(held));
        result.status = Swp00NoteOnStatus::NoVoiceStarted;
        return;
    }

    heldNotes_.push_back(std::move(held));
    result.status = result.startedVoiceCount == expectedVoiceCount &&
                    rejectedPartCount == 0
        ? Swp00NoteOnStatus::Started
        : Swp00NoteOnStatus::PartiallyStarted;
    return;
}

Swp00LayerReleaseResult Swp00VoiceDispatcher::releaseHeldVoice(
    const VoiceLease& lease, std::uint8_t releaseSpeed) {
    Swp00LayerReleaseResult layerResult;
    layerResult.layerIndex = lease.layerIndex;
    layerResult.channel = lease.channel;

    Swp00EnvelopeStatus envelope{};
    FixedString<255> error;
    if (!readSwp00VoiceEnvelopeStatus(swp_, lease.channel, envelope, &error)) {
        layerResult.status = Swp00LayerReleaseStatus::Failed;
        layerResult.message = error.view();
        return layerResult;
    }
    if (!envelope.active) {
        voiceOwners_[lease.channel] = {};
        layerResult.status = Swp00LayerReleaseStatus::AlreadyInactive;
        return layerResult;
    }

    const auto decaySpeedAddress = channelRegister(0x28, lease.channel);
    const auto decayLevelAddress = channelRegister(0x29, lease.channel);
    const auto priorDecaySpeed = swp_.read_register(decaySpeedAddress);
    const auto priorDecayLevel = swp_.read_register(decayLevelAddress);
    if (!triggerSwp00VoiceRelease(swp_, lease.channel, releaseSpeed, &error)) {
        layerResult.status = Swp00LayerReleaseStatus::Failed;
        layerResult.message = error.view();
        return layerResult;
    }

    envelopeBaselines_[lease.channel] = {
        priorDecaySpeed, priorDecayLevel, true
    };
    auto& owner = voiceOwners_[lease.channel];
    if (owner.kind != VoiceOwnerKind::None) {
        owner.releaseTail = true;
        owner.releaseOrder = nextReleaseOrder_++;
        if (nextReleaseOrder_ == 0) nextReleaseOrder_ = 1;
    }
    layerResult.status = Swp00LayerReleaseStatus::Released;
    return layerResult;
}

Swp00NoteOffResult Swp00VoiceDispatcher::releaseHeldNote(
    std::vector<HeldNote>::iterator held,
    const std::array<std::uint8_t, 16>& releaseSpeedByOwner) {
    Swp00NoteOffResult result;
    releaseHeldNoteInto(held, releaseSpeedByOwner, result);
    return result;
}

void Swp00VoiceDispatcher::releaseHeldNoteInto(
    std::vector<HeldNote>::iterator held,
    const std::array<std::uint8_t, 16>& releaseSpeedByOwner,
    Swp00NoteOffResult& result) {
    result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
    result.midiChannel = held->midiChannel;
    result.note = held->note;
    result.releasedVoiceCount = 0;
    result.alreadyInactiveVoiceCount = 0;
    result.ignoredByDrumNoteOffVoiceCount = 0;
    result.deferredVoiceCount = 0;
    result.resumedMonophonicVoiceCount = 0;
    result.layers.clear();

    for (const auto& lease : held->voices) {
        const auto layerResult = releaseHeldVoice(
            lease, releaseSpeedByOwner[lease.layerIndex]);
        if (layerResult.status == Swp00LayerReleaseStatus::Released)
            ++result.releasedVoiceCount;
        else if (layerResult.status == Swp00LayerReleaseStatus::AlreadyInactive)
            ++result.alreadyInactiveVoiceCount;
        else
            ++result.deferredVoiceCount;
        result.layers.push_back(layerResult);
    }

    // Performance-mode release remains group-based. Multi Part partial release
    // uses releasePendingMultiPartVoices() so independently held Parts survive.
    recycleAndEraseHeldNote(held);
    result.status = result.deferredVoiceCount != 0
        ? Swp00NoteOffStatus::DeferredBySustain
        : Swp00NoteOffStatus::Released;
}

Swp00NoteOffResult Swp00VoiceDispatcher::releasePendingMultiPartVoices(
    std::vector<HeldNote>::iterator held) {
    Swp00NoteOffResult result;
    result.midiChannel = held->midiChannel;
    result.note = held->note;

    auto lease = held->voices.begin();
    while (lease != held->voices.end()) {
        if (!lease->pendingRelease) {
            ++lease;
            continue;
        }
        if (sustainPedalDown_[held->midiChannel] ||
            (lease->receivesHold1 && lease->hold1Down) ||
            lease->sostenutoCaptured) {
            ++result.deferredVoiceCount;
            ++lease;
            continue;
        }

        if ((lease->monophonicPartVoice || lease->sameNoteSingleVoice) &&
            restoreMonophonicPartFallback(held, *lease)) {
            ++result.resumedMonophonicVoiceCount;
            lease = held->voices.erase(lease);
            continue;
        }

        const auto layerResult = releaseHeldVoice(*lease, lease->releaseSpeed);
        result.layers.push_back(layerResult);
        if (layerResult.status == Swp00LayerReleaseStatus::Released) {
            ++result.releasedVoiceCount;
            lease = held->voices.erase(lease);
        } else if (layerResult.status == Swp00LayerReleaseStatus::AlreadyInactive) {
            ++result.alreadyInactiveVoiceCount;
            lease = held->voices.erase(lease);
        } else {
            ++result.deferredVoiceCount;
            ++lease;
        }
    }

    if (held->voices.empty()) {
        recycleAndEraseHeldNote(held);
        result.status = Swp00NoteOffStatus::Released;
    } else {
        held->pendingRelease = true;
        result.status = Swp00NoteOffStatus::DeferredBySustain;
    }
    return result;
}

Swp00NoteOffResult Swp00VoiceDispatcher::noteOff(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00NoteOffResult result;
    noteOffInto(midiChannel, note, releaseSpeedByLayer, result);
    return result;
}

void Swp00VoiceDispatcher::noteOffInto(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    Swp00NoteOffResult& result) {
    result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
    result.midiChannel = midiChannel;
    result.note = note;
    result.releasedVoiceCount = 0;
    result.alreadyInactiveVoiceCount = 0;
    result.ignoredByDrumNoteOffVoiceCount = 0;
    result.deferredVoiceCount = 0;
    result.resumedMonophonicVoiceCount = 0;
    result.layers.clear();

    if (midiChannel > 15) {
        result.status = Swp00NoteOffStatus::InvalidMidiChannel;
        return;
    }
    if (note > 127) {
        result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
        return;
    }
    if (std::any_of(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00NoteOffStatus::InvalidReleaseSpeed;
        return;
    }

    const auto held = std::find_if(
        heldNotes_.begin(), heldNotes_.end(),
        [midiChannel, note](const HeldNote& candidate) {
            return candidate.midiChannel == midiChannel &&
                   candidate.note == note &&
                   !candidate.multiPart &&
                   !candidate.pendingRelease;
        });
    if (held == heldNotes_.end())
        return;

    std::array<std::uint8_t, 16> expanded{};
    std::copy(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(), expanded.begin());
    if (sustainPedalDown_[midiChannel]) {
        held->pendingRelease = true;
        held->releaseSpeedByOwner = expanded;
        result.deferredVoiceCount = held->voices.size();
        result.status = Swp00NoteOffStatus::DeferredBySustain;
        return;
    }
    releaseHeldNoteInto(held, expanded, result);
}

void Swp00VoiceDispatcher::noteOffEitherModeInto(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart,
    Swp00NoteOffResult& result) {
    const auto oldest = std::find_if(
        heldNotes_.begin(), heldNotes_.end(),
        [midiChannel, note](const HeldNote& candidate) {
            return candidate.midiChannel == midiChannel &&
                   candidate.note == note &&
                   !candidate.pendingRelease;
        });

    if (oldest == heldNotes_.end() || !oldest->multiPart) {
        noteOffInto(midiChannel, note, releaseSpeedByLayer, result);
        return;
    }

    noteOffMultiPartInto(midiChannel, note, releaseSpeedByPart, result);
}

Swp00NoteOffResult Swp00VoiceDispatcher::noteOffMultiPart(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) {
    Swp00NoteOffResult result;
    noteOffMultiPartInto(midiChannel, note, releaseSpeedByPart, result);
    return result;
}

void Swp00VoiceDispatcher::noteOffMultiPartInto(
    std::uint8_t midiChannel,
    std::uint8_t note,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart,
    Swp00NoteOffResult& result) {
    noteOffInternalInto(midiChannel, note, true, releaseSpeedByPart, result);
}

bool Swp00VoiceDispatcher::restoreMonophonicPartFallback(
    std::vector<HeldNote>::iterator current,
    const VoiceLease& activeLease) {
    if (!current->multiPart ||
        (!activeLease.monophonicPartVoice && !activeLease.sameNoteSingleVoice))
        return false;

    // Last-note priority: the closest older key group for the same Part that
    // remains physically held becomes active on the same SWP00 channel.
    for (auto candidate = std::make_reverse_iterator(current);
         candidate != heldNotes_.rend(); ++candidate) {
        if (!candidate->multiPart ||
            candidate->midiChannel != current->midiChannel ||
            candidate->pendingRelease ||
            (!activeLease.monophonicPartVoice && candidate->note != current->note))
            continue;

        const auto activeElementIndex =
            activeLease.hasMultiPartPlaybackPlan
                ? activeLease.multiPartPlaybackPlan.elementIndex
                : std::uint8_t{0};
        const auto snapshot = std::find_if(
            candidate->monoPartVoices.begin(), candidate->monoPartVoices.end(),
            [&](const MonoPartVoiceSnapshot& item) {
                return item.partIndex == activeLease.layerIndex &&
                       item.lease.hasMultiPartPlaybackPlan &&
                       item.lease.multiPartPlaybackPlan.elementIndex ==
                           activeElementIndex;
            });
        if (snapshot == candidate->monoPartVoices.end())
            continue;

        // A Poly->Mono collapse may have silenced the older note's original
        // channel. Restore its element image onto the currently active channel
        // for the same element index, so every element in the fallback group
        // remains aligned on the physical channel set now owned by Mono.
        auto restoredPlan = snapshot->plan;
        restoredPlan.channel = activeLease.channel;
        const auto* sample = samples_.find(restoredPlan.sampleId.view());
        if (!sample)
            return false;
        FixedString<255> error;
        if (!encodeSwp00SampleRegisterWrites(
                *sample, activeLease.channel, busMap_,
                restoredPlan.sampleRegisterWrites,
                snapshot->allowHypothesis, &error))
            return false;
        if (!applySwp00CompletePlaybackAndKeyOn(
                swp_, restoredPlan, snapshot->allowHypothesis, &error))
            return false;

        auto resumed = snapshot->lease;
        resumed.channel = activeLease.channel;
        resumed.pitchBaseRegisterWord = restoredPlan.pitchBaseRegisterWord;
        resumed.multiPartPlaybackPlan = restoredPlan;
        resumed.hasMultiPartPlaybackPlan = true;
        resumed.portamento = {}; // restored snapshot is its destination pitch
        resumed.monophonicPartVoice = activeLease.monophonicPartVoice;
        resumed.sameNoteSingleVoice = activeLease.sameNoteSingleVoice;
        resumed.pendingRelease = false;
        resumed.releaseSpeed = 0;
        candidate->voices.push_back(resumed);
        voiceOwners_[resumed.channel] = {
            VoiceOwnerKind::MultiPart, resumed.layerIndex,
            candidate->midiChannel
        };
        return true;
    }

    return false;
}

Swp00NoteOffResult Swp00VoiceDispatcher::noteOffInternal(
    std::uint8_t midiChannel,
    std::uint8_t note,
    bool multiPart,
    const std::array<std::uint8_t, 16>& releaseSpeedByOwner) {
    Swp00NoteOffResult result;
    noteOffInternalInto(midiChannel, note, multiPart, releaseSpeedByOwner, result);
    return result;
}

void Swp00VoiceDispatcher::noteOffInternalInto(
    std::uint8_t midiChannel,
    std::uint8_t note,
    bool multiPart,
    const std::array<std::uint8_t, 16>& releaseSpeedByOwner,
    Swp00NoteOffResult& result) {
    result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
    result.midiChannel = midiChannel;
    result.note = note;
    result.releasedVoiceCount = 0;
    result.alreadyInactiveVoiceCount = 0;
    result.ignoredByDrumNoteOffVoiceCount = 0;
    result.deferredVoiceCount = 0;
    result.resumedMonophonicVoiceCount = 0;
    result.layers.clear();

    if (midiChannel > 15) {
        result.status = Swp00NoteOffStatus::InvalidMidiChannel;
        return;
    }
    if (note > 127) {
        result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
        return;
    }
    if (std::any_of(releaseSpeedByOwner.begin(), releaseSpeedByOwner.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00NoteOffStatus::InvalidReleaseSpeed;
        return;
    }

    const auto held = std::find_if(
        heldNotes_.begin(), heldNotes_.end(),
        [midiChannel, note, multiPart](const HeldNote& candidate) {
            return candidate.midiChannel == midiChannel &&
                   candidate.note == note &&
                   candidate.multiPart == multiPart &&
                   !candidate.pendingRelease;
        });
    if (held == heldNotes_.end()) {
        result.status = Swp00NoteOffStatus::NoMatchingHeldNote;
        return;
    }

    if (!multiPart) {
        if (sustainPedalDown_[midiChannel]) {
            held->pendingRelease = true;
            held->releaseSpeedByOwner = releaseSpeedByOwner;
            result.deferredVoiceCount = held->voices.size();
            result.status = Swp00NoteOffStatus::DeferredBySustain;
            return;
        }
        releaseHeldNoteInto(held, releaseSpeedByOwner, result);
        return;
    }

    // XG Hold 1 is per Part, not per MIDI channel. Release melodic Parts
    // independently and retain only those leases whose Hold 1 is engaged.
    held->pendingRelease = true;
    held->releaseSpeedByOwner = releaseSpeedByOwner;
    auto lease = held->voices.begin();
    while (lease != held->voices.end()) {
        if (lease->drumSetupVoice && !lease->receivesDrumNoteOff) {
            // The one-shot drum sample continues naturally. Drop the MIDI key
            // bookkeeping, but leave SWP00 voice ownership intact until its
            // envelope becomes inactive so Element Reserve remains correct.
            ++result.ignoredByDrumNoteOffVoiceCount;
            lease = held->voices.erase(lease);
            continue;
        }
        lease->releaseSpeed = releaseSpeedByOwner[lease->layerIndex];
        const bool deferredByChannelSustain = sustainPedalDown_[midiChannel];
        const bool deferredByPartHold =
            (lease->receivesHold1 && lease->hold1Down) || lease->sostenutoCaptured;
        if (deferredByChannelSustain || deferredByPartHold) {
            lease->pendingRelease = true;
            ++result.deferredVoiceCount;
            ++lease;
            continue;
        }

        if ((lease->monophonicPartVoice || lease->sameNoteSingleVoice) &&
            restoreMonophonicPartFallback(held, *lease)) {
            ++result.resumedMonophonicVoiceCount;
            lease = held->voices.erase(lease);
            continue;
        }

        const auto layerResult = releaseHeldVoice(*lease, lease->releaseSpeed);
        result.layers.push_back(layerResult);
        if (layerResult.status == Swp00LayerReleaseStatus::Released) {
            ++result.releasedVoiceCount;
            lease = held->voices.erase(lease);
        } else if (layerResult.status == Swp00LayerReleaseStatus::AlreadyInactive) {
            ++result.alreadyInactiveVoiceCount;
            lease = held->voices.erase(lease);
        } else {
            // Keep a failed release attached to the key group so a later
            // pedal/Part refresh can retry instead of losing ownership.
            lease->pendingRelease = true;
            ++result.deferredVoiceCount;
            ++lease;
        }
    }

    if (held->voices.empty()) {
        recycleAndEraseHeldNote(held);
        result.status = Swp00NoteOffStatus::Released;
    } else {
        result.status = Swp00NoteOffStatus::DeferredBySustain;
    }
    return;
}


Swp00MidiNoteDispatchResult Swp00VoiceDispatcher::dispatchMidiNoteOn(
    const DecodedPerformance& performance,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer,
    bool allowHypothesis) {
    Swp00MidiNoteDispatchResult result;
    if (velocity == 0) {
        result.interpretedAsNoteOff = true;
        result.noteOff = noteOff(midiChannel, note, releaseSpeedByLayer);
    } else {
        result.noteOn = noteOn(performance, midiChannel, note, velocity, allowHypothesis);
    }
    return result;
}

Swp00MidiNoteDispatchResult Swp00VoiceDispatcher::dispatchMidiNoteOnMultiPart(
    const MultiModeState& multi,
    std::uint8_t midiChannel,
    std::uint8_t note,
    std::uint8_t velocity,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart,
    bool allowHypothesis) {
    Swp00MidiNoteDispatchResult result;
    if (velocity == 0) {
        result.interpretedAsNoteOff = true;
        result.noteOff = noteOffMultiPart(midiChannel, note, releaseSpeedByPart);
    } else {
        result.noteOn = noteOnMultiPart(multi, midiChannel, note, velocity,
                                        allowHypothesis);
    }
    return result;
}

Swp00MultiPartPitchUpdateResult Swp00VoiceDispatcher::updateHeldMultiPartPitch(
    const MultiModeState& multi, std::uint8_t midiChannel,
    const MultiPartMidiUpdateResult& midiState) {
    Swp00MultiPartPitchUpdateResult result;
    result.midiState = midiState;

    if (midiState.status != MultiPartMidiUpdateStatus::Applied &&
        midiState.status != MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch)
        return result;
    if (midiChannel > 15) {
        result.message = "MIDI channel must be in the range 0..15";
        return result;
    }

    for (auto& held : heldNotes_) {
        if (!held.multiPart || held.midiChannel != midiChannel)
            continue;

        // Keep suspended Mono key snapshots synchronized with live Bend,
        // Aftertouch and RPN tuning so a later priority fallback resumes at
        // the current Part pitch, not the pitch captured on its original keydown.
        for (auto& snapshot : held.monoPartVoices) {
            const auto* part = multi.findPart(snapshot.partIndex);
            if (!part)
                continue;
            const auto modulationCents =
                part->pitchModulationCentsForNote(held.note);
            const auto pitchWord = transposeSwp00PitchWordWithRpnTuning(
                snapshot.lease.pitchBaseRegisterWord,
                part->rpnCoarseTuneSemitones(),
                part->rpnFineTuneDelta(),
                modulationCents);
            if (!pitchWord)
                continue;
            snapshot.plan.pitchModulationCents = modulationCents;
            snapshot.plan.rpnFineTuneDelta = part->rpnFineTuneDelta();
            snapshot.plan.rpnCoarseTuneSemitones =
                part->rpnCoarseTuneSemitones();
            snapshot.plan.pitchRegisterWord = *pitchWord;
        }

        for (auto& lease : held.voices) {
            const auto* part = multi.findPart(lease.layerIndex);
            if (!part || lease.pitchBaseRegisterWord == 0) {
                ++result.failedVoiceCount;
                result.message = "Held Multi Part voice has no valid Part/base pitch record";
                continue;
            }

            Swp00EnvelopeStatus envelope{};
            FixedString<255> error;
            if (!readSwp00VoiceEnvelopeStatus(swp_, lease.channel, envelope, &error)) {
                ++result.failedVoiceCount;
                result.message = error.view();
                continue;
            }
            if (!envelope.active)
                continue;

            int modulationCents = part->pitchModulationCentsForNote(held.note);
            if (lease.drumSetupVoice) {
                // Drum1/Drum2 Pitch Coarse/Fine are per-key overrides. Keep
                // them live when Bend/Aftertouch/RPN changes recalculate an
                // already sounding drum voice; read presence rather than
                // inventing the underlying kit's absent defaults.
                const auto& drumSetups = multi.drumSetups();
                if (drumSetups.hasValue(lease.drumSetupIndex, held.note, 0x00))
                    modulationCents +=
                        (static_cast<int>(drumSetups.value(
                            lease.drumSetupIndex, held.note, 0x00)) - 0x40) * 100;
                if (drumSetups.hasValue(lease.drumSetupIndex, held.note, 0x01))
                    modulationCents += static_cast<int>(drumSetups.value(
                        lease.drumSetupIndex, held.note, 0x01)) - 0x40;
            }

            const auto pitchWord = transposeSwp00PitchWordWithRpnTuning(
                lease.pitchBaseRegisterWord,
                part->rpnCoarseTuneSemitones(),
                part->rpnFineTuneDelta(),
                static_cast<std::int16_t>(std::clamp(modulationCents, -7200, 7200)));
            if (!pitchWord) {
                ++result.failedVoiceCount;
                result.message = "Multi Part Pitch Bend/Aftertouch exceeds the SWP00 pitch range";
                continue;
            }

            std::uint16_t registerPitchWord = *pitchWord;
            if (lease.portamento.active &&
                lease.portamento.totalFrames != 0) {
                lease.portamento.targetPitchWord = *pitchWord;
                const auto interpolated = interpolateSwp00PitchWord(
                    lease.portamento.startPitchWord,
                    lease.portamento.targetPitchWord,
                    lease.portamento.elapsedFrames,
                    lease.portamento.totalFrames);
                if (interpolated)
                    registerPitchWord = *interpolated;
            }
            swp_.write_register(channelRegister(0x34, lease.channel),
                                static_cast<std::uint8_t>(registerPitchWord >> 8));
            swp_.write_register(channelRegister(0x35, lease.channel),
                                static_cast<std::uint8_t>(registerPitchWord));
            for (auto& snapshot : held.monoPartVoices) {
                if (snapshot.partIndex == lease.layerIndex &&
                    snapshot.lease.channel == lease.channel) {
                    snapshot.plan.pitchRegisterWord = *pitchWord;
                    snapshot.lease.portamento = lease.portamento;
                }
            }
            ++result.updatedVoiceCount;
        }
    }

    return result;
}

Swp00MultiPartPitchUpdateResult Swp00VoiceDispatcher::dispatchMultiPartPitchBend(
    MultiModeState& multi, std::uint8_t midiChannel,
    std::uint8_t lsb, std::uint8_t msb) {
    const auto update = multi.applyMidiPitchBend(midiChannel, lsb, msb);
    return updateHeldMultiPartPitch(multi, midiChannel, update);
}

Swp00MultiPartPitchUpdateResult Swp00VoiceDispatcher::dispatchMultiPartChannelAftertouch(
    MultiModeState& multi, std::uint8_t midiChannel, std::uint8_t pressure) {
    const auto update = multi.applyMidiChannelAftertouch(midiChannel, pressure);
    return updateHeldMultiPartPitch(multi, midiChannel, update);
}

Swp00MultiPartPitchUpdateResult Swp00VoiceDispatcher::dispatchMultiPartKeyAftertouch(
    MultiModeState& multi, std::uint8_t midiChannel,
    std::uint8_t note, std::uint8_t pressure) {
    const auto update = multi.applyMidiKeyAftertouch(midiChannel, note, pressure);
    return updateHeldMultiPartPitch(multi, midiChannel, update);
}

Swp00MultiPartPitchUpdateResult Swp00VoiceDispatcher::refreshMultiPartPitch(
    const MultiModeState& multi, std::uint8_t midiChannel) {
    MultiPartMidiUpdateResult refresh;
    refresh.status = MultiPartMidiUpdateStatus::Applied;
    refresh.midiChannel = midiChannel;
    return updateHeldMultiPartPitch(multi, midiChannel, refresh);
}

Swp00MultiPartControlChangeResult Swp00VoiceDispatcher::refreshMultiPartHold1Internal(
    const MultiModeState& multi, std::uint8_t midiChannel) {
    Swp00MultiPartControlChangeResult result;
    result.midiState.midiChannel = midiChannel;
    result.midiState.controller = 64;
    if (midiChannel > 15) {
        result.midiState.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        return result;
    }

    std::size_t i = 0;
    while (i < heldNotes_.size()) {
        auto held = heldNotes_.begin() + static_cast<std::ptrdiff_t>(i);
        if (!held->multiPart || held->midiChannel != midiChannel) {
            ++i;
            continue;
        }

        for (auto& lease : held->voices) {
            const auto* part = multi.findPart(lease.layerIndex);
            lease.receivesHold1 = part && part->receivesHold1();
            lease.hold1Down = lease.receivesHold1 &&
                              part->liveControllers().hold1 >= 64;
            lease.sostenutoCaptured = lease.sostenutoCaptured && part &&
                part->receivesSostenuto() &&
                part->liveControllers().sostenuto >= 64;
        }
        for (auto& snapshot : held->monoPartVoices) {
            const auto* part = multi.findPart(snapshot.partIndex);
            snapshot.lease.receivesHold1 = part && part->receivesHold1();
            snapshot.lease.hold1Down = snapshot.lease.receivesHold1 &&
                part->liveControllers().hold1 >= 64;
        }

        if (!held->pendingRelease) {
            ++i;
            continue;
        }

        auto released = releasePendingMultiPartVoices(held);
        result.releasedVoiceCount += released.releasedVoiceCount;
        result.deferredVoiceCount += released.deferredVoiceCount;
        result.failedVoiceCount += static_cast<std::size_t>(std::count_if(
            released.layers.begin(), released.layers.end(),
            [](const Swp00LayerReleaseResult& layer) {
                return layer.status == Swp00LayerReleaseStatus::Failed;
            }));
        if (released.status == Swp00NoteOffStatus::Released) {
            ++result.releasedNoteGroups;
            // The group was erased; the next element now occupies index i.
        } else {
            ++i;
        }
    }

    result.midiState.status = MultiPartMidiUpdateStatus::Applied;
    result.midiState.updatedPartCount = 1;
    return result;
}

Swp00MultiPartControlChangeResult Swp00VoiceDispatcher::dispatchMultiPartControlChange(
    MultiModeState& multi, std::uint8_t midiChannel,
    std::uint8_t controller, std::uint8_t value,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) {
    Swp00MultiPartControlChangeResult result;
    if ((controller == 64 || controller == 66) && midiChannel > 15) {
        result.midiState.status = MultiPartMidiUpdateStatus::InvalidMidiChannel;
        result.midiState.midiChannel = midiChannel;
        result.midiState.controller = controller;
        result.midiState.value = value;
        return result;
    }
    if (controller == 64 &&
        std::any_of(releaseSpeedByPart.begin(), releaseSpeedByPart.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.midiState.status = MultiPartMidiUpdateStatus::InvalidValue;
        result.midiState.midiChannel = midiChannel;
        result.midiState.controller = controller;
        result.midiState.value = value;
        return result;
    }

    std::array<bool, 16> sostenutoWasDown{};
    if (controller == 66) {
        for (std::size_t partIndex = 0; partIndex < sostenutoWasDown.size(); ++partIndex) {
            const auto* part = multi.findPart(partIndex);
            sostenutoWasDown[partIndex] = part &&
                part->liveControllers().sostenuto >= 64;
        }
    }

    result.midiState = multi.applyMidiControlChange(
        midiChannel, controller, value);
    if (result.midiState.status != MultiPartMidiUpdateStatus::Applied &&
        result.midiState.status != MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch)
        return result;

    if (result.midiState.pitchStateChanged) {
        const auto pitchRefresh = updateHeldMultiPartPitch(
            multi, midiChannel, result.midiState);
        result.updatedVoiceCount += pitchRefresh.updatedVoiceCount;
        result.failedVoiceCount += pitchRefresh.failedVoiceCount;
        if (!pitchRefresh.message.empty())
            result.message = pitchRefresh.message;
    }

    if (controller == 121) {
        // Reset channel-level sustain and all per-Part Hold1/Sostenuto latches.
        // Pending voices then release independently according to the CS1x reset
        // defaults. Bank/Program, Volume, Pan and effect sends are untouched.
        sustainPedalDown_[midiChannel] = false;

        const auto pitchRefresh = updateHeldMultiPartPitch(
            multi, midiChannel, result.midiState);
        result.updatedVoiceCount = pitchRefresh.updatedVoiceCount;
        result.failedVoiceCount += pitchRefresh.failedVoiceCount;
        if (!pitchRefresh.message.empty())
            result.message = pitchRefresh.message;

        const auto holdRefresh = refreshMultiPartHold1Internal(
            multi, midiChannel);
        result.releasedVoiceCount += holdRefresh.releasedVoiceCount;
        result.releasedNoteGroups += holdRefresh.releasedNoteGroups;
        result.deferredVoiceCount += holdRefresh.deferredVoiceCount;
        result.failedVoiceCount += holdRefresh.failedVoiceCount;
        if (!holdRefresh.message.empty())
            result.message = holdRefresh.message;
        return result;
    }

    if (result.midiState.updatedDrumMixerNoteCount != 0) {
        // Per-key Drum Level/Pan/FX NRPNs refresh only through the same
        // DumpVerified XG-to-SWP00 curves used by melodic Part controls.
        const auto drumMixerRefresh = refreshMultiPartMixer(multi, midiChannel);
        result.updatedVoiceCount += drumMixerRefresh.updatedVoiceCount;
        result.failedVoiceCount += drumMixerRefresh.failedVoiceCount;
        if (!drumMixerRefresh.message.empty() && mixerCalibration_)
            result.message = drumMixerRefresh.message;
    }

    if (controller == 7 || controller == 10 ||
        controller == 91 || controller == 93 || controller == 94) {
        const auto mixerRefresh = refreshMultiPartMixer(multi, midiChannel);
        result.updatedVoiceCount = mixerRefresh.updatedVoiceCount;
        result.failedVoiceCount += mixerRefresh.failedVoiceCount;
        if (!mixerRefresh.message.empty() && mixerCalibration_)
            result.message = mixerRefresh.message;
    }

    if (controller == 64 || controller == 66) {
        if (controller == 66 && result.midiState.status == MultiPartMidiUpdateStatus::Applied) {
            const bool down = value >= 64;
            for (auto& held : heldNotes_) {
                if (!held.multiPart || held.midiChannel != midiChannel)
                    continue;
                for (auto& lease : held.voices) {
                    const auto* part = multi.findPart(lease.layerIndex);
                    const bool receives = part && part->receivesSostenuto();
                    if (!down || !receives) {
                        lease.sostenutoCaptured = false;
                    } else if (!sostenutoWasDown[lease.layerIndex] &&
                               !held.pendingRelease) {
                        // Sostenuto captures only keys that were already held
                        // at the rising edge. Notes played afterwards are not captured.
                        lease.sostenutoCaptured = true;
                    }
                }
            }
        }

        const auto refreshed = refreshMultiPartHold1Internal(multi, midiChannel);
        result.releasedVoiceCount = refreshed.releasedVoiceCount;
        result.releasedNoteGroups = refreshed.releasedNoteGroups;
        result.deferredVoiceCount = refreshed.deferredVoiceCount;
        result.failedVoiceCount = refreshed.failedVoiceCount;
    }
    return result;
}

Swp00MultiPartControlChangeResult Swp00VoiceDispatcher::refreshMultiPartHold1(
    const MultiModeState& multi, std::uint8_t midiChannel) {
    return refreshMultiPartHold1Internal(multi, midiChannel);
}

Swp00AllNotesOffResult Swp00VoiceDispatcher::allNotesOff(
    std::uint8_t midiChannel,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00AllNotesOffResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllNotesOffStatus::InvalidMidiChannel;
        return result;
    }
    if (std::any_of(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00AllNotesOffStatus::InvalidReleaseSpeed;
        return result;
    }

    // Repeated notes are removed FIFO by noteOff(); loop until no held group
    // remains on this MIDI channel.
    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel &&
                       !candidate.multiPart && !candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto note = held->note;
        auto released = noteOff(midiChannel, note, releaseSpeedByLayer);
        if (released.status != Swp00NoteOffStatus::Released &&
            released.status != Swp00NoteOffStatus::DeferredBySustain)
            break;
        result.releasedVoiceCount += released.releasedVoiceCount;
        ++result.noteGroupsReleased;
        result.notes.push_back(std::move(released));
    }
    result.status = Swp00AllNotesOffStatus::Completed;
    return result;
}

Swp00AllNotesOffResult Swp00VoiceDispatcher::allNotesOffMultiPart(
    std::uint8_t midiChannel,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) {
    Swp00AllNotesOffResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllNotesOffStatus::InvalidMidiChannel;
        return result;
    }
    if (std::any_of(releaseSpeedByPart.begin(), releaseSpeedByPart.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00AllNotesOffStatus::InvalidReleaseSpeed;
        return result;
    }

    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel &&
                       candidate.multiPart && !candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto note = held->note;
        auto released = noteOffMultiPart(midiChannel, note, releaseSpeedByPart);
        if (released.status != Swp00NoteOffStatus::Released &&
            released.status != Swp00NoteOffStatus::DeferredBySustain)
            break;
        result.releasedVoiceCount += released.releasedVoiceCount;
        ++result.noteGroupsReleased;
        result.notes.push_back(std::move(released));
    }
    result.status = Swp00AllNotesOffStatus::Completed;
    return result;
}

Swp00AllNotesOffRealtimeResult Swp00VoiceDispatcher::allNotesOffRealtime(
    std::uint8_t midiChannel,
    const std::array<std::uint8_t, 4>& releaseSpeedByLayer) {
    Swp00AllNotesOffRealtimeResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllNotesOffStatus::InvalidMidiChannel;
        return result;
    }
    if (std::any_of(releaseSpeedByLayer.begin(), releaseSpeedByLayer.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00AllNotesOffStatus::InvalidReleaseSpeed;
        return result;
    }

    Swp00NoteOffResult noteOffScratch;
    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel &&
                       !candidate.multiPart && !candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto note = held->note;
        noteOffInto(midiChannel, note, releaseSpeedByLayer, noteOffScratch);
        if (noteOffScratch.status != Swp00NoteOffStatus::Released &&
            noteOffScratch.status != Swp00NoteOffStatus::DeferredBySustain)
            break;
        result.releasedVoiceCount += noteOffScratch.releasedVoiceCount;
        ++result.noteGroupsReleased;
    }
    result.status = Swp00AllNotesOffStatus::Completed;
    return result;
}

Swp00AllNotesOffRealtimeResult
Swp00VoiceDispatcher::allNotesOffMultiPartRealtime(
    std::uint8_t midiChannel,
    const std::array<std::uint8_t, 16>& releaseSpeedByPart) {
    Swp00AllNotesOffRealtimeResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllNotesOffStatus::InvalidMidiChannel;
        return result;
    }
    if (std::any_of(releaseSpeedByPart.begin(), releaseSpeedByPart.end(),
                    [](std::uint8_t speed) { return speed > 0x7f; })) {
        result.status = Swp00AllNotesOffStatus::InvalidReleaseSpeed;
        return result;
    }

    Swp00NoteOffResult noteOffScratch;
    while (true) {
        const auto held = std::find_if(
            heldNotes_.begin(), heldNotes_.end(),
            [midiChannel](const HeldNote& candidate) {
                return candidate.midiChannel == midiChannel &&
                       candidate.multiPart && !candidate.pendingRelease;
            });
        if (held == heldNotes_.end())
            break;

        const auto note = held->note;
        noteOffMultiPartInto(
            midiChannel, note, releaseSpeedByPart, noteOffScratch);
        if (noteOffScratch.status != Swp00NoteOffStatus::Released &&
            noteOffScratch.status != Swp00NoteOffStatus::DeferredBySustain)
            break;
        result.releasedVoiceCount += noteOffScratch.releasedVoiceCount;
        ++result.noteGroupsReleased;
    }
    result.status = Swp00AllNotesOffStatus::Completed;
    return result;
}

Swp00AllSoundOffResult Swp00VoiceDispatcher::allSoundsOff(
    std::uint8_t midiChannel) {
    Swp00AllSoundOffResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllSoundOffStatus::InvalidMidiChannel;
        return result;
    }

    for (std::size_t index = 0; index < voiceOwners_.size(); ++index) {
        auto& owner = voiceOwners_[index];
        if (owner.kind == VoiceOwnerKind::None ||
            owner.midiChannel != midiChannel)
            continue;

        Swp00EnvelopeStatus envelope{};
        FixedString<255> error;
        if (!readSwp00VoiceEnvelopeStatus(
                swp_, static_cast<std::uint8_t>(index), envelope, &error)) {
            result.status = Swp00AllSoundOffStatus::RegisterReadFailed;
            result.message = error.view();
            return result;
        }

        if (!envelope.active) {
            owner = {};
            ++result.alreadyInactiveVoiceCount;
            continue;
        }

        // This is deliberately not Note Off. SWP00 enters its terminal
        // envelope state immediately; no release ramp, sustain deferral or
        // Sostenuto/Hold1 deferral is performed. The host HeldNote group and
        // Part controller latches remain intact so later Note Off still
        // consumes the original MIDI key state.
        if (!swp_.silence_voice_immediately(static_cast<std::uint8_t>(index))) {
            result.status = Swp00AllSoundOffStatus::RegisterWriteFailed;
            result.message = "SWP00 rejected an immediate voice-silence request";
            return result;
        }

        owner = {};
        ++result.silencedVoiceCount;
    }

    // CC120 is an immediate sound stop, not a key-release event. Keep host
    // held-key groups so later Note Offs are consumed normally, but discard
    // suspended Mono fallback snapshots for this input channel: no older
    // key may be re-keyed after All Sound Off.
    for (auto& held : heldNotes_) {
        if (held.multiPart && held.midiChannel == midiChannel)
            held.monoPartVoices.clear();
    }

    result.status = Swp00AllSoundOffStatus::Completed;
    return result;

}

Swp00AllSoundOffResult Swp00VoiceDispatcher::allSoundsOffMultiPart(
    std::uint8_t midiChannel) {
    Swp00AllSoundOffResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00AllSoundOffStatus::InvalidMidiChannel;
        return result;
    }

    for (std::size_t index = 0; index < voiceOwners_.size(); ++index) {
        auto& owner = voiceOwners_[index];
        if (owner.kind != VoiceOwnerKind::MultiPart ||
            owner.midiChannel != midiChannel)
            continue;

        Swp00EnvelopeStatus envelope{};
        FixedString<255> error;
        if (!readSwp00VoiceEnvelopeStatus(
                swp_, static_cast<std::uint8_t>(index), envelope, &error)) {
            result.status = Swp00AllSoundOffStatus::RegisterReadFailed;
            result.message = error.view();
            return result;
        }

        if (!envelope.active) {
            owner = {};
            ++result.alreadyInactiveVoiceCount;
            continue;
        }

        // This is deliberately not Note Off. SWP00 enters its terminal
        // envelope state immediately; no release ramp, sustain deferral or
        // Sostenuto/Hold1 deferral is performed. The host HeldNote group and
        // Part controller latches remain intact so later Note Off still
        // consumes the original MIDI key state.
        if (!swp_.silence_voice_immediately(static_cast<std::uint8_t>(index))) {
            result.status = Swp00AllSoundOffStatus::RegisterWriteFailed;
            result.message = "SWP00 rejected an immediate voice-silence request";
            return result;
        }

        owner = {};
        ++result.silencedVoiceCount;
    }

    // CC120 is an immediate sound stop, not a key-release event. Keep host
    // held-key groups so later Note Offs are consumed normally, but discard
    // suspended Mono fallback snapshots for this input channel: no older
    // key may be re-keyed after All Sound Off.
    for (auto& held : heldNotes_) {
        if (held.multiPart && held.midiChannel == midiChannel)
            held.monoPartVoices.clear();
    }

    result.status = Swp00AllSoundOffStatus::Completed;
    return result;
}

Swp00SustainResult Swp00VoiceDispatcher::setSustainPedal(
    std::uint8_t midiChannel, std::uint8_t value) {
    Swp00SustainResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00SustainStatus::InvalidMidiChannel;
        return result;
    }

    const bool down = value >= 64;
    result.pedalDown = down;
    if (sustainPedalDown_[midiChannel] == down) {
        result.status = Swp00SustainStatus::Unchanged;
        return result;
    }

    sustainPedalDown_[midiChannel] = down;
    result.status = Swp00SustainStatus::Updated;
    if (down)
        return result;

    // Pedal-up flushes channel-sustain leases. Multi Part leases that still
    // have their own XG Hold 1 engaged remain pending independently.
    std::size_t i = 0;
    while (i < heldNotes_.size()) {
        auto held = heldNotes_.begin() + static_cast<std::ptrdiff_t>(i);
        if (held->midiChannel != midiChannel || !held->pendingRelease) {
            ++i;
            continue;
        }

        if (held->multiPart) {
            auto released = releasePendingMultiPartVoices(held);
            result.releasedVoiceCount += released.releasedVoiceCount;
            result.releasedNotes.push_back(std::move(released));
            if (result.releasedNotes.back().status == Swp00NoteOffStatus::Released) {
                ++result.releasedNoteGroups;
                // Erased; stay on this index.
            } else {
                ++i;
            }
        } else {
            const auto speeds = held->releaseSpeedByOwner;
            auto released = releaseHeldNote(held, speeds);
            result.releasedVoiceCount += released.releasedVoiceCount;
            result.releasedNotes.push_back(std::move(released));
            ++result.releasedNoteGroups;
            // Performance group was erased.
        }
    }
    return result;
}

Swp00SustainRealtimeResult Swp00VoiceDispatcher::setSustainPedalRealtime(
    std::uint8_t midiChannel, std::uint8_t value) {
    Swp00SustainRealtimeResult result;
    result.midiChannel = midiChannel;
    if (midiChannel > 15) {
        result.status = Swp00SustainStatus::InvalidMidiChannel;
        return result;
    }

    const bool down = value >= 64;
    result.pedalDown = down;
    if (sustainPedalDown_[midiChannel] == down) {
        result.status = Swp00SustainStatus::Unchanged;
        return result;
    }

    sustainPedalDown_[midiChannel] = down;
    result.status = Swp00SustainStatus::Updated;
    if (down)
        return result;

    std::size_t i = 0;
    while (i < heldNotes_.size()) {
        auto held = heldNotes_.begin() + static_cast<std::ptrdiff_t>(i);
        if (held->midiChannel != midiChannel || !held->pendingRelease) {
            ++i;
            continue;
        }

        if (held->multiPart) {
            const auto released = releasePendingMultiPartVoices(held);
            result.releasedVoiceCount += released.releasedVoiceCount;
            if (released.status == Swp00NoteOffStatus::Released) {
                ++result.releasedNoteGroups;
                // The held group was erased; keep the current index.
            } else {
                ++i;
            }
        } else {
            const auto speeds = held->releaseSpeedByOwner;
            Swp00NoteOffResult releaseScratch;
            releaseHeldNoteInto(held, speeds, releaseScratch);
            result.releasedVoiceCount += releaseScratch.releasedVoiceCount;
            ++result.releasedNoteGroups;
            // The Performance held group was erased.
        }
    }
    return result;
}

} // namespace cs1x

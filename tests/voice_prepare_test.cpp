#include "cs1x/awm2_voice_map.hpp"
#include "cs1x/swp00.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>

int main() {
    using namespace cs1x;

    // A synthetic sample and explicit map window exercise only the data path;
    // no original CS1x bank/program-to-waveform mapping is claimed here.
    Awm2SampleMap samples;
    Awm2SampleRecord sample;
    sample.id = "test-piano-zone";
    sample.name = "Synthetic test sample";
    sample.dataAddress = 0x1000;
    sample.encodedByteLength = 0x82; // 64 PCM16 pre-loop samples + 2-byte interpolation guard
    sample.loopAnchorAddress = 0x1080;
    sample.preLoopSamples = 64;
    sample.loopSamples = 0;
    sample.format = Swp00SampleFormat::Pcm16;
    sample.formatControl = 0x00;
    sample.evidence = WaveMapEvidence::DumpVerified;
    sample.sourceNote = "generated unit-test PCM bytes only";
    assert(samples.add(sample, Swp00WaveBusMap{}, true).status == SampleMapStatus::Unmapped);

    Swp00WaveBusMap bus;
    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis, "synthetic test window only"
    }, &error));
    assert(samples.add(sample, bus, true).valid());

    Awm2VoiceMap voices;
    Awm2VoiceZone zone;
    zone.id = "test-program-1-middle-c";
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = 1;
    zone.keyLow = 48;
    zone.keyHigh = 72;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = 60;
    zone.fineTuneCents = -3;
    zone.rootPitchWord = 0x0800; // synthetic normalized root pitch word
    zone.sampleId = sample.id;
    zone.evidence = WaveMapEvidence::DumpVerified;
    zone.sourceNote = "synthetic mapping fixture only";
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);

    auto missingRootPitch = zone;
    missingRootPitch.id = "missing-root-pitch";
    missingRootPitch.rootPitchWord = 0;
    assert(voices.addZone(missingRootPitch, &error) == Awm2VoiceMapStatus::InvalidZone);
    assert(!error.empty());

    // Zone validation rejects duplicates, invalid ranges and overlapping
    // key/velocity rectangles for the same bank/program selector.
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::DuplicateZoneId);
    auto overlap = zone;
    overlap.id = "overlap";
    overlap.keyLow = 60;
    overlap.keyHigh = 80;
    assert(voices.addZone(overlap, &error) == Awm2VoiceMapStatus::OverlappingZones);
    auto invalid = zone;
    invalid.id = "invalid-range";
    invalid.keyLow = 90;
    invalid.keyHigh = 10;
    assert(voices.addZone(invalid, &error) == Awm2VoiceMapStatus::InvalidZone);

    LayerNoteRequest request;
    request.layerIndex = 2;
    request.voiceBankMsb = 63;
    request.voiceBankLsb = 0;
    request.voiceNumberRaw = 0;
    request.voiceNumber = 1;
    request.inputNote = 60;
    request.outputNote = 64; // +4 semitones after Performance Note Shift
    request.inputVelocity = 100;
    request.volume = 0x64;
    request.panRaw = 0x40;
    request.chorusSend = 0x22;
    request.reverbSend = 0x28;
    request.variationSend = 0x7f;
    request.detuneRaw = {0x08, 0x00};
    for (std::size_t i = 0; i < request.rawLayerParameterBytes.size(); ++i)
        request.rawLayerParameterBytes[i] = static_cast<std::uint8_t>(i ^ 0x5aU);
    request.effectiveLayerParameterBytes[19] = 0x35;
    request.effectiveLayerParameterBytes[21] = 0x2a;
    request.detuneRaw = {0x08, 0x0a};
    request.detuneTenthsHz = 10;
    request.controlOffsets.ampEgAttack = -47;
    request.controlOffsets.ampEgRelease = -13;
    request.controlOffsets.filterEgAttack = 21;
    request.controlOffsets.pitchEgDecayTime = 38;
    request.controlOffsets.lfoParametersInDocumentedRange = true;

    auto prepared = voices.prepareLayerNote(request, 5, samples, bus, false);
    assert(prepared.status == Awm2VoiceMapStatus::EvidenceNotVerified);
    prepared = voices.prepareLayerNote(request, 5, samples, bus, true);
    assert(prepared.prepared());
    assert(prepared.plan.zoneId == zone.id);
    assert(prepared.plan.sampleId == sample.id);
    assert(prepared.plan.channel == 5);
    assert(prepared.plan.layerIndex == 2);
    assert(prepared.plan.programNumber == 1);
    assert(prepared.plan.inputNote == 60 && prepared.plan.outputNote == 64);
    assert(prepared.plan.rootKey == 60 && prepared.plan.semitoneOffset == 4);
    assert(prepared.plan.fineTuneCents == -3);
    assert(prepared.plan.rootPitchWord == 0x0800);
    const auto baseExpectedPitch = transposeSwp00PitchWord(0x0800, 4, -3);
    assert(baseExpectedPitch);
    const auto expectedPitch =
        offsetSwp00PitchWordByDetuneTenthsHz(*baseExpectedPitch, 64, -3, 10);
    assert(expectedPitch && prepared.plan.pitchRegisterWord == *expectedPitch);
    assert(prepared.plan.sampleAddress == sample.loopAnchorAddress);
    assert(prepared.plan.preLoopSamples == 64);
    assert(prepared.plan.loopSamples == 0);
    assert(prepared.plan.sampleFormatControl == 0x00);
    assert(prepared.plan.velocity == 100);
    assert(prepared.plan.volume == 0x64 && prepared.plan.panRaw == 0x40);
    assert(prepared.plan.chorusSend == 0x22);
    assert(prepared.plan.reverbSend == 0x28);
    assert(prepared.plan.variationSend == 0x7f);
    assert(prepared.plan.detuneRaw[0] == 0x08 && prepared.plan.detuneRaw[1] == 0x0a);
    assert(prepared.plan.rawLayerParameterBytes == request.rawLayerParameterBytes);
    assert(prepared.plan.effectiveLayerParameterBytes == request.effectiveLayerParameterBytes);
    assert(prepared.plan.detuneRaw[1] == 0x0a);
    assert(prepared.plan.detuneTenthsHz == 10);

    auto inconsistentDetune = request;
    inconsistentDetune.detuneTenthsHz = 11;
    const auto rejectedDetune = voices.prepareLayerNote(
        inconsistentDetune, 5, samples, bus, true);
    assert(!rejectedDetune.prepared());
    assert(prepared.plan.controlOffsets.ampEgAttack == -47);
    assert(prepared.plan.controlOffsets.ampEgRelease == -13);
    assert(prepared.plan.controlOffsets.filterEgAttack == 21);
    assert(prepared.plan.controlOffsets.pitchEgDecayTime == 38);
    assert(prepared.plan.controlOffsets.lfoParametersInDocumentedRange);
    assert(prepared.plan.sampleRegisterWrites[2].value == 0x00);

    // Apply only the eight sample-block writes. The helper validates the
    // complete address sequence before writing and does not trigger Key On.
    Swp00 swp;
    const auto keyOnBefore = swp.read_register(0x0b);
    assert(applySwp00SampleRegisterWrites(swp, prepared.plan, &error));
    for (const auto& write : prepared.plan.sampleRegisterWrites)
        assert(swp.read_register(write.address) == write.value);
    assert(swp.read_register(0x0b) == keyOnBefore);
    assert(applySwp00PitchRegisterWrite(swp, prepared.plan, &error));
    const auto pitchHighReg = static_cast<std::uint16_t>(((0x34 & 0x3eU) << 5) | ((5 & 0x1fU) << 1));
    const auto pitchLowReg = static_cast<std::uint16_t>(((0x35 & 0x3eU) << 5) | 1U | ((5 & 0x1fU) << 1));
    assert(swp.read_register(pitchHighReg) == static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord >> 8));
    assert(swp.read_register(pitchLowReg) == static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord));

    auto badPitchPlan = prepared.plan;
    badPitchPlan.pitchRegisterWord ^= 0x0100;
    assert(!applySwp00PitchRegisterWrite(swp, badPitchPlan, &error));
    assert(!error.empty());

    auto malformedAddressPlan = prepared.plan;
    malformedAddressPlan.sampleRegisterWrites[3].address ^= 1;
    assert(!applySwp00SampleRegisterWrites(swp, malformedAddressPlan, &error));
    assert(!error.empty());
    // Address validation is completed before the first hardware write.
    assert(swp.read_register(prepared.plan.sampleRegisterWrites[0].address) ==
           prepared.plan.sampleRegisterWrites[0].value);

    auto badSampleValuePlan = prepared.plan;
    badSampleValuePlan.sampleRegisterWrites[2].value ^= 0x40;
    assert(!applySwp00SampleRegisterWrites(swp, badSampleValuePlan, &error));
    assert(!error.empty());
    // Value validation is also atomic and leaves the programmed plan intact.
    assert(swp.read_register(prepared.plan.sampleRegisterWrites[0].address) ==
           prepared.plan.sampleRegisterWrites[0].value);

    auto badAddressPlan = prepared.plan;
    badAddressPlan.sampleAddress = Swp00WaveBusMap::addressSpaceBytes;
    assert(!applySwp00SampleRegisterWrites(swp, badAddressPlan, &error));

    // The combined helper validates both the stream block and pitch pair
    // before writing any register. A malformed pitch cannot leave a partial
    // sample address/format configuration behind.
    Swp00 combinedSwp;
    const auto sampleStartReg = prepared.plan.sampleRegisterWrites[0].address;
    const auto originalStartValue = combinedSwp.read_register(sampleStartReg);
    auto invalidCombinedPlan = prepared.plan;
    invalidCombinedPlan.pitchRegisterWord ^= 0x0100;
    assert(!applySwp00PlaybackRegisters(combinedSwp, invalidCombinedPlan, &error));
    assert(combinedSwp.read_register(sampleStartReg) == originalStartValue);

    assert(applySwp00PlaybackRegisters(combinedSwp, prepared.plan, &error));
    for (const auto& write : prepared.plan.sampleRegisterWrites)
        assert(combinedSwp.read_register(write.address) == write.value);
    const auto combinedPitchHigh = static_cast<std::uint16_t>(((0x34 & 0x3eU) << 5) | ((5 & 0x1fU) << 1));
    const auto combinedPitchLow = static_cast<std::uint16_t>(((0x35 & 0x3eU) << 5) | 1U | ((5 & 0x1fU) << 1));
    assert(combinedSwp.read_register(combinedPitchHigh) ==
           static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord >> 8));
    assert(combinedSwp.read_register(combinedPitchLow) ==
           static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord));


    // SWP00 key-on control is grouped by eight channels. Cover all 32 channels,
    // including the group boundaries and highest mask bit.
    for (std::uint8_t channel = 0; channel < 32; ++channel) {
        const auto command = swp00KeyOnCommand(channel);
        assert(command);
        assert(command->registerAddress == static_cast<std::uint16_t>(0x0bU - (channel >> 3U)));
        assert(command->voiceMask == static_cast<std::uint8_t>(1U << (channel & 0x07U)));
    }
    assert(!swp00KeyOnCommand(32));

    // Release is a two-register envelope operation. The speed bit 7 is the
    // SWP00 release trigger; the raw release parameter remains caller-owned.
    Swp00 released;
    constexpr std::uint8_t releaseChannel = 7;
    const auto decaySpeedAddress = static_cast<std::uint16_t>(
        ((0x28U & 0x3eU) << 5) | (releaseChannel << 1U));
    const auto decayLevelAddress = static_cast<std::uint16_t>(
        ((0x29U & 0x3eU) << 5) | 1U | (releaseChannel << 1U));
    assert(triggerSwp00VoiceRelease(released, releaseChannel, 0x35, &error));
    assert(released.read_register(decayLevelAddress) == 0xff);
    assert(released.read_register(decaySpeedAddress) == 0xb5);
    assert(!triggerSwp00VoiceRelease(released, releaseChannel, 0x80, &error));
    assert(released.read_register(decayLevelAddress) == 0xff);
    assert(released.read_register(decaySpeedAddress) == 0xb5);
    assert(!triggerSwp00VoiceRelease(released, 32, 0x20, &error));

    // The combined start helper validates the whole playback plan and issues
    // Key On only after the sample stream and pitch pairs are programmed.
    Swp00 started;
    assert(applySwp00PlaybackAndKeyOn(started, prepared.plan, &error));
    for (const auto& write : prepared.plan.sampleRegisterWrites)
        assert(started.read_register(write.address) == write.value);
    assert(started.read_register(pitchHighReg) ==
           static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord >> 8));
    assert(started.read_register(pitchLowReg) ==
           static_cast<std::uint8_t>(prepared.plan.pitchRegisterWord));


    // The SWP00 state port reports DECAY_DONE (mode 3) plus the 6-bit
    // attenuation level. Reset voices are inactive; Key On and release are active.
    Swp00 voicePool;
    Swp00EnvelopeStatus envelopeStatus{};
    assert(readSwp00VoiceEnvelopeStatus(voicePool, 0, envelopeStatus, &error));
    assert(envelopeStatus.mode == 3);
    assert(envelopeStatus.levelCode >= 0x20);
    assert(!envelopeStatus.active);
    assert(findFirstInactiveSwp00Voice(voicePool, &error) == 0);

    assert(triggerSwp00VoiceKeyOn(voicePool, 0, &error));
    assert(readSwp00VoiceEnvelopeStatus(voicePool, 0, envelopeStatus, &error));
    assert(envelopeStatus.mode == 0);
    assert(envelopeStatus.active);
    assert(findFirstInactiveSwp00Voice(voicePool, &error) == 1);

    assert(triggerSwp00VoiceRelease(voicePool, 0, 0x35, &error));
    assert(readSwp00VoiceEnvelopeStatus(voicePool, 0, envelopeStatus, &error));
    assert(envelopeStatus.mode == 2);
    assert(envelopeStatus.active);
    assert(findFirstInactiveSwp00Voice(voicePool, &error) == 1);
    assert(!readSwp00VoiceEnvelopeStatus(voicePool, 32, envelopeStatus, &error));
    // Fill the remaining envelope slots and verify the scanner reports no idle channel.
    for (std::uint8_t channel = 1; channel < 32; ++channel)
        assert(triggerSwp00VoiceKeyOn(voicePool, channel, &error));
    assert(!findFirstInactiveSwp00Voice(voicePool, &error).has_value());

    auto wrongKey = request;
    wrongKey.outputNote = 90;
    assert(voices.prepareLayerNote(wrongKey, 5, samples, bus, true).status ==
           Awm2VoiceMapStatus::NoMatchingZone);
    auto wrongVelocity = request;
    wrongVelocity.inputVelocity = 0;
    assert(voices.prepareLayerNote(wrongVelocity, 5, samples, bus, true).status ==
           Awm2VoiceMapStatus::InvalidRequest);
    auto wrongProgram = request;
    wrongProgram.voiceNumber = 2;
    assert(voices.prepareLayerNote(wrongProgram, 5, samples, bus, true).status ==
           Awm2VoiceMapStatus::NoMatchingZone);
    assert(voices.prepareLayerNote(request, 32, samples, bus, true).status ==
           Awm2VoiceMapStatus::InvalidRequest);

    auto hypothesisZone = zone;
    hypothesisZone.id = "hypothesis-zone";
    hypothesisZone.bankLsb = 1;
    hypothesisZone.evidence = WaveMapEvidence::Hypothesis;
    assert(voices.addZone(hypothesisZone, &error) == Awm2VoiceMapStatus::Prepared);
    auto hypothesisRequest = request;
    hypothesisRequest.voiceBankLsb = 1;
    assert(voices.prepareLayerNote(hypothesisRequest, 5, samples, bus, false).status ==
           Awm2VoiceMapStatus::EvidenceNotVerified);

    Awm2SampleMap missingSamples;
    assert(voices.prepareLayerNote(request, 5, missingSamples, bus, true).status ==
           Awm2VoiceMapStatus::MissingSample);

    assert(awm2VoiceMapStatusName(Awm2VoiceMapStatus::Prepared) == "prepared");
    std::cout << "AWM2 voice-zone map and Performance-to-sample preparation tests passed.\n";
        // Two elements may deliberately overlap in key/velocity and must not be
    // collapsed into a single sample zone by the legacy one-channel API.
    auto simultaneousElement = zone;
    simultaneousElement.id = "simultaneous-element-1";
    simultaneousElement.elementIndex = 1;
    assert(voices.addZone(simultaneousElement) == cs1x::Awm2VoiceMapStatus::Prepared);
    const auto multiElementResult =
        voices.prepareLayerNote(request, 12, samples, bus, true);
    assert(multiElementResult.status ==
           cs1x::Awm2VoiceMapStatus::MultipleMatchingElements);

    auto sameElementOverlap = zone;
    sameElementOverlap.id = "same-element-overlap";
    sameElementOverlap.elementIndex = zone.elementIndex;
    assert(voices.addZone(sameElementOverlap) ==
           cs1x::Awm2VoiceMapStatus::OverlappingZones);

    const std::array<std::uint8_t, cs1x::kMaxAwm2ElementsPerVoice> elementChannels{{
        5, 6, 7, 8
    }};
    const auto allElements = voices.prepareLayerNotes(
        request, elementChannels, 2, samples, bus, true);
    assert(allElements.prepared());
    assert(allElements.plans.size() == 2);
    assert(allElements.plans[0].elementIndex == 0);
    assert(allElements.plans[1].elementIndex == 1);
    assert(allElements.plans[0].channel == 5);
    assert(allElements.plans[1].channel == 6);
    auto simultaneousElement2 = zone;
    simultaneousElement2.id = "simultaneous-element-2";
    simultaneousElement2.elementIndex = 2;
    assert(voices.addZone(simultaneousElement2) == Awm2VoiceMapStatus::Prepared);
    auto simultaneousElement3 = zone;
    simultaneousElement3.id = "simultaneous-element-3";
    simultaneousElement3.elementIndex = 3;
    assert(voices.addZone(simultaneousElement3) == Awm2VoiceMapStatus::Prepared);

    const auto allFourElements = voices.prepareLayerNotes(
        request, elementChannels, 4, samples, bus, true);
    assert(allFourElements.prepared());
    assert(allFourElements.plans.size() == 4);
    for (std::size_t element = 0; element < allFourElements.plans.size(); ++element) {
        assert(allFourElements.plans[element].elementIndex == element);
        assert(allFourElements.plans[element].channel == elementChannels[element]);
    }
    assert(voices.prepareLayerNotes(
        request, elementChannels, 3, samples, bus, true).status ==
        Awm2VoiceMapStatus::InsufficientChannels);

    auto outOfRangeElement = zone;
    outOfRangeElement.id = "out-of-range-element";
    outOfRangeElement.elementIndex = cs1x::kMaxAwm2ElementsPerVoice;
    assert(voices.addZone(outOfRangeElement) == Awm2VoiceMapStatus::InvalidZone);

return 0;
}

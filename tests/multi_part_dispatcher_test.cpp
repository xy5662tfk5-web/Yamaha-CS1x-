#include "cs1x/swp00_voice_dispatcher.hpp"
#include "cs1x/panel_binding.hpp"
#include "cs1x/swp00.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace {
std::atomic<bool> trackHeapAllocations{false};
std::atomic<std::size_t> trackedHeapAllocationCount{0};

void noteHeapAllocation() noexcept {
    if (trackHeapAllocations.load(std::memory_order_relaxed))
        trackedHeapAllocationCount.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

void* operator new(std::size_t size) {
    noteHeapAllocation();
    if (void* memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}

void* operator new[](std::size_t size) {
    noteHeapAllocation();
    if (void* memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

void* operator new(std::size_t size, std::align_val_t alignment) {
    noteHeapAllocation();
    void* memory = nullptr;
    if (posix_memalign(&memory, static_cast<std::size_t>(alignment),
                       size == 0 ? 1 : size) == 0)
        return memory;
    throw std::bad_alloc();
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    noteHeapAllocation();
    void* memory = nullptr;
    if (posix_memalign(&memory, static_cast<std::size_t>(alignment),
                       size == 0 ? 1 : size) == 0)
        return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory, std::align_val_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::align_val_t) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept { std::free(memory); }

namespace {
using namespace cs1x;
using namespace cs1x;

std::uint16_t channelRegister(std::uint8_t reg, std::uint8_t channel) {
    return static_cast<std::uint16_t>(
        ((reg & 0x3eU) << 5U) | (reg & 1U) | ((channel & 0x1fU) << 1U));
}

SysExMessage xgPart(std::uint8_t part, std::uint8_t offset,
                    std::initializer_list<std::uint8_t> data) {
    SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x10, 0x4c, 0x08, part, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    message.bytes.push_back(0xf7);
    return message;
}

SysExMessage xgDrumSetup(
    std::uint8_t setup, std::uint8_t note, std::uint8_t offset,
    std::initializer_list<std::uint8_t> data) {
    SysExMessage message;
    message.bytes = {0xf0, 0x43, 0x10, 0x4c,
                     static_cast<std::uint8_t>(0x30U + setup), note, offset};
    message.bytes.insert(message.bytes.end(), data.begin(), data.end());
    message.bytes.push_back(0xf7);
    return message;
}

void clearElementReserves(MultiModeState& multi) {
    for (std::uint8_t part = 0; part < MultiModeState::partCount; ++part) {
        const auto* state = multi.findPart(part);
        assert(state != nullptr);
        if (state->elementReserve() == 0)
            continue;
        assert(multi.applyXgParameterChange(xgPart(part, 0x00, {0x00})).applied());
    }
}

void addSyntheticSample(Awm2SampleMap& samples, Swp00WaveBusMap& bus) {
    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis,
        "Multi Part dispatcher test-only window"
    }, &error));

    Awm2SampleRecord sample;
    sample.id = "multi-part-sample";
    sample.name = "Synthetic Multi Part sample";
    sample.dataAddress = 0x0000;
    sample.encodedByteLength = 0x100;
    sample.loopAnchorAddress = 0x0080;
    sample.preLoopSamples = 64;
    sample.loopSamples = 0;
    sample.format = Swp00SampleFormat::Pcm16;
    sample.formatControl = 0x00;
    sample.evidence = WaveMapEvidence::DumpVerified;
    sample.sourceNote = "synthetic fixture only; not a Yamaha ROM sample";
    assert(samples.add(sample, bus, true).valid());
}

void addXgProgramZone(Awm2VoiceMap& voices,
                       std::uint8_t bankMsb = 0,
                       std::uint8_t bankLsb = 0,
                       std::uint8_t programNumber = 1,
                       std::uint8_t velocityLow = 1,
                       std::uint8_t velocityHigh = 127) {
    Awm2VoiceZone zone;
    zone.id = "xg-" + std::to_string(bankMsb) + "-" +
              std::to_string(bankLsb) + "-" + std::to_string(programNumber) +
              "-v" + std::to_string(velocityLow) + "-" +
              std::to_string(velocityHigh);
    zone.bankMsb = bankMsb;
    zone.bankLsb = bankLsb;
    zone.programNumber = programNumber;
    zone.keyLow = 0;
    zone.keyHigh = 127;
    zone.velocityLow = velocityLow;
    zone.velocityHigh = velocityHigh;
    zone.rootKey = 60;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "multi-part-sample";
    zone.evidence = WaveMapEvidence::DumpVerified;
    zone.sourceNote = "synthetic XG mapping fixture only";

    Awm2VoiceControlBlock controls;
    controls.registers = {{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    controls.evidence = WaveMapEvidence::Hypothesis;
    controls.sourceNote = "synthetic SWP00 voice profile only";
    zone.swp00Controls = controls;

    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

void addXgDrumProgramZone(Awm2VoiceMap& voices,
                          std::uint8_t setupIndex,
                          std::uint8_t bankMsb,
                          std::uint8_t bankLsb,
                          std::uint8_t programNumber,
                          std::uint8_t keyLow,
                          std::uint8_t keyHigh) {
    Awm2VoiceZone zone;
    zone.kind = Awm2VoiceZoneKind::DrumSetup;
    zone.drumSetupIndex = setupIndex;
    zone.id = "drum-setup-" + std::to_string(setupIndex) + "-" +
              std::to_string(bankMsb) + "-" + std::to_string(bankLsb) + "-" +
              std::to_string(programNumber) + "-k" +
              std::to_string(keyLow) + "-" + std::to_string(keyHigh);
    zone.bankMsb = bankMsb;
    zone.bankLsb = bankLsb;
    zone.programNumber = programNumber;
    zone.keyLow = keyLow;
    zone.keyHigh = keyHigh;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = keyLow;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "multi-part-sample";
    zone.evidence = WaveMapEvidence::DumpVerified;
    zone.sourceNote = "synthetic Drum Setup-specific zone fixture only";

    Awm2VoiceControlBlock controls;
    controls.registers = {{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    controls.evidence = WaveMapEvidence::Hypothesis;
    controls.sourceNote = "synthetic SWP00 drum control profile only";
    zone.swp00Controls = controls;

    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

void addPerformanceProgramZone(Awm2VoiceMap& voices) {
    Awm2VoiceZone zone;
    zone.id = "performance-bank63-program1";
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = 1;
    zone.keyLow = 0;
    zone.keyHigh = 127;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = 60;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "multi-part-sample";
    zone.evidence = WaveMapEvidence::DumpVerified;
    zone.sourceNote = "synthetic Performance mapping fixture only";

    Awm2VoiceControlBlock controls;
    controls.registers = {{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    controls.evidence = WaveMapEvidence::Hypothesis;
    controls.sourceNote = "synthetic SWP00 voice profile only";
    zone.swp00Controls = controls;

    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

DecodedPerformance makeSingleLayerPerformance() {
    DecodedPerformance performance;
    auto& layer = performance.layers[0];
    layer.voiceBankMsb = 63;
    layer.voiceBankLsb = 0;
    layer.voiceNumberRaw = 0;
    layer.voiceNumber = 1;
    layer.noteShiftRaw = 0x40;
    layer.noteLimitLow = 0;
    layer.noteLimitHigh = 127;
    layer.velocityLimitLow = 1;
    layer.velocityLimitHigh = 127;
    layer.receiveNoteMuteRaw = 1;
    layer.volume = 0x64;
    layer.panRaw = 0x40;
    return performance;
}

void assertEnvelopeMode(Swp00& swp, std::uint8_t channel,
                        std::uint8_t expectedMode) {
    Swp00EnvelopeStatus status{};
    std::string error;
    assert(readSwp00VoiceEnvelopeStatus(swp, channel, status, &error));
    assert(status.mode == expectedMode);
}
} // namespace

static int runMultiPartDispatcherTestSuite() {
    using namespace cs1x;

    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSyntheticSample(samples, bus);

    Awm2VoiceMap voices;
    // Bank 0 / Program 1 has two velocity layers so the XG Part curve can be
    // verified before the AWM2 zone selection, not merely copied as metadata.
    addXgProgramZone(voices, 0, 0, 1, 1, 63);
    addXgProgramZone(voices, 0, 0, 1, 64, 127);
    addXgProgramZone(voices, 63, 12, 43);
    // A melodic zone intentionally shares the Drum Kit bank/program/key.
    // Drum routing must still select the explicitly typed DrumSetup zone.
    addXgProgramZone(voices, 127, 0, 1, 60, 60);
    addXgDrumProgramZone(voices, 0, 127, 0, 1, 60, 60);
    addXgDrumProgramZone(voices, 1, 127, 0, 1, 61, 61);
    addPerformanceProgramZone(voices);

    Swp00 swp;
    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    MultiModeState multi;
    clearElementReserves(multi);
    std::array<std::uint8_t, 16> releaseSpeeds{};
    releaseSpeeds[0] = 0x55;

    // A default Multi Part Note On now reaches the same SWP00 allocator used
    // by Performance mode; the test uses synthetic ROM/map/control fixtures.
    const auto started = dispatcher.noteOnMultiPart(multi, 0, 60, 100, true);
    assert(started.status == Swp00NoteOnStatus::Started);
    assert(started.startedVoiceCount == 1);
    assert(started.layers.size() == 1);
    assert(started.layers[0].layerIndex == 0); // Multi Part index
    assert(started.layers[0].channel == 0);
    assert(started.layers[0].receivedVelocity == 100);
    assert(started.layers[0].appliedVelocity == 100);
    assert(started.layers[0].voiceZoneId == "xg-0-0-1-v64-127");
    assert(dispatcher.heldNoteCount() == 1);
    assert(swp.read_register(channelRegister(0x30, 0)) == 0x00);
    assert(swp.read_register(channelRegister(0x31, 0)) == 0x00);
    assert(swp.read_register(channelRegister(0x32, 0)) == 0x00);
    assert(swp.read_register(channelRegister(0x33, 0)) == 0x80);
    assert(swp.read_register(channelRegister(0x34, 0)) == 0x0f);
    assert(swp.read_register(channelRegister(0x35, 0)) == 0x00);
    assertEnvelopeMode(swp, 0, 0);

    const auto released = dispatcher.noteOffMultiPart(0, 60, releaseSpeeds);
    assert(released.status == Swp00NoteOffStatus::Released);
    assert(released.releasedVoiceCount == 1);
    assert(released.layers.size() == 1);
    assert(released.layers[0].layerIndex == 0);
    assert(swp.read_register(channelRegister(0x29, 0)) == 0xff);
    assert(swp.read_register(channelRegister(0x28, 0)) == 0xd5);
    assertEnvelopeMode(swp, 0, 2);
    assert(dispatcher.heldNoteCount() == 0);

    // A Poly XG Part dispatches all matching AWM2 elements as one note
    // group, preserving Part-level Note Off and pitch-bend ownership.
    Awm2VoiceMap multiElementVoices;
    addXgProgramZone(multiElementVoices, 0, 0, 1, 1, 127);
    Awm2VoiceZone secondPartElement = multiElementVoices.zones().front();
    secondPartElement.id = "xg-0-0-1-element-1";
    secondPartElement.elementIndex = 1;
    secondPartElement.sourceNote = "synthetic second AWM2 element";
    assert(multiElementVoices.addZone(secondPartElement) ==
           Awm2VoiceMapStatus::Prepared);
    Swp00 multiElementPartSwp;
    Swp00VoiceDispatcher multiElementPartDispatcher(
        multiElementPartSwp, multiElementVoices, samples, bus);
    assert(multiElementPartDispatcher.prepareRealtimeCapacity(2, 4));
    MultiModeState multiElementPartState;
    clearElementReserves(multiElementPartState);
    assert(multiElementPartState.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied()); // Poly
    assert(multiElementPartState.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied()); // Same Note Key On Assign: Multi
    const auto multiElementPartStart =
        multiElementPartDispatcher.noteOnMultiPart(
            multiElementPartState, 0, 60, 100, true);
    if (multiElementPartStart.status != Swp00NoteOnStatus::Started) {
        std::cerr << "Multi-element Multi Part start failed: status="
                  << static_cast<unsigned>(multiElementPartStart.status)
                  << " started=" << multiElementPartStart.startedVoiceCount
                  << " layers=" << multiElementPartStart.layers.size() << '\n';
        for (const auto& layer : multiElementPartStart.layers) {
            std::cerr << "  part=" << static_cast<unsigned>(layer.layerIndex)
                      << " dispatch=" << static_cast<unsigned>(layer.status)
                      << " map=" << static_cast<unsigned>(layer.voiceMapStatus)
                      << " elements=" << static_cast<unsigned>(layer.elementCount)
                      << " message=" << layer.message.view() << '\n';
        }
    }
    assert(multiElementPartStart.status == Swp00NoteOnStatus::Started);
    assert(multiElementPartStart.startedVoiceCount == 2);
    assert(multiElementPartStart.layers.size() == 1);
    assert(multiElementPartStart.layers[0].elementCount == 2);
    assert(multiElementPartStart.layers[0].elementChannels[0] == 0);
    assert(multiElementPartStart.layers[0].elementChannels[1] == 1);
    assertEnvelopeMode(multiElementPartSwp, 0, 0);
    assertEnvelopeMode(multiElementPartSwp, 1, 0);
    const auto multiElementPartBend =
        multiElementPartDispatcher.dispatchMultiPartPitchBend(
            multiElementPartState, 0, 0x7f, 0x7f);
    assert(multiElementPartBend.accepted());
    assert(multiElementPartBend.updatedVoiceCount == 2);
    const auto multiElementPartOff =
        multiElementPartDispatcher.noteOffMultiPart(0, 60, releaseSpeeds);
    assert(multiElementPartOff.status == Swp00NoteOffStatus::Released);
    assert(multiElementPartOff.releasedVoiceCount == 2);
    assert(multiElementPartDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(multiElementPartSwp, 0, 2);
    assertEnvelopeMode(multiElementPartSwp, 1, 2);

    // XG Multi also expands the full AWM2 element range 0..3 into four
    // independent SWP00 channels. These synthetic fixtures validate allocator
    // grouping only; they are not CS1x factory voice/sample records.
    Awm2VoiceMap fourElementMultiVoices;
    addXgProgramZone(fourElementMultiVoices, 0, 0, 1, 1, 127);
    for (std::uint8_t elementIndex = 1; elementIndex < 4; ++elementIndex) {
        Awm2VoiceZone zone = fourElementMultiVoices.zones().front();
        zone.id = "xg-0-0-1-element-" + std::to_string(elementIndex);
        zone.elementIndex = elementIndex;
        zone.sourceNote =
            "synthetic XG Multi AWM2 element fixture; not Yamaha factory data";
        assert(fourElementMultiVoices.addZone(zone) ==
               Awm2VoiceMapStatus::Prepared);
    }
    auto fourElementMultiSwpStorage = std::make_unique<Swp00>();
    Swp00& fourElementMultiSwp = *fourElementMultiSwpStorage;
    Swp00VoiceDispatcher fourElementMultiDispatcher(
        fourElementMultiSwp, fourElementMultiVoices, samples, bus);
    MultiModeState fourElementMultiState;
    clearElementReserves(fourElementMultiState);
    assert(fourElementMultiState.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied()); // Poly
    assert(fourElementMultiState.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied()); // Same Note Key On Assign: Multi
    const auto fourElementMultiStart =
        fourElementMultiDispatcher.noteOnMultiPart(
            fourElementMultiState, 0, 60, 100, true);
    assert(fourElementMultiStart.status == Swp00NoteOnStatus::Started);
    assert(fourElementMultiStart.startedVoiceCount == 4);
    assert(fourElementMultiStart.layers.size() == 1);
    assert(fourElementMultiStart.layers[0].elementCount == 4);
    std::array<bool, 32> fourElementMultiChannelsSeen{};
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex) {
        const auto channel =
            fourElementMultiStart.layers[0].elementChannels[elementIndex];
        assert(channel < fourElementMultiChannelsSeen.size());
        assert(!fourElementMultiChannelsSeen[channel]);
        fourElementMultiChannelsSeen[channel] = true;
        assert(fourElementMultiStart.layers[0].elementZoneIds[elementIndex] ==
               (elementIndex == 0
                    ? fourElementMultiVoices.zones()[0].id
                    : "xg-0-0-1-element-" + std::to_string(elementIndex)));
        assertEnvelopeMode(fourElementMultiSwp, channel, 0);
    }
    const auto fourElementMultiBend =
        fourElementMultiDispatcher.dispatchMultiPartPitchBend(
            fourElementMultiState, 0, 0x7f, 0x7f);
    assert(fourElementMultiBend.accepted());
    assert(fourElementMultiBend.updatedVoiceCount == 4);
    const auto fourElementMultiOff =
        fourElementMultiDispatcher.noteOffMultiPart(
            0, 60, releaseSpeeds);
    assert(fourElementMultiOff.status == Swp00NoteOffStatus::Released);
    assert(fourElementMultiOff.releasedVoiceCount == 4);
    assert(fourElementMultiDispatcher.heldNoteCount() == 0);
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex)
        assertEnvelopeMode(
            fourElementMultiSwp,
            fourElementMultiStart.layers[0].elementChannels[elementIndex], 2);

    // Four simultaneous elements are admitted only when the aggregate
    // idle pool still preserves another Part's 28-element reservation.
    auto fourElementReserveSwp = std::make_unique<Swp00>();
    Swp00VoiceDispatcher fourElementReserveDispatcher(
        *fourElementReserveSwp, fourElementMultiVoices, samples, bus);
    MultiModeState fourElementReserveState;
    clearElementReserves(fourElementReserveState);
    assert(fourElementReserveState.applyXgParameterChange(
        xgPart(1, 0x00, {28})).applied()); // Part 1 reserves 28 idle elements
    const auto reserveProtectedFourStart =
        fourElementReserveDispatcher.noteOnMultiPart(
            fourElementReserveState, 0, 60, 100, true);
    assert(reserveProtectedFourStart.status == Swp00NoteOnStatus::Started);
    assert(reserveProtectedFourStart.startedVoiceCount == 4);
    const auto reserveProtectedFourBlocked =
        fourElementReserveDispatcher.noteOnMultiPart(
            fourElementReserveState, 0, 61, 100, true);
    assert(reserveProtectedFourBlocked.status ==
           Swp00NoteOnStatus::NoVoiceStarted);
    assert(reserveProtectedFourBlocked.startedVoiceCount == 0);
    assert(reserveProtectedFourBlocked.reserveBlockedPartCount == 1);
    assert(reserveProtectedFourBlocked.layers.size() == 1);
    assert(reserveProtectedFourBlocked.layers[0].status ==
           Swp00LayerDispatchStatus::NoVoiceDueToElementReserve);
    assert(fourElementReserveDispatcher.heldNoteCount() == 1);
    const auto reserveProtectedFourOff =
        fourElementReserveDispatcher.noteOffMultiPart(
            0, 60, releaseSpeeds);
    assert(reserveProtectedFourOff.status == Swp00NoteOffStatus::Released);
    assert(reserveProtectedFourOff.releasedVoiceCount == 4);
    assert(fourElementReserveDispatcher.heldNoteCount() == 0);

    // If only one physical channel is idle, a four-element XG voice must
    // fail atomically and leave that final channel untouched.
    auto fourElementShortageSwp = std::make_unique<Swp00>();
    for (std::uint8_t channel = 0; channel < 31; ++channel)
        assert(triggerSwp00VoiceKeyOn(*fourElementShortageSwp, channel));
    Swp00VoiceDispatcher fourElementShortageDispatcher(
        *fourElementShortageSwp, fourElementMultiVoices, samples, bus);
    MultiModeState fourElementShortageState;
    clearElementReserves(fourElementShortageState);
    assert(fourElementShortageState.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied());
    assert(fourElementShortageState.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied());
    const auto fourElementShortage =
        fourElementShortageDispatcher.noteOnMultiPart(
            fourElementShortageState, 0, 60, 100, true);
    assert(fourElementShortage.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(fourElementShortage.startedVoiceCount == 0);
    assert(fourElementShortage.layers.size() == 1);
    assert(fourElementShortage.layers[0].status ==
           Swp00LayerDispatchStatus::NoIdleVoice);
    assert(fourElementShortageDispatcher.heldNoteCount() == 0);
    Swp00EnvelopeStatus lastMultiChannel{};
    assert(readSwp00VoiceEnvelopeStatus(
        *fourElementShortageSwp, 31, lastMultiChannel));
    assert(!lastMultiChannel.active);

    // XG Part Hold1 must defer and release every element lease as one
    // group; this is distinct from channel-global Performance Sustain.
    const auto fourElementHoldDown =
        fourElementMultiDispatcher.dispatchMultiPartControlChange(
            fourElementMultiState, 0, 64, 127, releaseSpeeds);
    assert(fourElementHoldDown.accepted());
    const auto fourElementHeldStart =
        fourElementMultiDispatcher.noteOnMultiPart(
            fourElementMultiState, 0, 62, 100, true);
    assert(fourElementHeldStart.status == Swp00NoteOnStatus::Started);
    assert(fourElementHeldStart.startedVoiceCount == 4);
    const auto fourElementHeldOff =
        fourElementMultiDispatcher.noteOffMultiPart(
            0, 62, releaseSpeeds);
    assert(fourElementHeldOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(fourElementHeldOff.releasedVoiceCount == 0);
    assert(fourElementHeldOff.deferredVoiceCount == 4);
    assert(fourElementMultiDispatcher.heldNoteCount() == 1);
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex)
        assertEnvelopeMode(
            fourElementMultiSwp,
            fourElementHeldStart.layers[0].elementChannels[elementIndex], 0);
    const auto fourElementHoldUp =
        fourElementMultiDispatcher.dispatchMultiPartControlChange(
            fourElementMultiState, 0, 64, 0, releaseSpeeds);
    assert(fourElementHoldUp.accepted());
    assert(fourElementHoldUp.releasedVoiceCount == 4);
    assert(fourElementMultiDispatcher.heldNoteCount() == 0);
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex)
        assertEnvelopeMode(
            fourElementMultiSwp,
            fourElementHeldStart.layers[0].elementChannels[elementIndex], 2);

    // The grouped Multi Part hot path must retain the existing zero-allocation
    // guarantee when channel/result storage is prepared before audio starts.
    Swp00 multiElementAuditSwp;
    Swp00VoiceDispatcher multiElementAuditDispatcher(
        multiElementAuditSwp, fourElementMultiVoices, samples, bus);
    assert(multiElementAuditDispatcher.prepareRealtimeCapacity(2, 4));
    MultiModeState multiElementAuditState;
    clearElementReserves(multiElementAuditState);
    assert(multiElementAuditState.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied());
    assert(multiElementAuditState.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied());
    Swp00NoteOnResult multiElementAuditOn;
    Swp00NoteOffResult multiElementAuditOff;
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    multiElementAuditDispatcher.noteOnMultiPartInto(
        multiElementAuditState, 0, 65, 100, multiElementAuditOn, true);
    multiElementAuditDispatcher.noteOffMultiPartInto(
        0, 65, releaseSpeeds, multiElementAuditOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    assert(multiElementAuditOn.status == Swp00NoteOnStatus::Started);
    assert(multiElementAuditOn.startedVoiceCount == 4);
    assert(multiElementAuditOff.status == Swp00NoteOffStatus::Released);
    assert(multiElementAuditOff.releasedVoiceCount == 4);
    assert(multiElementAuditDispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    // Multi block rendering uses a summary-only CC123 path with no diagnostic
    // vector of Note Off objects.
    Swp00 realtimeAllOffSwp;
    Swp00VoiceDispatcher realtimeAllOffDispatcher(
        realtimeAllOffSwp, voices, samples, bus);
    assert(realtimeAllOffDispatcher.noteOnMultiPart(
        multi, 2, 61, 100, true).status == Swp00NoteOnStatus::Started);
    assert(realtimeAllOffDispatcher.noteOnMultiPart(
        multi, 2, 62, 100, true).status == Swp00NoteOnStatus::Started);
    const auto realtimeMultiAllOff =
        realtimeAllOffDispatcher.allNotesOffMultiPartRealtime(2, releaseSpeeds);
    assert(realtimeMultiAllOff.status == Swp00AllNotesOffStatus::Completed);
    assert(realtimeMultiAllOff.noteGroupsReleased == 2);
    assert(realtimeMultiAllOff.releasedVoiceCount == 2);
    assert(realtimeAllOffDispatcher.heldNoteCount() == 0);
    // Allocation audit for the prepared XG Multi event path. All setup,
    // maps, Part state and fixed result buffers exist before tracking starts.
    Swp00 allocationAuditMultiSwp;
    Swp00VoiceDispatcher allocationAuditMultiDispatcher(
        allocationAuditMultiSwp, voices, samples, bus);
    MultiModeState allocationAuditMulti;
    clearElementReserves(allocationAuditMulti);
    MultiModeState allocationAuditDrumMulti;
    clearElementReserves(allocationAuditDrumMulti);
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgPart(9, 0x04, {0x09})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgPart(9, 0x07, {0x02})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgPart(9, 0x01, {0x7f})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgPart(9, 0x02, {0x00})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgPart(9, 0x03, {0x00})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x01})).applied());
    assert(allocationAuditDrumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied());
    assert(allocationAuditMultiDispatcher.prepareRealtimeCapacity(4, 16));
    Swp00NoteOnResult allocationAuditMultiNoteOn;
    Swp00NoteOnResult allocationAuditDrumNoteOn;
    Swp00NoteOffResult allocationAuditMultiNoteOff;
    const std::array<std::uint8_t, 16> allocationAuditMultiRelease{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);

    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 70, 100, allocationAuditMultiNoteOn, true);
    const bool allocationAuditMultiStarted =
        allocationAuditMultiNoteOn.status == Swp00NoteOnStatus::Started;
    const auto allocationAuditVolume =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 7, 84, allocationAuditMultiRelease);
    const auto allocationAuditPan =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 10, 52, allocationAuditMultiRelease);
    const auto allocationAuditBend =
        allocationAuditMultiDispatcher.dispatchMultiPartPitchBend(
            allocationAuditMulti, 3, 0x7f, 0x7f);
    const auto allocationAuditChannelAftertouch =
        allocationAuditMultiDispatcher.dispatchMultiPartChannelAftertouch(
            allocationAuditMulti, 3, 72);
    const auto allocationAuditKeyAftertouch =
        allocationAuditMultiDispatcher.dispatchMultiPartKeyAftertouch(
            allocationAuditMulti, 3, 70, 65);
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        3, 70, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditMultiReleased =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::Released;

    const auto allocationAuditMultiSustainDown =
        allocationAuditMultiDispatcher.setSustainPedalRealtime(3, 127);
    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 71, 100, allocationAuditMultiNoteOn, true);
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        3, 71, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditMultiDeferred =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    const auto allocationAuditMultiSustainUp =
        allocationAuditMultiDispatcher.setSustainPedalRealtime(3, 0);

    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 72, 100, allocationAuditMultiNoteOn, true);
    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 73, 100, allocationAuditMultiNoteOn, true);
    const auto allocationAuditMultiAllOff =
        allocationAuditMultiDispatcher.allNotesOffMultiPartRealtime(
            3, allocationAuditMultiRelease);

    allocationAuditMultiDispatcher.noteOnDrumSetupInto(
        allocationAuditDrumMulti, 9, 60, 100,
        allocationAuditDrumNoteOn, true);
    const bool allocationAuditDrumStarted =
        allocationAuditDrumNoteOn.status == Swp00NoteOnStatus::Started;
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        9, 60, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditDrumReleased =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::Released;

    const auto allocationAuditHoldDown =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 64, 127, allocationAuditMultiRelease);
    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 74, 100, allocationAuditMultiNoteOn, true);
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        3, 74, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditHoldDeferred =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    const auto allocationAuditHoldUp =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 64, 0, allocationAuditMultiRelease);

    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 75, 100, allocationAuditMultiNoteOn, true);
    const auto allocationAuditSostenutoDown =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 66, 127, allocationAuditMultiRelease);
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        3, 75, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditSostenutoDeferred =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    const auto allocationAuditSostenutoUp =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 66, 0, allocationAuditMultiRelease);

    allocationAuditMultiDispatcher.noteOnMultiPartInto(
        allocationAuditMulti, 3, 76, 100, allocationAuditMultiNoteOn, true);
    const auto allocationAuditResetHoldDown =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 64, 127, allocationAuditMultiRelease);
    allocationAuditMultiDispatcher.noteOffMultiPartInto(
        3, 76, allocationAuditMultiRelease, allocationAuditMultiNoteOff);
    const bool allocationAuditResetDeferred =
        allocationAuditMultiNoteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    const auto allocationAuditAllControllersReset =
        allocationAuditMultiDispatcher.dispatchMultiPartControlChange(
            allocationAuditMulti, 3, 121, 0, allocationAuditMultiRelease);

    Swp00MegEffectCalibration noVerifiedMegProfiles;
    FixedString<255> allocationAuditMegError;
    const bool allocationAuditMissingMegProfile =
        allocationAuditMultiDispatcher.applyMultiPartSystemEffect1(
            allocationAuditMulti, noVerifiedMegProfiles, &allocationAuditMegError);

    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto trackedMultiAllocations =
        trackedHeapAllocationCount.load(std::memory_order_relaxed);
    assert(allocationAuditMultiStarted && allocationAuditMultiReleased);
    assert(allocationAuditVolume.accepted());
    assert(allocationAuditPan.accepted());
    assert(allocationAuditBend.accepted());
    assert(allocationAuditChannelAftertouch.accepted());
    assert(allocationAuditKeyAftertouch.accepted());
    assert(allocationAuditMultiSustainDown.status == Swp00SustainStatus::Updated);
    assert(allocationAuditMultiDeferred);
    assert(allocationAuditMultiSustainUp.status == Swp00SustainStatus::Updated);
    assert(allocationAuditMultiSustainUp.releasedNoteGroups == 1);
    assert(allocationAuditMultiAllOff.status == Swp00AllNotesOffStatus::Completed);
    assert(allocationAuditMultiAllOff.noteGroupsReleased == 2);
    assert(allocationAuditDrumStarted && allocationAuditDrumReleased);
    assert(allocationAuditHoldDown.accepted() && allocationAuditHoldDeferred);
    assert(allocationAuditHoldUp.accepted());
    assert(allocationAuditHoldUp.releasedNoteGroups == 1);
    assert(allocationAuditSostenutoDown.accepted() && allocationAuditSostenutoDeferred);
    assert(allocationAuditSostenutoUp.accepted());
    assert(allocationAuditSostenutoUp.releasedNoteGroups == 1);
    assert(allocationAuditResetHoldDown.accepted() && allocationAuditResetDeferred);
    assert(allocationAuditAllControllersReset.accepted());
    assert(allocationAuditAllControllersReset.releasedNoteGroups == 1);
    assert(!allocationAuditMissingMegProfile);
    assert(!allocationAuditMegError.empty());
    assert(allocationAuditMultiDispatcher.heldNoteCount() == 0);
    assert(trackedMultiAllocations == 0);

    // A Mono Part with a two-element voice must take over both element
    // channels together and restore both lower-key snapshots on Note Off.
    Swp00 groupedMonoSwp;
    Swp00VoiceDispatcher groupedMonoDispatcher(
        groupedMonoSwp, multiElementVoices, samples, bus);
    assert(groupedMonoDispatcher.prepareRealtimeCapacity(4, 4));
    MultiModeState groupedMonoMulti;
    clearElementReserves(groupedMonoMulti);
    assert(groupedMonoMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied()); // Mono
    assert(groupedMonoMulti.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied()); // Same Note Multi

    const auto groupedMonoLower = groupedMonoDispatcher.noteOnMultiPart(
        groupedMonoMulti, 0, 60, 100, true);
    assert(groupedMonoLower.status == Swp00NoteOnStatus::Started);
    assert(groupedMonoLower.startedVoiceCount == 2);
    assert(groupedMonoLower.layers[0].elementCount == 2);
    const auto groupedMonoChannel0 = groupedMonoLower.layers[0].elementChannels[0];
    const auto groupedMonoChannel1 = groupedMonoLower.layers[0].elementChannels[1];
    assert(groupedMonoChannel0 != groupedMonoChannel1);
    const auto readGroupedMonoPitch = [&groupedMonoSwp](std::uint8_t channel) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(
                 groupedMonoSwp.read_register(channelRegister(0x34, channel))) << 8U) |
            groupedMonoSwp.read_register(channelRegister(0x35, channel)));
    };
    const auto groupedMonoLowerPitch0 = readGroupedMonoPitch(groupedMonoChannel0);
    const auto groupedMonoLowerPitch1 = readGroupedMonoPitch(groupedMonoChannel1);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel0, 0);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel1, 0);

    const auto groupedMonoUpper = groupedMonoDispatcher.noteOnMultiPart(
        groupedMonoMulti, 0, 64, 100, true);
    assert(groupedMonoUpper.status == Swp00NoteOnStatus::Started);
    assert(groupedMonoUpper.startedVoiceCount == 2);
    assert(groupedMonoUpper.layers[0].elementChannels[0] == groupedMonoChannel0);
    assert(groupedMonoUpper.layers[0].elementChannels[1] == groupedMonoChannel1);
    assert(groupedMonoDispatcher.heldNoteCount() == 2);
    const auto groupedMonoUpperPitch0 = readGroupedMonoPitch(groupedMonoChannel0);
    const auto groupedMonoUpperPitch1 = readGroupedMonoPitch(groupedMonoChannel1);
    assert(groupedMonoUpperPitch0 != groupedMonoLowerPitch0);
    assert(groupedMonoUpperPitch1 != groupedMonoLowerPitch1);

    const auto groupedMonoUpperOff = groupedMonoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds);
    assert(groupedMonoUpperOff.status == Swp00NoteOffStatus::Released);
    assert(groupedMonoUpperOff.releasedVoiceCount == 0);
    assert(groupedMonoUpperOff.resumedMonophonicVoiceCount == 2);
    assert(groupedMonoDispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel0, 0);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel1, 0);
    assert(readGroupedMonoPitch(groupedMonoChannel0) == groupedMonoLowerPitch0);
    assert(readGroupedMonoPitch(groupedMonoChannel1) == groupedMonoLowerPitch1);

    const auto groupedMonoLowerOff = groupedMonoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(groupedMonoLowerOff.status == Swp00NoteOffStatus::Released);
    assert(groupedMonoLowerOff.releasedVoiceCount == 2);
    assert(groupedMonoLowerOff.resumedMonophonicVoiceCount == 0);
    assert(groupedMonoDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel0, 2);
    assertEnvelopeMode(groupedMonoSwp, groupedMonoChannel1, 2);

    // A two-element Poly Part can enter Mono, silence lower voices, and
    // later restore older element snapshots onto the current Mono channel set.
    Swp00 groupedPolyToMonoSwp;
    Swp00VoiceDispatcher groupedPolyToMonoDispatcher(
        groupedPolyToMonoSwp, multiElementVoices, samples, bus);
    assert(groupedPolyToMonoDispatcher.prepareRealtimeCapacity(4, 4));
    MultiModeState groupedPolyToMonoMulti;
    clearElementReserves(groupedPolyToMonoMulti);
    assert(groupedPolyToMonoMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied()); // Poly
    assert(groupedPolyToMonoMulti.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied()); // Same Note Multi
    const auto groupedPolyLower = groupedPolyToMonoDispatcher.noteOnMultiPart(
        groupedPolyToMonoMulti, 0, 60, 100, true);
    const auto groupedPolyUpper = groupedPolyToMonoDispatcher.noteOnMultiPart(
        groupedPolyToMonoMulti, 0, 64, 100, true);
    assert(groupedPolyLower.status == Swp00NoteOnStatus::Started);
    assert(groupedPolyUpper.status == Swp00NoteOnStatus::Started);
    assert(groupedPolyLower.startedVoiceCount == 2);
    assert(groupedPolyUpper.startedVoiceCount == 2);
    const auto groupedPolyLower0 = groupedPolyLower.layers[0].elementChannels[0];
    const auto groupedPolyLower1 = groupedPolyLower.layers[0].elementChannels[1];
    const auto groupedPolyUpper0 = groupedPolyUpper.layers[0].elementChannels[0];
    const auto groupedPolyUpper1 = groupedPolyUpper.layers[0].elementChannels[1];
    assert(groupedPolyLower0 != groupedPolyUpper0);
    assert(groupedPolyLower1 != groupedPolyUpper1);
    const auto readGroupedPolyPitch = [&groupedPolyToMonoSwp](std::uint8_t channel) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(groupedPolyToMonoSwp.read_register(
                 channelRegister(0x34, channel))) << 8U) |
            groupedPolyToMonoSwp.read_register(channelRegister(0x35, channel)));
    };
    const auto groupedPolyLowerPitch0 = readGroupedPolyPitch(groupedPolyLower0);
    const auto groupedPolyLowerPitch1 = readGroupedPolyPitch(groupedPolyLower1);

    assert(groupedPolyToMonoMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied()); // Enter Mono
    const auto groupedMonoTop = groupedPolyToMonoDispatcher.noteOnMultiPart(
        groupedPolyToMonoMulti, 0, 67, 100, true);
    assert(groupedMonoTop.status == Swp00NoteOnStatus::Started);
    assert(groupedMonoTop.startedVoiceCount == 2);
    assert(groupedMonoTop.layers[0].elementChannels[0] == groupedPolyUpper0);
    assert(groupedMonoTop.layers[0].elementChannels[1] == groupedPolyUpper1);
    Swp00EnvelopeStatus groupedPolySilenced0{}, groupedPolySilenced1{};
    assert(readSwp00VoiceEnvelopeStatus(
        groupedPolyToMonoSwp, groupedPolyLower0, groupedPolySilenced0));
    assert(readSwp00VoiceEnvelopeStatus(
        groupedPolyToMonoSwp, groupedPolyLower1, groupedPolySilenced1));
    assert(!groupedPolySilenced0.active && !groupedPolySilenced1.active);

    const auto groupedMonoTopOff = groupedPolyToMonoDispatcher.noteOffMultiPart(
        0, 67, releaseSpeeds);
    assert(groupedMonoTopOff.status == Swp00NoteOffStatus::Released);
    assert(groupedMonoTopOff.resumedMonophonicVoiceCount == 2);
    assert(groupedPolyToMonoDispatcher.heldNoteCount() == 2);
    assertEnvelopeMode(groupedPolyToMonoSwp, groupedPolyUpper0, 0);
    assertEnvelopeMode(groupedPolyToMonoSwp, groupedPolyUpper1, 0);

    // The older Poly key's snapshot originally lived on lower0/lower1, which
    // were silenced on Mono entry. It must be restored on the active channels.
    const auto groupedPolyUpperOff = groupedPolyToMonoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds);
    assert(groupedPolyUpperOff.status == Swp00NoteOffStatus::Released);
    assert(groupedPolyUpperOff.resumedMonophonicVoiceCount == 2);
    assert(groupedPolyToMonoDispatcher.heldNoteCount() == 1);
    assert(readGroupedPolyPitch(groupedPolyUpper0) == groupedPolyLowerPitch0);
    assert(readGroupedPolyPitch(groupedPolyUpper1) == groupedPolyLowerPitch1);
    const auto groupedPolyLowerOff = groupedPolyToMonoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(groupedPolyLowerOff.status == Swp00NoteOffStatus::Released);
    assert(groupedPolyLowerOff.releasedVoiceCount == 2);
    assert(groupedPolyToMonoDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(groupedPolyToMonoSwp, groupedPolyUpper0, 2);
    assertEnvelopeMode(groupedPolyToMonoSwp, groupedPolyUpper1, 2);

    // The complete grouped Poly->Mono takeover and two-stage fallback
    // remains allocation-free when realtime storage is prepared in advance.
    Swp00 groupedPolyMonoAuditSwp;
    Swp00VoiceDispatcher groupedPolyMonoAuditDispatcher(
        groupedPolyMonoAuditSwp, multiElementVoices, samples, bus);
    assert(groupedPolyMonoAuditDispatcher.prepareRealtimeCapacity(4, 4));
    MultiModeState groupedPolyMonoAuditMulti;
    clearElementReserves(groupedPolyMonoAuditMulti);
    assert(groupedPolyMonoAuditMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied());
    assert(groupedPolyMonoAuditMulti.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied());
    Swp00NoteOnResult groupedPolyMonoAuditLower, groupedPolyMonoAuditUpper,
        groupedPolyMonoAuditTop;
    Swp00NoteOffResult groupedPolyMonoAuditTopOff,
        groupedPolyMonoAuditUpperOff, groupedPolyMonoAuditLowerOff;
    assert(groupedPolyMonoAuditMulti.findPart(0)->raw()[0x05] == 0x01);
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOnMultiPartInto(
        groupedPolyMonoAuditMulti, 0, 60, 100, groupedPolyMonoAuditLower, true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocLower =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOnMultiPartInto(
        groupedPolyMonoAuditMulti, 0, 64, 100, groupedPolyMonoAuditUpper, true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocUpper =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    // XG Part parameter parsing/configuration is outside the audio dispatcher
    // hot path measured by this audit.
    assert(groupedPolyMonoAuditMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied()); // Enter Mono

    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOnMultiPartInto(
        groupedPolyMonoAuditMulti, 0, 67, 100, groupedPolyMonoAuditTop, true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocTakeover =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOffMultiPartInto(
        0, 67, releaseSpeeds, groupedPolyMonoAuditTopOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocFallbackUpper =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOffMultiPartInto(
        0, 64, releaseSpeeds, groupedPolyMonoAuditUpperOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocFallbackLower =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedPolyMonoAuditDispatcher.noteOffMultiPartInto(
        0, 60, releaseSpeeds, groupedPolyMonoAuditLowerOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedMonoAllocRelease =
        trackedHeapAllocationCount.exchange(0, std::memory_order_relaxed);

    std::cerr << "Grouped Mono allocation counts: lower="
              << groupedMonoAllocLower << " upper=" << groupedMonoAllocUpper
              << " takeover=" << groupedMonoAllocTakeover
              << " fallbackUpper=" << groupedMonoAllocFallbackUpper
              << " fallbackLower=" << groupedMonoAllocFallbackLower
              << " release=" << groupedMonoAllocRelease << '\n';
    assert(groupedPolyMonoAuditLower.status == Swp00NoteOnStatus::Started);
    assert(groupedPolyMonoAuditUpper.status == Swp00NoteOnStatus::Started);
    assert(groupedPolyMonoAuditTop.status == Swp00NoteOnStatus::Started);
    assert(groupedPolyMonoAuditTopOff.resumedMonophonicVoiceCount == 2);
    assert(groupedPolyMonoAuditUpperOff.resumedMonophonicVoiceCount == 2);
    assert(groupedPolyMonoAuditLowerOff.releasedVoiceCount == 2);
    assert(groupedPolyMonoAuditDispatcher.heldNoteCount() == 0);
    assert(groupedMonoAllocLower == 0);
    assert(groupedMonoAllocUpper == 0);
    assert(groupedMonoAllocTakeover == 0);
    assert(groupedMonoAllocFallbackUpper == 0);
    assert(groupedMonoAllocFallbackLower == 0);
    assert(groupedMonoAllocRelease == 0);

    // Poly + Same-Note Single also keeps both physical element channels
    // when the same MIDI key is retriggered. The first FIFO Note Off removes
    // only the older key bookkeeping; the second releases both active elements.
    Swp00 groupedSameNoteSingleSwp;
    Swp00VoiceDispatcher groupedSameNoteSingleDispatcher(
        groupedSameNoteSingleSwp, multiElementVoices, samples, bus);
    assert(groupedSameNoteSingleDispatcher.prepareRealtimeCapacity(4, 4));
    MultiModeState groupedSameNoteSingleMulti;
    clearElementReserves(groupedSameNoteSingleMulti);
    assert(groupedSameNoteSingleMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x01})).applied()); // Poly
    assert(groupedSameNoteSingleMulti.applyXgParameterChange(
        xgPart(0, 0x06, {0x00})).applied()); // Same Note Single
    const auto groupedSameNoteFirst =
        groupedSameNoteSingleDispatcher.noteOnMultiPart(
            groupedSameNoteSingleMulti, 0, 60, 100, true);
    const auto groupedSameNoteSecond =
        groupedSameNoteSingleDispatcher.noteOnMultiPart(
            groupedSameNoteSingleMulti, 0, 60, 110, true);
    assert(groupedSameNoteFirst.status == Swp00NoteOnStatus::Started);
    assert(groupedSameNoteSecond.status == Swp00NoteOnStatus::Started);
    assert(groupedSameNoteFirst.startedVoiceCount == 2);
    assert(groupedSameNoteSecond.startedVoiceCount == 2);
    assert(groupedSameNoteSecond.layers[0].elementChannels[0] ==
           groupedSameNoteFirst.layers[0].elementChannels[0]);
    assert(groupedSameNoteSecond.layers[0].elementChannels[1] ==
           groupedSameNoteFirst.layers[0].elementChannels[1]);
    assert(groupedSameNoteSingleDispatcher.heldNoteCount() == 2);
    const auto groupedSameNoteOffFirst =
        groupedSameNoteSingleDispatcher.noteOffMultiPart(
            0, 60, releaseSpeeds);
    assert(groupedSameNoteOffFirst.status == Swp00NoteOffStatus::Released);
    assert(groupedSameNoteOffFirst.releasedVoiceCount == 0);
    assert(groupedSameNoteSingleDispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(groupedSameNoteSingleSwp,
        groupedSameNoteFirst.layers[0].elementChannels[0], 0);
    assertEnvelopeMode(groupedSameNoteSingleSwp,
        groupedSameNoteFirst.layers[0].elementChannels[1], 0);
    const auto groupedSameNoteOffSecond =
        groupedSameNoteSingleDispatcher.noteOffMultiPart(
            0, 60, releaseSpeeds);
    assert(groupedSameNoteOffSecond.status == Swp00NoteOffStatus::Released);
    assert(groupedSameNoteOffSecond.releasedVoiceCount == 2);
    assert(groupedSameNoteSingleDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(groupedSameNoteSingleSwp,
        groupedSameNoteFirst.layers[0].elementChannels[0], 2);
    assertEnvelopeMode(groupedSameNoteSingleSwp,
        groupedSameNoteFirst.layers[0].elementChannels[1], 2);

    // Mono Parts reuse their one active SWP00 channel for each new key.
    // A stale Note Off for a superseded key must not release the latest note.
    Swp00 monoSwp;
    Swp00VoiceDispatcher monoDispatcher(monoSwp, voices, samples, bus);
    MultiModeState monoMulti;
    clearElementReserves(monoMulti);
    assert(monoMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied()); // Mono
    const auto monoFirst = monoDispatcher.noteOnMultiPart(
        monoMulti, 0, 60, 100, true);
    assert(monoFirst.status == Swp00NoteOnStatus::Started);
    assert(monoFirst.layers[0].channel == 0);
    const auto readMonoPitch = [&monoSwp]() {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(
                 monoSwp.read_register(channelRegister(0x34, 0))) << 8U) |
            monoSwp.read_register(channelRegister(0x35, 0)));
    };
    const auto firstMonoPitch = readMonoPitch();
    const auto monoSecond = monoDispatcher.noteOnMultiPart(
        monoMulti, 0, 64, 100, true);
    assert(monoSecond.status == Swp00NoteOnStatus::Started);
    assert(monoSecond.layers[0].channel == monoFirst.layers[0].channel);
    assert(monoDispatcher.heldNoteCount() == 2);
    assertEnvelopeMode(monoSwp, 0, 0);
    const auto secondMonoPitch = readMonoPitch();
    assert(firstMonoPitch != secondMonoPitch);

    // Last-note priority: releasing the top key restores the previous held
    // key on the same voice, including its stored AWM2 sample/pitch plan.
    const auto currentMonoOff = monoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds);
    assert(currentMonoOff.status == Swp00NoteOffStatus::Released);
    assert(currentMonoOff.releasedVoiceCount == 0);
    assert(currentMonoOff.resumedMonophonicVoiceCount == 1);
    assert(monoDispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(monoSwp, 0, 0);
    assert(readMonoPitch() == firstMonoPitch);

    const auto restoredMonoOff = monoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(restoredMonoOff.status == Swp00NoteOffStatus::Released);
    assert(restoredMonoOff.releasedVoiceCount == 1);
    assert(monoDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(monoSwp, 0, 2);

    // A Note Off for a superseded lower key cannot stop the current top key.
    const auto monoLower = monoDispatcher.noteOnMultiPart(
        monoMulti, 0, 60, 100, true);
    const auto monoUpper = monoDispatcher.noteOnMultiPart(
        monoMulti, 0, 64, 100, true);
    assert(monoLower.status == Swp00NoteOnStatus::Started);
    assert(monoUpper.status == Swp00NoteOnStatus::Started);
    assert(monoLower.layers[0].channel == monoUpper.layers[0].channel);
    const auto supersededMonoOff = monoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(supersededMonoOff.status == Swp00NoteOffStatus::Released);
    assert(supersededMonoOff.releasedVoiceCount == 0);
    assert(monoDispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(monoSwp, monoUpper.layers[0].channel, 0);
    assert(monoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds).releasedVoiceCount == 1);
    assert(monoDispatcher.heldNoteCount() == 0);
    // Sustain delays the current Mono key's transition. When the pedal
    // lifts, last-note priority restores the older still-held key rather
    // than releasing the shared SWP00 voice.
    Swp00 monoSustainSwp;
    Swp00VoiceDispatcher monoSustainDispatcher(
        monoSustainSwp, voices, samples, bus);
    MultiModeState monoSustainMulti;
    clearElementReserves(monoSustainMulti);
    assert(monoSustainMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied());
    const auto sustainLower = monoSustainDispatcher.noteOnMultiPart(
        monoSustainMulti, 0, 60, 100, true);
    const auto sustainPitch = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(monoSustainSwp.read_register(
             channelRegister(0x34, sustainLower.layers[0].channel))) << 8U) |
        monoSustainSwp.read_register(
            channelRegister(0x35, sustainLower.layers[0].channel)));
    const auto sustainUpper = monoSustainDispatcher.noteOnMultiPart(
        monoSustainMulti, 0, 64, 100, true);
    assert(sustainLower.layers[0].channel == sustainUpper.layers[0].channel);
    assert(monoSustainDispatcher.setSustainPedal(0, 127).status ==
           Swp00SustainStatus::Updated);
    const auto sustainUpperOff = monoSustainDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds);
    assert(sustainUpperOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(monoSustainDispatcher.heldNoteCount() == 2);
    const auto sustainPedalUp = monoSustainDispatcher.setSustainPedal(0, 0);
    assert(sustainPedalUp.status == Swp00SustainStatus::Updated);
    assert(monoSustainDispatcher.heldNoteCount() == 1);
    assert(sustainPedalUp.releasedNotes.size() == 1);
    assert(sustainPedalUp.releasedNotes[0].resumedMonophonicVoiceCount == 1);
    assertEnvelopeMode(monoSustainSwp, sustainLower.layers[0].channel, 0);
    const auto restoredSustainPitch = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(monoSustainSwp.read_register(
             channelRegister(0x34, sustainLower.layers[0].channel))) << 8U) |
        monoSustainSwp.read_register(
            channelRegister(0x35, sustainLower.layers[0].channel)));
    assert(restoredSustainPitch == sustainPitch);
    assert(monoSustainDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);
    assert(monoSustainDispatcher.heldNoteCount() == 0);

    // Switching an already-sounding Poly Part to Mono collapses its old
    // voices to the newest key's channel; older key groups cannot terminate
    // the replacement Mono voice.
    Swp00 polyToMonoSwp;
    Swp00VoiceDispatcher polyToMonoDispatcher(
        polyToMonoSwp, voices, samples, bus);
    MultiModeState polyToMonoMulti;
    clearElementReserves(polyToMonoMulti);
    const auto polyHeldLower = polyToMonoDispatcher.noteOnMultiPart(
        polyToMonoMulti, 0, 60, 100, true);
    const auto polyHeldUpper = polyToMonoDispatcher.noteOnMultiPart(
        polyToMonoMulti, 0, 64, 100, true);
    assert(polyHeldLower.layers[0].channel != polyHeldUpper.layers[0].channel);
    assert(polyToMonoMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied());
    const auto enteredMono = polyToMonoDispatcher.noteOnMultiPart(
        polyToMonoMulti, 0, 67, 100, true);
    assert(enteredMono.status == Swp00NoteOnStatus::Started);
    assert(enteredMono.layers[0].channel == polyHeldUpper.layers[0].channel);
    Swp00EnvelopeStatus silencedOldPoly{};
    assert(readSwp00VoiceEnvelopeStatus(
        polyToMonoSwp, polyHeldLower.layers[0].channel, silencedOldPoly));
    assert(!silencedOldPoly.active);
    assertEnvelopeMode(polyToMonoSwp, enteredMono.layers[0].channel, 0);
    assert(polyToMonoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 0);
    assert(polyToMonoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds).releasedVoiceCount == 0);
    assert(polyToMonoDispatcher.noteOffMultiPart(
        0, 67, releaseSpeeds).releasedVoiceCount == 1);
    assert(polyToMonoDispatcher.heldNoteCount() == 0);

    // Poly Parts remain unchanged: simultaneous keys consume independent
    // SWP00 elements and each Note Off releases only its own lease.
    Swp00 polySwp;
    Swp00VoiceDispatcher polyDispatcher(polySwp, voices, samples, bus);
    MultiModeState polyMulti;
    clearElementReserves(polyMulti);
    assert(polyMulti.findPart(0)->raw()[0x05] == 0x01);
    const auto polyFirst = polyDispatcher.noteOnMultiPart(
        polyMulti, 0, 60, 100, true);
    const auto polySecond = polyDispatcher.noteOnMultiPart(
        polyMulti, 0, 64, 100, true);
    assert(polyFirst.status == Swp00NoteOnStatus::Started);
    assert(polySecond.status == Swp00NoteOnStatus::Started);
    assert(polyFirst.layers[0].channel != polySecond.layers[0].channel);
    assert(polyDispatcher.noteOffMultiPart(0, 60, releaseSpeeds).releasedVoiceCount == 1);
    assert(polyDispatcher.noteOffMultiPart(0, 64, releaseSpeeds).releasedVoiceCount == 1);

    // Same Note Key On Assign is independent of Mono/Poly mode. Single
    // reuses the active Part channel for repeated copies of the same key;
    // Multi allocates a separate voice for each copy.
    auto sameNoteSwp = std::make_unique<Swp00>();
    Swp00VoiceDispatcher sameNoteDispatcher(
        *sameNoteSwp, voices, samples, bus);
    MultiModeState sameNoteSingle;
    clearElementReserves(sameNoteSingle);
    assert(sameNoteSingle.findPart(0)->raw()[0x05] == 0x01); // Poly
    assert(sameNoteSingle.findPart(0)->raw()[0x06] == 0x00); // Single assign
    const auto singleSameNoteA = sameNoteDispatcher.noteOnMultiPart(
        sameNoteSingle, 0, 60, 100, true);
    const auto singleSameNoteB = sameNoteDispatcher.noteOnMultiPart(
        sameNoteSingle, 0, 60, 100, true);
    if (singleSameNoteA.layers.size() != 1 ||
        singleSameNoteB.layers.size() != 1)
        return 1;
    assert(singleSameNoteA.layers[0].channel ==
           singleSameNoteB.layers[0].channel);
    assert(sameNoteDispatcher.heldNoteCount() == 2);
    const auto singleSameNoteOffA = sameNoteDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(singleSameNoteOffA.status == Swp00NoteOffStatus::Released);
    assert(singleSameNoteOffA.releasedVoiceCount == 0);
    assert(sameNoteDispatcher.heldNoteCount() == 1);
    Swp00EnvelopeStatus singleAssignEnvelope{};
    assert(readSwp00VoiceEnvelopeStatus(
        *sameNoteSwp, singleSameNoteA.layers[0].channel,
        singleAssignEnvelope));
    assert(singleAssignEnvelope.active);
    const auto singleSameNoteOffB = sameNoteDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(singleSameNoteOffB.status == Swp00NoteOffStatus::Released);
    assert(singleSameNoteOffB.releasedVoiceCount == 1);
    assert(sameNoteDispatcher.heldNoteCount() == 0);

    MultiModeState sameNoteMulti;
    clearElementReserves(sameNoteMulti);
    assert(sameNoteMulti.applyXgParameterChange(
        xgPart(0, 0x06, {0x01})).applied()); // Multi assignment
    const auto multiSameNoteA = sameNoteDispatcher.noteOnMultiPart(
        sameNoteMulti, 0, 60, 100, true);
    const auto multiSameNoteB = sameNoteDispatcher.noteOnMultiPart(
        sameNoteMulti, 0, 60, 100, true);
    if (multiSameNoteA.layers.size() != 1 ||
        multiSameNoteB.layers.size() != 1)
        return 1;
    assert(multiSameNoteA.layers[0].channel !=
           multiSameNoteB.layers[0].channel);
    assert(sameNoteDispatcher.heldNoteCount() == 2);
    assert(sameNoteDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);
    assert(sameNoteDispatcher.heldNoteCount() == 1);
    assert(sameNoteDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);
    assert(sameNoteDispatcher.heldNoteCount() == 0);
    // Pitch Bend and Aftertouch update SWP00 pitch registers for voices that
    // are already sounding. The baseline is retained so repeated updates do
    // not accumulate rounding drift.
    MultiModeState pitchMulti;
    clearElementReserves(pitchMulti);
    const auto pitchVoice = dispatcher.noteOnMultiPart(
        pitchMulti, 0, 60, 100, true);
    assert(pitchVoice.status == Swp00NoteOnStatus::Started);
    const auto pitchChannel = pitchVoice.layers[0].channel;
    const auto readPitchWord = [&swp](std::uint8_t channel) {
        const auto high = swp.read_register(channelRegister(0x34, channel));
        const auto low = swp.read_register(channelRegister(0x35, channel));
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(high) << 8U) | low);
    };
    const auto pitchBaseWord = readPitchWord(pitchChannel);
    const auto bend = dispatcher.dispatchMultiPartPitchBend(
        pitchMulti, 0, 0x7f, 0x7f);
    assert(bend.midiState.applied());
    assert(bend.updatedVoiceCount == 1);
    const auto bendExpected = transposeSwp00PitchWord(pitchBaseWord, 0, 200);
    assert(bendExpected && readPitchWord(pitchChannel) == *bendExpected);

    assert(pitchMulti.applyXgParameterChange(xgPart(0, 0x4d, {0x41})).applied());
    assert(pitchMulti.applyXgParameterChange(xgPart(0, 0x53, {0x3f})).applied());
    const auto channelPressure = dispatcher.dispatchMultiPartChannelAftertouch(
        pitchMulti, 0, 127);
    assert(channelPressure.midiState.applied());
    assert(channelPressure.updatedVoiceCount == 1);
    const auto channelPressureExpected =
        transposeSwp00PitchWord(pitchBaseWord, 0, 300);
    assert(channelPressureExpected &&
           readPitchWord(pitchChannel) == *channelPressureExpected);

    const auto keyPressure = dispatcher.dispatchMultiPartKeyAftertouch(
        pitchMulti, 0, 60, 127);
    assert(keyPressure.midiState.applied());
    assert(keyPressure.updatedVoiceCount == 1);
    assert(readPitchWord(pitchChannel) == *bendExpected); // +2 -1 +1 semitones
    const auto pitchRelease = dispatcher.noteOffMultiPart(0, 60, releaseSpeeds);
    assert(pitchRelease.releasedVoiceCount == 1);

    // A note started while Bend/Channel Aftertouch are already held begins at
    // the modulated pitch without waiting for another MIDI event.
    const auto preModulatedNote = dispatcher.noteOnMultiPart(
        pitchMulti, 0, 62, 100, true);
    assert(preModulatedNote.status == Swp00NoteOnStatus::Started);
    const auto expectedPreModulatedBase =
        transposeSwp00PitchWord(0x0f00, 2, 0);
    assert(expectedPreModulatedBase);
    const auto expectedPreModulatedPitch =
        transposeSwp00PitchWord(*expectedPreModulatedBase, 0, 300);
    assert(expectedPreModulatedPitch);
    assert(readPitchWord(preModulatedNote.layers[0].channel) ==
           *expectedPreModulatedPitch);
    const auto preModulatedOff = dispatcher.noteOffMultiPart(0, 62, releaseSpeeds);
    assert(preModulatedOff.releasedVoiceCount == 1);

    // An XG SysEx depth edit changes the pitch of a held voice immediately
    // when the host calls refreshMultiPartPitch(); disabling Rcv Pitch Bend
    // clears the old modulation even though the next Bend event is ignored.
    MultiModeState liveEditMulti;
    clearElementReserves(liveEditMulti);
    const auto liveEditNote = dispatcher.noteOnMultiPart(
        liveEditMulti, 0, 65, 100, true);
    assert(liveEditNote.status == Swp00NoteOnStatus::Started);
    const auto liveEditChannel = liveEditNote.layers[0].channel;
    const auto liveEditBase = readPitchWord(liveEditChannel);

    const auto liveEditBend = dispatcher.dispatchMultiPartPitchBend(
        liveEditMulti, 0, 0x7f, 0x7f);
    assert(liveEditBend.updatedVoiceCount == 1);
    const auto twoSemitones = transposeSwp00PitchWord(liveEditBase, 0, 200);
    assert(twoSemitones && readPitchWord(liveEditChannel) == *twoSemitones);

    assert(liveEditMulti.applyXgParameterChange(xgPart(0, 0x23, {0x44})).applied());
    const auto bendDepthRefresh = dispatcher.refreshMultiPartPitch(liveEditMulti, 0);
    assert(bendDepthRefresh.updatedVoiceCount == 1);
    const auto fourSemitones = transposeSwp00PitchWord(liveEditBase, 0, 400);
    assert(fourSemitones && readPitchWord(liveEditChannel) == *fourSemitones);

    assert(liveEditMulti.applyXgParameterChange(xgPart(0, 0x30, {0x00})).applied());
    const auto switchRefresh = dispatcher.refreshMultiPartPitch(liveEditMulti, 0);
    assert(switchRefresh.updatedVoiceCount == 1);
    assert(readPitchWord(liveEditChannel) == liveEditBase);

    const auto ignoredBendRefresh = dispatcher.dispatchMultiPartPitchBend(
        liveEditMulti, 0, 0x00, 0x00);
    assert(ignoredBendRefresh.midiState.status ==
           MultiPartMidiUpdateStatus::IgnoredByReceiveSwitch);
    assert(ignoredBendRefresh.updatedVoiceCount == 1);
    assert(readPitchWord(liveEditChannel) == liveEditBase);
    const auto liveEditOff = dispatcher.noteOffMultiPart(0, 65, releaseSpeeds);
    assert(liveEditOff.releasedVoiceCount == 1);

    // RPN 00/00 Pitch Bend Sensitivity retunes already sounding Multi
    // voices through the dispatcher, not only future note requests.
    Swp00 rpnPitchSwp;
    Swp00VoiceDispatcher rpnPitchDispatcher(
        rpnPitchSwp, voices, samples, bus);
    MultiModeState rpnPitchMulti;
    clearElementReserves(rpnPitchMulti);
    const auto rpnPitchNote = rpnPitchDispatcher.noteOnMultiPart(
        rpnPitchMulti, 0, 60, 100, true);
    assert(rpnPitchNote.status == Swp00NoteOnStatus::Started);
    const auto rpnPitchChannel = rpnPitchNote.layers[0].channel;
    const auto readRpnPitch = [&rpnPitchSwp](std::uint8_t channel) {
        const auto high = rpnPitchSwp.read_register(channelRegister(0x34, channel));
        const auto low = rpnPitchSwp.read_register(channelRegister(0x35, channel));
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(high) << 8U) | low);
    };
    const auto rpnPitchBase = readRpnPitch(rpnPitchChannel);
    assert(rpnPitchDispatcher.dispatchMultiPartPitchBend(
        rpnPitchMulti, 0, 0x7f, 0x7f).updatedVoiceCount == 1);
    const auto defaultRpnBend = transposeSwp00PitchWord(rpnPitchBase, 0, 200);
    assert(defaultRpnBend && readRpnPitch(rpnPitchChannel) == *defaultRpnBend);

    assert(rpnPitchMulti.applyMidiControlChange(0, 101, 0).applied());
    assert(rpnPitchMulti.applyMidiControlChange(0, 100, 0).applied());
    const auto rpnSensitivity = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 6, 12, releaseSpeeds);
    assert(rpnSensitivity.accepted());
    assert(rpnSensitivity.midiState.status == MultiPartMidiUpdateStatus::Applied);
    assert(rpnSensitivity.updatedVoiceCount == 1);
    assert(rpnPitchMulti.findPart(0)->raw()[0x23] == 0x4c);
    const auto twelveSemitoneBend =
        transposeSwp00PitchWord(rpnPitchBase, 0, 1200);
    assert(twelveSemitoneBend &&
           readRpnPitch(rpnPitchChannel) == *twelveSemitoneBend);

    const auto rpnSensitivityUp = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 96, 0, releaseSpeeds);
    assert(rpnSensitivityUp.accepted());
    assert(rpnPitchMulti.findPart(0)->raw()[0x23] == 0x4d);
    const auto thirteenSemitoneBend =
        transposeSwp00PitchWord(rpnPitchBase, 0, 1300);
    assert(thirteenSemitoneBend &&
           readRpnPitch(rpnPitchChannel) == *thirteenSemitoneBend);

    const auto rpnSensitivityDown = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 97, 127, releaseSpeeds);
    assert(rpnSensitivityDown.accepted());
    assert(rpnPitchMulti.findPart(0)->raw()[0x23] == 0x4c);
    assert(readRpnPitch(rpnPitchChannel) == *twelveSemitoneBend);

    // Fine Tune MSB/LSB and Coarse Tune update the same held voice using
    // the high-resolution RPN conversion, without retriggering the note.
    assert(rpnPitchMulti.applyMidiControlChange(0, 101, 0).applied());
    assert(rpnPitchMulti.applyMidiControlChange(0, 100, 1).applied());
    const auto rpnFineMsb = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 6, 0x7f, releaseSpeeds);
    assert(rpnFineMsb.accepted() && rpnFineMsb.updatedVoiceCount == 1);
    const auto rpnFineLsb = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 38, 0x7f, releaseSpeeds);
    assert(rpnFineLsb.accepted() && rpnFineLsb.updatedVoiceCount == 1);
    assert(rpnPitchMulti.findPart(0)->rpnFineTuneDelta() == 8191);
    const auto rpnFineExpected = transposeSwp00PitchWordWithRpnTuning(
        rpnPitchBase, 0, 8191, 1200);
    assert(rpnFineExpected && readRpnPitch(rpnPitchChannel) == *rpnFineExpected);

    assert(rpnPitchMulti.applyMidiControlChange(0, 101, 0).applied());
    assert(rpnPitchMulti.applyMidiControlChange(0, 100, 2).applied());
    const auto rpnCoarse = rpnPitchDispatcher.dispatchMultiPartControlChange(
        rpnPitchMulti, 0, 6, 0x45, releaseSpeeds);
    assert(rpnCoarse.accepted() && rpnCoarse.updatedVoiceCount == 1);
    assert(rpnPitchMulti.findPart(0)->rpnCoarseTuneSemitones() == 5);
    const auto rpnCombinedExpected = transposeSwp00PitchWordWithRpnTuning(
        rpnPitchBase, 5, 8191, 1200);
    assert(rpnCombinedExpected &&
           readRpnPitch(rpnPitchChannel) == *rpnCombinedExpected);

    assert(rpnPitchDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);

    // Portamento is driven by a measured frame-time curve, not a guessed
    // milliseconds formula. CC84 selects the still-held source key.
    Swp00PortamentoCalibration portamentoCalibration;
    std::array<std::uint32_t, Swp00PortamentoCalibration::valueCount>
        portamentoFrames{};
    for (std::size_t value = 0; value < portamentoFrames.size(); ++value)
        portamentoFrames[value] = static_cast<std::uint32_t>(value * 10U);
    assert(portamentoCalibration.setFrameCurve(
        portamentoFrames, WaveMapEvidence::DumpVerified,
        "synthetic test transfer curve; validates frame-ramp integration only"));

    auto portamentoSwp = std::make_unique<Swp00>();
    Swp00VoiceDispatcher portamentoDispatcher(
        *portamentoSwp, voices, samples, bus);
    portamentoDispatcher.setPortamentoCalibration(&portamentoCalibration);
    MultiModeState portamentoMulti;
    clearElementReserves(portamentoMulti);
    assert(portamentoDispatcher.dispatchMultiPartControlChange(
        portamentoMulti, 0, 65, 127, releaseSpeeds).accepted());
    assert(portamentoDispatcher.dispatchMultiPartControlChange(
        portamentoMulti, 0, 5, 20, releaseSpeeds).accepted());

    const auto portamentoSource = portamentoDispatcher.noteOnMultiPart(
        portamentoMulti, 0, 60, 100, true);
    assert(portamentoSource.status == Swp00NoteOnStatus::Started);
    assert(portamentoDispatcher.dispatchMultiPartControlChange(
        portamentoMulti, 0, 84, 60, releaseSpeeds).accepted());
    const auto sourceChannel = portamentoSource.layers[0].channel;
    const auto readPortamentoPitch = [&portamentoSwp](std::uint8_t channel) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(portamentoSwp->read_register(
                channelRegister(0x34, channel))) << 8U) |
            portamentoSwp->read_register(channelRegister(0x35, channel)));
    };
    const auto sourcePortamentoPitch = readPortamentoPitch(sourceChannel);
    const auto portamentoTarget = transposeSwp00PitchWord(0x0f00, 4, 0);
    assert(portamentoTarget && sourcePortamentoPitch == 0x0f00);

    const auto portamentoDestination = portamentoDispatcher.noteOnMultiPart(
        portamentoMulti, 0, 64, 100, true);
    assert(portamentoDestination.status == Swp00NoteOnStatus::Started);
    const auto destinationChannel = portamentoDestination.layers[0].channel;
    assert(destinationChannel != sourceChannel);
    assert(portamentoDispatcher.hasActiveMultiPartPortamento());
    assert(readPortamentoPitch(destinationChannel) == sourcePortamentoPitch);

    assert(portamentoDispatcher.advanceMultiPartPortamentoFrames(100) == 1);
    const auto middlePortamentoPitch = readPortamentoPitch(destinationChannel);
    assert(middlePortamentoPitch != sourcePortamentoPitch);
    assert(middlePortamentoPitch != *portamentoTarget);
    assert(portamentoDispatcher.hasActiveMultiPartPortamento());

    assert(portamentoDispatcher.advanceMultiPartPortamentoFrames(100) == 1);
    assert(readPortamentoPitch(destinationChannel) == *portamentoTarget);
    assert(!portamentoDispatcher.hasActiveMultiPartPortamento());
    assert(portamentoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds).releasedVoiceCount == 1);
    assert(portamentoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);

    // Without a verified curve, the same Portamento controls remain stored
    // but the new voice starts at its destination pitch immediately.
    portamentoDispatcher.setPortamentoCalibration(nullptr);
    const auto noCurveSource = portamentoDispatcher.noteOnMultiPart(
        portamentoMulti, 0, 60, 100, true);
    const auto noCurveDestination = portamentoDispatcher.noteOnMultiPart(
        portamentoMulti, 0, 64, 100, true);
    assert(noCurveSource.status == Swp00NoteOnStatus::Started);
    assert(noCurveDestination.status == Swp00NoteOnStatus::Started);
    assert(!portamentoDispatcher.hasActiveMultiPartPortamento());
    assert(readPortamentoPitch(noCurveDestination.layers[0].channel) ==
           *portamentoTarget);
    assert(portamentoDispatcher.noteOffMultiPart(
        0, 64, releaseSpeeds).releasedVoiceCount == 1);
    assert(portamentoDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds).releasedVoiceCount == 1);

    // Bank Select MSB/LSB + Program Change modify the selected Part and the
    // updated selector must resolve to a distinct AWM2 zone before Key On.
    MultiModeState selectedProgram;
    clearElementReserves(selectedProgram);
    assert(selectedProgram.applyMidiControlChange(0, 0, 63).applied());
    assert(selectedProgram.applyMidiControlChange(0, 32, 12).applied());
    assert(selectedProgram.applyMidiProgramChange(0, 42).applied());
    const auto selectedPlayback = dispatcher.noteOnMultiPart(
        selectedProgram, 0, 60, 100, true);
    assert(selectedPlayback.status == Swp00NoteOnStatus::Started);
    assert(selectedPlayback.layers.size() == 1);
    assert(selectedPlayback.layers[0].status == Swp00LayerDispatchStatus::Started);
    const auto selectedPlaybackOff = dispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(selectedPlaybackOff.releasedVoiceCount == 1);

    // Incoming velocity 100 becomes 36 with Depth=64 / Offset=32; the mapped
    // velocity selects the lower AWM2 zone (1..63) before SWP00 Key On.
    MultiModeState velocityMapped;
    clearElementReserves(velocityMapped);
    assert(velocityMapped.applyXgParameterChange(xgPart(0, 0x0d, {0x20})).applied());
    const auto velocityMappedNote = dispatcher.noteOnMultiPart(
        velocityMapped, 0, 60, 100, true);
    assert(velocityMappedNote.status == Swp00NoteOnStatus::Started);
    assert(velocityMappedNote.layers[0].receivedVelocity == 100);
    assert(velocityMappedNote.layers[0].appliedVelocity == 36);
    assert(velocityMappedNote.layers[0].voiceZoneId == "xg-0-0-1-v1-63");
    const auto velocityMappedOff = dispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(velocityMappedOff.releasedVoiceCount == 1);

    // Mixer conversion is intentionally calibration-driven. These tables are
    // synthetic wiring fixtures, not claimed Yamaha transfer curves.
    Swp00MultiPartMixerCalibration mixerCalibration;
    std::array<std::uint8_t, 128> volumeMap{};
    std::array<std::uint8_t, 128> panMap{};
    std::array<std::uint8_t, 128> dryMap{};
    std::array<std::uint8_t, 128> chorusMap{};
    std::array<std::uint8_t, 128> reverbMap{};
    std::array<std::uint8_t, 128> variationMap{};
    for (std::size_t i = 0; i < 128; ++i) {
        volumeMap[i] = static_cast<std::uint8_t>(255U - i);
        panMap[i] = static_cast<std::uint8_t>(i ^ 0x5aU);
        dryMap[i] = static_cast<std::uint8_t>(i + 10U);
        chorusMap[i] = static_cast<std::uint8_t>(i + 20U);
        reverbMap[i] = static_cast<std::uint8_t>(i + 30U);
        variationMap[i] = static_cast<std::uint8_t>(i + 40U);
    }
    std::string mixerCalibrationError;
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::Volume, volumeMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test Volume capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::Pan, panMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test PAN capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::DryLevel, dryMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test DRY capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::ChorusSend, chorusMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test CHO capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::ReverbSend, reverbMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test REV capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.setCurve(
        Swp00MixerParameter::VariationSend, variationMap, WaveMapEvidence::DumpVerified,
        "synthetic unit-test VAR capture; not authentic CS1x data",
        &mixerCalibrationError));
    assert(mixerCalibration.calibratedParameterCount() == 6);

    Swp00 calibratedSwp;
    Swp00VoiceDispatcher calibratedDispatcher(calibratedSwp, voices, samples, bus);
    calibratedDispatcher.setMultiPartMixerCalibration(&mixerCalibration);

    // XG Part Tone Control curves are separate from the mixer transfer tables.
    // These synthetic values prove that panel Part Attack reaches the active
    // SWP00 voice through the evidence-gated path; they are not Yamaha curves.
    Swp00MultiPartControlCalibration partToneCalibration;
    std::array<std::uint8_t, 128> partAttackCurve{};
    partAttackCurve.fill(0x44);
    partAttackCurve[0x40] = 0x5a;
    partAttackCurve[0x50] = 0x66;
    assert(partToneCalibration.setCurve(
        0x1a, 6, partAttackCurve, WaveMapEvidence::DumpVerified,
        "synthetic unit-test Part Attack capture; not authentic CS1x data",
        &mixerCalibrationError));
    calibratedDispatcher.setMultiPartControlCalibration(&partToneCalibration);

    MultiModeState calibratedMulti;
    clearElementReserves(calibratedMulti);
    const std::uint8_t initialPartAttack = 0x40;
    assert(calibratedMulti.findPart(0)->applyParameterChange(
        0x1a, &initialPartAttack, 1).applied());
    const auto calibratedNote = calibratedDispatcher.noteOnMultiPart(
        calibratedMulti, 0, 60, 100, true);
    assert(calibratedNote.status == Swp00NoteOnStatus::Started);
    assert(calibratedNote.layers[0].calibratedMixerRegisterCount == 6);
    assert(calibratedNote.layers[0].calibratedMultiPartControlRegisterCount == 1);
    const auto calibratedChannel = calibratedNote.layers[0].channel;
    assert(calibratedSwp.read_register(channelRegister(0x26, calibratedChannel)) == 0x5a);
    assert(calibratedSwp.read_register(channelRegister(0x2e, calibratedChannel)) ==
           volumeMap[100]);
    assert(calibratedSwp.read_register(channelRegister(0x2f, calibratedChannel)) ==
           panMap[64]);
    assert(calibratedSwp.read_register(channelRegister(0x2b, calibratedChannel)) ==
           dryMap[127]);
    assert(calibratedSwp.read_register(channelRegister(0x2c, calibratedChannel)) ==
           chorusMap[0]);
    assert(calibratedSwp.read_register(channelRegister(0x2a, calibratedChannel)) ==
           reverbMap[40]);
    assert(calibratedSwp.read_register(channelRegister(0x2d, calibratedChannel)) ==
           variationMap[0]);

    // Direct panel Part edits refresh already-held Multi voices through the
    // configured DumpVerified mixer curves.
    DecodedPerformance panelPerformance{};
    Cs1xPanelBinding multiPanel(panelPerformance, calibratedMulti);
    multiPanel.attachVoiceDispatcher(&calibratedDispatcher);
    multiPanel.setMode(Cs1xPanelMode::Multi);
    assert(multiPanel.selectPart(0));
    assert(multiPanel.setMidiChannel(0));
    assert(multiPanel.setKnob(Cs1xPanelKnob::Attack, 80) == Cs1xPanelStatus::Applied);
    assert(calibratedSwp.read_register(channelRegister(0x26, calibratedChannel)) == 0x66);
    assert(multiPanel.setMultiPartParameter(0x0b, 70).applied());
    assert(calibratedSwp.read_register(channelRegister(0x2e, calibratedChannel)) ==
           volumeMap[70]);

    // CC7/CC10 refresh active voices. SysEx Dry/FX send edits are applied by
    // an explicit mixer refresh using the same provenance-verified curves.
    const auto calibratedVolume = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 7, 90, releaseSpeeds);
    assert(calibratedVolume.accepted());
    assert(calibratedVolume.updatedVoiceCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x2e, calibratedChannel)) ==
           volumeMap[90]);
    const auto calibratedPan = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 10, 24, releaseSpeeds);
    assert(calibratedPan.accepted());
    assert(calibratedPan.updatedVoiceCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x2f, calibratedChannel)) ==
           panMap[24]);

    // CS1x XG effect-depth controllers update the Part send parameters and
    // refresh active SWP00 voices through the verified calibration curves.
    const auto calibratedReverb = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 91, 53, releaseSpeeds);
    assert(calibratedReverb.accepted());
    assert(calibratedReverb.midiState.status == MultiPartMidiUpdateStatus::Applied);
    assert(calibratedReverb.updatedVoiceCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x2a, calibratedChannel)) ==
           reverbMap[53]);

    const auto calibratedChorus = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 93, 54, releaseSpeeds);
    assert(calibratedChorus.accepted());
    assert(calibratedChorus.updatedVoiceCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x2c, calibratedChannel)) ==
           chorusMap[54]);

    // CC94 is ineffective while Variation is an Insertion effect and is
    // therefore accepted as a valid but mode-ignored controller event.
    const auto insertionVariation = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 94, 61, releaseSpeeds);
    assert(insertionVariation.accepted());
    assert(insertionVariation.midiState.status ==
           MultiPartMidiUpdateStatus::IgnoredByEffectMode);
    assert(insertionVariation.updatedVoiceCount == 0);
    assert(calibratedMulti.findPart(0)->raw()[0x14] == 0);

    SysExMessage systemVariationMode;
    systemVariationMode.bytes = {0xf0,0x43,0x10,0x4c,0x02,0x01,0x5a,0x01,0xf7};
    assert(calibratedMulti.applyXgParameterChange(systemVariationMode).applied());
    const auto systemVariation = calibratedDispatcher.dispatchMultiPartControlChange(
        calibratedMulti, 0, 94, 61, releaseSpeeds);
    assert(systemVariation.accepted());
    assert(systemVariation.midiState.status == MultiPartMidiUpdateStatus::Applied);
    assert(systemVariation.updatedVoiceCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x2d, calibratedChannel)) ==
           variationMap[61]);

    assert(calibratedMulti.applyXgParameterChange(xgPart(0, 0x11, {100})).applied());
    assert(calibratedMulti.applyXgParameterChange(xgPart(0, 0x12, {10})).applied());
    assert(calibratedMulti.applyXgParameterChange(xgPart(0, 0x13, {25})).applied());
    assert(calibratedMulti.applyXgParameterChange(xgPart(0, 0x14, {30})).applied());
    const auto calibratedRefresh = calibratedDispatcher.refreshMultiPartMixer(
        calibratedMulti, 0);
    assert(calibratedRefresh.updatedVoiceCount == 1);
    assert(calibratedRefresh.updatedRegisterCount == 6);
    assert(calibratedSwp.read_register(channelRegister(0x2e, calibratedChannel)) ==
           volumeMap[90]);
    assert(calibratedSwp.read_register(channelRegister(0x2f, calibratedChannel)) ==
           panMap[24]);
    assert(calibratedSwp.read_register(channelRegister(0x2b, calibratedChannel)) ==
           dryMap[100]);
    assert(calibratedSwp.read_register(channelRegister(0x2c, calibratedChannel)) ==
           chorusMap[10]);
    assert(calibratedSwp.read_register(channelRegister(0x2a, calibratedChannel)) ==
           reverbMap[25]);
    assert(calibratedSwp.read_register(channelRegister(0x2d, calibratedChannel)) ==
           variationMap[30]);
    const auto calibratedOff = calibratedDispatcher.noteOffMultiPart(
        0, 60, releaseSpeeds);
    assert(calibratedOff.releasedVoiceCount == 1);

    // Drum Setup keys with multiple AWM2 elements use the same grouped
    // channel model while preserving per-key Receive Note Off and setup index.
    Awm2VoiceMap multiElementDrumVoices;
    addXgDrumProgramZone(multiElementDrumVoices, 0, 127, 0, 1, 60, 60);
    Awm2VoiceZone secondDrumElement = multiElementDrumVoices.zones().front();
    secondDrumElement.id = "drum-setup-0-127-0-1-k60-element-1";
    secondDrumElement.elementIndex = 1;
    secondDrumElement.sourceNote = "synthetic second Drum Setup element";
    assert(multiElementDrumVoices.addZone(secondDrumElement) ==
           Awm2VoiceMapStatus::Prepared);
    for (std::uint8_t elementIndex = 2; elementIndex < 4; ++elementIndex) {
        Awm2VoiceZone element = multiElementDrumVoices.zones().front();
        element.id = "drum-setup-0-127-0-1-k60-element-" +
                     std::to_string(elementIndex);
        element.elementIndex = elementIndex;
        element.sourceNote =
            "synthetic Drum Setup element fixture; not Yamaha factory data";
        assert(multiElementDrumVoices.addZone(element) ==
               Awm2VoiceMapStatus::Prepared);
    }
    Swp00 multiElementDrumSwp;
    Swp00VoiceDispatcher multiElementDrumDispatcher(
        multiElementDrumSwp, multiElementDrumVoices, samples, bus);
    assert(multiElementDrumDispatcher.prepareRealtimeCapacity(2, 4));
    MultiModeState multiElementDrumState;
    clearElementReserves(multiElementDrumState);
    assert(multiElementDrumState.applyXgParameterChange(
        xgPart(9, 0x04, {0x09})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgPart(9, 0x07, {0x02})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgPart(9, 0x01, {0x7f})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgPart(9, 0x02, {0x00})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgPart(9, 0x03, {0x00})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x01})).applied());
    assert(multiElementDrumState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied());
    const auto multiElementDrumStart =
        multiElementDrumDispatcher.noteOnDrumSetup(
            multiElementDrumState, 9, 60, 100, true);
    assert(multiElementDrumStart.status == Swp00NoteOnStatus::Started);
    assert(multiElementDrumStart.startedVoiceCount == 4);
    assert(multiElementDrumStart.layers.size() == 1);
    assert(multiElementDrumStart.layers[0].elementCount == 4);
    assert(multiElementDrumStart.layers[0].drumSetupIndex == 0);
    assert(multiElementDrumStart.layers[0].elementChannels[0] == 0);
    assert(multiElementDrumStart.layers[0].elementChannels[1] == 1);
    assert(multiElementDrumStart.layers[0].elementChannels[2] == 2);
    assert(multiElementDrumStart.layers[0].elementChannels[3] == 3);
    assertEnvelopeMode(multiElementDrumSwp, 0, 0);
    assertEnvelopeMode(multiElementDrumSwp, 1, 0);
    assertEnvelopeMode(multiElementDrumSwp, 2, 0);
    assertEnvelopeMode(multiElementDrumSwp, 3, 0);
    const auto multiElementDrumOff =
        multiElementDrumDispatcher.noteOffMultiPart(
            9, 60, releaseSpeeds);
    assert(multiElementDrumOff.status == Swp00NoteOffStatus::Released);
    assert(multiElementDrumOff.releasedVoiceCount == 4);
    assert(multiElementDrumDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(multiElementDrumSwp, 0, 2);
    assertEnvelopeMode(multiElementDrumSwp, 1, 2);
    assertEnvelopeMode(multiElementDrumSwp, 2, 2);
    assertEnvelopeMode(multiElementDrumSwp, 3, 2);

    // Prepared grouped Drum Setup events must also stay allocation-free on
    // the realtime thread, including the shared Drum Note Off path.
    Swp00 multiElementDrumAuditSwp;
    Swp00VoiceDispatcher multiElementDrumAuditDispatcher(
        multiElementDrumSwp, multiElementDrumVoices, samples, bus);
    assert(multiElementDrumAuditDispatcher.prepareRealtimeCapacity(2, 4));
    MultiModeState multiElementDrumAuditState;
    clearElementReserves(multiElementDrumAuditState);
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgPart(9, 0x04, {0x09})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgPart(9, 0x07, {0x02})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgPart(9, 0x01, {0x7f})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgPart(9, 0x02, {0x00})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgPart(9, 0x03, {0x00})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x01})).applied());
    assert(multiElementDrumAuditState.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied());
    Swp00NoteOnResult multiElementDrumAuditOn;
    Swp00NoteOffResult multiElementDrumAuditOff;
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    multiElementDrumAuditDispatcher.noteOnDrumSetupInto(
        multiElementDrumAuditState, 9, 60, 100, multiElementDrumAuditOn, true);
    multiElementDrumAuditDispatcher.noteOffMultiPartInto(
        9, 60, releaseSpeeds, multiElementDrumAuditOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    assert(multiElementDrumAuditOn.status == Swp00NoteOnStatus::Started);
    assert(multiElementDrumAuditOn.startedVoiceCount == 4);
    assert(multiElementDrumAuditOff.status == Swp00NoteOffStatus::Released);
    assert(multiElementDrumAuditOff.releasedVoiceCount == 4);
    assert(multiElementDrumAuditDispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    // The same DumpVerified calibration API applies per-key Drum Setup
    // Level/Pan/FX values to the active SWP00 voice. Synthetic tables here
    // verify register routing only, not authentic Yamaha transfer curves.
    Swp00 drumMixerSwp;
    Swp00VoiceDispatcher drumMixerDispatcher(
        drumMixerSwp, voices, samples, bus);
    drumMixerDispatcher.setMultiPartMixerCalibration(&mixerCalibration);
    MultiModeState drumMixerMulti;
    clearElementReserves(drumMixerMulti);
    assert(drumMixerMulti.applyXgParameterChange(
        xgPart(9, 0x04, {0x09})).applied());
    assert(drumMixerMulti.applyXgParameterChange(
        xgPart(9, 0x07, {0x02})).applied());
    assert(drumMixerMulti.applyXgParameterChange(
        xgPart(9, 0x01, {0x7f})).applied());
    assert(drumMixerMulti.applyXgParameterChange(
        xgPart(9, 0x02, {0x00})).applied());
    assert(drumMixerMulti.applyXgParameterChange(
        xgPart(9, 0x03, {0x00})).applied());
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x02, {80})).applied()); // Level
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x04, {30})).applied()); // Pan
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x05, {40})).applied()); // Reverb
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x06, {50})).applied()); // Chorus
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x07, {60})).applied()); // Variation
    assert(drumMixerMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied()); // Receive Note On

    const auto calibratedDrum = drumMixerDispatcher.noteOnDrumSetup(
        drumMixerMulti, 9, 60, 100, true);
    assert(calibratedDrum.status == Swp00NoteOnStatus::Started);
    assert(calibratedDrum.layers[0].calibratedMixerRegisterCount == 6);
    const auto calibratedDrumChannel = calibratedDrum.layers[0].channel;
    assert(drumMixerSwp.read_register(channelRegister(0x2e, calibratedDrumChannel)) ==
           volumeMap[80]);
    assert(drumMixerSwp.read_register(channelRegister(0x2f, calibratedDrumChannel)) ==
           panMap[30]);
    assert(drumMixerSwp.read_register(channelRegister(0x2b, calibratedDrumChannel)) ==
           dryMap[127]);
    assert(drumMixerSwp.read_register(channelRegister(0x2c, calibratedDrumChannel)) ==
           chorusMap[50]);
    assert(drumMixerSwp.read_register(channelRegister(0x2a, calibratedDrumChannel)) ==
           reverbMap[40]);
    assert(drumMixerSwp.read_register(channelRegister(0x2d, calibratedDrumChannel)) ==
           variationMap[60]);

    const auto selectDrumMixerNrpn = [&](std::uint8_t msb) {
        assert(drumMixerDispatcher.dispatchMultiPartControlChange(
            drumMixerMulti, 9, 99, msb, releaseSpeeds).accepted());
        assert(drumMixerDispatcher.dispatchMultiPartControlChange(
            drumMixerMulti, 9, 98, 60, releaseSpeeds).accepted());
    };
    selectDrumMixerNrpn(0x1a); // Drum Level
    const auto liveDrumLevel = drumMixerDispatcher.dispatchMultiPartControlChange(
        drumMixerMulti, 9, 6, 90, releaseSpeeds);
    assert(liveDrumLevel.accepted());
    assert(liveDrumLevel.midiState.updatedDrumMixerNoteCount == 1);
    assert(liveDrumLevel.updatedVoiceCount == 1);
    assert(drumMixerSwp.read_register(channelRegister(0x2e, calibratedDrumChannel)) ==
           volumeMap[90]);

    selectDrumMixerNrpn(0x1c); // Drum Pan
    const auto liveDrumPan = drumMixerDispatcher.dispatchMultiPartControlChange(
        drumMixerMulti, 9, 6, 24, releaseSpeeds);
    assert(liveDrumPan.accepted());
    assert(liveDrumPan.updatedVoiceCount == 1);
    assert(drumMixerSwp.read_register(channelRegister(0x2f, calibratedDrumChannel)) ==
           panMap[24]);

    selectDrumMixerNrpn(0x1d); // Drum Reverb Send
    const auto liveDrumReverb = drumMixerDispatcher.dispatchMultiPartControlChange(
        drumMixerMulti, 9, 6, 53, releaseSpeeds);
    assert(liveDrumReverb.accepted());
    assert(liveDrumReverb.updatedVoiceCount == 1);
    assert(drumMixerSwp.read_register(channelRegister(0x2a, calibratedDrumChannel)) ==
           reverbMap[53]);

    selectDrumMixerNrpn(0x1e); // Drum Chorus Send
    const auto liveDrumChorus = drumMixerDispatcher.dispatchMultiPartControlChange(
        drumMixerMulti, 9, 6, 54, releaseSpeeds);
    assert(liveDrumChorus.accepted());
    assert(liveDrumChorus.updatedVoiceCount == 1);
    assert(drumMixerSwp.read_register(channelRegister(0x2c, calibratedDrumChannel)) ==
           chorusMap[54]);

    selectDrumMixerNrpn(0x1f); // Drum Variation Send
    const auto liveDrumVariation = drumMixerDispatcher.dispatchMultiPartControlChange(
        drumMixerMulti, 9, 6, 61, releaseSpeeds);
    assert(liveDrumVariation.accepted());
    assert(liveDrumVariation.updatedVoiceCount == 1);
    assert(drumMixerSwp.read_register(channelRegister(0x2d, calibratedDrumChannel)) ==
           variationMap[61]);
    const auto calibratedDrumOff = drumMixerDispatcher.noteOffMultiPart(
        9, 60, releaseSpeeds);
    assert(calibratedDrumOff.releasedVoiceCount == 1);

    // Partial calibration may override only the confirmed register(s).
    // The remaining mixer fields must remain byte-for-byte from the AWM2
    // voice profile rather than being filled from guessed default curves.
    Swp00MultiPartMixerCalibration volumeOnlyCalibration;
    assert(volumeOnlyCalibration.setCurve(
        Swp00MixerParameter::Volume, volumeMap,
        WaveMapEvidence::DumpVerified,
        "synthetic Volume-only test curve; not authentic CS1x data",
        &mixerCalibrationError));
    Swp00 partialCalibratedSwp;
    Swp00VoiceDispatcher partialCalibratedDispatcher(
        partialCalibratedSwp, voices, samples, bus);
    partialCalibratedDispatcher.setMultiPartMixerCalibration(
        &volumeOnlyCalibration);
    MultiModeState partialCalibratedMulti;
    clearElementReserves(partialCalibratedMulti);
    const auto partialCalibratedNote =
        partialCalibratedDispatcher.noteOnMultiPart(
            partialCalibratedMulti, 0, 61, 100, true);
    assert(partialCalibratedNote.status == Swp00NoteOnStatus::Started);
    assert(partialCalibratedNote.layers[0].calibratedMixerRegisterCount == 1);
    const auto partialChannel = partialCalibratedNote.layers[0].channel;
    assert(partialCalibratedSwp.read_register(channelRegister(0x2e, partialChannel)) ==
           volumeMap[100]);
    assert(partialCalibratedSwp.read_register(channelRegister(0x2f, partialChannel)) == 0x00);
    assert(partialCalibratedSwp.read_register(channelRegister(0x2b, partialChannel)) == 0x00);
    assert(partialCalibratedSwp.read_register(channelRegister(0x2c, partialChannel)) == 0xff);
    assert(partialCalibratedSwp.read_register(channelRegister(0x2a, partialChannel)) == 0xff);
    assert(partialCalibratedSwp.read_register(channelRegister(0x2d, partialChannel)) == 0xff);
    const auto partialCalibratedOff = partialCalibratedDispatcher.noteOffMultiPart(
        0, 61, releaseSpeeds);
    assert(partialCalibratedOff.releasedVoiceCount == 1);
    // Part 2 is assigned to the same MIDI channel. Both parts allocate separate
    // voices and retain their own owner index/release speed.
    MultiModeState twoParts;
    clearElementReserves(twoParts);
    assert(twoParts.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    const auto layered = dispatcher.noteOnMultiPart(twoParts, 0, 64, 90, true);
    assert(layered.status == Swp00NoteOnStatus::Started);
    assert(layered.startedVoiceCount == 2);
    assert(layered.layers[0].layerIndex == 0);
    assert(layered.layers[1].layerIndex == 1);
    assert(layered.layers[0].channel != layered.layers[1].channel);
    releaseSpeeds[0] = 0x21;
    releaseSpeeds[1] = 0x32;
    const auto layeredOff = dispatcher.noteOffMultiPart(0, 64, releaseSpeeds);
    assert(layeredOff.releasedVoiceCount == 2);
    assert(dispatcher.heldNoteCount() == 0);

    // Sustain stores the 16-entry Part release table with the deferred Note Off.
    assert(dispatcher.setSustainPedal(0, 127).status == Swp00SustainStatus::Updated);
    const auto sustained = dispatcher.noteOnMultiPart(multi, 0, 67, 100, true);
    assert(sustained.status == Swp00NoteOnStatus::Started);
    releaseSpeeds[0] = 0x44;
    const auto deferred = dispatcher.noteOffMultiPart(0, 67, releaseSpeeds);
    assert(deferred.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(dispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(swp, sustained.layers[0].channel, 0);
    const auto pedalUp = dispatcher.setSustainPedal(0, 0);
    assert(pedalUp.releasedNoteGroups == 1);
    assert(pedalUp.releasedVoiceCount == 1);
    assert(dispatcher.heldNoteCount() == 0);
    assert(swp.read_register(channelRegister(0x28, sustained.layers[0].channel)) == 0xc4);

    // XG Hold1 is independent per Part. Both Parts share MIDI channel 0, but
    // Part 1 has Receive Hold1 disabled: its voice releases immediately while
    // Part 0 remains held until the Part CC64 value returns below 64.
    MultiModeState mixedHold;
    clearElementReserves(mixedHold);
    assert(mixedHold.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    assert(mixedHold.applyXgParameterChange(xgPart(1, 0x3c, {0x00})).applied());
    assert(mixedHold.findPart(0)->receivesHold1());
    assert(!mixedHold.findPart(1)->receivesHold1());
    auto mixedHoldSpeeds = releaseSpeeds;
    mixedHoldSpeeds[0] = 0x41;
    mixedHoldSpeeds[1] = 0x42;
    const auto mixedHoldOn = dispatcher.noteOnMultiPart(
        mixedHold, 0, 68, 100, true);
    assert(mixedHoldOn.status == Swp00NoteOnStatus::Started);
    assert(mixedHoldOn.startedVoiceCount == 2);

    const auto holdDown = dispatcher.dispatchMultiPartControlChange(
        mixedHold, 0, 64, 127, mixedHoldSpeeds);
    assert(holdDown.accepted());
    assert(holdDown.midiState.updatedPartCount == 1);
    assert(mixedHold.findPart(0)->liveControllers().hold1 == 127);
    assert(mixedHold.findPart(1)->liveControllers().hold1 == 0);

    const auto mixedHoldOff = dispatcher.noteOffMultiPart(0, 68, mixedHoldSpeeds);
    assert(mixedHoldOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(mixedHoldOff.releasedVoiceCount == 1);
    assert(mixedHoldOff.deferredVoiceCount == 1);
    assert(mixedHoldOff.layers.size() == 1);
    assert(mixedHoldOff.layers[0].layerIndex == 1);
    assert(dispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(swp, mixedHoldOn.layers[0].channel, 0);
    assertEnvelopeMode(swp, mixedHoldOn.layers[1].channel, 2);

    const auto holdUp = dispatcher.dispatchMultiPartControlChange(
        mixedHold, 0, 64, 0, mixedHoldSpeeds);
    assert(holdUp.accepted());
    assert(holdUp.releasedVoiceCount == 1);
    assert(holdUp.releasedNoteGroups == 1);
    assert(dispatcher.heldNoteCount() == 0);
    assert(swp.read_register(channelRegister(0x28, mixedHoldOn.layers[0].channel)) == 0xc1);

    // An XG SysEx edit that disables Rcv Hold1 flushes a lease already deferred
    // by that Part's old Hold1 value after explicit state refresh.
    MultiModeState holdSysExEdit;
    clearElementReserves(holdSysExEdit);
    const auto holdSysExOn = dispatcher.noteOnMultiPart(
        holdSysExEdit, 0, 68, 100, true);
    assert(holdSysExOn.status == Swp00NoteOnStatus::Started);
    assert(dispatcher.dispatchMultiPartControlChange(
        holdSysExEdit, 0, 64, 127, mixedHoldSpeeds).accepted());
    const auto holdSysExOff = dispatcher.noteOffMultiPart(
        0, 68, mixedHoldSpeeds);
    assert(holdSysExOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(dispatcher.heldNoteCount() == 1);
    assert(holdSysExEdit.applyXgParameterChange(xgPart(0, 0x3c, {0x00})).applied());
    const auto holdSwitchRefresh = dispatcher.refreshMultiPartHold1(
        holdSysExEdit, 0);
    assert(holdSwitchRefresh.releasedVoiceCount == 1);
    assert(holdSwitchRefresh.releasedNoteGroups == 1);
    assert(dispatcher.heldNoteCount() == 0);

    // Channel-wide Sustain and XG Part Hold1 compose: pedal-up releases the
    // Part without Hold1, while the Part with Hold1 remains pending.
    MultiModeState combinedHold;
    clearElementReserves(combinedHold);
    assert(combinedHold.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    assert(combinedHold.applyXgParameterChange(xgPart(1, 0x3c, {0x00})).applied());
    assert(dispatcher.dispatchMultiPartControlChange(
        combinedHold, 0, 64, 127, mixedHoldSpeeds).accepted());
    assert(dispatcher.setSustainPedal(0, 127).status == Swp00SustainStatus::Updated);
    const auto combinedHoldOn = dispatcher.noteOnMultiPart(
        combinedHold, 0, 69, 100, true);
    assert(combinedHoldOn.status == Swp00NoteOnStatus::Started);
    const auto combinedHoldOff = dispatcher.noteOffMultiPart(
        0, 69, mixedHoldSpeeds);
    assert(combinedHoldOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(combinedHoldOff.deferredVoiceCount == 2);
    const auto channelPedalUp = dispatcher.setSustainPedal(0, 0);
    assert(channelPedalUp.releasedVoiceCount == 1);
    assert(dispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(swp, combinedHoldOn.layers[0].channel, 0);
    assertEnvelopeMode(swp, combinedHoldOn.layers[1].channel, 2);
    const auto partPedalUp = dispatcher.dispatchMultiPartControlChange(
        combinedHold, 0, 64, 0, mixedHoldSpeeds);
    assert(partPedalUp.releasedVoiceCount == 1);
    assert(dispatcher.heldNoteCount() == 0);

    // Sostenuto captures only voices already held on its rising edge. Receive
    // Sostenuto is per Part, so one Part can release immediately while the
    // captured Part waits for CC66-up.
    MultiModeState sostenutoMulti;
    clearElementReserves(sostenutoMulti);
    assert(sostenutoMulti.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    assert(sostenutoMulti.applyXgParameterChange(xgPart(1, 0x3e, {0x00})).applied());
    const auto sostenutoNote = dispatcher.noteOnMultiPart(
        sostenutoMulti, 0, 73, 100, true);
    assert(sostenutoNote.status == Swp00NoteOnStatus::Started);
    const auto sostenutoDown = dispatcher.dispatchMultiPartControlChange(
        sostenutoMulti, 0, 66, 127, mixedHoldSpeeds);
    assert(sostenutoDown.accepted());
    assert(sostenutoDown.midiState.updatedPartCount == 1);
    const auto sostenutoOff = dispatcher.noteOffMultiPart(
        0, 73, mixedHoldSpeeds);
    assert(sostenutoOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(sostenutoOff.releasedVoiceCount == 1);
    assert(sostenutoOff.deferredVoiceCount == 1);
    assert(sostenutoOff.layers.size() == 1);
    assert(sostenutoOff.layers[0].layerIndex == 1);
    assert(dispatcher.heldNoteCount() == 1);
    assertEnvelopeMode(swp, sostenutoNote.layers[0].channel, 0);
    assertEnvelopeMode(swp, sostenutoNote.layers[1].channel, 2);

    const auto sostenutoUp = dispatcher.dispatchMultiPartControlChange(
        sostenutoMulti, 0, 66, 0, mixedHoldSpeeds);
    assert(sostenutoUp.accepted());
    assert(sostenutoUp.releasedVoiceCount == 1);
    assert(sostenutoUp.releasedNoteGroups == 1);
    assert(dispatcher.heldNoteCount() == 0);

    // A note played after Sostenuto was already down is not captured.
    MultiModeState sostenutoBeforeNote;
    clearElementReserves(sostenutoBeforeNote);
    assert(dispatcher.dispatchMultiPartControlChange(
        sostenutoBeforeNote, 0, 66, 127, mixedHoldSpeeds).accepted());
    const auto lateSostenutoNote = dispatcher.noteOnMultiPart(
        sostenutoBeforeNote, 0, 74, 100, true);
    assert(lateSostenutoNote.status == Swp00NoteOnStatus::Started);
    const auto lateSostenutoOff = dispatcher.noteOffMultiPart(
        0, 74, mixedHoldSpeeds);
    assert(lateSostenutoOff.status == Swp00NoteOffStatus::Released);
    assert(lateSostenutoOff.releasedVoiceCount == 1);

    // A SysEx Receive Sostenuto switch change reconciles already-captured
    // voices on explicit refresh, just like the Hold1 switch refresh.
    MultiModeState sostenutoSysExEdit;
    clearElementReserves(sostenutoSysExEdit);
    const auto sostenutoSysExOn = dispatcher.noteOnMultiPart(
        sostenutoSysExEdit, 0, 75, 100, true);
    assert(sostenutoSysExOn.status == Swp00NoteOnStatus::Started);
    assert(dispatcher.dispatchMultiPartControlChange(
        sostenutoSysExEdit, 0, 66, 127, mixedHoldSpeeds).accepted());
    const auto sostenutoSysExOff = dispatcher.noteOffMultiPart(
        0, 75, mixedHoldSpeeds);
    assert(sostenutoSysExOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(dispatcher.heldNoteCount() == 1);
    assert(sostenutoSysExEdit.applyXgParameterChange(xgPart(0, 0x3e, {0x00})).applied());
    const auto sostenutoSysExRefresh = dispatcher.refreshMultiPartHold1(
        sostenutoSysExEdit, 0);
    assert(sostenutoSysExRefresh.releasedVoiceCount == 1);
    assert(sostenutoSysExRefresh.releasedNoteGroups == 1);
    assert(dispatcher.heldNoteCount() == 0);

    // CS1x CC121 resets live pitch/controllers and releases pending voices,
    // but preserves Bank/Program/Volume/Pan and the Part's Pitch Bend depth.
    MultiModeState resetMulti;
    clearElementReserves(resetMulti);
    assert(resetMulti.applyMidiControlChange(0, 0, 63).applied());
    assert(resetMulti.applyMidiControlChange(0, 32, 12).applied());
    assert(resetMulti.applyMidiProgramChange(0, 42).applied());
    assert(resetMulti.applyMidiControlChange(0, 7, 92).applied());
    assert(resetMulti.applyMidiControlChange(0, 10, 24).applied());
    assert(resetMulti.applyXgParameterChange(xgPart(0, 0x23, {0x42})).applied());
    assert(resetMulti.applyXgParameterChange(xgPart(0, 0x4d, {0x41})).applied());

    const auto resetBankMsb = resetMulti.findPart(0)->bankMsb();
    const auto resetBankLsb = resetMulti.findPart(0)->bankLsb();
    const auto resetProgram = resetMulti.findPart(0)->programNumberRaw();
    const auto resetVolume = resetMulti.findPart(0)->volume();
    const auto resetPan = resetMulti.findPart(0)->panRaw();
    const auto resetBendDepth = resetMulti.findPart(0)->raw()[0x23];

    const auto resetNote = dispatcher.noteOnMultiPart(
        resetMulti, 0, 77, 100, true);
    assert(resetNote.status == Swp00NoteOnStatus::Started);
    const auto resetChannel = resetNote.layers[0].channel;
    const auto resetPitchBase = readPitchWord(resetChannel);

    assert(dispatcher.dispatchMultiPartPitchBend(
        resetMulti, 0, 0x7f, 0x7f).updatedVoiceCount == 1);
    assert(dispatcher.dispatchMultiPartChannelAftertouch(
        resetMulti, 0, 127).updatedVoiceCount == 1);
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 1, 100, releaseSpeeds).accepted());
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 16, 90, releaseSpeeds).accepted());
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 5, 41, releaseSpeeds).accepted());
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 11, 80, releaseSpeeds).accepted());
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 64, 127, releaseSpeeds).accepted());
    assert(dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 66, 127, releaseSpeeds).accepted());
    assert(dispatcher.setSustainPedal(0, 127).status == Swp00SustainStatus::Updated);

    const auto resetNoteOff = dispatcher.noteOffMultiPart(
        0, 77, releaseSpeeds);
    assert(resetNoteOff.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(resetNoteOff.deferredVoiceCount == 1);
    assert(dispatcher.heldNoteCount() == 1);
    const auto resetPitchBefore = transposeSwp00PitchWord(
        resetPitchBase, 0, 300);
    assert(resetPitchBefore && readPitchWord(resetChannel) == *resetPitchBefore);

    const auto resetAllControllers = dispatcher.dispatchMultiPartControlChange(
        resetMulti, 0, 121, 0, releaseSpeeds);
    assert(resetAllControllers.accepted());
    assert(resetAllControllers.updatedVoiceCount == 1);
    assert(resetAllControllers.releasedVoiceCount == 1);
    assert(resetAllControllers.releasedNoteGroups == 1);
    assert(dispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(swp, resetChannel, 2);
    assert(readPitchWord(resetChannel) == resetPitchBase);
    assert(resetMulti.findPart(0)->liveControllers().pitchBend == 8192);
    assert(resetMulti.findPart(0)->liveControllers().channelAftertouch == 0);
    assert(resetMulti.findPart(0)->liveControllers().modulation == 0);
    assert(resetMulti.findPart(0)->liveControllers().footController == 90);
    assert(resetMulti.findPart(0)->liveControllers().portamentoTime == 41);
    assert(resetMulti.findPart(0)->extendedRaw()[0x68 - 0x30] == 41);
    assert(resetMulti.findPart(0)->liveControllers().expression == 127);
    assert(resetMulti.findPart(0)->liveControllers().hold1 == 0);
    assert(resetMulti.findPart(0)->liveControllers().sostenuto == 0);
    assert(resetMulti.findPart(0)->liveControllers().softPedal == 0);
    assert(resetMulti.findPart(0)->bankMsb() == resetBankMsb);
    assert(resetMulti.findPart(0)->bankLsb() == resetBankLsb);
    assert(resetMulti.findPart(0)->programNumberRaw() == resetProgram);
    assert(resetMulti.findPart(0)->volume() == resetVolume);
    assert(resetMulti.findPart(0)->panRaw() == resetPan);
    assert(resetMulti.findPart(0)->raw()[0x23] == resetBendDepth);

    // Multi Part Note On supports a caller-owned result just like
    // Performance mode, allowing the host/block renderer to reuse layer slots.
    Swp00NoteOnResult reusableMultiNoteOn;
    Swp00LayerDispatchResult multiStringSeed{};
    multiStringSeed.voiceZoneId.assign(144, 'p');
    assert(reusableMultiNoteOn.layers.push_back(multiStringSeed));
    const auto multiStringCapacity =
        reusableMultiNoteOn.layers[0].voiceZoneId.capacity();
    dispatcher.noteOnMultiPartInto(
        multi, 0, 68, 100, reusableMultiNoteOn, true);
    assert(reusableMultiNoteOn.status == Swp00NoteOnStatus::Started);
    assert(reusableMultiNoteOn.layers.size() == 1);
    assert(reusableMultiNoteOn.layers[0].voiceZoneId.capacity() >= multiStringCapacity);
    Swp00NoteOffResult reusableMultiNoteOff;
    Swp00LayerReleaseResult multiReleaseStringSeed{};
    multiReleaseStringSeed.message.assign(176, 'q');
    assert(reusableMultiNoteOff.layers.push_back(multiReleaseStringSeed));
    const auto multiReleaseStringCapacity =
        reusableMultiNoteOff.layers[0].message.capacity();
    dispatcher.noteOffMultiPartInto(
        0, 68, releaseSpeeds, reusableMultiNoteOff);
    assert(reusableMultiNoteOff.status == Swp00NoteOffStatus::Released);
    assert(reusableMultiNoteOff.releasedVoiceCount == 1);
    assert(reusableMultiNoteOff.layers.size() == 1);
    assert(reusableMultiNoteOff.layers[0].message.capacity() >=
           multiReleaseStringCapacity);
    dispatcher.noteOffMultiPartInto(
        0, 68, releaseSpeeds, reusableMultiNoteOff);
    assert(reusableMultiNoteOff.status == Swp00NoteOffStatus::NoMatchingHeldNote);
    assert(reusableMultiNoteOff.layers.empty());
    // The MIDI adapter maps Note On velocity zero to the Multi Part Note Off path.
    const auto adapterStart = dispatcher.dispatchMidiNoteOnMultiPart(
        multi, 0, 69, 100, releaseSpeeds, true);
    assert(adapterStart.noteOn.status == Swp00NoteOnStatus::Started);
    const auto adapterOff = dispatcher.dispatchMidiNoteOnMultiPart(
        multi, 0, 69, 0, releaseSpeeds, true);
    assert(adapterOff.interpretedAsNoteOff);
    assert(adapterOff.noteOff.status == Swp00NoteOffStatus::Released);
    assert(adapterOff.noteOff.releasedVoiceCount == 1);
    // CC123 releases every non-pending Multi Part note group on this channel.
    const auto allOffA = dispatcher.noteOnMultiPart(multi, 0, 70, 100, true);
    const auto allOffB = dispatcher.noteOnMultiPart(multi, 0, 71, 100, true);
    assert(allOffA.status == Swp00NoteOnStatus::Started);
    assert(allOffB.status == Swp00NoteOnStatus::Started);
    const auto allOff = dispatcher.allNotesOffMultiPart(0, releaseSpeeds);
    assert(allOff.status == Swp00AllNotesOffStatus::Completed);
    assert(allOff.noteGroupsReleased == 2);
    assert(allOff.releasedVoiceCount == 2);
    assert(dispatcher.heldNoteCount() == 0);
    // Performance and Multi Part share the 32-channel pool, but Note Off
    // and CC123 are mode-scoped so equal channel/note pairs stay independent.
    const auto singlePerformance = makeSingleLayerPerformance();
    const auto multiHeld = dispatcher.noteOnMultiPart(multi, 0, 72, 100, true);
    const auto performanceHeld = dispatcher.noteOn(
        singlePerformance, 0, 72, 100, true);
    assert(multiHeld.status == Swp00NoteOnStatus::Started);
    assert(performanceHeld.status == Swp00NoteOnStatus::Started);
    assert(multiHeld.layers[0].channel != performanceHeld.layers[0].channel);
    const auto performanceOnlyOff = dispatcher.noteOff(
        0, 72, std::array<std::uint8_t, 4>{{0x22, 0, 0, 0}});
    assert(performanceOnlyOff.releasedVoiceCount == 1);
    assert(performanceOnlyOff.layers[0].channel == performanceHeld.layers[0].channel);
    assertEnvelopeMode(swp, multiHeld.layers[0].channel, 0);
    const auto multiOnlyOff = dispatcher.allNotesOffMultiPart(0, releaseSpeeds);
    assert(multiOnlyOff.noteGroupsReleased == 1);
    assert(multiOnlyOff.releasedVoiceCount == 1);
    assert(dispatcher.heldNoteCount() == 0);
    // Element Reserve protects other Parts' unfulfilled tone-generator
    // budgets. Default reservations total 30: Part 1 can use its two reserved
    // elements plus the two initially unreserved elements, but not Part 2's
    // two reserved elements.
    Swp00 reserveGuardSwp;
    Swp00VoiceDispatcher reserveGuardDispatcher(
        reserveGuardSwp, voices, samples, bus);
    MultiModeState reserveGuard;
    for (std::uint8_t note = 40; note < 44; ++note) {
        const auto startedPart0 = reserveGuardDispatcher.noteOnMultiPart(
            reserveGuard, 0, note, 100, true);
        assert(startedPart0.status == Swp00NoteOnStatus::Started);
        assert(startedPart0.startedVoiceCount == 1);
    }
    const auto blockedPart0 = reserveGuardDispatcher.noteOnMultiPart(
        reserveGuard, 0, 44, 100, true);
    assert(blockedPart0.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(blockedPart0.reserveBlockedPartCount == 1);
    assert(blockedPart0.layers.size() == 1);
    assert(blockedPart0.layers[0].status ==
           Swp00LayerDispatchStatus::NoVoiceDueToElementReserve);

    // The protected reserve is available to Part 2 once it receives the input
    // channel; the allocator does not treat Element Reserve as a hard per-Part
    // cap on the total number of elements it may eventually use.
    assert(reserveGuard.applyXgParameterChange(xgPart(0, 0x04, {0x7f})).applied());
    assert(reserveGuard.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    for (std::uint8_t note = 70; note < 72; ++note) {
        const auto startedPart1 = reserveGuardDispatcher.noteOnMultiPart(
            reserveGuard, 0, note, 100, true);
        assert(startedPart1.status == Swp00NoteOnStatus::Started);
        assert(startedPart1.startedVoiceCount == 1);
        assert(startedPart1.layers[0].layerIndex == 1);
    }

    // Release-tail elements still count toward their original Part's reserve.
    // Once Part 2 has filled its two reserves, Part 1 may dynamically use every
    // remaining element even after those two notes have entered Release mode.
    Swp00 releaseReserveSwp;
    Swp00VoiceDispatcher releaseReserveDispatcher(
        releaseReserveSwp, voices, samples, bus);
    MultiModeState releaseReserve;
    for (std::uint8_t part = 2; part < 16; ++part) {
        if (part == 9)
            continue;
        assert(releaseReserve.applyXgParameterChange(
            xgPart(part, 0x00, {0x00})).applied());
    }
    assert(releaseReserve.findPart(0)->elementReserve() == 2);
    assert(releaseReserve.findPart(1)->elementReserve() == 2);
    assert(releaseReserve.applyXgParameterChange(xgPart(0, 0x04, {0x7f})).applied());
    assert(releaseReserve.applyXgParameterChange(xgPart(1, 0x04, {0x00})).applied());
    const auto reserveTailA = releaseReserveDispatcher.noteOnMultiPart(
        releaseReserve, 0, 50, 100, true);
    const auto reserveTailB = releaseReserveDispatcher.noteOnMultiPart(
        releaseReserve, 0, 51, 100, true);
    assert(reserveTailA.status == Swp00NoteOnStatus::Started);
    assert(reserveTailB.status == Swp00NoteOnStatus::Started);
    const auto reserveTailOffA = releaseReserveDispatcher.noteOffMultiPart(
        0, 50, releaseSpeeds);
    const auto reserveTailOffB = releaseReserveDispatcher.noteOffMultiPart(
        0, 51, releaseSpeeds);
    assert(reserveTailOffA.releasedVoiceCount == 1);
    assert(reserveTailOffB.releasedVoiceCount == 1);
    assertEnvelopeMode(releaseReserveSwp, reserveTailA.layers[0].channel, 2);
    assertEnvelopeMode(releaseReserveSwp, reserveTailB.layers[0].channel, 2);

    assert(releaseReserve.applyXgParameterChange(xgPart(1, 0x04, {0x7f})).applied());
    assert(releaseReserve.applyXgParameterChange(xgPart(0, 0x04, {0x00})).applied());
    std::size_t dynamicallyAllocated = 0;
    for (std::uint8_t note = 0; note < 30; ++note) {
        const auto dynamicNote = releaseReserveDispatcher.noteOnMultiPart(
            releaseReserve, 0, note, 100, true);
        assert(dynamicNote.status == Swp00NoteOnStatus::Started);
        assert(dynamicNote.startedVoiceCount == 1);
        ++dynamicallyAllocated;
    }
    assert(dynamicallyAllocated == 30); // 2 release-tail Part 2 + 30 dynamic Part 1
    const auto noIdleAfterFullPool = releaseReserveDispatcher.noteOnMultiPart(
        releaseReserve, 0, 30, 100, true);
    assert(noIdleAfterFullPool.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(noIdleAfterFullPool.reserveBlockedPartCount == 0);
    assert(noIdleAfterFullPool.layers[0].status == Swp00LayerDispatchStatus::NoIdleVoice);
    // XG Drum1 (Part Mode 2) and Drum2 (Part Mode 3) notes enter the
    // same AWM2/SWP00 allocator via their per-key Drum Setup records.
    // The fixtures below are synthetic: they verify the routing contract,
    // not authentic factory Drum Kit sample assignments or parameter values.
    Swp00 drumSwp;
    Swp00VoiceDispatcher drumDispatcher(drumSwp, voices, samples, bus);
    MultiModeState drumMulti;
    clearElementReserves(drumMulti);
    assert(drumMulti.applyXgParameterChange(xgPart(9, 0x04, {0x09})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(9, 0x07, {0x02})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(9, 0x01, {0x7f})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(9, 0x02, {0x00})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(9, 0x03, {0x00})).applied());
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x02, {100})).applied()); // per-key Level
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x00, {0x42})).applied()); // per-key Pitch Coarse +2 semitones
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x01, {0x42})).applied()); // per-key Pitch Fine +2 cents
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x04, {0x40})).applied()); // per-key Pan
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x00})).applied()); // Rcv Note Off = off
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied()); // Rcv Note On = on

    const auto routedDrum = drumMulti.routeDrumNoteOn(9, 60, 100);
    assert(routedDrum.routed());
    assert(routedDrum.requestCount == 1);
    assert(routedDrum.requests[0].partIndex == 9);
    assert(routedDrum.requests[0].setupIndex == 0);
    assert(routedDrum.requests[0].receivesNoteOn());
    assert(!routedDrum.requests[0].receivesNoteOff());
    assert(routedDrum.requests[0].parameterPresent[0x02]);
    assert(routedDrum.requests[0].parameterOverrides[0x02] == 100);

    const auto drumStarted = drumDispatcher.noteOnDrumSetup(
        drumMulti, 9, 60, 100, true);
    assert(drumStarted.status == Swp00NoteOnStatus::Started);
    assert(drumStarted.startedVoiceCount == 1);
    assert(drumStarted.layers[0].layerIndex == 9);
    assert(drumStarted.layers[0].drumSetupIndex == 0);
    assert(drumStarted.layers[0].voiceZoneId ==
           "drum-setup-0-127-0-1-k60-60");
    assert(drumStarted.layers[0].receivedVelocity == 100);
    assert(drumStarted.layers[0].appliedVelocity == 100);
    const auto drumChannel = drumStarted.layers[0].channel;
    assertEnvelopeMode(drumSwp, drumChannel, 0);

    const auto readDrumPitch = [&drumSwp](std::uint8_t channel) {
        const auto high = drumSwp.read_register(channelRegister(0x34, channel));
        const auto low = drumSwp.read_register(channelRegister(0x35, channel));
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(high) << 8U) | low);
    };
    const auto initialDrumPitch = transposeSwp00PitchWord(0x0f00, 0, 202);
    assert(initialDrumPitch && readDrumPitch(drumChannel) == *initialDrumPitch);

    // Live Part Pitch Bend must add to, not replace, the per-key Drum Setup
    // Coarse/Fine offsets retained when the SWP00 voice was started.
    const auto drumBend = drumDispatcher.dispatchMultiPartPitchBend(
        drumMulti, 9, 0x7f, 0x7f);
    assert(drumBend.updatedVoiceCount == 1);
    const auto bentDrumPitch = transposeSwp00PitchWord(0x0f00, 0, 402);
    assert(bentDrumPitch && readDrumPitch(drumChannel) == *bentDrumPitch);

    // A Drum NRPN Coarse Pitch edit while the note is sounding updates the
    // same active SWP00 pitch pair and preserves Fine + Bend contributions.
    assert(drumMulti.applyMidiControlChange(9, 99, 0x18).applied());
    assert(drumMulti.applyMidiControlChange(9, 98, 60).applied());
    const auto liveDrumCoarse = drumDispatcher.dispatchMultiPartControlChange(
        drumMulti, 9, 6, 0x44, releaseSpeeds);
    assert(liveDrumCoarse.accepted());
    assert(liveDrumCoarse.updatedVoiceCount == 1);
    const auto updatedDrumPitch = transposeSwp00PitchWord(0x0f00, 0, 602);
    assert(updatedDrumPitch && readDrumPitch(drumChannel) == *updatedDrumPitch);

    const auto drumNoteOff = drumDispatcher.noteOffMultiPart(
        9, 60, releaseSpeeds);
    assert(drumNoteOff.ignoredByDrumNoteOffVoiceCount == 1);
    assert(drumNoteOff.releasedVoiceCount == 0);
    assert(drumDispatcher.heldNoteCount() == 0);
    assertEnvelopeMode(drumSwp, drumChannel, 0); // one-shot keeps sounding

    // Rcv Note Off enabled on Drum2 sends a normal release to its assigned
    // SWP00 channel. Drum1/Drum2 are kept separate by the Setup index.
    assert(drumMulti.applyXgParameterChange(xgPart(10, 0x04, {0x0a})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(10, 0x07, {0x03})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(10, 0x01, {0x7f})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(10, 0x02, {0x00})).applied());
    assert(drumMulti.applyXgParameterChange(xgPart(10, 0x03, {0x00})).applied());
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(1, 61, 0x0a, {0x01})).applied());
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(1, 61, 0x09, {0x01})).applied());
    Swp00NoteOnResult reusableDrumNoteOn;
    Swp00LayerDispatchResult drumStringSeed{};
    drumStringSeed.voiceZoneId.assign(144, 'd');
    assert(reusableDrumNoteOn.layers.push_back(drumStringSeed));
    const auto drumStringCapacity =
        reusableDrumNoteOn.layers[0].voiceZoneId.capacity();
    drumDispatcher.noteOnDrumSetupInto(
        drumMulti, 10, 61, 90, reusableDrumNoteOn, true);
    const auto& drum2Started = reusableDrumNoteOn;
    assert(drum2Started.status == Swp00NoteOnStatus::Started);
    assert(drum2Started.layers[0].voiceZoneId.capacity() >= drumStringCapacity);
    assert(drum2Started.layers[0].drumSetupIndex == 1);
    assert(drum2Started.layers[0].voiceZoneId ==
           "drum-setup-1-127-0-1-k61-61");
    const auto drum2Off = drumDispatcher.noteOffMultiPart(
        10, 61, releaseSpeeds);
    assert(drum2Off.releasedVoiceCount == 1);
    assert(drum2Off.ignoredByDrumNoteOffVoiceCount == 0);
    assertEnvelopeMode(drumSwp, drum2Started.layers[0].channel, 2);

    // An explicit per-key Rcv Note On=0 filters the key. Other absent
    // Drum Setup values remain distinguishable from explicit zero.
    assert(drumMulti.applyXgParameterChange(
        xgDrumSetup(1, 62, 0x0a, {0x00})).applied());
    assert(drumMulti.routeDrumNoteOn(10, 62, 90).status ==
           XgDrumNoteRouteStatus::NoMatchingParts);
    assert(drumMulti.routeDrumNoteOn(10, 0x0c, 90).status ==
           XgDrumNoteRouteStatus::InvalidNote);
    // A single MIDI key on a shared channel can address both a melodic
    // Part and Drum1. Merge the two voice allocations into one held-note group
    // so a single Note Off releases every receiving Part exactly once.
    MultiModeState mixedDrumMulti;
    clearElementReserves(mixedDrumMulti);
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(0, 0x04, {0x09})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(9, 0x04, {0x09})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(9, 0x07, {0x02})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(9, 0x01, {0x7f})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(9, 0x02, {0x00})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(xgPart(9, 0x03, {0x00})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x09, {0x01})).applied());
    assert(mixedDrumMulti.applyXgParameterChange(
        xgDrumSetup(0, 60, 0x0a, {0x01})).applied());
    // One active-group slot plus one prepared scratch slot lets Drum Setup
    // merge into the active melodic group without allocating another group.
    assert(drumDispatcher.prepareRealtimeCapacity(1, 2));
    assert(drumDispatcher.availablePreparedHeldNoteSlots() == 2);
    const auto mixedMelodic = drumDispatcher.noteOnMultiPart(
        mixedDrumMulti, 9, 60, 100, true);
    assert(mixedMelodic.status == Swp00NoteOnStatus::Started);
    assert(drumDispatcher.heldNoteCount() == 1);
    assert(drumDispatcher.availablePreparedHeldNoteSlots() == 1);
    const auto mixedDrum = drumDispatcher.noteOnDrumSetup(
        mixedDrumMulti, 9, 60, 100, true, true);
    assert(mixedDrum.status == Swp00NoteOnStatus::Started);
    assert(mixedDrum.layers[0].drumSetupIndex == 0);
    assert(drumDispatcher.heldNoteCount() == 1); // merged, not a second key group
    assert(drumDispatcher.availablePreparedHeldNoteSlots() == 1); // scratch returned

    const auto mixedDrumOff = drumDispatcher.noteOffMultiPart(
        9, 60, releaseSpeeds);
    assert(mixedDrumOff.status == Swp00NoteOffStatus::Released);
    assert(mixedDrumOff.releasedVoiceCount == 2);
    assert(mixedDrumOff.ignoredByDrumNoteOffVoiceCount == 0);
    assert(drumDispatcher.heldNoteCount() == 0);
    assert(drumDispatcher.availablePreparedHeldNoteSlots() == 2);
    assertEnvelopeMode(drumSwp, mixedMelodic.layers[0].channel, 2);
    assertEnvelopeMode(drumSwp, mixedDrum.layers[0].channel, 2);
    // All Sound Off is scoped by the MIDI input channel recorded when
    // each voice was allocated: two Parts on channel 0 are silenced, while a
    // third Part sounding on channel 1 is unaffected.
    Swp00 channelScopedSoundOffSwp;
    Swp00VoiceDispatcher channelScopedSoundOffDispatcher(
        channelScopedSoundOffSwp, voices, samples, bus);
    MultiModeState channelScopedSoundOff;
    clearElementReserves(channelScopedSoundOff);
    assert(channelScopedSoundOff.applyXgParameterChange(
        xgPart(1, 0x04, {0x00})).applied()); // Part 2 joins MIDI channel 1
    assert(channelScopedSoundOff.applyXgParameterChange(
        xgPart(2, 0x04, {0x01})).applied()); // Part 3 stays on MIDI channel 2

    const auto channelZeroNotes = channelScopedSoundOffDispatcher.noteOnMultiPart(
        channelScopedSoundOff, 0, 60, 100, true);
    assert(channelZeroNotes.status == Swp00NoteOnStatus::Started);
    assert(channelZeroNotes.startedVoiceCount == 2);
    assert(channelZeroNotes.layers[0].layerIndex == 0);
    assert(channelZeroNotes.layers[1].layerIndex == 1);
    const auto channelOneNote = channelScopedSoundOffDispatcher.noteOnMultiPart(
        channelScopedSoundOff, 1, 61, 100, true);
    assert(channelOneNote.status == Swp00NoteOnStatus::Started);
    assert(channelOneNote.startedVoiceCount == 1);
    const auto channelZeroOff = channelScopedSoundOffDispatcher.allSoundsOffMultiPart(0);
    assert(channelZeroOff.status == Swp00AllSoundOffStatus::Completed);
    assert(channelZeroOff.silencedVoiceCount == 2);
    assert(channelScopedSoundOffDispatcher.heldNoteCount() == 2);

    for (const auto& layer : channelZeroNotes.layers) {
        Swp00EnvelopeStatus silenced{};
        assert(readSwp00VoiceEnvelopeStatus(
            channelScopedSoundOffSwp, layer.channel, silenced));
        assert(!silenced.active && silenced.mode == 3);
    }
    Swp00EnvelopeStatus untouchedChannelOne{};
    assert(readSwp00VoiceEnvelopeStatus(
        channelScopedSoundOffSwp, channelOneNote.layers[0].channel,
        untouchedChannelOne));
    assert(untouchedChannelOne.active);

    const auto channelZeroKeysReleased =
        channelScopedSoundOffDispatcher.noteOffMultiPart(0, 60, releaseSpeeds);
    assert(channelZeroKeysReleased.status == Swp00NoteOffStatus::Released);
    assert(channelZeroKeysReleased.releasedVoiceCount == 0);
    assert(channelScopedSoundOffDispatcher.heldNoteCount() == 1);
    assert(readSwp00VoiceEnvelopeStatus(
        channelScopedSoundOffSwp, channelOneNote.layers[0].channel,
        untouchedChannelOne));
    assert(untouchedChannelOne.active);

    assert(channelScopedSoundOffDispatcher.noteOffMultiPart(
        1, 61, releaseSpeeds).releasedVoiceCount == 1);
    assertEnvelopeMode(channelScopedSoundOffSwp,
                       channelOneNote.layers[0].channel, 2);
    // CC120 silences the current Mono voice immediately and must not
    // resurrect a suspended lower key when the host later sends Note Off.
    auto monoSoundOffSwp = std::make_unique<Swp00>();
    Swp00VoiceDispatcher monoSoundOffDispatcher(
        *monoSoundOffSwp, voices, samples, bus);
    MultiModeState monoSoundOffMulti;
    clearElementReserves(monoSoundOffMulti);
    assert(monoSoundOffMulti.applyXgParameterChange(
        xgPart(0, 0x05, {0x00})).applied());
    const auto monoSoundOffLower = monoSoundOffDispatcher.noteOnMultiPart(
        monoSoundOffMulti, 0, 60, 100, true);
    if (monoSoundOffLower.layers.empty()) {
        return 1;
    }
    const auto monoSoundOffUpper = monoSoundOffDispatcher.noteOnMultiPart(
        monoSoundOffMulti, 0, 64, 100, true);
    if (monoSoundOffUpper.layers.empty()) {
        return 1;
    }
    assert(monoSoundOffLower.layers[0].channel ==
           monoSoundOffUpper.layers[0].channel);
    const auto monoSoundOff = monoSoundOffDispatcher.allSoundsOffMultiPart(0);
    assert(monoSoundOff.status == Swp00AllSoundOffStatus::Completed);
    assert(monoSoundOff.silencedVoiceCount == 1);
    assert(monoSoundOffDispatcher.heldNoteCount() == 2);
    Swp00EnvelopeStatus monoAllOffEnvelope{};
    assert(readSwp00VoiceEnvelopeStatus(
        *monoSoundOffSwp, monoSoundOffLower.layers[0].channel,
        monoAllOffEnvelope));
    assert(!monoAllOffEnvelope.active);

    const auto monoSoundOffUpperNoteOff =
        monoSoundOffDispatcher.noteOffMultiPart(0, 64, releaseSpeeds);
    assert(monoSoundOffUpperNoteOff.releasedVoiceCount == 0);
    assert(monoSoundOffUpperNoteOff.resumedMonophonicVoiceCount == 0);
    assert(monoSoundOffDispatcher.heldNoteCount() == 1);
    assert(readSwp00VoiceEnvelopeStatus(
        *monoSoundOffSwp, monoSoundOffLower.layers[0].channel,
        monoAllOffEnvelope));
    assert(!monoAllOffEnvelope.active);
    const auto monoSoundOffLowerNoteOff =
        monoSoundOffDispatcher.noteOffMultiPart(0, 60, releaseSpeeds);
    assert(monoSoundOffLowerNoteOff.releasedVoiceCount == 0);
    assert(monoSoundOffLowerNoteOff.resumedMonophonicVoiceCount == 0);
    assert(monoSoundOffDispatcher.heldNoteCount() == 0);
    assert(readSwp00VoiceEnvelopeStatus(
        *monoSoundOffSwp, monoSoundOffLower.layers[0].channel,
        monoAllOffEnvelope));
    assert(!monoAllOffEnvelope.active);

    // Invalid Part release values are rejected before any release write.
    releaseSpeeds[15] = 0x80;
    assert(dispatcher.noteOffMultiPart(0, 60, releaseSpeeds).status ==
           Swp00NoteOffStatus::InvalidReleaseSpeed);
    assert(dispatcher.allNotesOffMultiPart(0, releaseSpeeds).status ==
           Swp00AllNotesOffStatus::InvalidReleaseSpeed);

    std::cout << "SWP00 Multi Part dispatcher tests passed.\n";
    return 0;
}

int main() {
#if defined(__unix__) || defined(__APPLE__)
    // This integration test intentionally exercises many independent maps,
    // dispatchers and by-value compatibility results in one suite. Give its
    // test-only frame a larger stack; production render callbacks do not use
    // this entry point or this stack adjustment.
    struct rlimit stackLimit {};
    if (getrlimit(RLIMIT_STACK, &stackLimit) == 0) {
        constexpr rlim_t requestedStack = 64U * 1024U * 1024U;
        rlim_t targetStack = requestedStack;
        if (stackLimit.rlim_max != RLIM_INFINITY &&
            targetStack > stackLimit.rlim_max)
            targetStack = stackLimit.rlim_max;
        if (stackLimit.rlim_cur < targetStack) {
            stackLimit.rlim_cur = targetStack;
            (void)setrlimit(RLIMIT_STACK, &stackLimit);
        }
    }
#endif
    return runMultiPartDispatcherTestSuite();
}

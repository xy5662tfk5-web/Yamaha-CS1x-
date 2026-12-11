#include "cs1x/swp00_voice_dispatcher.hpp"
#include "cs1x/swp00.hpp"
#include "cs1x/swp00_performance_control_calibration.hpp"
#include "cs1x/panel_binding.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace {
using namespace cs1x;

// Audio-path metadata/results must remain plain value types. This prevents
// hidden owning-string destructors/copies from entering a prepared callback.
static_assert(std::is_trivially_copyable<FixedString<255>>::value,
              "FixedString must remain trivially copyable");
static_assert(std::is_trivially_copyable<Awm2VoicePlaybackPlan>::value,
              "Awm2VoicePlaybackPlan must not own dynamic resources");
static_assert(std::is_trivially_copyable<Swp00NoteOnResult>::value,
              "Note On result must remain a fixed value object");
static_assert(std::is_trivially_copyable<Swp00NoteOffResult>::value,
              "Note Off result must remain a fixed value object");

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
    const auto alignedSize = size == 0 ? 1 : size;
    if (posix_memalign(&memory, static_cast<std::size_t>(alignment),
                       alignedSize) == 0)
        return memory;
    throw std::bad_alloc();
}

void* operator new[](std::size_t size, std::align_val_t alignment) {
    noteHeapAllocation();
    void* memory = nullptr;
    const auto alignedSize = size == 0 ? 1 : size;
    if (posix_memalign(&memory, static_cast<std::size_t>(alignment),
                       alignedSize) == 0)
        return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory, std::align_val_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::align_val_t) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept { std::free(memory); }

namespace {

void addSyntheticSample(Awm2SampleMap& samples, Swp00WaveBusMap& bus) {
    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis, "dispatcher unit-test window"
    }, &error));

    Awm2SampleRecord sample;
    sample.id = "dispatcher-sample";
    sample.name = "Synthetic dispatcher sample";
    sample.dataAddress = 0x0000;
    sample.encodedByteLength = 0x100;
    sample.loopAnchorAddress = 0x0080;
    sample.preLoopSamples = 64;
    sample.loopSamples = 0;
    sample.format = Swp00SampleFormat::Pcm16;
    sample.formatControl = 0x00;
    sample.evidence = WaveMapEvidence::Hypothesis;
    sample.sourceNote = "synthetic fixture only; not a Yamaha sample dump";
    assert(samples.add(sample, bus, true).valid());
}

void addProgramZone(Awm2VoiceMap& voices, std::uint8_t program, bool withControlProfile = true,
                    std::uint8_t decaySpeed = 0x03, std::uint8_t decayLevel = 0x10) {
    Awm2VoiceZone zone;
    zone.id = "dispatcher-program-" + std::to_string(program);
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = program;
    zone.keyLow = 0;
    zone.keyHigh = 127;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = 60;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "dispatcher-sample";
    zone.evidence = WaveMapEvidence::Hypothesis;
    zone.sourceNote = "synthetic mapping fixture only";
    if (withControlProfile) {
        Awm2VoiceControlBlock controls;
        controls.registers = {{
            0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
            decaySpeed, decayLevel, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
        }};
        controls.evidence = WaveMapEvidence::Hypothesis;
        controls.sourceNote = "synthetic SWP00 register fixture only; not measured CS1x data";
        zone.swp00Controls = controls;
    }
    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

DecodedPerformance makePerformance(std::uint8_t layerCount) {
    DecodedPerformance performance;
    for (std::uint8_t i = 0; i < layerCount; ++i) {
        auto& layer = performance.layers[i];
        layer.voiceBankMsb = 63;
        layer.voiceBankLsb = 0;
        layer.voiceNumberRaw = i;
        layer.voiceNumber = static_cast<std::uint8_t>(i + 1);
        layer.noteShiftRaw = 0x40;
        layer.noteLimitLow = 0;
        layer.noteLimitHigh = 127;
        layer.velocityLimitLow = 1;
        layer.velocityLimitHigh = 127;
        layer.receiveNoteMuteRaw = 1;
        layer.volume = 0x64;
        layer.panRaw = 0x40;
        layer.raw[21] = static_cast<std::uint8_t>(0x10 + i);
    }
    return performance;
}

std::uint16_t channelRegister(std::uint8_t reg, std::uint8_t channel) {
    return static_cast<std::uint16_t>(
        ((reg & 0x3eU) << 5U) | (reg & 1U) | ((channel & 0x1fU) << 1U));
}

void assertMode(Swp00& swp, std::uint8_t channel, std::uint8_t expectedMode) {
    Swp00EnvelopeStatus status{};
    std::string error;
    assert(readSwp00VoiceEnvelopeStatus(swp, channel, status, &error));
    assert(status.mode == expectedMode);
}
} // namespace

int main() {
    using namespace cs1x;

    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSyntheticSample(samples, bus);

    Awm2VoiceMap voices;
    addProgramZone(voices, 1);
    addProgramZone(voices, 2);
    addProgramZone(voices, 3);
    addProgramZone(voices, 4, false); // map exists, but no verified/raw DSP control profile

    // Playback-plan IDs/provenance are owning fixed strings: assignment
    // and copying do not allocate, while over-capacity values are rejected.
    FixedString<8> boundedText;
    assert(boundedText.assign("zone-1"));
    assert(boundedText == "zone-1");
    const FixedString<8> copiedBoundedText = boundedText;
    assert(copiedBoundedText == std::string_view("zone-1"));
    assert(!boundedText.assign("identifier-too-long"));
    assert(boundedText.overflowed());
    assert(boundedText.empty());

    LayerNoteRequest firstLayerRequest{};
    firstLayerRequest.layerIndex = 0;
    firstLayerRequest.voiceBankMsb = 63;
    firstLayerRequest.voiceBankLsb = 0;
    firstLayerRequest.voiceNumberRaw = 0;
    firstLayerRequest.voiceNumber = 1;
    firstLayerRequest.inputNote = 60;
    firstLayerRequest.outputNote = 60;
    firstLayerRequest.inputVelocity = 100;
    firstLayerRequest.detuneRaw = {{0x08, 0x00}};
    firstLayerRequest.detuneTenthsHz = decodeCs1xDetuneTenthsHz(
        firstLayerRequest.detuneRaw);
    firstLayerRequest.volume = 0x64;
    firstLayerRequest.panRaw = 0x40;
    const auto fixedPlan = voices.prepareLayerNote(
        firstLayerRequest, 0, samples, bus, true);
    assert(fixedPlan.prepared());
    assert(fixedPlan.plan.zoneId == "dispatcher-program-1");
    assert(fixedPlan.plan.sampleId == "dispatcher-sample");
    assert(fixedPlan.plan.swp00Controls.has_value());
    assert(fixedPlan.plan.swp00Controls->sourceNote ==
           "synthetic SWP00 register fixture only; not measured CS1x data");

    Awm2VoiceZone tooLongZone;
    tooLongZone.id.assign(97, 'z');
    tooLongZone.bankMsb = 63;
    tooLongZone.bankLsb = 0;
    tooLongZone.programNumber = 5;
    tooLongZone.keyLow = 0;
    tooLongZone.keyHigh = 127;
    tooLongZone.velocityLow = 1;
    tooLongZone.velocityHigh = 127;
    tooLongZone.rootKey = 60;
    tooLongZone.rootPitchWord = 0x0f00;
    tooLongZone.sampleId = "dispatcher-sample";
    tooLongZone.sourceNote = "test fixture";
    assert(voices.addZone(tooLongZone) == Awm2VoiceMapStatus::InvalidZone);

    Awm2VoiceZone overflowControlZone;
    overflowControlZone.id = "overflow-control-source";
    overflowControlZone.bankMsb = 63;
    overflowControlZone.bankLsb = 0;
    overflowControlZone.programNumber = 6;
    overflowControlZone.keyLow = 0;
    overflowControlZone.keyHigh = 127;
    overflowControlZone.velocityLow = 1;
    overflowControlZone.velocityHigh = 127;
    overflowControlZone.rootKey = 60;
    overflowControlZone.rootPitchWord = 0x0f00;
    overflowControlZone.sampleId = "dispatcher-sample";
    overflowControlZone.sourceNote = "test fixture";
    Awm2VoiceControlBlock overflowControls;
    overflowControls.sourceNote.assign(std::string(300, 's'));
    overflowControlZone.swp00Controls = overflowControls;
    assert(overflowControlZone.swp00Controls->sourceNote.overflowed());
    assert(voices.addZone(overflowControlZone) ==
           Awm2VoiceMapStatus::InvalidZone);

    auto swpStorage = std::make_unique<Swp00>();
    Swp00& swp = *swpStorage;
    // Seed channel envelope defaults so the dispatcher must restore these
    // after a release write overwrites Decay Speed/Level.
    for (std::uint8_t channel = 0; channel < 32; ++channel) {
        swp.write_register(channelRegister(0x28, channel),
                           static_cast<std::uint8_t>(0x03 + channel));
        swp.write_register(channelRegister(0x29, channel),
                           static_cast<std::uint8_t>(0x10 + (channel & 0x0fU)));
    }
    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    const auto performance = makePerformance(3);

    FixedCapacityVector<LayerNoteRequest, 4> fixedLayerRequests;
    routePerformanceNoteOnInto(performance, 60, 100, fixedLayerRequests);
    assert(fixedLayerRequests.size() == 3);
    assert(fixedLayerRequests[0].layerIndex == 0);
    assert(fixedLayerRequests[2].layerIndex == 2);
    routePerformanceNoteOnInto(performance, 60, 0, fixedLayerRequests);
    assert(fixedLayerRequests.empty());

    // Explicit setup-time reservation bounds internal held-note storage.
    // The second note is rejected before it can key on or consume a voice.
    auto capacitySwpStorage = std::make_unique<Swp00>();
    Swp00& capacitySwp = *capacitySwpStorage;
    Swp00VoiceDispatcher capacityDispatcher(
        capacitySwp, voices, samples, bus);
    assert(capacityDispatcher.prepareRealtimeCapacity(1, 3));
    assert(capacityDispatcher.hasPreparedRealtimeCapacity());
    assert(capacityDispatcher.preparedHeldNoteGroupCapacity() == 1);
    assert(capacityDispatcher.preparedVoicesPerGroupCapacity() == 3);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 2);
    const Swp00NoteOnResult fixedNoteOnResult{};
    const Swp00NoteOffResult fixedNoteOffResult{};
    assert(fixedNoteOnResult.layers.capacity() == 16);
    assert(fixedNoteOffResult.layers.capacity() == 16);
    assert(!capacityDispatcher.prepareRealtimeCapacity(0, 3));
    assert(!capacityDispatcher.prepareRealtimeCapacity(1, 33));
    const auto capacityFirst = capacityDispatcher.noteOn(
        performance, 0, 60, 100, true);
    assert(capacityFirst.status == Swp00NoteOnStatus::Started);
    assert(capacityFirst.startedVoiceCount == 3);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 1);
    const auto activeCapacityVoices = [&]() {
        std::size_t active = 0;
        for (std::uint8_t channel = 0; channel < 32; ++channel) {
            Swp00EnvelopeStatus envelope{};
            std::string error;
            assert(readSwp00VoiceEnvelopeStatus(
                capacitySwp, channel, envelope, &error));
            if (envelope.active) ++active;
        }
        return active;
    };
    assert(activeCapacityVoices() == 3);
    const auto capacityRejected = capacityDispatcher.noteOn(
        performance, 0, 61, 100, true);
    assert(capacityRejected.status == Swp00NoteOnStatus::CapacityExceeded);
    assert(capacityRejected.startedVoiceCount == 0);
    assert(capacityDispatcher.heldNoteCount() == 1);
    assert(activeCapacityVoices() == 3); // No extra Key On/register allocation.
    const std::array<std::uint8_t, 4> capacityRelease{{0, 0, 0, 0}};
    assert(capacityDispatcher.noteOff(0, 60, capacityRelease).releasedVoiceCount == 3);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 2);
    const auto capacityRecovered = capacityDispatcher.noteOn(
        performance, 0, 61, 100, true);
    assert(capacityRecovered.status == Swp00NoteOnStatus::Started);
    assert(capacityRecovered.startedVoiceCount == 3);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 1);
    assert(capacityDispatcher.noteOff(0, 61, capacityRelease).releasedVoiceCount == 3);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 2);

    // Repeat the same Note On/Off sequence beyond the pool size. The free
    // prepared slots and the caller-owned result array/string buffers are
    // reused rather than rebuilding their backing storage for every note.
    Swp00NoteOnResult reusableNoteOnResult;
    std::size_t firstZoneStringCapacity = 0;
    for (std::uint8_t cycle = 0; cycle < 8; ++cycle) {
        capacityDispatcher.noteOnInto(
            performance, 0, static_cast<std::uint8_t>(62 + cycle), 100,
            reusableNoteOnResult, true);
        assert(reusableNoteOnResult.status == Swp00NoteOnStatus::Started);
        assert(reusableNoteOnResult.layers.size() == 3);
        assert(capacityDispatcher.heldNoteCount() == 1);
        assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 1);
        const auto currentStringCapacity =
            reusableNoteOnResult.layers[0].voiceZoneId.capacity();
        if (cycle == 0)
            firstZoneStringCapacity = currentStringCapacity;
        else
            assert(currentStringCapacity >= firstZoneStringCapacity);
        const auto releasedCapacity = capacityDispatcher.noteOff(
            0, static_cast<std::uint8_t>(62 + cycle), capacityRelease);
        assert(releasedCapacity.releasedVoiceCount == 3);
        assert(capacityDispatcher.heldNoteCount() == 0);
        assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 2);
    }

    // Replacing the runtime clears active note bookkeeping without discarding
    // the preallocated realtime storage that the new ROM/maps will reuse.
    const auto beforeRuntimeReset = capacityDispatcher.noteOn(
        performance, 0, 75, 100, true);
    assert(beforeRuntimeReset.status == Swp00NoteOnStatus::Started);
    assert(capacityDispatcher.heldNoteCount() == 1);
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 1);
    capacitySwp.reset();
    capacityDispatcher.resetForRuntimeReplacement();
    assert(capacityDispatcher.heldNoteCount() == 0);
    assert(capacityDispatcher.hasPreparedRealtimeCapacity());
    assert(capacityDispatcher.availablePreparedHeldNoteSlots() == 2);
    assert(capacityDispatcher.stolenReleaseTailCount() == 0);

    // Caller-owned Note Off storage survives repeated releases. Seed a
    // long diagnostic string in slot 0; successful release writes back into
    // that slot without discarding its existing capacity.
    auto noteOffReuseSwpStorage = std::make_unique<Swp00>();
    Swp00& noteOffReuseSwp = *noteOffReuseSwpStorage;
    Swp00VoiceDispatcher noteOffReuseDispatcher(
        noteOffReuseSwp, voices, samples, bus);
    assert(noteOffReuseDispatcher.prepareRealtimeCapacity(1, 3));
    Swp00NoteOffResult reusableNoteOffResult;
    Swp00LayerReleaseResult longReleaseResult{};
    longReleaseResult.message.assign(96, 'r');
    assert(reusableNoteOffResult.layers.push_back(longReleaseResult));
    const auto releaseMessageCapacity =
        reusableNoteOffResult.layers[0].message.capacity();
    const auto reusableReleaseKey = static_cast<std::uint8_t>(90);
    const auto reusableReleaseStarted = noteOffReuseDispatcher.noteOn(
        performance, 0, reusableReleaseKey, 100, true);
    assert(reusableReleaseStarted.status == Swp00NoteOnStatus::Started);
    const std::array<std::uint8_t, 4> noteOffReuseRelease{{0, 0, 0, 0}};
    noteOffReuseDispatcher.noteOffInto(
        0, reusableReleaseKey, noteOffReuseRelease, reusableNoteOffResult);
    assert(reusableNoteOffResult.status == Swp00NoteOffStatus::Released);
    assert(reusableNoteOffResult.releasedVoiceCount == 3);
    assert(reusableNoteOffResult.layers.size() == 3);
    assert(reusableNoteOffResult.layers[0].message.capacity() >=
           releaseMessageCapacity);
    assert(noteOffReuseDispatcher.availablePreparedHeldNoteSlots() == 2);
    // Reusing the same result for a missing key clears the former layer list.
    noteOffReuseDispatcher.noteOffInto(
        0, 91, noteOffReuseRelease, reusableNoteOffResult);
    assert(reusableNoteOffResult.status == Swp00NoteOffStatus::NoMatchingHeldNote);
    assert(reusableNoteOffResult.layers.empty());

    auto heapAuditMissingControlPerformance = makePerformance(1);
    heapAuditMissingControlPerformance.layers[0].voiceNumberRaw = 3;
    heapAuditMissingControlPerformance.layers[0].voiceNumber = 4;
    const auto missingControl = dispatcher.noteOn(
        heapAuditMissingControlPerformance, 1, 58, 100, true);
    assert(missingControl.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(missingControl.layers.size() == 1);
    assert(missingControl.layers[0].status ==
           Swp00LayerDispatchStatus::MissingVoiceControlProfile);
    assert(dispatcher.heldNoteCount() == 0);

    // Only an explicitly installed DumpVerified transfer curve may
    // replace a baseline per-voice SWP00 control byte.
    auto calibratedSwpStorage = std::make_unique<Swp00>();
    Swp00& calibratedSwp = *calibratedSwpStorage;
    for (std::uint8_t channel = 0; channel < 32; ++channel) {
        calibratedSwp.write_register(channelRegister(0x28, channel), 0x03);
        calibratedSwp.write_register(channelRegister(0x29, channel), 0x10);
    }
    Swp00VoiceDispatcher calibratedDispatcher(calibratedSwp, voices, samples, bus);
    Swp00PerformanceControlCalibration performanceCalibration;
    std::array<std::uint8_t, 128> attackTransfer{};
    attackTransfer.fill(0x44);
    attackTransfer[0x40] = 0x5a;
    attackTransfer[0x50] = 0x66;
    std::string calibrationError;
    assert(performanceCalibration.setCurve(
        19, 6, attackTransfer, WaveMapEvidence::DumpVerified,
        "synthetic fixture verifies routing only; not a measured Yamaha curve",
        &calibrationError));
    calibratedDispatcher.setPerformanceControlCalibration(&performanceCalibration);

    auto calibratedPerformance = makePerformance(1);
    calibratedPerformance.layers[0].ampEgAttackRaw = 0x40;
    calibratedPerformance.layers[0].raw[19] = 0x40;
    calibratedPerformance.common.knobValues.fill(0x40);
    const auto calibratedStart = calibratedDispatcher.noteOn(
        calibratedPerformance, 3, 60, 100, true);
    assert(calibratedStart.status == Swp00NoteOnStatus::Started);
    assert(calibratedStart.layers.size() == 1);
    assert(calibratedStart.layers[0].calibratedPerformanceControlRegisterCount == 1);
    assert(calibratedSwp.read_register(channelRegister(0x26, 0)) == 0x5a);

    // The actual panel adapter pushes a Sound Control edit to a voice that
    // is already held; no host-side manual refresh call is necessary.
    MultiModeState calibratedMulti;
    Cs1xPanelBinding calibratedPanel(calibratedPerformance, calibratedMulti);
    calibratedPanel.attachVoiceDispatcher(&calibratedDispatcher);
    assert(calibratedPanel.setKnob(Cs1xPanelKnob::Attack, 80) ==
           Cs1xPanelStatus::Applied);
    assert(calibratedSwp.read_register(channelRegister(0x26, 0)) == 0x66);
    assert(calibratedPanel.setKnob(Cs1xPanelKnob::Attack, 80) ==
           Cs1xPanelStatus::Applied);
    assert(calibratedSwp.read_register(channelRegister(0x26, 0)) == 0x66);

    const std::array<std::uint8_t, 4> calibratedRelease{{0x20, 0, 0, 0}};
    assert(calibratedDispatcher.noteOff(3, 60, calibratedRelease).releasedVoiceCount == 1);

    // A single Performance layer with two simultaneous AWM2 elements
    // allocates two SWP00 channels and retains both in one held-note group.
    Awm2VoiceMap multiElementVoices;
    addProgramZone(multiElementVoices, 1);
    Awm2VoiceZone secondElement = multiElementVoices.zones().front();
    secondElement.id = "dispatcher-program-1-element-1";
    secondElement.elementIndex = 1;
    secondElement.sourceNote = "synthetic second-element fixture only";
    assert(multiElementVoices.addZone(secondElement) == Awm2VoiceMapStatus::Prepared);

    auto multiElementSwpStorage = std::make_unique<Swp00>();
    Swp00& multiElementSwp = *multiElementSwpStorage;
    Swp00VoiceDispatcher multiElementDispatcher(
        multiElementSwp, multiElementVoices, samples, bus);
    assert(multiElementDispatcher.prepareRealtimeCapacity(1, 4));
    auto multiElementPerformance = makePerformance(1);
    multiElementPerformance.common.pitchBendControl = 0x40;
    const auto multiElementStart = multiElementDispatcher.noteOn(
        multiElementPerformance, 9, 60, 100, true);
    assert(multiElementStart.status == Swp00NoteOnStatus::Started);
    assert(multiElementStart.startedVoiceCount == 2);
    assert(multiElementStart.layers.size() == 1);
    assert(multiElementStart.layers[0].status == Swp00LayerDispatchStatus::Started);
    assert(multiElementStart.layers[0].elementCount == 2);
    assert(multiElementStart.layers[0].elementChannels[0] == 0);
    assert(multiElementStart.layers[0].elementChannels[1] == 1);
    assert(multiElementStart.layers[0].elementZoneIds[0] == "dispatcher-program-1");
    assert(multiElementStart.layers[0].elementZoneIds[1] ==
           "dispatcher-program-1-element-1");
    assertMode(multiElementSwp, 0, 0);
    assertMode(multiElementSwp, 1, 0);
    const auto multiElementBend = multiElementDispatcher.dispatchPerformancePitchBend(
        multiElementPerformance, 9, 0x7f, 0x7f);
    assert(multiElementBend.accepted);
    assert(multiElementBend.updatedVoiceCount == 2);
    const std::array<std::uint8_t, 4> multiElementRelease{{0x35, 0, 0, 0}};
    const auto multiElementOff = multiElementDispatcher.noteOff(
        9, 60, multiElementRelease);
    assert(multiElementOff.status == Swp00NoteOffStatus::Released);
    assert(multiElementOff.releasedVoiceCount == 2);
    assert(multiElementDispatcher.heldNoteCount() == 0);
    assertMode(multiElementSwp, 0, 2);
    assertMode(multiElementSwp, 1, 2);

    // Validate every element's control profile before issuing the first
    // Key On. A missing second-element profile must not leave element 0 keyed.
    Awm2VoiceMap incompleteElementControls;
    addProgramZone(incompleteElementControls, 1);
    Awm2VoiceZone elementWithoutControls =
        incompleteElementControls.zones().front();
    elementWithoutControls.id = "dispatcher-program-1-element-1-no-controls";
    elementWithoutControls.elementIndex = 1;
    elementWithoutControls.swp00Controls.reset();
    elementWithoutControls.sourceNote =
        "synthetic missing-control regression fixture";
    assert(incompleteElementControls.addZone(elementWithoutControls) ==
           Awm2VoiceMapStatus::Prepared);
    auto incompleteElementControlsSwpStorage = std::make_unique<Swp00>();
    Swp00& incompleteElementControlsSwp = *incompleteElementControlsSwpStorage;
    Swp00VoiceDispatcher incompleteElementControlsDispatcher(
        incompleteElementControlsSwp, incompleteElementControls, samples, bus);
    auto incompleteElementPerformance = makePerformance(1);
    const auto incompleteElementStart =
        incompleteElementControlsDispatcher.noteOn(
            incompleteElementPerformance, 14, 60, 100, true);
    assert(incompleteElementStart.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(incompleteElementStart.startedVoiceCount == 0);
    assert(incompleteElementStart.layers.size() == 1);
    assert(incompleteElementStart.layers[0].status ==
           Swp00LayerDispatchStatus::MissingVoiceControlProfile);
    assert(incompleteElementControlsDispatcher.heldNoteCount() == 0);
    for (std::uint8_t channel = 0; channel < 32; ++channel) {
        Swp00EnvelopeStatus envelope{};
        std::string detail;
        assert(readSwp00VoiceEnvelopeStatus(
            incompleteElementControlsSwp, channel, envelope, &detail));
        assert(!envelope.active);
    }

    // Key/velocity splits are resolved independently for each simultaneous
    // element. Element 0 is split by velocity; element 1 is split by key.
    // These synthetic fixtures test routing only, not factory CS1x data.
    Awm2VoiceMap splitElementVoices;
    const auto addSplitElementZone = [&](const char* id,
                                         std::uint8_t elementIndex,
                                         std::uint8_t keyLow,
                                         std::uint8_t keyHigh,
                                         std::uint8_t velocityLow,
                                         std::uint8_t velocityHigh) {
        Awm2VoiceZone zone;
        zone.id = id;
        zone.bankMsb = 63;
        zone.bankLsb = 0;
        zone.programNumber = 1;
        zone.elementIndex = elementIndex;
        zone.keyLow = keyLow;
        zone.keyHigh = keyHigh;
        zone.velocityLow = velocityLow;
        zone.velocityHigh = velocityHigh;
        zone.rootKey = 60;
        zone.rootPitchWord = 0x0f00;
        zone.sampleId = "dispatcher-sample";
        zone.evidence = WaveMapEvidence::Hypothesis;
        zone.sourceNote = "synthetic per-element split fixture; not Yamaha factory data";
        Awm2VoiceControlBlock controls;
        controls.registers = {{
            0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
            0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
        }};
        controls.evidence = WaveMapEvidence::Hypothesis;
        controls.sourceNote = "synthetic SWP00 register fixture only";
        zone.swp00Controls = controls;
        std::string detail;
        assert(splitElementVoices.addZone(zone, &detail) ==
               Awm2VoiceMapStatus::Prepared);
    };
    addSplitElementZone("element-0-velocity-low", 0, 0, 127, 1, 63);
    addSplitElementZone("element-0-velocity-high", 0, 0, 127, 64, 127);
    addSplitElementZone("element-1-key-low", 1, 0, 59, 1, 127);
    addSplitElementZone("element-1-key-high", 1, 60, 127, 1, 127);

    auto splitElementSwpStorage = std::make_unique<Swp00>();
    Swp00& splitElementSwp = *splitElementSwpStorage;
    Swp00VoiceDispatcher splitElementDispatcher(
        splitElementSwp, splitElementVoices, samples, bus);
    auto splitElementPerformance = makePerformance(1);
    const std::array<std::uint8_t, 4> splitElementRelease{{0x35, 0, 0, 0}};

    const auto highVelocityUpperKey = splitElementDispatcher.noteOn(
        splitElementPerformance, 10, 60, 100, true);
    assert(highVelocityUpperKey.status == Swp00NoteOnStatus::Started);
    assert(highVelocityUpperKey.startedVoiceCount == 2);
    assert(highVelocityUpperKey.layers[0].elementZoneIds[0] ==
           "element-0-velocity-high");
    assert(highVelocityUpperKey.layers[0].elementZoneIds[1] ==
           "element-1-key-high");
    assert(splitElementDispatcher.noteOff(
        10, 60, splitElementRelease).releasedVoiceCount == 2);

    const auto lowVelocityUpperKey = splitElementDispatcher.noteOn(
        splitElementPerformance, 10, 60, 40, true);
    assert(lowVelocityUpperKey.status == Swp00NoteOnStatus::Started);
    assert(lowVelocityUpperKey.layers[0].elementZoneIds[0] ==
           "element-0-velocity-low");
    assert(lowVelocityUpperKey.layers[0].elementZoneIds[1] ==
           "element-1-key-high");
    assert(splitElementDispatcher.noteOff(
        10, 60, splitElementRelease).releasedVoiceCount == 2);

    const auto highVelocityLowerKey = splitElementDispatcher.noteOn(
        splitElementPerformance, 10, 55, 100, true);
    assert(highVelocityLowerKey.status == Swp00NoteOnStatus::Started);
    assert(highVelocityLowerKey.layers[0].elementZoneIds[0] ==
           "element-0-velocity-high");
    assert(highVelocityLowerKey.layers[0].elementZoneIds[1] ==
           "element-1-key-low");
    assert(splitElementDispatcher.noteOff(
        10, 55, splitElementRelease).releasedVoiceCount == 2);

    // The AWM2 element index range is 0..3. Exercise all four simultaneously
    // on four independent SWP00 channels; fixtures remain synthetic hypotheses.
    Awm2VoiceMap fourElementVoices;
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex) {
        Awm2VoiceZone zone;
        zone.id = "dispatcher-four-element-" + std::to_string(elementIndex);
        zone.bankMsb = 63;
        zone.bankLsb = 0;
        zone.programNumber = 1;
        zone.elementIndex = elementIndex;
        zone.keyLow = 0;
        zone.keyHigh = 127;
        zone.velocityLow = 1;
        zone.velocityHigh = 127;
        zone.rootKey = 60;
        zone.rootPitchWord = 0x0f00;
        zone.sampleId = "dispatcher-sample";
        zone.evidence = WaveMapEvidence::Hypothesis;
        zone.sourceNote = "synthetic four-element routing fixture; not Yamaha factory data";
        Awm2VoiceControlBlock controls;
        controls.registers = {{
            0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
            0x03, 0x10, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
        }};
        controls.evidence = WaveMapEvidence::Hypothesis;
        controls.sourceNote = "synthetic SWP00 profile only; not measured CS1x data";
        zone.swp00Controls = controls;
        std::string detail;
        assert(fourElementVoices.addZone(zone, &detail) ==
               Awm2VoiceMapStatus::Prepared);
    }
    auto fourElementSwpStorage = std::make_unique<Swp00>();
    Swp00& fourElementSwp = *fourElementSwpStorage;
    Swp00VoiceDispatcher fourElementDispatcher(
        fourElementSwp, fourElementVoices, samples, bus);
    auto fourElementPerformance = makePerformance(1);
    const auto fourElementStart = fourElementDispatcher.noteOn(
        fourElementPerformance, 15, 60, 100, true);
    assert(fourElementStart.status == Swp00NoteOnStatus::Started);
    assert(fourElementStart.startedVoiceCount == 4);
    assert(fourElementStart.layers.size() == 1);
    assert(fourElementStart.layers[0].elementCount == 4);
    std::array<bool, 32> fourElementChannelsSeen{};
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex) {
        const auto channel = fourElementStart.layers[0].elementChannels[elementIndex];
        assert(channel < fourElementChannelsSeen.size());
        assert(!fourElementChannelsSeen[channel]);
        fourElementChannelsSeen[channel] = true;
        assert(fourElementStart.layers[0].elementZoneIds[elementIndex] ==
               "dispatcher-four-element-" + std::to_string(elementIndex));
    }
    const auto fourElementOff = fourElementDispatcher.noteOff(
        15, 60, splitElementRelease);
    assert(fourElementOff.status == Swp00NoteOffStatus::Released);
    assert(fourElementOff.releasedVoiceCount == 4);
    assert(fourElementDispatcher.heldNoteCount() == 0);

    // Performance channel-global Sustain must retain all four element
    // channels after Note Off and release them together on pedal-up.
    assert(fourElementDispatcher.setSustainPedal(15, 127).status ==
           Swp00SustainStatus::Updated);
    const auto fourElementSustainedStart = fourElementDispatcher.noteOn(
        fourElementPerformance, 15, 61, 96, true);
    assert(fourElementSustainedStart.status == Swp00NoteOnStatus::Started);
    assert(fourElementSustainedStart.startedVoiceCount == 4);
    const auto fourElementSustainedOff = fourElementDispatcher.noteOff(
        15, 61, splitElementRelease);
    assert(fourElementSustainedOff.status ==
           Swp00NoteOffStatus::DeferredBySustain);
    assert(fourElementSustainedOff.releasedVoiceCount == 0);
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex)
        assertMode(fourElementSwp,
                   fourElementSustainedStart.layers[0].elementChannels[elementIndex],
                   0);
    const auto fourElementSustainUp =
        fourElementDispatcher.setSustainPedal(15, 0);
    assert(fourElementSustainUp.status == Swp00SustainStatus::Updated);
    assert(fourElementSustainUp.releasedNoteGroups == 1);
    assert(fourElementSustainUp.releasedVoiceCount == 4);
    assert(fourElementDispatcher.heldNoteCount() == 0);
    for (std::uint8_t elementIndex = 0; elementIndex < 4; ++elementIndex)
        assertMode(fourElementSwp,
                   fourElementSustainedStart.layers[0].elementChannels[elementIndex],
                   2);

    // Sustain must defer the whole multi-element note group, then release
    // every element together when the channel-global pedal comes up.
    auto sustainMultiElementSwpStorage = std::make_unique<Swp00>();
    Swp00& sustainMultiElementSwp = *sustainMultiElementSwpStorage;
    Swp00VoiceDispatcher sustainMultiElementDispatcher(
        sustainMultiElementSwp, splitElementVoices, samples, bus);
    assert(sustainMultiElementDispatcher.setSustainPedal(11, 127).status ==
           Swp00SustainStatus::Updated);
    const auto sustainMultiElementStart = sustainMultiElementDispatcher.noteOn(
        splitElementPerformance, 11, 60, 100, true);
    assert(sustainMultiElementStart.status == Swp00NoteOnStatus::Started);
    assert(sustainMultiElementStart.startedVoiceCount == 2);
    const auto sustainMultiElementOff = sustainMultiElementDispatcher.noteOff(
        11, 60, splitElementRelease);
    assert(sustainMultiElementOff.status ==
           Swp00NoteOffStatus::DeferredBySustain);
    assert(sustainMultiElementOff.releasedVoiceCount == 0);
    assert(sustainMultiElementDispatcher.heldNoteCount() == 1);
    assertMode(sustainMultiElementSwp,
               sustainMultiElementStart.layers[0].elementChannels[0], 0);
    assertMode(sustainMultiElementSwp,
               sustainMultiElementStart.layers[0].elementChannels[1], 0);
    const auto sustainMultiElementPedalUp =
        sustainMultiElementDispatcher.setSustainPedal(11, 0);
    assert(sustainMultiElementPedalUp.status == Swp00SustainStatus::Updated);
    assert(sustainMultiElementPedalUp.releasedNoteGroups == 1);
    assert(sustainMultiElementPedalUp.releasedVoiceCount == 2);
    assert(sustainMultiElementDispatcher.heldNoteCount() == 0);
    assertMode(sustainMultiElementSwp,
               sustainMultiElementStart.layers[0].elementChannels[0], 2);
    assertMode(sustainMultiElementSwp,
               sustainMultiElementStart.layers[0].elementChannels[1], 2);

    // A grouped two-element voice must not partially start when only one
    // physical SWP00 channel is free. The final idle channel remains silent.
    auto insufficientElementChannelsSwpStorage = std::make_unique<Swp00>();
    Swp00& insufficientElementChannelsSwp = *insufficientElementChannelsSwpStorage;
    for (std::uint8_t channel = 0; channel < 31; ++channel)
        assert(triggerSwp00VoiceKeyOn(insufficientElementChannelsSwp, channel));
    Swp00VoiceDispatcher insufficientElementChannelsDispatcher(
        insufficientElementChannelsSwp, multiElementVoices, samples, bus);
    const auto insufficientElementChannelsStart =
        insufficientElementChannelsDispatcher.noteOn(
            multiElementPerformance, 13, 60, 100, true);
    assert(insufficientElementChannelsStart.status ==
           Swp00NoteOnStatus::NoVoiceStarted);
    assert(insufficientElementChannelsStart.startedVoiceCount == 0);
    assert(insufficientElementChannelsStart.layers.size() == 1);
    assert(insufficientElementChannelsStart.layers[0].status ==
           Swp00LayerDispatchStatus::NoIdleVoice);
    assert(insufficientElementChannelsDispatcher.heldNoteCount() == 0);
    Swp00EnvelopeStatus lastChannelStatus{};
    std::string lastChannelError;
    assert(readSwp00VoiceEnvelopeStatus(
        insufficientElementChannelsSwp, 31, lastChannelStatus,
        &lastChannelError));
    assert(!lastChannelStatus.active);

    // Three Performance layers allocate distinct SWP00 channels.
    const auto first = dispatcher.noteOn(performance, 2, 60, 100, true);
    assert(first.status == Swp00NoteOnStatus::Started);
    assert(first.startedVoiceCount == 3);
    assert(first.layers.size() == 3);
    assert(first.layers[0].channel == 0);
    assert(first.layers[1].channel == 1);
    assert(first.layers[2].channel == 2);
    assert(dispatcher.heldNoteCount() == 1);
    assertMode(swp, 0, 0);
    assertMode(swp, 1, 0);
    assertMode(swp, 2, 0);
    assert(swp.read_register(channelRegister(0x26, 0)) == 0xff); // attack speed
    assert(swp.read_register(channelRegister(0x28, 0)) == 0x03); // decay speed
    assert(swp.read_register(channelRegister(0x29, 0)) == 0x10); // decay target
    assert(swp.read_register(channelRegister(0x2b, 0)) == 0x00); // dry path
    assert(swp.read_register(channelRegister(0x2e, 0)) == 0x00); // global gain

    // Repeated equal notes are paired FIFO on the same MIDI input channel.
    const auto second = dispatcher.noteOn(performance, 2, 60, 90, true);
    assert(second.status == Swp00NoteOnStatus::Started);
    assert(second.startedVoiceCount == 3);
    assert(second.layers[0].channel == 3);
    assert(second.layers[1].channel == 4);
    assert(second.layers[2].channel == 5);
    assert(dispatcher.heldNoteCount() == 2);

    const std::array<std::uint8_t, 4> releaseFirst{{0x11, 0x22, 0x33, 0}};
    const auto offFirst = dispatcher.noteOff(2, 60, releaseFirst);
    assert(offFirst.status == Swp00NoteOffStatus::Released);
    assert(offFirst.releasedVoiceCount == 3);
    assert(offFirst.alreadyInactiveVoiceCount == 0);
    assert(dispatcher.heldNoteCount() == 1);
    assertMode(swp, 0, 2);
    assertMode(swp, 1, 2);
    assertMode(swp, 2, 2);
    assertMode(swp, 3, 0);
    assert(swp.read_register(channelRegister(0x28, 0)) == 0x91);
    assert(swp.read_register(channelRegister(0x28, 1)) == 0xa2);
    assert(swp.read_register(channelRegister(0x28, 2)) == 0xb3);

    const std::array<std::uint8_t, 4> releaseSecond{{0x31, 0x32, 0x33, 0}};
    const auto offSecond = dispatcher.noteOff(2, 60, releaseSecond);
    assert(offSecond.releasedVoiceCount == 3);
    assert(dispatcher.heldNoteCount() == 0);
    assertMode(swp, 3, 2);
    assertMode(swp, 4, 2);
    assertMode(swp, 5, 2);

    const auto unmatched = dispatcher.noteOff(2, 60, releaseSecond);
    assert(unmatched.status == Swp00NoteOffStatus::NoMatchingHeldNote);

    // MIDI 1.0 Note On velocity 0 is equivalent to Note Off.
    const auto midiPositive = dispatcher.dispatchMidiNoteOn(
        performance, 6, 70, 100, releaseFirst, true);
    assert(!midiPositive.interpretedAsNoteOff);
    assert(midiPositive.noteOn.status == Swp00NoteOnStatus::Started);
    const auto midiZero = dispatcher.dispatchMidiNoteOn(
        performance, 6, 70, 0, releaseFirst, true);
    assert(midiZero.interpretedAsNoteOff);
    assert(midiZero.noteOff.status == Swp00NoteOffStatus::Released);
    assert(midiZero.noteOff.releasedVoiceCount == 3);
    assert(dispatcher.heldNoteCount() == 0);

    // All Notes Off soft-releases every held group on the requested MIDI channel.
    assert(dispatcher.dispatchMidiNoteOn(performance, 7, 60, 96, releaseSecond, true)
               .noteOn.status == Swp00NoteOnStatus::Started);
    assert(dispatcher.dispatchMidiNoteOn(performance, 7, 61, 80, releaseSecond, true)
               .noteOn.status == Swp00NoteOnStatus::Started);
    const auto allOff = dispatcher.allNotesOff(7, releaseSecond);
    assert(allOff.status == Swp00AllNotesOffStatus::Completed);
    assert(allOff.noteGroupsReleased == 2);
    assert(allOff.releasedVoiceCount == 6);
    assert(allOff.notes.size() == 2);
    assert(dispatcher.heldNoteCount() == 0);
    assert(dispatcher.allNotesOff(16, releaseSecond).status ==
           Swp00AllNotesOffStatus::InvalidMidiChannel);

    // The block-renderer summary path releases the same groups/voices without
    // accumulating a vector of per-group diagnostic result objects.
    auto realtimeAllOffSwpStorage = std::make_unique<Swp00>();
    Swp00& realtimeAllOffSwp = *realtimeAllOffSwpStorage;
    Swp00VoiceDispatcher realtimeAllOffDispatcher(
        realtimeAllOffSwp, voices, samples, bus);
    assert(realtimeAllOffDispatcher.prepareRealtimeCapacity(2, 4));
    assert(realtimeAllOffDispatcher.noteOn(
        performance, 7, 60, 96, true).status == Swp00NoteOnStatus::Started);
    assert(realtimeAllOffDispatcher.noteOn(
        performance, 7, 61, 80, true).status == Swp00NoteOnStatus::Started);
    const auto realtimeAllOff = realtimeAllOffDispatcher.allNotesOffRealtime(
        7, releaseSecond);
    assert(realtimeAllOff.status == Swp00AllNotesOffStatus::Completed);
    assert(realtimeAllOff.noteGroupsReleased == 2);
    assert(realtimeAllOff.releasedVoiceCount == 6);
    assert(realtimeAllOffDispatcher.heldNoteCount() == 0);

    auto realtimeSustainSwpStorage = std::make_unique<Swp00>();
    Swp00& realtimeSustainSwp = *realtimeSustainSwpStorage;
    Swp00VoiceDispatcher realtimeSustainDispatcher(
        realtimeSustainSwp, voices, samples, bus);
    assert(realtimeSustainDispatcher.prepareRealtimeCapacity(1, 4));
    assert(realtimeSustainDispatcher.setSustainPedalRealtime(
        9, 127).status == Swp00SustainStatus::Updated);
    assert(realtimeSustainDispatcher.noteOn(
        performance, 9, 62, 96, true).status == Swp00NoteOnStatus::Started);
    Swp00NoteOffResult realtimeSustainOff;
    realtimeSustainDispatcher.noteOffInto(
        9, 62, releaseSecond, realtimeSustainOff);
    assert(realtimeSustainOff.status == Swp00NoteOffStatus::DeferredBySustain);
    const auto realtimePedalUp =
        realtimeSustainDispatcher.setSustainPedalRealtime(9, 0);
    assert(realtimePedalUp.status == Swp00SustainStatus::Updated);
    assert(realtimePedalUp.releasedNoteGroups == 1);
    assert(realtimePedalUp.releasedVoiceCount == 3);
    assert(realtimeSustainDispatcher.heldNoteCount() == 0);

    // CC123 while sustain is down removes key-down state but defers envelope
    // release until CC64 rises.
    assert(dispatcher.setSustainPedal(9, 127).status == Swp00SustainStatus::Updated);
    assert(dispatcher.dispatchMidiNoteOn(performance, 9, 60, 96, releaseFirst, true)
               .noteOn.status == Swp00NoteOnStatus::Started);
    assert(dispatcher.dispatchMidiNoteOn(performance, 9, 61, 96, releaseSecond, true)
               .noteOn.status == Swp00NoteOnStatus::Started);
    const auto allOffUnderPedal = dispatcher.allNotesOff(9, releaseFirst);
    assert(allOffUnderPedal.status == Swp00AllNotesOffStatus::Completed);
    assert(allOffUnderPedal.noteGroupsReleased == 2);
    assert(allOffUnderPedal.releasedVoiceCount == 0);
    assert(allOffUnderPedal.notes.size() == 2);
    assert(allOffUnderPedal.notes[0].status == Swp00NoteOffStatus::DeferredBySustain);
    assert(allOffUnderPedal.notes[1].status == Swp00NoteOffStatus::DeferredBySustain);
    assert(dispatcher.heldNoteCount() == 2);
    const auto releasePedal = dispatcher.setSustainPedal(9, 0);
    assert(releasePedal.releasedNoteGroups == 2);
    assert(releasePedal.releasedVoiceCount == 6);
    assert(dispatcher.heldNoteCount() == 0);
    const std::array<std::uint8_t, 4> invalidAllOffSpeeds{{0, 0x80, 0, 0}};
    assert(dispatcher.allNotesOff(7, invalidAllOffSpeeds).status ==
           Swp00AllNotesOffStatus::InvalidReleaseSpeed);

    // CC64 sustain defers Note Off until pedal-up, retaining each note group's
    // own per-layer release speeds. Repeated equal notes flush FIFO.
    const auto pedalDown = dispatcher.setSustainPedal(8, 127);
    assert(pedalDown.status == Swp00SustainStatus::Updated && pedalDown.pedalDown);
    const auto sustainFirst = dispatcher.dispatchMidiNoteOn(
        performance, 8, 60, 100, releaseFirst, true);
    const auto sustainSecond = dispatcher.dispatchMidiNoteOn(
        performance, 8, 60, 90, releaseSecond, true);
    assert(sustainFirst.noteOn.status == Swp00NoteOnStatus::Started);
    assert(sustainSecond.noteOn.status == Swp00NoteOnStatus::Started);
    const auto sustainOff1 = dispatcher.noteOff(8, 60, releaseFirst);
    const auto sustainOff2 = dispatcher.noteOff(8, 60, releaseSecond);
    assert(sustainOff1.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(sustainOff2.status == Swp00NoteOffStatus::DeferredBySustain);
    assert(dispatcher.heldNoteCount() == 2);
    const auto firstSustainChannel = sustainFirst.noteOn.layers[0].channel;
    const auto secondSustainChannel = sustainSecond.noteOn.layers[0].channel;
    assertMode(swp, firstSustainChannel, 0);
    assertMode(swp, secondSustainChannel, 0);
    const auto pedalUp = dispatcher.setSustainPedal(8, 0);
    assert(pedalUp.status == Swp00SustainStatus::Updated && !pedalUp.pedalDown);
    assert(pedalUp.releasedNoteGroups == 2);
    assert(pedalUp.releasedVoiceCount == 6);
    assert(pedalUp.releasedNotes.size() == 2);
    assert(swp.read_register(channelRegister(0x28, firstSustainChannel)) == 0x91);
    assert(swp.read_register(channelRegister(0x28, secondSustainChannel)) == 0xb1);
    assertMode(swp, firstSustainChannel, 2);
    assertMode(swp, secondSustainChannel, 2);
    assert(dispatcher.heldNoteCount() == 0);
    assert(dispatcher.setSustainPedal(8, 0).status == Swp00SustainStatus::Unchanged);
    assert(dispatcher.setSustainPedal(16, 127).status ==
           Swp00SustainStatus::InvalidMidiChannel);

    assert(dispatcher.noteOn(performance, 16, 60, 100, true).status ==
           Swp00NoteOnStatus::InvalidMidiChannel);
    assert(dispatcher.noteOn(performance, 2, 60, 0, true).status ==
           Swp00NoteOnStatus::InvalidVelocity);
    const std::array<std::uint8_t, 4> badRelease{{0, 0x80, 0, 0}};
    assert(dispatcher.noteOff(2, 60, badRelease).status ==
           Swp00NoteOffStatus::InvalidReleaseSpeed);

    // A one-shot may end naturally while its MIDI key is still held.
    // After SWP00 reset makes those channels idle, a new Note On reuses them.
    // The old Note Off must consume its empty note record, not release the new sound.
    swp.reset();
    const auto naturallyExpired = dispatcher.noteOn(performance, 4, 60, 100, true);
    assert(naturallyExpired.startedVoiceCount == 3);
    assert(naturallyExpired.layers[0].channel == 0);
    // A released channel's pre-release decay pair is restored before Key On.
    assert(swp.read_register(channelRegister(0x28, 0)) == 0x03);
    assert(swp.read_register(channelRegister(0x29, 0)) == 0x10);
    swp.reset(); // Simulate all three one-shot envelopes becoming inactive.
    const auto reused = dispatcher.noteOn(performance, 4, 62, 100, true);
    assert(reused.startedVoiceCount == 3);
    assert(reused.layers[0].channel == 0);
    const std::array<std::uint8_t, 4> releaseOld{{0x10, 0x10, 0x10, 0}};
    const auto oldOff = dispatcher.noteOff(4, 60, releaseOld);
    assert(oldOff.status == Swp00NoteOffStatus::Released);
    assert(oldOff.releasedVoiceCount == 0);
    assert(oldOff.layers.empty());
    assertMode(swp, 0, 0); // The reused channel remains in its new Attack.
    const std::array<std::uint8_t, 4> releaseNew{{0x20, 0x20, 0x20, 0}};
    const auto newOff = dispatcher.noteOff(4, 62, releaseNew);
    assert(newOff.releasedVoiceCount == 3);
    assertMode(swp, 0, 2);

    // A new Performance note may reclaim the oldest already-released
    // envelope tails when the 32-channel pool is otherwise occupied. Held
    // keys remain protected and only channels after successful Note-Off are
    // eligible for this policy.
    auto tailStealSwpStorage = std::make_unique<Swp00>();
    Swp00& tailStealSwp = *tailStealSwpStorage;
    Swp00VoiceDispatcher tailStealDispatcher(
        tailStealSwp, voices, samples, bus);
    const auto tailStealFirst = tailStealDispatcher.noteOn(
        performance, 5, 60, 100, true);
    assert(tailStealFirst.status == Swp00NoteOnStatus::Started);
    assert(tailStealFirst.startedVoiceCount == 3);
    const std::array<std::uint8_t, 4> tailStealRelease{{0x11, 0x22, 0x33, 0}};
    const auto tailStealOff = tailStealDispatcher.noteOff(
        5, 60, tailStealRelease);
    assert(tailStealOff.status == Swp00NoteOffStatus::Released);
    assert(tailStealOff.releasedVoiceCount == 3);
    assertMode(tailStealSwp, 0, 2);
    assertMode(tailStealSwp, 1, 2);
    assertMode(tailStealSwp, 2, 2);
    assert(tailStealDispatcher.stolenReleaseTailCount() == 0);
    // Occupy every other hardware channel with external active voices, so the
    // next three-element Performance note can start only by reclaiming tails
    // that the dispatcher itself knows have already received Note-Off.
    for (std::uint8_t channel = 3; channel < 32; ++channel)
        assert(triggerSwp00VoiceKeyOn(tailStealSwp, channel));

    const auto tailStealSecond = tailStealDispatcher.noteOn(
        performance, 5, 64, 100, true);
    assert(tailStealSecond.status == Swp00NoteOnStatus::Started);
    assert(tailStealSecond.startedVoiceCount == 3);
    assert(tailStealSecond.layers[0].channel == 0);
    assert(tailStealSecond.layers[1].channel == 1);
    assert(tailStealSecond.layers[2].channel == 2);
    assert(tailStealDispatcher.stolenReleaseTailCount() == 3);
    assertMode(tailStealSwp, 0, 0);
    assertMode(tailStealSwp, 1, 0);
    assertMode(tailStealSwp, 2, 0);
    // The released first key group was already consumed at Note-Off; stealing
    // its tail cannot make a later stale Note-Off release the replacement.
    const auto tailStealStaleOff = tailStealDispatcher.noteOff(
        5, 60, tailStealRelease);
    assert(tailStealStaleOff.status == Swp00NoteOffStatus::NoMatchingHeldNote);
    assertMode(tailStealSwp, 0, 0);
    assert(tailStealDispatcher.noteOff(
        5, 64, tailStealRelease).releasedVoiceCount == 3);

    // Exhaust all channels. No active channel may be stolen. The dispatcher
    // must be reset together with SWP00 so stale release-tail ownership from
    // the previous runtime cannot make newly triggered voices stealable.
    swp.reset();
    dispatcher.resetForRuntimeReplacement();
    for (std::uint8_t channel = 0; channel < 32; ++channel)
        assert(triggerSwp00VoiceKeyOn(swp, channel));
    const auto exhausted = dispatcher.noteOn(performance, 2, 64, 100, true);
    assert(exhausted.status == Swp00NoteOnStatus::NoVoiceStarted);
    assert(exhausted.startedVoiceCount == 0);
    assert(exhausted.layers.size() == 3);
    for (const auto& layer : exhausted.layers)
        assert(layer.status == Swp00LayerDispatchStatus::NoIdleVoice);
    assert(dispatcher.heldNoteCount() == 0);

    // Full dispatcher-to-stereo smoke: invented PCM and a hypothetical control
    // profile exercise the actual SWP00 renderer path without claiming CS1x ROM data.
    std::vector<std::uint8_t> syntheticRom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        syntheticRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        syntheticRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    auto audioSwpStorage = std::make_unique<Swp00>();
    Swp00& audioSwp = *audioSwpStorage;
    audioSwp.set_wave_rom(std::move(syntheticRom));
    audioSwp.write_register(0x200 + 0xbe * 2, 0x00);
    audioSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    audioSwp.write_register(0x200 + 0x01 * 2, 0x00);
    audioSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    Awm2VoiceMap audioVoices;
    addProgramZone(audioVoices, 1, true, 0x00, 0x00);
    addProgramZone(audioVoices, 2, true, 0x00, 0x00);
    addProgramZone(audioVoices, 3, true, 0x00, 0x00);
    Swp00VoiceDispatcher audioDispatcher(audioSwp, audioVoices, samples, bus);
    const auto audioPerformance = makePerformance(1);
    const auto audioStarted = audioDispatcher.noteOn(audioPerformance, 0, 60, 100, true);
    assert(audioStarted.status == Swp00NoteOnStatus::Started);
    assert(audioSwp.read_register(channelRegister(0x30, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x31, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x32, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x33, 0)) == 0x80);
    assert(audioSwp.read_register(channelRegister(0x0a, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x0b, 0)) == 0x40);
    assert(audioSwp.read_register(channelRegister(0x34, 0)) == 0x0f);
    assert(audioSwp.read_register(channelRegister(0x35, 0)) == 0x00);
    // The synthetic control profile preserves SWP00 clear() values for LPF/LFO.
    assert(audioSwp.read_register(channelRegister(0x20, 0)) == 0x27);
    assert(audioSwp.read_register(channelRegister(0x21, 0)) == 0xff);
    assert(audioSwp.read_register(channelRegister(0x22, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x23, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x24, 0)) == 0x80);
    assert(audioSwp.read_register(channelRegister(0x25, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x26, 0)) == 0xff);
    assert(audioSwp.read_register(channelRegister(0x2b, 0)) == 0x00);
    assert(audioSwp.read_register(channelRegister(0x2e, 0)) == 0x00);
    std::array<float, 128> left{};
    std::array<float, 128> right{};
    audioSwp.render(left.data(), right.data(), left.size());
    bool audibleLeft = false;
    bool audibleRight = false;
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    for (std::size_t i = 0; i < left.size(); ++i) {
        audibleLeft = audibleLeft || left[i] > 0.001f || left[i] < -0.001f;
        audibleRight = audibleRight || right[i] > 0.001f || right[i] < -0.001f;
        peakLeft = std::max(peakLeft, left[i] < 0.0f ? -left[i] : left[i]);
        peakRight = std::max(peakRight, right[i] < 0.0f ? -right[i] : right[i]);
    }
    if (!audibleLeft || !audibleRight)
        std::cerr << "dispatcher PCM peaks: L=" << peakLeft << " R=" << peakRight << "\\n";
    assert(audibleLeft && audibleRight);

    // Once all setup-time maps and held-note slots are prepared, successful
    // dispatcher Note On/Off, Sustain-up and All Notes Off must not allocate.
    auto allocationAuditSwpStorage = std::make_unique<Swp00>();
    Swp00& allocationAuditSwp = *allocationAuditSwpStorage;
    Swp00VoiceDispatcher allocationAuditDispatcher(
        allocationAuditSwp, voices, samples, bus);
    assert(allocationAuditDispatcher.prepareRealtimeCapacity(4, 4));
    Swp00NoteOnResult allocationAuditNoteOn;
    Swp00NoteOffResult allocationAuditNoteOff;
    auto allocationAuditPerformance = performance;
    allocationAuditPerformance.common.pitchBendControl = 0x42;
    const std::array<std::uint8_t, 4> allocationAuditRelease{{0x20, 0x20, 0x20, 0}};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);

    allocationAuditDispatcher.noteOnInto(
        allocationAuditPerformance, 0, 60, 100, allocationAuditNoteOn, true);
    const bool allocationAuditFirstNoteStarted =
        allocationAuditNoteOn.status == Swp00NoteOnStatus::Started;
    const auto allocationAuditBend =
        allocationAuditDispatcher.dispatchPerformancePitchBend(
            allocationAuditPerformance, 0, 0x7f, 0x7f);
    allocationAuditDispatcher.noteOffInto(
        0, 60, allocationAuditRelease, allocationAuditNoteOff);
    const bool allocationAuditFirstNoteReleased =
        allocationAuditNoteOff.status == Swp00NoteOffStatus::Released;

    const auto allocationAuditSustainDown =
        allocationAuditDispatcher.setSustainPedalRealtime(0, 127);
    allocationAuditDispatcher.noteOnInto(
        allocationAuditPerformance, 0, 61, 100, allocationAuditNoteOn, true);
    allocationAuditDispatcher.noteOffInto(
        0, 61, allocationAuditRelease, allocationAuditNoteOff);
    const bool allocationAuditDeferred =
        allocationAuditNoteOff.status == Swp00NoteOffStatus::DeferredBySustain;
    const auto allocationAuditSustainUp =
        allocationAuditDispatcher.setSustainPedalRealtime(0, 0);

    allocationAuditDispatcher.noteOnInto(
        allocationAuditPerformance, 0, 62, 100, allocationAuditNoteOn, true);
    allocationAuditDispatcher.noteOnInto(
        allocationAuditPerformance, 0, 63, 100, allocationAuditNoteOn, true);
    const auto allocationAuditAllOff =
        allocationAuditDispatcher.allNotesOffRealtime(0, allocationAuditRelease);

    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto trackedAllocations =
        trackedHeapAllocationCount.load(std::memory_order_relaxed);
    assert(allocationAuditFirstNoteStarted && allocationAuditFirstNoteReleased);
    assert(allocationAuditBend.accepted);
    assert(allocationAuditSustainDown.status == Swp00SustainStatus::Updated);
    assert(allocationAuditDeferred);
    assert(allocationAuditSustainUp.status == Swp00SustainStatus::Updated);
    assert(allocationAuditSustainUp.releasedNoteGroups == 1);
    assert(allocationAuditAllOff.status == Swp00AllNotesOffStatus::Completed);
    assert(allocationAuditAllOff.noteGroupsReleased == 2);
    assert(allocationAuditDispatcher.heldNoteCount() == 0);
    assert(trackedAllocations == 0);

    // Grouped Performance AWM2 elements keep the prepared Note On/Off path
    // allocation-free as well; both physical channels belong to one MIDI key.
    auto groupedAllocationAuditSwpStorage = std::make_unique<Swp00>();
    Swp00& groupedAllocationAuditSwp = *groupedAllocationAuditSwpStorage;
    Swp00VoiceDispatcher groupedAllocationAuditDispatcher(
        groupedAllocationAuditSwp, fourElementVoices, samples, bus);
    assert(groupedAllocationAuditDispatcher.prepareRealtimeCapacity(1, 4));
    Swp00NoteOnResult groupedAllocationAuditOn;
    Swp00NoteOffResult groupedAllocationAuditOff;
    const std::array<std::uint8_t, 4> groupedAllocationAuditRelease{{
        0x20, 0, 0, 0
    }};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    groupedAllocationAuditDispatcher.noteOnInto(
        fourElementPerformance, 12, 60, 100,
        groupedAllocationAuditOn, true);
    groupedAllocationAuditDispatcher.noteOffInto(
        12, 60, groupedAllocationAuditRelease, groupedAllocationAuditOff);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto groupedTrackedAllocations =
        trackedHeapAllocationCount.load(std::memory_order_relaxed);
    assert(groupedAllocationAuditOn.status == Swp00NoteOnStatus::Started);
    assert(groupedAllocationAuditOn.startedVoiceCount == 4);
    assert(groupedAllocationAuditOn.layers.size() == 1);
    assert(groupedAllocationAuditOn.layers[0].elementCount == 4);
    assert(groupedAllocationAuditOff.status == Swp00NoteOffStatus::Released);
    assert(groupedAllocationAuditOff.releasedVoiceCount == 4);
    assert(groupedAllocationAuditDispatcher.heldNoteCount() == 0);
    assert(groupedTrackedAllocations == 0);

    // Invalid-input/error paths also report through bounded error sinks.
    // These must not allocate even though they populate diagnostic text.
    FixedString<255> boundedError;
    Swp00EnvelopeStatus invalidEnvelope{};
    Awm2VoicePlaybackPlan invalidPlaybackPlan{};
    std::array<Swp00SampleRegisterWrite, 8> invalidSampleWrites{};
    LayerNoteRequest invalidLayerRequest{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const bool invalidEnvelopeRead =
        readSwp00VoiceEnvelopeStatus(
            allocationAuditSwp, 32, invalidEnvelope, &boundedError);
    const bool invalidKeyOn =
        triggerSwp00VoiceKeyOn(allocationAuditSwp, 32, &boundedError);
    const bool invalidRelease =
        triggerSwp00VoiceRelease(allocationAuditSwp, 32, 0, &boundedError);
    const bool invalidCompletePlayback =
        applySwp00CompletePlaybackAndKeyOn(
            allocationAuditSwp, invalidPlaybackPlan, true, &boundedError);
    const bool invalidSampleEncode =
        encodeSwp00SampleRegisterWrites(
            samples.records()[0], 32, bus, invalidSampleWrites,
            true, &boundedError);
    const auto invalidLayerPlan = voices.prepareLayerNote(
        invalidLayerRequest, 32, samples, bus, true);

    auto heapAuditNoProfilePerformance = makePerformance(1);
    heapAuditNoProfilePerformance.layers[0].voiceNumberRaw = 3;
    heapAuditNoProfilePerformance.layers[0].voiceNumber = 4;
    allocationAuditDispatcher.noteOnInto(
        heapAuditNoProfilePerformance, 0, 64, 100, allocationAuditNoteOn, true);
    const bool missingControlRejected =
        allocationAuditNoteOn.status == Swp00NoteOnStatus::NoVoiceStarted &&
        allocationAuditNoteOn.layers.size() == 1 &&
        allocationAuditNoteOn.layers[0].status ==
            Swp00LayerDispatchStatus::MissingVoiceControlProfile &&
        !allocationAuditNoteOn.layers[0].message.empty();

    auto heapAuditMissingZonePerformance = makePerformance(1);
    heapAuditMissingZonePerformance.layers[0].voiceNumberRaw = 98;
    heapAuditMissingZonePerformance.layers[0].voiceNumber = 99;
    allocationAuditDispatcher.noteOnInto(
        heapAuditMissingZonePerformance, 0, 65, 100, allocationAuditNoteOn, true);
    const bool missingZoneRejected =
        allocationAuditNoteOn.status == Swp00NoteOnStatus::NoVoiceStarted &&
        allocationAuditNoteOn.layers.size() == 1 &&
        allocationAuditNoteOn.layers[0].voiceMapStatus ==
            Awm2VoiceMapStatus::NoMatchingZone &&
        !allocationAuditNoteOn.layers[0].message.empty();

    Awm2SampleMap invalidSampleMap;
    Awm2SampleRecord invalidSampleRecord;
    const auto invalidSampleValidation =
        invalidSampleMap.validate(invalidSampleRecord, bus, true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    const auto trackedErrorAllocations =
        trackedHeapAllocationCount.load(std::memory_order_relaxed);
    assert(!invalidEnvelopeRead && !boundedError.empty());
    assert(!invalidKeyOn);
    assert(!invalidRelease);
    assert(!invalidCompletePlayback);
    assert(!invalidSampleEncode);
    assert(invalidLayerPlan.status == Awm2VoiceMapStatus::InvalidRequest);
    assert(missingControlRejected);
    assert(missingZoneRejected);
    assert(invalidSampleValidation.status == SampleMapStatus::InvalidId);
    assert(trackedErrorAllocations == 0);

    std::cout << "SWP00 Performance voice dispatcher tests passed.\n";
    return 0;
}

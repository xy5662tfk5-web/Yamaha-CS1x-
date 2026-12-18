#include "cs1x/swp00_midi_block_processor.hpp"
#include "cs1x/panel_binding.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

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

 
void clearElementReserves(MultiModeState& multi) {
    for (std::uint8_t part = 0; part < MultiModeState::partCount; ++part) {
        const auto* state = multi.findPart(part);
        assert(state != nullptr);
        if (state->elementReserve() == 0)
            continue;
        assert(multi.applyXgParameterChange(xgPart(part, 0x00, {0x00})).applied());
    }
}

void addSample(Awm2SampleMap& samples, Swp00WaveBusMap& bus) {
    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis, "MIDI block test window"
    }, &error));

    Awm2SampleRecord sample;
    sample.id = "midi-block-sample";
    sample.name = "Synthetic MIDI block sample";
    sample.dataAddress = 0;
    sample.encodedByteLength = 0x100;
    sample.loopAnchorAddress = 0x80;
    sample.preLoopSamples = 64;
    sample.loopSamples = 0;
    sample.format = Swp00SampleFormat::Pcm16;
    sample.formatControl = 0;
    sample.evidence = WaveMapEvidence::Hypothesis;
    sample.sourceNote = "synthetic PCM fixture only";
    assert(samples.add(sample, bus, true).valid());
}

void addZone(Awm2VoiceMap& voices, std::uint8_t programNumber = 1) {
    Awm2VoiceZone zone;
    zone.id = "midi-block-zone-" + std::to_string(programNumber);
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = programNumber;
    zone.keyLow = 0;
    zone.keyHigh = 127;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = 60;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "midi-block-sample";
    zone.evidence = WaveMapEvidence::Hypothesis;
    zone.sourceNote = "synthetic voice zone only";

    Awm2VoiceControlBlock controls;
    controls.registers = {{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x00, 0x00, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    controls.evidence = WaveMapEvidence::Hypothesis;
    controls.sourceNote = "SWP00 reset/profile test values; not CS1x preset data";
    zone.swp00Controls = controls;

    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

DecodedPerformance performance() {
    DecodedPerformance result;
    auto& layer = result.layers[0];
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
    layer.detuneRaw = {{0x08, 0x00}};
    layer.raw[21] = 0x10;
    return result;
}

void assertPreparedPerformanceBlockHasNoHeapAllocations() {
    Awm2SampleMap blockSamples;
    Swp00WaveBusMap blockBus;
    addSample(blockSamples, blockBus);
    Awm2VoiceMap blockVoices;
    addZone(blockVoices, 1);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 blockSwp;
    blockSwp.set_wave_rom(std::move(rom));
    blockSwp.write_register(0x200 + 0xbe * 2, 0x00);
    blockSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    blockSwp.write_register(0x200 + 0x01 * 2, 0x00);
    blockSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher blockDispatcher(
        blockSwp, blockVoices, blockSamples, blockBus);
    assert(blockDispatcher.prepareRealtimeCapacity(2, 4));
    Swp00MidiEventQueue blockQueue;
    const std::array<std::uint8_t, 4> release{{0x35, 0, 0, 0}};

    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 8;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByLayer = release;
    assert(blockQueue.enqueue(on));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 24;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByLayer = release;
    assert(blockQueue.enqueue(off));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00MidiBlock(
        blockSwp, blockDispatcher, blockQueue, performance(), 0,
        left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 2);
    assert(rendered.rejectedEvents == 0);
    assert(blockQueue.empty());
    assert(blockDispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertPreparedMultiBlockHasNoHeapAllocations() {
    Awm2SampleMap blockSamples;
    Swp00WaveBusMap blockBus;
    addSample(blockSamples, blockBus);
    Awm2VoiceMap blockVoices;
    addZone(blockVoices, 1);
    addZone(blockVoices, 2);

    // Exercise the complete sample-frame/SPSC callback with a four-element
    // XG voice. Each synthetic element maps to its own SWP00 channel.
    for (const std::uint8_t program : {std::uint8_t{1}, std::uint8_t{2}}) {
        const auto baseIt = std::find_if(
            blockVoices.zones().begin(), blockVoices.zones().end(),
            [program](const Awm2VoiceZone& zone) {
                return zone.programNumber == program && zone.elementIndex == 0;
            });
        assert(baseIt != blockVoices.zones().end());
        const Awm2VoiceZone baseZone = *baseIt;
        for (std::uint8_t elementIndex = 1; elementIndex < 4; ++elementIndex) {
            Awm2VoiceZone zone = baseZone;
            zone.id = baseZone.id + "-element-" + std::to_string(elementIndex);
            zone.elementIndex = elementIndex;
            zone.sourceNote =
                "synthetic four-element callback fixture; not Yamaha factory data";
            assert(blockVoices.addZone(zone) == Awm2VoiceMapStatus::Prepared);
        }
    }

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 blockSwp;
    blockSwp.set_wave_rom(std::move(rom));
    blockSwp.write_register(0x200 + 0xbe * 2, 0x00);
    blockSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    blockSwp.write_register(0x200 + 0x01 * 2, 0x00);
    blockSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher blockDispatcher(
        blockSwp, blockVoices, blockSamples, blockBus);
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());
    assert(blockDispatcher.prepareRealtimeCapacity(2, 16));

    Swp00MidiEventQueue blockQueue;
    std::array<std::uint8_t, 16> release{};
    release[0] = 0x35;
    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 8;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByPart = release;
    assert(blockQueue.enqueue(on));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 24;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByPart = release;
    assert(blockQueue.enqueue(off));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00MultiPartMidiBlock(
        blockSwp, blockDispatcher, blockQueue, multi, 0,
        left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 2);
    assert(rendered.rejectedEvents == 0);
    assert(blockQueue.empty());
    assert(blockDispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertPreparedSpscPerformanceBlockHasNoHeapAllocations() {
    Awm2SampleMap blockSamples;
    Swp00WaveBusMap blockBus;
    addSample(blockSamples, blockBus);
    Awm2VoiceMap blockVoices;
    addZone(blockVoices, 1);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, blockVoices, blockSamples, blockBus);
    assert(dispatcher.prepareRealtimeCapacity(2, 4));
    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    const std::array<std::uint8_t, 4> release{{0x35, 0, 0, 0}};

    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 8;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByLayer = release;
    assert(ingress.enqueue(on));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 24;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByLayer = release;
    assert(ingress.enqueue(off));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00RealtimeMidiBlock(
        swp, dispatcher, ingress, audioTimeline, performance(), 0,
        left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 2);
    assert(rendered.ingressEventsTransferred == 2);
    assert(!rendered.ingressBackpressured);
    assert(rendered.rejectedEvents == 0);
    assert(ingress.emptyApprox());
    assert(audioTimeline.empty());
    assert(dispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertPreparedSpscMultiBlockHasNoHeapAllocations() {
    Awm2SampleMap blockSamples;
    Swp00WaveBusMap blockBus;
    addSample(blockSamples, blockBus);
    Awm2VoiceMap blockVoices;
    addZone(blockVoices, 1);
    addZone(blockVoices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, blockVoices, blockSamples, blockBus);
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());
    assert(dispatcher.prepareRealtimeCapacity(2, 16));

    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    std::array<std::uint8_t, 16> release{};
    release[0] = 0x35;

    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 8;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByPart = release;
    assert(ingress.enqueue(on));

    Swp00ScheduledMidiEvent pitchBend{};
    pitchBend.type = Swp00MidiEventType::PitchBend;
    pitchBend.absoluteFrame = 10;
    pitchBend.midiChannel = 0;
    pitchBend.valueLsb = 0x7f;
    pitchBend.value = 0x7f;
    pitchBend.releaseSpeedByPart = release;
    assert(ingress.enqueue(pitchBend));

    Swp00ScheduledMidiEvent channelAftertouch{};
    channelAftertouch.type = Swp00MidiEventType::ChannelAftertouch;
    channelAftertouch.absoluteFrame = 12;
    channelAftertouch.midiChannel = 0;
    channelAftertouch.value = 80;
    channelAftertouch.releaseSpeedByPart = release;
    assert(ingress.enqueue(channelAftertouch));

    Swp00ScheduledMidiEvent keyAftertouch{};
    keyAftertouch.type = Swp00MidiEventType::KeyAftertouch;
    keyAftertouch.absoluteFrame = 13;
    keyAftertouch.midiChannel = 0;
    keyAftertouch.note = 60;
    keyAftertouch.value = 72;
    keyAftertouch.releaseSpeedByPart = release;
    assert(ingress.enqueue(keyAftertouch));

    Swp00ScheduledMidiEvent volumeChange{};
    volumeChange.type = Swp00MidiEventType::ControlChange;
    volumeChange.absoluteFrame = 14;
    volumeChange.midiChannel = 0;
    volumeChange.controller = 7;
    volumeChange.value = 84;
    volumeChange.releaseSpeedByPart = release;
    assert(ingress.enqueue(volumeChange));

    Swp00ScheduledMidiEvent panChange{};
    panChange.type = Swp00MidiEventType::ControlChange;
    panChange.absoluteFrame = 15;
    panChange.midiChannel = 0;
    panChange.controller = 10;
    panChange.value = 52;
    panChange.releaseSpeedByPart = release;
    assert(ingress.enqueue(panChange));

    Swp00ScheduledMidiEvent holdDown{};
    holdDown.type = Swp00MidiEventType::SustainPedal;
    holdDown.absoluteFrame = 16;
    holdDown.midiChannel = 0;
    holdDown.value = 127;
    holdDown.releaseSpeedByPart = release;
    assert(ingress.enqueue(holdDown));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 24;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByPart = release;
    assert(ingress.enqueue(off));

    Swp00ScheduledMidiEvent holdUp{};
    holdUp.type = Swp00MidiEventType::SustainPedal;
    holdUp.absoluteFrame = 32;
    holdUp.midiChannel = 0;
    holdUp.value = 0;
    holdUp.releaseSpeedByPart = release;
    assert(ingress.enqueue(holdUp));

    Swp00ScheduledMidiEvent sostenutoNote{};
    sostenutoNote.type = Swp00MidiEventType::NoteOn;
    sostenutoNote.absoluteFrame = 40;
    sostenutoNote.midiChannel = 0;
    sostenutoNote.note = 61;
    sostenutoNote.value = 100;
    sostenutoNote.releaseSpeedByPart = release;
    assert(ingress.enqueue(sostenutoNote));

    Swp00ScheduledMidiEvent sostenutoDown{};
    sostenutoDown.type = Swp00MidiEventType::ControlChange;
    sostenutoDown.absoluteFrame = 44;
    sostenutoDown.midiChannel = 0;
    sostenutoDown.controller = 66;
    sostenutoDown.value = 127;
    sostenutoDown.releaseSpeedByPart = release;
    assert(ingress.enqueue(sostenutoDown));

    Swp00ScheduledMidiEvent sostenutoOff{};
    sostenutoOff.type = Swp00MidiEventType::NoteOff;
    sostenutoOff.absoluteFrame = 48;
    sostenutoOff.midiChannel = 0;
    sostenutoOff.note = 61;
    sostenutoOff.releaseSpeedByPart = release;
    assert(ingress.enqueue(sostenutoOff));

    Swp00ScheduledMidiEvent sostenutoUp{};
    sostenutoUp.type = Swp00MidiEventType::ControlChange;
    sostenutoUp.absoluteFrame = 56;
    sostenutoUp.midiChannel = 0;
    sostenutoUp.controller = 66;
    sostenutoUp.value = 0;
    sostenutoUp.releaseSpeedByPart = release;
    assert(ingress.enqueue(sostenutoUp));

    Swp00ScheduledMidiEvent allSoundNote{};
    allSoundNote.type = Swp00MidiEventType::NoteOn;
    allSoundNote.absoluteFrame = 58;
    allSoundNote.midiChannel = 0;
    allSoundNote.note = 62;
    allSoundNote.value = 100;
    allSoundNote.releaseSpeedByPart = release;
    assert(ingress.enqueue(allSoundNote));

    Swp00ScheduledMidiEvent allSoundOff{};
    allSoundOff.type = Swp00MidiEventType::ControlChange;
    allSoundOff.absoluteFrame = 60;
    allSoundOff.midiChannel = 0;
    allSoundOff.controller = 120;
    allSoundOff.value = 0;
    allSoundOff.releaseSpeedByPart = release;
    assert(ingress.enqueue(allSoundOff));

    Swp00ScheduledMidiEvent allSoundNoteOff{};
    allSoundNoteOff.type = Swp00MidiEventType::NoteOff;
    allSoundNoteOff.absoluteFrame = 62;
    allSoundNoteOff.midiChannel = 0;
    allSoundNoteOff.note = 62;
    allSoundNoteOff.releaseSpeedByPart = release;
    assert(ingress.enqueue(allSoundNoteOff));

    std::array<float, 64> left{};
    std::array<float, 64> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00RealtimeMultiPartMidiBlock(
        swp, dispatcher, ingress, audioTimeline, multi, 0,
        left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 16);
    assert(rendered.ingressEventsTransferred == 16);
    assert(!rendered.ingressBackpressured);
    assert(rendered.rejectedEvents == 0);
    assert(ingress.emptyApprox());
    assert(audioTimeline.empty());
    assert(dispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertPreparedFourElementSpscMultiBlockHasNoHeapAllocations() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);
    Awm2VoiceZone baseZone = voices.zones().front();
    baseZone.id = "midi-block-xg-bank0-program1-element-0";
    baseZone.bankMsb = 0;
    baseZone.bankLsb = 0;
    baseZone.elementIndex = 0;
    // XG Multi stores Program Number zero-based; the voice resolver uses 1-based IDs.
    baseZone.programNumber = 2;

    Awm2VoiceMap fourElementVoices;
    assert(fourElementVoices.addZone(baseZone) ==
           Awm2VoiceMapStatus::Prepared);
    for (std::uint8_t elementIndex = 1; elementIndex < 4; ++elementIndex) {
        Awm2VoiceZone zone = baseZone;
        zone.id = baseZone.id + "-element-" + std::to_string(elementIndex);
        zone.elementIndex = elementIndex;
        zone.sourceNote =
            "synthetic four-element XG callback fixture; not Yamaha factory data";
        assert(fourElementVoices.addZone(zone) == Awm2VoiceMapStatus::Prepared);
    }

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    auto swpStorage = std::make_unique<Swp00>();
    Swp00& swp = *swpStorage;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, fourElementVoices, samples, bus);
    MultiModeState multi;
    clearElementReserves(multi);
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {0})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());
    assert(dispatcher.prepareRealtimeCapacity(1, 4));

    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    std::array<std::uint8_t, 16> release{};
    release[0] = 0x35;

    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 4;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByPart = release;
    assert(ingress.enqueue(on));

    Swp00ScheduledMidiEvent sustainDown{};
    sustainDown.type = Swp00MidiEventType::SustainPedal;
    sustainDown.absoluteFrame = 8;
    sustainDown.midiChannel = 0;
    sustainDown.value = 127;
    sustainDown.releaseSpeedByPart = release;
    assert(ingress.enqueue(sustainDown));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 12;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByPart = release;
    assert(ingress.enqueue(off));

    Swp00ScheduledMidiEvent sustainUp{};
    sustainUp.type = Swp00MidiEventType::SustainPedal;
    sustainUp.absoluteFrame = 20;
    sustainUp.midiChannel = 0;
    sustainUp.value = 0;
    sustainUp.releaseSpeedByPart = release;
    assert(ingress.enqueue(sustainUp));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00RealtimeMultiPartMidiBlock(
        swp, dispatcher, ingress, audioTimeline, multi, 0,
        left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 4);
    assert(rendered.ingressEventsTransferred == 4);
    assert(!rendered.ingressBackpressured);
    assert(rendered.rejectedEvents == 0);
    assert(ingress.emptyApprox());
    assert(audioTimeline.empty());
    assert(dispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    float peak = 0.0f;
    for (const auto sample : left)
        peak = std::max(peak, std::abs(sample));
    assert(peak > 0.001f);
}

void assertPanelModeSwitchRoutesWithinOneAudioBlock() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);
    addZone(voices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(6, 16));

    auto currentPerformance = performance();
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());

    Cs1xPanelBinding panel(currentPerformance, multi);
    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    const std::array<std::uint8_t, 4> layerRelease{{0x35, 0, 0, 0}};
    const std::array<std::uint8_t, 16> partRelease{{
        0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    }};

    Swp00ScheduledMidiEvent performanceOn{};
    performanceOn.type = Swp00MidiEventType::NoteOn;
    performanceOn.absoluteFrame = 4;
    performanceOn.midiChannel = 0;
    performanceOn.note = 60;
    performanceOn.value = 100;
    performanceOn.releaseSpeedByLayer = layerRelease;
    performanceOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOn));

    Swp00ScheduledMidiEvent performanceSustainDown{};
    performanceSustainDown.type = Swp00MidiEventType::SustainPedal;
    performanceSustainDown.absoluteFrame = 8;
    performanceSustainDown.midiChannel = 0;
    performanceSustainDown.value = 127;
    performanceSustainDown.releaseSpeedByLayer = layerRelease;
    performanceSustainDown.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceSustainDown));

    Swp00ScheduledMidiEvent toMulti{};
    toMulti.type = Swp00MidiEventType::PanelControl;
    toMulti.absoluteFrame = 12;
    toMulti.panelControl = Swp00PanelControl::Mode;
    toMulti.value = 1;
    assert(ingress.enqueue(toMulti));

    Swp00ScheduledMidiEvent performanceOff{};
    performanceOff.type = Swp00MidiEventType::NoteOff;
    performanceOff.absoluteFrame = 20;
    performanceOff.midiChannel = 0;
    performanceOff.note = 60;
    performanceOff.releaseSpeedByLayer = layerRelease;
    performanceOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOff));

    Swp00ScheduledMidiEvent multiOn{};
    multiOn.type = Swp00MidiEventType::NoteOn;
    multiOn.absoluteFrame = 16;
    multiOn.midiChannel = 0;
    multiOn.note = 60;
    multiOn.value = 100;
    multiOn.releaseSpeedByLayer = layerRelease;
    multiOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOn));

    Swp00ScheduledMidiEvent toPerformance{};
    toPerformance.type = Swp00MidiEventType::PanelControl;
    toPerformance.absoluteFrame = 28;
    toPerformance.panelControl = Swp00PanelControl::Mode;
    toPerformance.value = 0;
    assert(ingress.enqueue(toPerformance));

    Swp00ScheduledMidiEvent multiOff{};
    multiOff.type = Swp00MidiEventType::NoteOff;
    multiOff.absoluteFrame = 22;
    multiOff.midiChannel = 0;
    multiOff.note = 60;
    multiOff.releaseSpeedByLayer = layerRelease;
    multiOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOff));

    Swp00ScheduledMidiEvent performanceSustainUp{};
    performanceSustainUp.type = Swp00MidiEventType::SustainPedal;
    performanceSustainUp.absoluteFrame = 24;
    performanceSustainUp.midiChannel = 0;
    performanceSustainUp.value = 0;
    performanceSustainUp.releaseSpeedByLayer = layerRelease;
    performanceSustainUp.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceSustainUp));

    Swp00ScheduledMidiEvent utilityMode{};
    utilityMode.type = Swp00MidiEventType::PanelControl;
    utilityMode.absoluteFrame = 32;
    utilityMode.panelControl = Swp00PanelControl::Mode;
    utilityMode.value = 2;
    assert(ingress.enqueue(utilityMode));

    Swp00ScheduledMidiEvent utilityPageOn{};
    utilityPageOn.type = Swp00MidiEventType::NoteOn;
    utilityPageOn.absoluteFrame = 36;
    utilityPageOn.midiChannel = 0;
    utilityPageOn.note = 62;
    utilityPageOn.value = 100;
    utilityPageOn.releaseSpeedByLayer = layerRelease;
    utilityPageOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(utilityPageOn));

    Swp00ScheduledMidiEvent performanceAllSoundOff{};
    performanceAllSoundOff.type = Swp00MidiEventType::ControlChange;
    performanceAllSoundOff.absoluteFrame = 38;
    performanceAllSoundOff.midiChannel = 0;
    performanceAllSoundOff.controller = 120;
    performanceAllSoundOff.value = 0;
    performanceAllSoundOff.releaseSpeedByLayer = layerRelease;
    performanceAllSoundOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceAllSoundOff));

    Swp00ScheduledMidiEvent utilityPageOff{};
    utilityPageOff.type = Swp00MidiEventType::NoteOff;
    utilityPageOff.absoluteFrame = 40;
    utilityPageOff.midiChannel = 0;
    utilityPageOff.note = 62;
    utilityPageOff.releaseSpeedByLayer = layerRelease;
    utilityPageOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(utilityPageOff));

    Swp00ScheduledMidiEvent monoMode{};
    monoMode.type = Swp00MidiEventType::ControlChange;
    monoMode.absoluteFrame = 44;
    monoMode.midiChannel = 0;
    monoMode.controller = 126;
    monoMode.value = 0;
    monoMode.releaseSpeedByLayer = layerRelease;
    monoMode.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(monoMode));

    Swp00ScheduledMidiEvent polyMode{};
    polyMode.type = Swp00MidiEventType::ControlChange;
    polyMode.absoluteFrame = 46;
    polyMode.midiChannel = 0;
    polyMode.controller = 127;
    polyMode.value = 0;
    polyMode.releaseSpeedByLayer = layerRelease;
    polyMode.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(polyMode));

    std::array<float, 48> left{};
    std::array<float, 48> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, audioTimeline, currentPerformance, multi,
        panel, 0, left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 14);
    assert(rendered.ingressEventsTransferred == 14);
    assert(!rendered.ingressBackpressured);
    assert(rendered.rejectedEvents == 0);
    assert(ingress.emptyApprox());
    assert(audioTimeline.empty());
    assert(dispatcher.heldNoteCount() == 0);
    assert(panel.mode() == Cs1xPanelMode::Utility);
    assert(panel.audioMode() == Cs1xPanelMode::Performance);
    assert(multi.findPart(0)->raw()[0x05] == 0x01);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertCrossModeNoteOffUsesGlobalFifo() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);
    addZone(voices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(4, 16));
    auto currentPerformance = performance();
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());

    Swp00NoteOnResult performanceOn;
    Swp00NoteOnResult multiOn;
    const std::array<std::uint8_t, 4> layerRelease{{0x35, 0, 0, 0}};
    const std::array<std::uint8_t, 16> partRelease{{
        0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    }};
    dispatcher.noteOnInto(
        currentPerformance, 0, 60, 100, performanceOn, true);
    dispatcher.noteOnMultiPartInto(
        multi, 0, 60, 100, multiOn, true);
    assert(performanceOn.status == Swp00NoteOnStatus::Started);
    assert(multiOn.status == Swp00NoteOnStatus::Started);
    assert(performanceOn.layers.size() == 1);
    assert(multiOn.layers.size() == 1);
    assert(performanceOn.layers[0].channel != multiOn.layers[0].channel);

    Swp00NoteOffResult noteOff;
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    dispatcher.noteOffEitherModeInto(
        0, 60, layerRelease, partRelease, noteOff);
    const auto firstReleasedChannel =
        noteOff.layers.empty() ? 0xff : noteOff.layers[0].channel;
    const auto firstStatus = noteOff.status;
    const auto heldAfterFirstOff = dispatcher.heldNoteCount();

    dispatcher.noteOffEitherModeInto(
        0, 60, layerRelease, partRelease, noteOff);
    const auto secondReleasedChannel =
        noteOff.layers.empty() ? 0xff : noteOff.layers[0].channel;
    const auto secondStatus = noteOff.status;
    const auto heldAfterSecondOff = dispatcher.heldNoteCount();
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(firstStatus == Swp00NoteOffStatus::Released);
    assert(firstReleasedChannel == performanceOn.layers[0].channel);
    assert(heldAfterFirstOff == 1);
    assert(secondStatus == Swp00NoteOffStatus::Released);
    assert(secondReleasedChannel == multiOn.layers[0].channel);
    assert(heldAfterSecondOff == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertUnifiedResetAllControllersClearsBothEngines() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);
    addZone(voices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(6, 16));
    auto currentPerformance = performance();
    currentPerformance.common.pitchBendControl = 0x42;
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());

    Cs1xPanelBinding panel(currentPerformance, multi);
    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    const std::array<std::uint8_t, 4> layerRelease{{0x35, 0, 0, 0}};
    const std::array<std::uint8_t, 16> partRelease{{
        0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    }};

    Swp00ScheduledMidiEvent performanceOn{};
    performanceOn.type = Swp00MidiEventType::NoteOn;
    performanceOn.absoluteFrame = 4;
    performanceOn.midiChannel = 0;
    performanceOn.note = 60;
    performanceOn.value = 100;
    performanceOn.releaseSpeedByLayer = layerRelease;
    performanceOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOn));

    Swp00ScheduledMidiEvent bend{};
    bend.type = Swp00MidiEventType::PitchBend;
    bend.absoluteFrame = 6;
    bend.midiChannel = 0;
    bend.valueLsb = 0x7f;
    bend.value = 0x7f;
    bend.releaseSpeedByLayer = layerRelease;
    bend.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(bend));

    Swp00ScheduledMidiEvent sustainDown{};
    sustainDown.type = Swp00MidiEventType::SustainPedal;
    sustainDown.absoluteFrame = 8;
    sustainDown.midiChannel = 0;
    sustainDown.value = 127;
    sustainDown.releaseSpeedByLayer = layerRelease;
    sustainDown.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(sustainDown));

    Swp00ScheduledMidiEvent switchMulti{};
    switchMulti.type = Swp00MidiEventType::PanelControl;
    switchMulti.absoluteFrame = 12;
    switchMulti.panelControl = Swp00PanelControl::Mode;
    switchMulti.value = 1;
    assert(ingress.enqueue(switchMulti));

    Swp00ScheduledMidiEvent performanceOff{};
    performanceOff.type = Swp00MidiEventType::NoteOff;
    performanceOff.absoluteFrame = 14;
    performanceOff.midiChannel = 0;
    performanceOff.note = 60;
    performanceOff.releaseSpeedByLayer = layerRelease;
    performanceOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOff));

    Swp00ScheduledMidiEvent multiOn{};
    multiOn.type = Swp00MidiEventType::NoteOn;
    multiOn.absoluteFrame = 16;
    multiOn.midiChannel = 0;
    multiOn.note = 61;
    multiOn.value = 100;
    multiOn.releaseSpeedByLayer = layerRelease;
    multiOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOn));

    Swp00ScheduledMidiEvent multiOff{};
    multiOff.type = Swp00MidiEventType::NoteOff;
    multiOff.absoluteFrame = 18;
    multiOff.midiChannel = 0;
    multiOff.note = 61;
    multiOff.releaseSpeedByLayer = layerRelease;
    multiOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOff));

    Swp00ScheduledMidiEvent reset{};
    reset.type = Swp00MidiEventType::ControlChange;
    reset.absoluteFrame = 20;
    reset.midiChannel = 0;
    reset.controller = 121;
    reset.value = 0;
    reset.releaseSpeedByLayer = layerRelease;
    reset.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(reset));

    std::array<float, 24> left{};
    std::array<float, 24> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto firstBlock = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, audioTimeline, currentPerformance, multi,
        panel, 0, left.data(), right.data(), left.size(), true);

    const auto noHeldNotesAfterReset = dispatcher.heldNoteCount() == 0;
    const auto partHoldReset =
        multi.findPart(0)->liveControllers().hold1 == 0;
    const auto multiSostenutoReset =
        multi.findPart(0)->liveControllers().sostenuto == 0;

    // A new Multi note after CC121 must not inherit the previous Hold1 latch.
    Swp00ScheduledMidiEvent afterResetOn{};
    afterResetOn.type = Swp00MidiEventType::NoteOn;
    afterResetOn.absoluteFrame = 26;
    afterResetOn.midiChannel = 0;
    afterResetOn.note = 62;
    afterResetOn.value = 100;
    afterResetOn.releaseSpeedByLayer = layerRelease;
    afterResetOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(afterResetOn));

    Swp00ScheduledMidiEvent afterResetOff{};
    afterResetOff.type = Swp00MidiEventType::NoteOff;
    afterResetOff.absoluteFrame = 28;
    afterResetOff.midiChannel = 0;
    afterResetOff.note = 62;
    afterResetOff.releaseSpeedByLayer = layerRelease;
    afterResetOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(afterResetOff));

    Swp00ScheduledMidiEvent switchPerformance{};
    switchPerformance.type = Swp00MidiEventType::PanelControl;
    switchPerformance.absoluteFrame = 30;
    switchPerformance.panelControl = Swp00PanelControl::Mode;
    switchPerformance.value = 0;
    assert(ingress.enqueue(switchPerformance));

    Swp00ScheduledMidiEvent performanceAfterResetOn{};
    performanceAfterResetOn.type = Swp00MidiEventType::NoteOn;
    performanceAfterResetOn.absoluteFrame = 32;
    performanceAfterResetOn.midiChannel = 0;
    performanceAfterResetOn.note = 63;
    performanceAfterResetOn.value = 100;
    performanceAfterResetOn.releaseSpeedByLayer = layerRelease;
    performanceAfterResetOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceAfterResetOn));

    Swp00ScheduledMidiEvent performanceAfterResetOff{};
    performanceAfterResetOff.type = Swp00MidiEventType::NoteOff;
    performanceAfterResetOff.absoluteFrame = 36;
    performanceAfterResetOff.midiChannel = 0;
    performanceAfterResetOff.note = 63;
    performanceAfterResetOff.releaseSpeedByLayer = layerRelease;
    performanceAfterResetOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceAfterResetOff));

    std::array<float, 16> secondLeft{};
    std::array<float, 16> secondRight{};
    const auto secondBlock = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, audioTimeline, currentPerformance, multi,
        panel, 24, secondLeft.data(), secondRight.data(), secondLeft.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(firstBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(firstBlock.eventsProcessed == 8);
    assert(firstBlock.ingressEventsTransferred == 8);
    assert(firstBlock.rejectedEvents == 0);
    assert(noHeldNotesAfterReset);
    assert(partHoldReset && multiSostenutoReset);
    assert(secondBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(secondBlock.eventsProcessed == 5);
    assert(secondBlock.ingressEventsTransferred == 5);
    assert(secondBlock.rejectedEvents == 0);
    assert(ingress.emptyApprox() && audioTimeline.empty());
    assert(dispatcher.heldNoteCount() == 0);
    assert(panel.audioMode() == Cs1xPanelMode::Performance);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertUnifiedOmniChannelModeMessagesAreAllNotesOff() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);
    addZone(voices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(6, 16));
    auto currentPerformance = performance();
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {1})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x04, {0x10})).applied());
    const auto originalReceiveChannel = multi.findPart(0)->receiveChannelRaw();

    Cs1xPanelBinding panel(currentPerformance, multi);
    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue audioTimeline;
    const std::array<std::uint8_t, 4> layerRelease{{0x35, 0, 0, 0}};
    const std::array<std::uint8_t, 16> partRelease{{
        0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    }};

    Swp00ScheduledMidiEvent performanceOn{};
    performanceOn.type = Swp00MidiEventType::NoteOn;
    performanceOn.absoluteFrame = 4;
    performanceOn.midiChannel = 0;
    performanceOn.note = 60;
    performanceOn.value = 100;
    performanceOn.releaseSpeedByLayer = layerRelease;
    performanceOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOn));

    Swp00ScheduledMidiEvent switchMulti{};
    switchMulti.type = Swp00MidiEventType::PanelControl;
    switchMulti.absoluteFrame = 6;
    switchMulti.panelControl = Swp00PanelControl::Mode;
    switchMulti.value = 1;
    assert(ingress.enqueue(switchMulti));

    Swp00ScheduledMidiEvent multiOn{};
    multiOn.type = Swp00MidiEventType::NoteOn;
    multiOn.absoluteFrame = 8;
    multiOn.midiChannel = 0;
    multiOn.note = 61;
    multiOn.value = 100;
    multiOn.releaseSpeedByLayer = layerRelease;
    multiOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOn));

    Swp00ScheduledMidiEvent sustainDown{};
    sustainDown.type = Swp00MidiEventType::SustainPedal;
    sustainDown.absoluteFrame = 10;
    sustainDown.midiChannel = 0;
    sustainDown.value = 127;
    sustainDown.releaseSpeedByLayer = layerRelease;
    sustainDown.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(sustainDown));

    Swp00ScheduledMidiEvent switchPerformance{};
    switchPerformance.type = Swp00MidiEventType::PanelControl;
    switchPerformance.absoluteFrame = 12;
    switchPerformance.panelControl = Swp00PanelControl::Mode;
    switchPerformance.value = 0;
    assert(ingress.enqueue(switchPerformance));

    Swp00ScheduledMidiEvent performanceOff{};
    performanceOff.type = Swp00MidiEventType::NoteOff;
    performanceOff.absoluteFrame = 14;
    performanceOff.midiChannel = 0;
    performanceOff.note = 60;
    performanceOff.releaseSpeedByLayer = layerRelease;
    performanceOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(performanceOff));

    Swp00ScheduledMidiEvent multiOff{};
    multiOff.type = Swp00MidiEventType::NoteOff;
    multiOff.absoluteFrame = 16;
    multiOff.midiChannel = 0;
    multiOff.note = 61;
    multiOff.releaseSpeedByLayer = layerRelease;
    multiOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(multiOff));

    Swp00ScheduledMidiEvent omniOff{};
    omniOff.type = Swp00MidiEventType::ControlChange;
    omniOff.absoluteFrame = 18;
    omniOff.midiChannel = 0;
    omniOff.controller = 124;
    omniOff.value = 0;
    omniOff.releaseSpeedByLayer = layerRelease;
    omniOff.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(omniOff));

    Swp00ScheduledMidiEvent omniOn{};
    omniOn.type = Swp00MidiEventType::ControlChange;
    omniOn.absoluteFrame = 20;
    omniOn.midiChannel = 0;
    omniOn.controller = 125;
    omniOn.value = 0;
    omniOn.releaseSpeedByLayer = layerRelease;
    omniOn.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(omniOn));

    Swp00ScheduledMidiEvent sustainUp{};
    sustainUp.type = Swp00MidiEventType::SustainPedal;
    sustainUp.absoluteFrame = 22;
    sustainUp.midiChannel = 0;
    sustainUp.value = 0;
    sustainUp.releaseSpeedByLayer = layerRelease;
    sustainUp.releaseSpeedByPart = partRelease;
    assert(ingress.enqueue(sustainUp));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto rendered = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, audioTimeline, currentPerformance, multi,
        panel, 0, left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.eventsProcessed == 10);
    assert(rendered.ingressEventsTransferred == 10);
    assert(rendered.rejectedEvents == 0);
    assert(dispatcher.heldNoteCount() == 0);
    assert(multi.findPart(0)->receiveChannelRaw() == originalReceiveChannel);
    assert(ingress.emptyApprox() && audioTimeline.empty());
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertModeAwareProgramChangeDoesNotMutateInactiveEngine() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    Awm2VoiceMap voices;
    Swp00 swp;
    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(2, 16));

    auto currentPerformance = performance();
    MultiModeState multi;
    assert(multi.applyXgParameterChange(xgPart(0, 0x01, {63})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x02, {0})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x03, {0})).applied());
    const auto originalBankMsb = multi.findPart(0)->bankMsb();
    const auto originalBankLsb = multi.findPart(0)->bankLsb();
    const auto originalProgram = multi.findPart(0)->programNumberRaw();

    Cs1xPanelBinding panel(currentPerformance, multi);
    Swp00MidiEventSpscQueue ingress;
    Swp00MidiEventQueue timeline;

    const auto enqueueControl = [&](std::uint64_t frame,
                                    std::uint8_t controller,
                                    std::uint8_t value) {
        Swp00ScheduledMidiEvent event{};
        event.type = Swp00MidiEventType::ControlChange;
        event.absoluteFrame = frame;
        event.midiChannel = 0;
        event.controller = controller;
        event.value = value;
        return ingress.enqueue(event);
    };
    assert(enqueueControl(2, 0, 63));
    assert(enqueueControl(4, 32, 64));
    Swp00ScheduledMidiEvent performanceProgram{};
    performanceProgram.type = Swp00MidiEventType::ProgramChange;
    performanceProgram.absoluteFrame = 6;
    performanceProgram.midiChannel = 0;
    performanceProgram.value = 5;
    assert(ingress.enqueue(performanceProgram));

    std::array<float, 16> left{};
    std::array<float, 16> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto performanceBlock = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, timeline, currentPerformance, multi,
        panel, 0, left.data(), right.data(), left.size(), true);
    const bool hiddenMultiUnchanged =
        multi.findPart(0)->bankMsb() == originalBankMsb &&
        multi.findPart(0)->bankLsb() == originalBankLsb &&
        multi.findPart(0)->programNumberRaw() == originalProgram;

    Swp00ScheduledMidiEvent switchMulti{};
    switchMulti.type = Swp00MidiEventType::PanelControl;
    switchMulti.absoluteFrame = 16;
    switchMulti.panelControl = Swp00PanelControl::Mode;
    switchMulti.value = 1;
    assert(ingress.enqueue(switchMulti));
    assert(enqueueControl(18, 0, 0));
    assert(enqueueControl(19, 32, 0));
    Swp00ScheduledMidiEvent multiProgram{};
    multiProgram.type = Swp00MidiEventType::ProgramChange;
    multiProgram.absoluteFrame = 20;
    multiProgram.midiChannel = 0;
    multiProgram.value = 4;
    assert(ingress.enqueue(multiProgram));

    const auto multiBlock = renderSwp00RealtimePanelModeBlock(
        swp, dispatcher, ingress, timeline, currentPerformance, multi,
        panel, 16, left.data(), right.data(), left.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(performanceBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(performanceBlock.eventsProcessed == 3);
    assert(performanceBlock.ingressEventsTransferred == 3);
    assert(performanceBlock.rejectedEvents == 3);
    assert(hiddenMultiUnchanged);
    assert(multiBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(multiBlock.eventsProcessed == 4);
    assert(multiBlock.ingressEventsTransferred == 4);
    assert(multiBlock.rejectedEvents == 0);
    assert(panel.audioMode() == Cs1xPanelMode::Multi);
    assert(multi.findPart(0)->bankMsb() == 0);
    assert(multi.findPart(0)->bankLsb() == 0);
    assert(multi.findPart(0)->programNumberRaw() == 4);
    assert(ingress.emptyApprox() && timeline.empty());
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertPreparedMegEffectApplyHasNoHeapAllocations() {
    MultiModeState multi;
    Swp00MegEffectCalibration calibration;
    Swp00MegEffectImage image;
    image.control = 0x80;
    for (std::size_t i = 0; i < image.offsetBytes.size(); ++i)
        image.offsetBytes[i] = static_cast<std::uint8_t>(i * 3U);
    for (std::size_t i = 0; i < image.constantBytes.size(); ++i)
        image.constantBytes[i] = static_cast<std::uint8_t>(i * 5U);

    std::string setupError;
    assert(calibration.addProfile(
        multi.effect1(), image, WaveMapEvidence::DumpVerified,
        "synthetic MEG register image for bounded-write test", &setupError));
    assert(setupError.empty());

    Swp00MegEffectCalibration emptyCalibration;
    Swp00 swp;
    FixedString<255> boundedError;
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const bool missingProfileApplied =
        emptyCalibration.apply(multi.effect1(), swp, &boundedError);
    const bool matchedProfileApplied =
        calibration.apply(multi.effect1(), swp, &boundedError);
    trackHeapAllocations.store(false, std::memory_order_relaxed);

    assert(!missingProfileApplied);
    assert(matchedProfileApplied);
    assert(boundedError.empty());
    assert(swp.read_register(0x04) == image.control);
    assert(swp.read_register(0x180) == image.offsetBytes[0]);
    assert(swp.read_register(0x1ff) == image.offsetBytes.back());
    assert(swp.read_register(0x200) == image.constantBytes[0]);
    assert(swp.read_register(0x37f) == image.constantBytes.back());
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);
}

void assertSwp00RenderEffectsHaveNoHeapAllocations() {
    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);
    Awm2VoiceMap voices;
    addZone(voices, 1);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    // Seed the two global MEG output scaling coefficients used by the mixer.
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    assert(dispatcher.prepareRealtimeCapacity(2, 4));
    const auto currentPerformance = performance();
    Swp00NoteOnResult noteOn;
    dispatcher.noteOnInto(
        currentPerformance, 0, 60, 100, noteOn, true);
    assert(noteOn.status == Swp00NoteOnStatus::Started);

    constexpr std::array<std::uint8_t, 4> megModes{{0x00, 0x40, 0x80, 0xc0}};
    std::array<float, 32> left{};
    std::array<float, 32> right{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    for (const auto mode : megModes) {
        swp.write_register(0x04, mode);
        swp.render(left.data(), right.data(), left.size());
    }
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    Swp00NoteOffResult noteOff;
    const std::array<std::uint8_t, 4> release{{0x35, 0, 0, 0}};
    dispatcher.noteOffInto(0, 60, release, noteOff);
    assert(noteOff.status == Swp00NoteOffStatus::Released);
}
} // namespace

int main() {
    using namespace cs1x;

    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);

    Awm2VoiceMap voices;
    addZone(voices, 1);
    addZone(voices, 2);

    std::vector<std::uint8_t> rom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        rom[address] = static_cast<std::uint8_t>(sample & 0xff);
        rom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 swp;
    swp.set_wave_rom(std::move(rom));
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);
    Swp00MidiEventQueue queue;
    const std::array<std::uint8_t, 4> release{{0x35, 0, 0, 0}};

    Swp00ScheduledMidiEvent on{};
    on.type = Swp00MidiEventType::NoteOn;
    on.absoluteFrame = 8;
    on.midiChannel = 0;
    on.note = 60;
    on.value = 100;
    on.releaseSpeedByLayer = release;
    assert(queue.enqueue(on));

    Swp00ScheduledMidiEvent off{};
    off.type = Swp00MidiEventType::NoteOff;
    off.absoluteFrame = 24;
    off.midiChannel = 0;
    off.note = 60;
    off.releaseSpeedByLayer = release;
    assert(queue.enqueue(off));

    std::array<float, 32> left{};
    std::array<float, 32> right{};
    const auto rendered = renderSwp00MidiBlock(
        swp, dispatcher, queue, performance(), 0,
        left.data(), right.data(), left.size(), true);

    assert(rendered.status == Swp00MidiBlockStatus::Rendered);
    assert(rendered.outputFrames == 32);
    assert(rendered.eventsProcessed == 2);
    assert(rendered.lateEvents == 0);
    assert(rendered.rejectedEvents == 0);
    assert(queue.empty());
    assert(dispatcher.heldNoteCount() == 0);

    for (std::size_t i = 0; i < 8; ++i) {
        assert(left[i] == 0.0f);
        assert(right[i] == 0.0f);
    }
    float peakLeft = 0.0f;
    float peakRight = 0.0f;
    for (std::size_t i = 8; i < 24; ++i) {
        peakLeft = std::max(peakLeft, left[i] < 0.0f ? -left[i] : left[i]);
        peakRight = std::max(peakRight, right[i] < 0.0f ? -right[i] : right[i]);
    }
    assert(peakLeft > 0.001f && peakRight > 0.001f);

    // The panel-aware entry point applies the separate Master Output Volume
    // after the same sample-accurate render, without changing Part/Layer data.
    std::vector<std::uint8_t> panelRom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        panelRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        panelRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    Swp00 panelSwp;
    panelSwp.set_wave_rom(std::move(panelRom));
    panelSwp.write_register(0x200 + 0xbe * 2, 0x00);
    panelSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    panelSwp.write_register(0x200 + 0x01 * 2, 0x00);
    panelSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher panelDispatcher(panelSwp, voices, samples, bus);
    Swp00MidiEventQueue panelQueue;
    assert(panelQueue.enqueue(on));
    assert(panelQueue.enqueue(off));
    auto panelPerformance = performance();
    MultiModeState panelMulti;
    Cs1xPanelBinding panelBinding(panelPerformance, panelMulti);
    panelBinding.attachVoiceDispatcher(&panelDispatcher);
    assert(panelBinding.setKnob(Cs1xPanelKnob::OutputVolume, 63) ==
           Cs1xPanelStatus::Applied);

    std::array<float, 32> panelLeft{};
    std::array<float, 32> panelRight{};
    const auto panelRendered = renderSwp00PanelMidiBlock(
        panelSwp, panelDispatcher, panelQueue, panelPerformance, panelBinding,
        0, panelLeft.data(), panelRight.data(), panelLeft.size(), true);
    assert(panelRendered.status == Swp00MidiBlockStatus::Rendered);
    assert(panelRendered.eventsProcessed == 2);
    assert(panelQueue.empty());
    float panelPeakLeft = 0.0f;
    float panelPeakRight = 0.0f;
    for (std::size_t i = 8; i < 24; ++i) {
        panelPeakLeft = std::max(panelPeakLeft,
            panelLeft[i] < 0.0f ? -panelLeft[i] : panelLeft[i]);
        panelPeakRight = std::max(panelPeakRight,
            panelRight[i] < 0.0f ? -panelRight[i] : panelRight[i]);
    }
    const float expectedOutputGain = 63.0f / 127.0f;
    assert(std::abs(panelPeakLeft - peakLeft * expectedOutputGain) < 0.00001f);
    assert(std::abs(panelPeakRight - peakRight * expectedOutputGain) < 0.00001f);

    Swp00EnvelopeStatus envelope{};
    std::string error;
    assert(readSwp00VoiceEnvelopeStatus(swp, 0, envelope, &error));
    assert(envelope.mode == 2);

    // Multi Mode uses the same frame queue but its 16-Part dispatcher. Pitch
    // Bend/Channel AT/Key AT arrive at distinct frames and update the active
    // SWP00 pitch word at each event boundary.
    std::vector<std::uint8_t> multiRom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        const auto address = i * 2;
        multiRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        multiRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }

    Swp00 multiSwp;
    multiSwp.set_wave_rom(std::move(multiRom));
    multiSwp.write_register(0x200 + 0xbe * 2, 0x00);
    multiSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    multiSwp.write_register(0x200 + 0x01 * 2, 0x00);
    multiSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);

    Swp00VoiceDispatcher multiDispatcher(multiSwp, voices, samples, bus);
    Swp00MidiEventQueue multiQueue;
    MultiModeState multi;
    Swp00MultiPartMixerCalibration frameMixerCalibration;
    std::array<std::uint8_t, 128> frameVolumeCurve{};
    std::array<std::uint8_t, 128> framePanCurve{};
    for (std::size_t value = 0; value < 128; ++value) {
        frameVolumeCurve[value] = static_cast<std::uint8_t>(255U - value);
        framePanCurve[value] = static_cast<std::uint8_t>(value ^ 0x35U);
    }
    std::string frameMixerError;
    assert(frameMixerCalibration.setCurve(
        Swp00MixerParameter::Volume, frameVolumeCurve,
        WaveMapEvidence::DumpVerified,
        "synthetic frame-render test Volume curve; not authentic CS1x data",
        &frameMixerError));
    assert(frameMixerCalibration.setCurve(
        Swp00MixerParameter::Pan, framePanCurve,
        WaveMapEvidence::DumpVerified,
        "synthetic frame-render test Pan curve; not authentic CS1x data",
        &frameMixerError));
    multiDispatcher.setMultiPartMixerCalibration(&frameMixerCalibration);
    assert(multi.applyXgParameterChange(xgPart(0, 0x4d, {0x41})).applied());
    assert(multi.applyXgParameterChange(xgPart(0, 0x53, {0x3f})).applied());
    SysExMessage effectSystemMode;
    effectSystemMode.bytes = {0xf0,0x43,0x10,0x4c,0x02,0x01,0x5a,0x01,0xf7};
    assert(multi.applyXgParameterChange(effectSystemMode).applied());

    std::array<std::uint8_t, 16> partRelease{};
    partRelease[0] = 0x35;

    Swp00ScheduledMidiEvent bankSelect{};
    bankSelect.type = Swp00MidiEventType::ControlChange;
    bankSelect.absoluteFrame = 2;
    bankSelect.midiChannel = 0;
    bankSelect.controller = 0;
    bankSelect.value = 63;
    assert(multiQueue.enqueue(bankSelect));

    Swp00ScheduledMidiEvent programSelect{};
    programSelect.type = Swp00MidiEventType::ProgramChange;
    programSelect.absoluteFrame = 4;
    programSelect.midiChannel = 0;
    programSelect.value = 1; // XG Program Change is zero-based; select Data List Program 2.
    assert(multiQueue.enqueue(programSelect));

    Swp00ScheduledMidiEvent partVolume{};
    partVolume.type = Swp00MidiEventType::ControlChange;
    partVolume.absoluteFrame = 6;
    partVolume.midiChannel = 0;
    partVolume.controller = 7;
    partVolume.value = 90;
    assert(multiQueue.enqueue(partVolume));

    Swp00ScheduledMidiEvent holdDown{};
    holdDown.type = Swp00MidiEventType::ControlChange;
    holdDown.absoluteFrame = 7;
    holdDown.midiChannel = 0;
    holdDown.controller = 64;
    holdDown.value = 127;
    holdDown.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(holdDown));

    Swp00ScheduledMidiEvent multiOn{};
    multiOn.type = Swp00MidiEventType::NoteOn;
    multiOn.absoluteFrame = 8;
    multiOn.midiChannel = 0;
    multiOn.note = 60;
    multiOn.value = 100;
    multiOn.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(multiOn));

    Swp00ScheduledMidiEvent sostenutoDown{};
    sostenutoDown.type = Swp00MidiEventType::ControlChange;
    sostenutoDown.absoluteFrame = 14;
    sostenutoDown.midiChannel = 0;
    sostenutoDown.controller = 66;
    sostenutoDown.value = 127;
    assert(multiQueue.enqueue(sostenutoDown));

    Swp00ScheduledMidiEvent liveVolume{};
    liveVolume.type = Swp00MidiEventType::ControlChange;
    liveVolume.absoluteFrame = 12;
    liveVolume.midiChannel = 0;
    liveVolume.controller = 7;
    liveVolume.value = 77;
    liveVolume.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(liveVolume));

    Swp00ScheduledMidiEvent livePan{};
    livePan.type = Swp00MidiEventType::ControlChange;
    livePan.absoluteFrame = 13;
    livePan.midiChannel = 0;
    livePan.controller = 10;
    livePan.value = 33;
    livePan.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(livePan));

    Swp00ScheduledMidiEvent pitchBend{};
    pitchBend.type = Swp00MidiEventType::PitchBend;
    pitchBend.absoluteFrame = 16;
    pitchBend.midiChannel = 0;
    pitchBend.valueLsb = 0x7f;
    pitchBend.value = 0x7f;
    assert(multiQueue.enqueue(pitchBend));

    Swp00ScheduledMidiEvent reverbDepth{};
    reverbDepth.type = Swp00MidiEventType::ControlChange;
    reverbDepth.absoluteFrame = 17;
    reverbDepth.midiChannel = 0;
    reverbDepth.controller = 91;
    reverbDepth.value = 45;
    assert(multiQueue.enqueue(reverbDepth));

    Swp00ScheduledMidiEvent chorusDepth{};
    chorusDepth.type = Swp00MidiEventType::ControlChange;
    chorusDepth.absoluteFrame = 18;
    chorusDepth.midiChannel = 0;
    chorusDepth.controller = 93;
    chorusDepth.value = 56;
    assert(multiQueue.enqueue(chorusDepth));

    Swp00ScheduledMidiEvent variationDepth{};
    variationDepth.type = Swp00MidiEventType::ControlChange;
    variationDepth.absoluteFrame = 19;
    variationDepth.midiChannel = 0;
    variationDepth.controller = 94;
    variationDepth.value = 67;
    assert(multiQueue.enqueue(variationDepth));

    Swp00ScheduledMidiEvent channelAt{};
    channelAt.type = Swp00MidiEventType::ChannelAftertouch;
    channelAt.absoluteFrame = 20;
    channelAt.midiChannel = 0;
    channelAt.value = 127;
    assert(multiQueue.enqueue(channelAt));

    Swp00ScheduledMidiEvent footController{};
    footController.type = Swp00MidiEventType::ControlChange;
    footController.absoluteFrame = 21;
    footController.midiChannel = 0;
    footController.controller = 16; // CS1x Foot Controller
    footController.value = 67;
    assert(multiQueue.enqueue(footController));

    Swp00ScheduledMidiEvent portamentoTime{};
    portamentoTime.type = Swp00MidiEventType::ControlChange;
    portamentoTime.absoluteFrame = 21;
    portamentoTime.midiChannel = 0;
    portamentoTime.controller = 5;
    portamentoTime.value = 45;
    assert(multiQueue.enqueue(portamentoTime));

    Swp00ScheduledMidiEvent keyAt{};
    keyAt.type = Swp00MidiEventType::KeyAftertouch;
    keyAt.absoluteFrame = 22;
    keyAt.midiChannel = 0;
    keyAt.note = 60;
    keyAt.value = 127;
    assert(multiQueue.enqueue(keyAt));

    Swp00ScheduledMidiEvent resetControllers{};
    resetControllers.type = Swp00MidiEventType::ControlChange;
    resetControllers.absoluteFrame = 23;
    resetControllers.midiChannel = 0;
    resetControllers.controller = 121;
    resetControllers.value = 0;
    assert(multiQueue.enqueue(resetControllers));

    Swp00ScheduledMidiEvent multiOff{};
    multiOff.type = Swp00MidiEventType::NoteOff;
    multiOff.absoluteFrame = 24;
    multiOff.midiChannel = 0;
    multiOff.note = 60;
    multiOff.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(multiOff));

    Swp00ScheduledMidiEvent holdUp{};
    holdUp.type = Swp00MidiEventType::SustainPedal;
    holdUp.absoluteFrame = 26;
    holdUp.midiChannel = 0;
    holdUp.value = 0;
    holdUp.releaseSpeedByPart = partRelease;
    assert(multiQueue.enqueue(holdUp));

    Swp00ScheduledMidiEvent sostenutoUp{};
    sostenutoUp.type = Swp00MidiEventType::ControlChange;
    sostenutoUp.absoluteFrame = 28;
    sostenutoUp.midiChannel = 0;
    sostenutoUp.controller = 66;
    sostenutoUp.value = 0;
    assert(multiQueue.enqueue(sostenutoUp));

    std::array<float, 32> multiLeft{};
    std::array<float, 32> multiRight{};
    DecodedPerformance unusedPerformanceForMultiPanel{};
    Cs1xPanelBinding multiPanelBinding(unusedPerformanceForMultiPanel, multi);
    multiPanelBinding.setMode(Cs1xPanelMode::Multi);
    multiPanelBinding.attachVoiceDispatcher(&multiDispatcher);
    assert(multiPanelBinding.setKnob(Cs1xPanelKnob::OutputVolume, 80) ==
           Cs1xPanelStatus::Applied);
    assert(multiPanelBinding.queuePanelControl(
        multiQueue, 30, "attack", 88));
    const auto multiRendered = renderSwp00PanelMultiPartMidiBlock(
        multiSwp, multiDispatcher, multiQueue, multi, multiPanelBinding, 0,
        multiLeft.data(), multiRight.data(), multiLeft.size(), true);
    assert(multiRendered.status == Swp00MidiBlockStatus::Rendered);
    assert(multiRendered.outputFrames == 32);
    assert(multiRendered.eventsProcessed == 21);
    assert(multiRendered.lateEvents == 0);
    assert(multiRendered.rejectedEvents == 0);
    assert(multiQueue.empty());
    assert(multiDispatcher.heldNoteCount() == 0);
    assert(multi.findPart(0)->bankMsb() == 63);
    assert(multi.findPart(0)->programNumberOneBased() == 2);
    assert(multi.findPart(0)->volume() == 77);
    assert(multi.findPart(0)->raw()[0x1a] == 88); // Queued Panel Attack.
    assert(multi.findPart(0)->panRaw() == 33);
    assert(multi.findPart(0)->raw()[0x13] == 45); // CC91 Reverb Depth
    assert(multi.findPart(0)->raw()[0x12] == 56); // CC93 Chorus Depth
    assert(multi.findPart(0)->raw()[0x14] == 67); // CC94 System Variation Depth
    assert(multi.findPart(0)->liveControllers().hold1 == 0);
    assert(multi.findPart(0)->liveControllers().sostenuto == 0);
    assert(multi.findPart(0)->liveControllers().pitchBend == 8192);
    assert(multi.findPart(0)->liveControllers().channelAftertouch == 0);
    assert(multi.findPart(0)->liveControllers().keyAftertouch[60] == 0);
    assert(multi.findPart(0)->liveControllers().footController == 67);
    assert(multi.findPart(0)->liveControllers().portamentoTime == 45);

    const auto basePitch = transposeSwp00PitchWord(0x0f00, 0, 0);
    assert(basePitch);
    const auto expectedFinalPitch = *basePitch; // CC121 centered Bend and Aftertouch
    const auto pitchHigh = multiSwp.read_register(channelRegister(0x34, 0));
    const auto pitchLow = multiSwp.read_register(channelRegister(0x35, 0));
    const auto actualPitch = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(pitchHigh) << 8U) | pitchLow);
    assert(actualPitch == expectedFinalPitch);
    assert(multiSwp.read_register(channelRegister(0x2e, 0)) ==
           frameVolumeCurve[77]);
    assert(multiSwp.read_register(channelRegister(0x2f, 0)) ==
           framePanCurve[33]);

    // CC120 All Sound Off is not the release-based CC123 path. It
    // immediately terminates the SWP00 envelope, preserves the key group,
    // frees the channel, and prevents a stale old Note Off from touching a
    // newly allocated voice that reuses the same SWP00 channel.
    Swp00 allSoundOffSwp;
    std::vector<std::uint8_t> allSoundOffRom(256, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        allSoundOffRom[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        allSoundOffRom[i * 2 + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    allSoundOffSwp.set_wave_rom(std::move(allSoundOffRom));
    allSoundOffSwp.write_register(0x200 + 0xbe * 2, 0x00);
    allSoundOffSwp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    allSoundOffSwp.write_register(0x200 + 0x01 * 2, 0x00);
    allSoundOffSwp.write_register(0x200 + 0x01 * 2 + 1, 0x80);
    Swp00VoiceDispatcher allSoundOffDispatcher(
        allSoundOffSwp, voices, samples, bus);
    Swp00MidiEventQueue allSoundOffQueue;
    MultiModeState allSoundOffMulti;
    assert(allSoundOffMulti.applyXgParameterChange(
        xgPart(0, 0x01, {63})).applied()); // Bank MSB for test zone
    assert(allSoundOffMulti.applyXgParameterChange(
        xgPart(0, 0x33, {0x00})).applied()); // CC120 bypasses Rcv CC
    const auto allSoundOffNote = allSoundOffDispatcher.noteOnMultiPart(
        allSoundOffMulti, 0, 60, 100, true);
    assert(allSoundOffNote.status == Swp00NoteOnStatus::Started);
    const auto allSoundOffChannel = allSoundOffNote.layers[0].channel;
    assert(allSoundOffDispatcher.heldNoteCount() == 1);
    Swp00EnvelopeStatus beforeAllSoundOff{};
    assert(readSwp00VoiceEnvelopeStatus(
        allSoundOffSwp, allSoundOffChannel, beforeAllSoundOff));
    assert(beforeAllSoundOff.active);

    Swp00ScheduledMidiEvent cc120{};
    cc120.type = Swp00MidiEventType::ControlChange;
    cc120.absoluteFrame = 0;
    cc120.midiChannel = 0;
    cc120.controller = 120;
    cc120.value = 0;
    cc120.releaseSpeedByPart = partRelease;
    assert(allSoundOffQueue.enqueue(cc120));
    std::array<float, 1> soundOffLeft{};
    std::array<float, 1> soundOffRight{};
    const auto soundOffRendered = renderSwp00MultiPartMidiBlock(
        allSoundOffSwp, allSoundOffDispatcher, allSoundOffQueue,
        allSoundOffMulti, 0, soundOffLeft.data(), soundOffRight.data(), 1, true);
    assert(soundOffRendered.status == Swp00MidiBlockStatus::Rendered);
    assert(soundOffRendered.eventsProcessed == 1);
    assert(soundOffRendered.rejectedEvents == 0);
    assert(allSoundOffDispatcher.heldNoteCount() == 1); // key state remains
    Swp00EnvelopeStatus silencedEnvelope{};
    assert(readSwp00VoiceEnvelopeStatus(
        allSoundOffSwp, allSoundOffChannel, silencedEnvelope));
    assert(!silencedEnvelope.active);
    assert(silencedEnvelope.mode == 3); // Immediate DECAY_DONE, no Release ramp.

    // The silent channel can be reused. The old key group is retained until
    // its Note Off, but its stale voice lease is detached before Key On.
    const auto reusedVoice = allSoundOffDispatcher.noteOnMultiPart(
        allSoundOffMulti, 0, 61, 100, true);
    assert(reusedVoice.status == Swp00NoteOnStatus::Started);
    assert(reusedVoice.layers[0].channel == allSoundOffChannel);
    Swp00EnvelopeStatus reusedEnvelope{};
    assert(readSwp00VoiceEnvelopeStatus(
        allSoundOffSwp, allSoundOffChannel, reusedEnvelope));
    assert(reusedEnvelope.active);
    const auto oldKeyOff = allSoundOffDispatcher.noteOffMultiPart(
        0, 60, partRelease);
    assert(oldKeyOff.status == Swp00NoteOffStatus::Released);
    assert(oldKeyOff.releasedVoiceCount == 0);
    assert(readSwp00VoiceEnvelopeStatus(
        allSoundOffSwp, allSoundOffChannel, reusedEnvelope));
    assert(reusedEnvelope.active); // Old Note Off cannot release the new key.
    assert(allSoundOffDispatcher.noteOffMultiPart(
        0, 61, partRelease).releasedVoiceCount == 1);

    // Non-zero CC120 data is rejected and leaves the currently sounding voice.
    const auto invalidSoundOffNote = allSoundOffDispatcher.noteOnMultiPart(
        allSoundOffMulti, 0, 62, 100, true);
    assert(invalidSoundOffNote.status == Swp00NoteOnStatus::Started);
    Swp00ScheduledMidiEvent invalidCc120 = cc120;
    invalidCc120.absoluteFrame = 0;
    invalidCc120.value = 1;
    assert(allSoundOffQueue.enqueue(invalidCc120));
    std::array<float, 1> invalidSoundOffLeft{};
    std::array<float, 1> invalidSoundOffRight{};
    const auto invalidSoundOffRendered = renderSwp00MultiPartMidiBlock(
        allSoundOffSwp, allSoundOffDispatcher, allSoundOffQueue,
        allSoundOffMulti, 0, invalidSoundOffLeft.data(),
        invalidSoundOffRight.data(), 1, true);
    assert(invalidSoundOffRendered.rejectedEvents == 1);
    assert(allSoundOffDispatcher.heldNoteCount() == 1);
    assert(readSwp00VoiceEnvelopeStatus(
        allSoundOffSwp, invalidSoundOffNote.layers[0].channel, reusedEnvelope));
    assert(reusedEnvelope.active);
    assert(allSoundOffDispatcher.noteOffMultiPart(
        0, 62, partRelease).releasedVoiceCount == 1);

    // CS1x Mono/Poly commands perform immediate All Sounds Off and
    // set the matching Part's Mono/Poly Data List parameter. They bypass
    // ordinary Rcv Control Change and preserve the remembered MIDI key group.
    for (const auto modeCase : {
             std::array<std::uint8_t, 3>{{126, 16, 0}},
             std::array<std::uint8_t, 3>{{127, 0, 1}}}) {
        Swp00 modeSwp;
        Swp00VoiceDispatcher modeDispatcher(modeSwp, voices, samples, bus);
        Swp00MidiEventQueue modeQueue;
        MultiModeState modeMulti;
        assert(modeMulti.applyXgParameterChange(
            xgPart(0, 0x01, {63})).applied());
        assert(modeMulti.applyXgParameterChange(
            xgPart(0, 0x02, {0})).applied());
        assert(modeMulti.applyXgParameterChange(
            xgPart(0, 0x33, {0x00})).applied()); // Channel Mode bypasses Rcv CC

        const auto modeNote = modeDispatcher.noteOnMultiPart(
            modeMulti, 0, 60, 90, true);
        assert(modeNote.status == Swp00NoteOnStatus::Started);
        const auto modeChannel = modeNote.layers[0].channel;

        Swp00ScheduledMidiEvent modeEvent{};
        modeEvent.type = Swp00MidiEventType::ControlChange;
        modeEvent.absoluteFrame = 0;
        modeEvent.midiChannel = 0;
        modeEvent.controller = modeCase[0];
        modeEvent.value = modeCase[1];
        modeEvent.releaseSpeedByPart = partRelease;
        assert(modeQueue.enqueue(modeEvent));

        std::array<float, 1> modeLeft{};
        std::array<float, 1> modeRight{};
        const auto modeRendered = renderSwp00MultiPartMidiBlock(
            modeSwp, modeDispatcher, modeQueue, modeMulti, 0,
            modeLeft.data(), modeRight.data(), 1, true);
        assert(modeRendered.status == Swp00MidiBlockStatus::Rendered);
        assert(modeRendered.eventsProcessed == 1);
        assert(modeRendered.rejectedEvents == 0);
        assert(modeQueue.empty());
        assert(modeDispatcher.heldNoteCount() == 1);

        const auto* modePart = modeMulti.findPart(0);
        assert(modePart != nullptr);
        assert(modePart->monoPolyRaw() == modeCase[2]);
        assert(modePart->isMonoMode() == (modeCase[2] == 0));

        Swp00EnvelopeStatus modeEnvelope{};
        assert(readSwp00VoiceEnvelopeStatus(modeSwp, modeChannel, modeEnvelope));
        assert(!modeEnvelope.active);
        assert(modeEnvelope.mode == 3); // same immediate silence as CC120

        // The original key-off consumes the retained MIDI key group but
        // cannot run a Release write against the already-silenced SWP00 slot.
        const auto oldModeKeyOff = modeDispatcher.noteOffMultiPart(
            0, 60, partRelease);
        assert(oldModeKeyOff.releasedVoiceCount == 0);
        assert(modeDispatcher.heldNoteCount() == 0);
    }

    // Mono accepts 0..16; Poly accepts only data 00. Invalid commands do
    // not silence the current voice or change the Part's mode byte.
    Swp00 invalidMonoPolySwp;
    Swp00VoiceDispatcher invalidMonoPolyDispatcher(
        invalidMonoPolySwp, voices, samples, bus);
    Swp00MidiEventQueue invalidMonoPolyQueue;
    MultiModeState invalidMonoPolyMulti;
    assert(invalidMonoPolyMulti.applyXgParameterChange(
        xgPart(0, 0x01, {63})).applied());
    assert(invalidMonoPolyMulti.applyXgParameterChange(
        xgPart(0, 0x02, {0})).applied());
    const auto invalidMonoPolyVoice = invalidMonoPolyDispatcher.noteOnMultiPart(
        invalidMonoPolyMulti, 0, 61, 90, true);
    assert(invalidMonoPolyVoice.status == Swp00NoteOnStatus::Started);
    for (std::size_t index = 0; index < 2; ++index) {
        Swp00ScheduledMidiEvent invalidMonoPoly{};
        invalidMonoPoly.type = Swp00MidiEventType::ControlChange;
        invalidMonoPoly.absoluteFrame = index;
        invalidMonoPoly.midiChannel = 0;
        invalidMonoPoly.controller = index == 0 ? 126 : 127;
        invalidMonoPoly.value = index == 0 ? 17 : 1;
        invalidMonoPoly.releaseSpeedByPart = partRelease;
        assert(invalidMonoPolyQueue.enqueue(invalidMonoPoly));
    }
    std::array<float, 2> invalidMonoPolyLeft{};
    std::array<float, 2> invalidMonoPolyRight{};
    const auto invalidMonoPolyRendered = renderSwp00MultiPartMidiBlock(
        invalidMonoPolySwp, invalidMonoPolyDispatcher, invalidMonoPolyQueue,
        invalidMonoPolyMulti, 0, invalidMonoPolyLeft.data(), invalidMonoPolyRight.data(),
        2, true);
    assert(invalidMonoPolyRendered.eventsProcessed == 2);
    assert(invalidMonoPolyRendered.rejectedEvents == 2);
    assert(invalidMonoPolyDispatcher.heldNoteCount() == 1);
    assert(invalidMonoPolyMulti.findPart(0)->monoPolyRaw() == 0x01);
    Swp00EnvelopeStatus invalidMonoPolyEnvelope{};
    assert(readSwp00VoiceEnvelopeStatus(
        invalidMonoPolySwp, invalidMonoPolyVoice.layers[0].channel, invalidMonoPolyEnvelope));
    assert(invalidMonoPolyEnvelope.active);
    assert(invalidMonoPolyDispatcher.noteOffMultiPart(
        0, 61, partRelease).releasedVoiceCount == 1);

    // CS1x Channel Mode CC123/124/125 all release Multi Part notes,
    // even when the ordinary per-Part Rcv Control Change switch is disabled.
    // Use a fresh SWP00 pool for each code: released envelope tails correctly
    // keep owning channels and must not be ignored to make this test pass.
    for (const std::uint8_t controller : {std::uint8_t{123},
                                          std::uint8_t{124},
                                          std::uint8_t{125}}) {
        Swp00 channelModeSwp;
        Swp00VoiceDispatcher channelModeDispatcher(
            channelModeSwp, voices, samples, bus);
        Swp00MidiEventQueue channelModeQueue;
        MultiModeState channelModeMulti;
        assert(channelModeMulti.applyXgParameterChange(
            xgPart(0, 0x01, {63})).applied());
        assert(channelModeMulti.applyXgParameterChange(
            xgPart(0, 0x02, {0})).applied());
        assert(channelModeMulti.applyXgParameterChange(
            xgPart(0, 0x33, {0x00})).applied()); // Rcv Control Change off

        const auto modeNote = channelModeDispatcher.noteOnMultiPart(
            channelModeMulti, 0, 60, 90, true);
        assert(modeNote.status == Swp00NoteOnStatus::Started);
        const auto modeChannel = modeNote.layers[0].channel;

        Swp00ScheduledMidiEvent channelMode{};
        channelMode.type = Swp00MidiEventType::ControlChange;
        channelMode.absoluteFrame = 0;
        channelMode.midiChannel = 0;
        channelMode.controller = controller;
        channelMode.value = 0;
        channelMode.releaseSpeedByPart = partRelease;
        assert(channelModeQueue.enqueue(channelMode));

        std::array<float, 1> modeLeft{};
        std::array<float, 1> modeRight{};
        const auto modeRendered = renderSwp00MultiPartMidiBlock(
            channelModeSwp, channelModeDispatcher, channelModeQueue,
            channelModeMulti, 0, modeLeft.data(), modeRight.data(),
            modeLeft.size(), true);
        assert(modeRendered.status == Swp00MidiBlockStatus::Rendered);
        assert(modeRendered.eventsProcessed == 1);
        assert(modeRendered.rejectedEvents == 0);
        assert(channelModeQueue.empty());
        assert(channelModeDispatcher.heldNoteCount() == 0);
        Swp00EnvelopeStatus releasedMode{};
        assert(readSwp00VoiceEnvelopeStatus(
            channelModeSwp, modeChannel, releasedMode));
        assert(releasedMode.mode == 2); // Channel Mode note release enters Release.
    }

    // Channel Mode messages require the documented zero data byte. Invalid
    // values are rejected without discarding the active held-note group.
    Swp00 invalidModeSwp;
    Swp00VoiceDispatcher invalidModeDispatcher(
        invalidModeSwp, voices, samples, bus);
    Swp00MidiEventQueue invalidModeQueue;
    MultiModeState invalidModeMulti;
    assert(invalidModeMulti.applyXgParameterChange(
        xgPart(0, 0x01, {63})).applied());
    assert(invalidModeMulti.applyXgParameterChange(
        xgPart(0, 0x02, {0})).applied());
    assert(invalidModeMulti.applyXgParameterChange(
        xgPart(0, 0x33, {0x00})).applied());
    const auto invalidModeNote = invalidModeDispatcher.noteOnMultiPart(
        invalidModeMulti, 0, 60, 90, true);
    assert(invalidModeNote.status == Swp00NoteOnStatus::Started);
    Swp00ScheduledMidiEvent invalidChannelMode{};
    invalidChannelMode.type = Swp00MidiEventType::ControlChange;
    invalidChannelMode.absoluteFrame = 0;
    invalidChannelMode.midiChannel = 0;
    invalidChannelMode.controller = 123;
    invalidChannelMode.value = 1;
    invalidChannelMode.releaseSpeedByPart = partRelease;
    assert(invalidModeQueue.enqueue(invalidChannelMode));
    std::array<float, 1> invalidModeLeft{};
    std::array<float, 1> invalidModeRight{};
    const auto invalidModeRendered = renderSwp00MultiPartMidiBlock(
        invalidModeSwp, invalidModeDispatcher, invalidModeQueue,
        invalidModeMulti, 0, invalidModeLeft.data(), invalidModeRight.data(),
        1, true);
    assert(invalidModeRendered.rejectedEvents == 1);
    assert(invalidModeDispatcher.heldNoteCount() == 1);
    assert(invalidModeDispatcher.noteOffMultiPart(
        0, 60, partRelease).releasedVoiceCount == 1);
    assert(invalidModeDispatcher.heldNoteCount() == 0);

    // RPN/NRPN selectors and Data Entry remain ordered sample-accurate
    // Control Change events in the Multi renderer.
    Swp00 parameterSwp;
    Swp00VoiceDispatcher parameterDispatcher(parameterSwp, voices, samples, bus);
    Swp00MidiEventQueue parameterQueue;
    MultiModeState parameterMulti;
    const std::array<std::array<std::uint8_t, 2>, 20> parameterEvents{{
        {{101,0x00}}, {{100,0x00}}, {{6,10}}, {{96,0}}, {{97,0}},
        {{101,0x00}}, {{100,0x01}}, {{6,0x40}}, {{38,0x20}},
        {{101,0x00}}, {{100,0x02}}, {{6,0x42}},
        {{101,0x7f}}, {{100,0x7f}},
        {{99,0x01}}, {{98,0x20}}, {{6,0x50}},
        {{99,0x7f}}, {{98,0x7f}}, {{121,0}}
    }};
    for (std::size_t index = 0; index < parameterEvents.size(); ++index) {
        Swp00ScheduledMidiEvent parameterEvent{};
        parameterEvent.type = Swp00MidiEventType::ControlChange;
        parameterEvent.absoluteFrame = index;
        parameterEvent.midiChannel = 0;
        parameterEvent.controller = parameterEvents[index][0];
        parameterEvent.value = parameterEvents[index][1];
        parameterEvent.releaseSpeedByPart = partRelease;
        assert(parameterQueue.enqueue(parameterEvent));
    }

    std::array<float, 20> parameterLeft{};
    std::array<float, 20> parameterRight{};
    const auto parameterRendered = renderSwp00MultiPartMidiBlock(
        parameterSwp, parameterDispatcher, parameterQueue, parameterMulti,
        0, parameterLeft.data(), parameterRight.data(),
        parameterLeft.size(), true);
    assert(parameterRendered.status == Swp00MidiBlockStatus::Rendered);
    assert(parameterRendered.eventsProcessed == parameterEvents.size());
    assert(parameterRendered.rejectedEvents == 0);
    assert(parameterQueue.empty());
    assert(parameterMulti.findPart(0)->raw()[0x23] == 0x4a); // RPN PB Sens=10
    assert(parameterMulti.findPart(0)->raw()[0x18] == 0x50); // NRPN Filter Cutoff
    assert(parameterMulti.findPart(0)->rpnFineTuneDelta() == 0x20);
    assert(parameterMulti.findPart(0)->rpnCoarseTuneSemitones() == 2);
    assert(parameterMulti.findPart(0)->liveControllers().rpnMsb == 0x7f);
    assert(parameterMulti.findPart(0)->liveControllers().rpnLsb == 0x7f);
    assert(parameterMulti.findPart(0)->liveControllers().nrpnMsb == 0x7f);
    assert(parameterMulti.findPart(0)->liveControllers().nrpnLsb == 0x7f);

    // Full sample-accurate XG Portamento sequence: bank/program selection,
    // CC65 switch, CC5 time, CC84 source key, then two Note Ons. The second
    // note must begin at the source pitch and advance only as output frames
    // are rendered by the Multi block processor.
    auto glideSwp = std::make_unique<Swp00>();
    std::vector<std::uint8_t> glideRom(256, 0xff);
    for (std::size_t sampleIndex = 0; sampleIndex < 128; ++sampleIndex) {
        const std::int16_t sample = (sampleIndex & 8U) ? 12000 : -12000;
        const auto address = sampleIndex * 2;
        glideRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        glideRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    glideSwp->set_wave_rom(std::move(glideRom));
    Swp00VoiceDispatcher glideDispatcher(*glideSwp, voices, samples, bus);
    Swp00MidiEventQueue glideQueue;
    Swp00PortamentoCalibration glideCalibration;
    std::array<std::uint32_t, Swp00PortamentoCalibration::valueCount>
        glideFrames{};
    for (std::size_t value = 0; value < glideFrames.size(); ++value)
        glideFrames[value] = static_cast<std::uint32_t>(value * 10U);
    assert(glideCalibration.setFrameCurve(
        glideFrames, WaveMapEvidence::DumpVerified,
        "synthetic MIDI block timing fixture only"));
    glideDispatcher.setPortamentoCalibration(&glideCalibration);
    MultiModeState glideMulti;

    const auto enqueueGlideCc = [&](std::uint64_t frame,
                                    std::uint8_t controller,
                                    std::uint8_t value) {
        Swp00ScheduledMidiEvent event{};
        event.type = Swp00MidiEventType::ControlChange;
        event.absoluteFrame = frame;
        event.midiChannel = 0;
        event.controller = controller;
        event.value = value;
        event.releaseSpeedByPart = partRelease;
        assert(glideQueue.enqueue(event));
    };
    enqueueGlideCc(0, 0, 63); // XG Part Bank MSB
    Swp00ScheduledMidiEvent glideProgram{};
    glideProgram.type = Swp00MidiEventType::ProgramChange;
    glideProgram.absoluteFrame = 1;
    glideProgram.midiChannel = 0;
    glideProgram.value = 1; // Data List Program 2 (fixture zone 2)
    assert(glideQueue.enqueue(glideProgram));
    enqueueGlideCc(2, 65, 127); // Portamento On
    enqueueGlideCc(3, 5, 20);   // calibrated duration = 200 frames
    Swp00ScheduledMidiEvent glideSourceNote{};
    glideSourceNote.type = Swp00MidiEventType::NoteOn;
    glideSourceNote.absoluteFrame = 4;
    glideSourceNote.midiChannel = 0;
    glideSourceNote.note = 60;
    glideSourceNote.value = 100;
    glideSourceNote.releaseSpeedByPart = partRelease;
    assert(glideQueue.enqueue(glideSourceNote));
    enqueueGlideCc(5, 84, 60); // Source key for the next Note On
    Swp00ScheduledMidiEvent glideDestinationNote{};
    glideDestinationNote.type = Swp00MidiEventType::NoteOn;
    glideDestinationNote.absoluteFrame = 6;
    glideDestinationNote.midiChannel = 0;
    glideDestinationNote.note = 64;
    glideDestinationNote.value = 100;
    glideDestinationNote.releaseSpeedByPart = partRelease;
    assert(glideQueue.enqueue(glideDestinationNote));

    const auto readGlidePitch = [&glideSwp](std::uint8_t channel) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(glideSwp->read_register(
                channelRegister(0x34, channel))) << 8U) |
            glideSwp->read_register(channelRegister(0x35, channel)));
    };
    std::array<float, 100> glideLeftA{};
    std::array<float, 100> glideRightA{};
    const auto glideBlockA = renderSwp00MultiPartMidiBlock(
        *glideSwp, glideDispatcher, glideQueue, glideMulti, 0,
        glideLeftA.data(), glideRightA.data(), glideLeftA.size(), true);
    assert(glideBlockA.status == Swp00MidiBlockStatus::Rendered);
    assert(glideBlockA.eventsProcessed == 7);
    assert(glideBlockA.rejectedEvents == 0);
    assert(glideQueue.empty());
    assert(glideDispatcher.hasActiveMultiPartPortamento());
    assert(glideDispatcher.heldNoteCount() == 2);
    // Part 0's first and second Poly notes occupy channels 0 and 1.
    constexpr std::uint8_t glideDestinationChannel = 1;
    const auto glidePitchAtBoundary = readGlidePitch(glideDestinationChannel);
    const auto glideTargetWord = transposeSwp00PitchWord(0x0f00, 4, 0);
    assert(glideTargetWord);
    assert(glidePitchAtBoundary != 0x0f00);
    assert(glidePitchAtBoundary != *glideTargetWord);

    std::array<float, 106> glideLeftB{};
    std::array<float, 106> glideRightB{};
    const auto glideBlockB = renderSwp00MultiPartMidiBlock(
        *glideSwp, glideDispatcher, glideQueue, glideMulti, 100,
        glideLeftB.data(), glideRightB.data(), glideLeftB.size(), true);
    assert(glideBlockB.status == Swp00MidiBlockStatus::Rendered);
    assert(glideBlockB.eventsProcessed == 0);
    assert(!glideDispatcher.hasActiveMultiPartPortamento());
    assert(readGlidePitch(glideDestinationChannel) == *glideTargetWord);

    // Performance Pitch Bend uses the Yamaha Common Bend Pitch Control value.
    // The fixture uses +2 semitones (raw 0x42): the first note starts neutral,
    // the wheel bends it at frame 8, and a later note inherits the held wheel.
    auto bendSwp = std::make_unique<Swp00>();
    std::vector<std::uint8_t> bendRom(256, 0xff);
    for (std::size_t sampleIndex = 0; sampleIndex < 128; ++sampleIndex) {
        const std::int16_t sample = (sampleIndex & 8U) ? 12000 : -12000;
        const auto address = sampleIndex * 2;
        bendRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        bendRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    bendSwp->set_wave_rom(std::move(bendRom));
    bendSwp->write_register(0x200 + 0xbe * 2, 0x00);
    bendSwp->write_register(0x200 + 0xbe * 2 + 1, 0x80);
    bendSwp->write_register(0x200 + 0x01 * 2, 0x00);
    bendSwp->write_register(0x200 + 0x01 * 2 + 1, 0x80);
    Swp00VoiceDispatcher bendDispatcher(*bendSwp, voices, samples, bus);
    auto bendPerformance = performance();
    bendPerformance.common.pitchBendControl = 0x42;
    Swp00MidiEventQueue bendQueue;
    Swp00ScheduledMidiEvent bendOn{};
    bendOn.type = Swp00MidiEventType::NoteOn;
    bendOn.absoluteFrame = 0;
    bendOn.midiChannel = 0;
    bendOn.note = 60;
    bendOn.value = 100;
    bendOn.releaseSpeedByLayer = release;
    assert(bendQueue.enqueue(bendOn));
    Swp00ScheduledMidiEvent bendWheel{};
    bendWheel.type = Swp00MidiEventType::PitchBend;
    bendWheel.absoluteFrame = 8;
    bendWheel.midiChannel = 0;
    bendWheel.valueLsb = 127;
    bendWheel.value = 127;
    assert(bendQueue.enqueue(bendWheel));
    Swp00ScheduledMidiEvent bendOff{};
    bendOff.type = Swp00MidiEventType::NoteOff;
    bendOff.absoluteFrame = 24;
    bendOff.midiChannel = 0;
    bendOff.note = 60;
    bendOff.releaseSpeedByLayer = release;
    assert(bendQueue.enqueue(bendOff));
    std::array<float, 32> bendLeft{};
    std::array<float, 32> bendRight{};
    const auto bendBlock = renderSwp00MidiBlock(
        *bendSwp, bendDispatcher, bendQueue, bendPerformance, 0,
        bendLeft.data(), bendRight.data(), bendLeft.size(), true);
    assert(bendBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(bendBlock.eventsProcessed == 3);
    assert(bendBlock.rejectedEvents == 0);
    const auto readBendPitch = [&](std::uint8_t channel) {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(bendSwp->read_register(
                channelRegister(0x34, channel))) << 8U) |
            bendSwp->read_register(channelRegister(0x35, channel)));
    };
    const auto plusTwoSemitones =
        transposeSwp00PitchWordWithRpnTuning(0x0f00, 0, 0, 200);
    assert(plusTwoSemitones);
    assert(readBendPitch(0) == *plusTwoSemitones);

    // The stored wheel position also affects a note started after the event.
    const auto note64Base = transposeSwp00PitchWord(0x0f00, 4, 0);
    assert(note64Base);
    const auto note64Bent = transposeSwp00PitchWordWithRpnTuning(
        *note64Base, 0, 0, 200);
    assert(note64Bent);
    Swp00ScheduledMidiEvent bentNextNote = bendOn;
    bentNextNote.absoluteFrame = 32;
    bentNextNote.note = 64;
    assert(bendQueue.enqueue(bentNextNote));
    std::array<float, 1> bentNextLeft{};
    std::array<float, 1> bentNextRight{};
    const auto bentNextBlock = renderSwp00MidiBlock(
        *bendSwp, bendDispatcher, bendQueue, bendPerformance, 32,
        bentNextLeft.data(), bentNextRight.data(), 1, true);
    assert(bentNextBlock.eventsProcessed == 1);
    assert(bentNextBlock.rejectedEvents == 0);
    assert(readBendPitch(1) == *note64Bent);

    // Returning the wheel to centre updates the currently held note only.
    Swp00ScheduledMidiEvent bendCentre{};
    bendCentre.type = Swp00MidiEventType::PitchBend;
    bendCentre.absoluteFrame = 33;
    bendCentre.midiChannel = 0;
    bendCentre.valueLsb = 0;
    bendCentre.value = 64;
    assert(bendQueue.enqueue(bendCentre));
    std::array<float, 1> centreLeft{};
    std::array<float, 1> centreRight{};
    const auto centreBlock = renderSwp00MidiBlock(
        *bendSwp, bendDispatcher, bendQueue, bendPerformance, 33,
        centreLeft.data(), centreRight.data(), 1, true);
    assert(centreBlock.eventsProcessed == 1);
    assert(centreBlock.rejectedEvents == 0);
    assert(readBendPitch(1) == *note64Base);

    // Verify the full CS1x Pitch Bend endpoints, not only the +2 default.
    bendPerformance.common.pitchBendControl = 0x58; // +24 semitones.
    const auto fullUpExpected = transposeSwp00PitchWordWithRpnTuning(
        *note64Base, 0, 0, 2400);
    assert(fullUpExpected);
    const auto fullUp = bendDispatcher.dispatchPerformancePitchBend(
        bendPerformance, 0, 127, 127);
    assert(fullUp.accepted);
    assert(fullUp.bendCents == 2400);
    assert(fullUp.updatedVoiceCount == 1);
    assert(readBendPitch(1) == *fullUpExpected);

    bendPerformance.common.pitchBendControl = 0x28; // -24 semitones: inverted wheel direction.
    const auto fullDownExpected = transposeSwp00PitchWordWithRpnTuning(
        *note64Base, 0, 0, -2400);
    assert(fullDownExpected);
    const auto fullDown = bendDispatcher.dispatchPerformancePitchBend(
        bendPerformance, 0, 127, 127);
    assert(fullDown.accepted);
    assert(fullDown.bendCents == -2400);
    assert(fullDown.updatedVoiceCount == 1);
    assert(readBendPitch(1) == *fullDownExpected);

    // Invalid Common Bend Pitch Control values must not mutate wheel state.
    bendPerformance.common.pitchBendControl = 0x59;
    const auto invalidBendRange = bendDispatcher.dispatchPerformancePitchBend(
        bendPerformance, 0, 0, 0);
    assert(!invalidBendRange.accepted);
    assert(readBendPitch(1) == *fullDownExpected);

    // Producer-to-audio SPSC ingress bridge. Events are transferred into the
    // audio-owned sorted timeline and still reach the exact SWP00 sample frames.
    auto realtimeSwp = std::make_unique<Swp00>();
    std::vector<std::uint8_t> realtimeRom(256, 0xff);
    for (std::size_t sampleIndex = 0; sampleIndex < 128; ++sampleIndex) {
        const std::int16_t sample = (sampleIndex & 8U) ? 12000 : -12000;
        const auto address = sampleIndex * 2;
        realtimeRom[address] = static_cast<std::uint8_t>(sample & 0xff);
        realtimeRom[address + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    realtimeSwp->set_wave_rom(std::move(realtimeRom));
    realtimeSwp->write_register(0x200 + 0xbe * 2, 0x00);
    realtimeSwp->write_register(0x200 + 0xbe * 2 + 1, 0x80);
    realtimeSwp->write_register(0x200 + 0x01 * 2, 0x00);
    realtimeSwp->write_register(0x200 + 0x01 * 2 + 1, 0x80);
    Swp00VoiceDispatcher realtimeDispatcher(*realtimeSwp, voices, samples, bus);
    assert(realtimeDispatcher.prepareRealtimeCapacity(4, 4));
    Swp00MidiEventSpscQueue producerIngress;
    Swp00MidiEventQueue audioTimeline;

    Swp00ScheduledMidiEvent realtimeOn{};
    realtimeOn.type = Swp00MidiEventType::NoteOn;
    realtimeOn.absoluteFrame = 4;
    realtimeOn.midiChannel = 0;
    realtimeOn.note = 60;
    realtimeOn.value = 100;
    realtimeOn.releaseSpeedByLayer = release;
    assert(producerIngress.enqueue(realtimeOn));

    Swp00ScheduledMidiEvent realtimeOff{};
    realtimeOff.type = Swp00MidiEventType::NoteOff;
    realtimeOff.absoluteFrame = 20;
    realtimeOff.midiChannel = 0;
    realtimeOff.note = 60;
    realtimeOff.releaseSpeedByLayer = release;
    assert(producerIngress.enqueue(realtimeOff));

    auto realtimePerformance = performance();
    realtimePerformance.common.knobValues.fill(0x40);
    realtimePerformance.layers[0].ampEgAttackRaw = 0x40;
    realtimePerformance.layers[1].ampEgAttackRaw = 64;
    MultiModeState realtimePanelMulti;
    Cs1xPanelBinding realtimePanel(realtimePerformance, realtimePanelMulti);
    std::array<float, 32> realtimeLeft{};
    std::array<float, 32> realtimeRight{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto realtimeRendered = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, producerIngress, audioTimeline,
        realtimePerformance, realtimePanel, 0, realtimeLeft.data(),
        realtimeRight.data(), realtimeLeft.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    assert(realtimeRendered.status == Swp00MidiBlockStatus::Rendered);
    assert(realtimeRendered.ingressEventsTransferred == 2);
    assert(!realtimeRendered.ingressBackpressured);
    assert(realtimeRendered.eventsProcessed == 2);
    assert(realtimeRendered.rejectedEvents == 0);
    assert(producerIngress.emptyApprox());
    assert(audioTimeline.empty());
    float realtimePeak = 0.0f;
    for (std::size_t frame = 4; frame < 20; ++frame)
        realtimePeak = std::max(realtimePeak,
            realtimeLeft[frame] < 0.0f
                ? -realtimeLeft[frame] : realtimeLeft[frame]);
    assert(realtimePeak > 0.001f);
    assert(realtimeDispatcher.heldNoteCount() == 0);
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    // Timestamped panel edits are applied by the audio thread at the exact
    // event frame. Master Volume affects only samples after its boundary.
    realtimePanel.attachVoiceDispatcher(&realtimeDispatcher);
    assert(realtimePanel.masterVolume() == 127);
    assert(realtimePanel.queuePanelNote(
        producerIngress, 32, 60, true, 100, release, partRelease));
    assert(realtimePanel.queuePanelControl(
        producerIngress, 40, "attack", 80));
    assert(realtimePanel.queuePanelControl(
        producerIngress, 40, "master_volume", 0));
    assert(realtimePanel.queuePanelNote(
        producerIngress, 56, 60, false, 0, release, partRelease));
    std::array<float, 32> panelAutomationLeft{};
    std::array<float, 32> panelAutomationRight{};
    trackedHeapAllocationCount.store(0, std::memory_order_relaxed);
    trackHeapAllocations.store(true, std::memory_order_relaxed);
    const auto panelAutomation = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, producerIngress, audioTimeline,
        realtimePerformance, realtimePanel, 32, panelAutomationLeft.data(),
        panelAutomationRight.data(), panelAutomationLeft.size(), true);
    trackHeapAllocations.store(false, std::memory_order_relaxed);
    assert(panelAutomation.status == Swp00MidiBlockStatus::Rendered);
    assert(panelAutomation.ingressEventsTransferred == 4);
    assert(panelAutomation.eventsProcessed == 4);
    assert(panelAutomation.rejectedEvents == 0);
    float firstSegmentPeak = 0.0f;
    for (std::size_t frame = 0; frame < 8; ++frame)
        firstSegmentPeak = std::max(firstSegmentPeak,
            std::abs(panelAutomationLeft[frame]));
    assert(firstSegmentPeak > 0.001f);
    for (std::size_t frame = 8; frame < panelAutomationLeft.size(); ++frame) {
        assert(panelAutomationLeft[frame] == 0.0f);
        assert(panelAutomationRight[frame] == 0.0f);
    }
    assert(realtimePerformance.layers[0].ampEgAttackRaw == 80);
    assert(realtimePanel.masterVolume() == 0);
    assert(realtimeDispatcher.heldNoteCount() == 0);
    assert(producerIngress.emptyApprox());
    assert(audioTimeline.empty());
    assert(trackedHeapAllocationCount.load(std::memory_order_relaxed) == 0);

    // The CS1x Scene 1/2 buttons enable Mod Wheel scene morph. CC1 is
    // timestamped through the same MIDI queue and updates the decoded
    // Performance layer parameters at the event boundary.
    auto scenePerformance = performance();
    scenePerformance.common.knobValues.fill(64);
    scenePerformance.common.scene1.fill(32);
    scenePerformance.common.scene2.fill(96);
    scenePerformance.layers[0].ampEgAttackRaw = 64;
    MultiModeState sceneMulti;
    Cs1xPanelBinding scenePanel(scenePerformance, sceneMulti);
    scenePanel.attachVoiceDispatcher(&realtimeDispatcher);
    Swp00MidiEventSpscQueue sceneIngress;
    Swp00MidiEventQueue sceneTimeline;
    assert(scenePanel.queuePanelControl(sceneIngress, 64, "scene", 0));
    assert(scenePanel.queuePanelModulation(sceneIngress, 72, 96));
    std::array<float, 32> sceneLeft{};
    std::array<float, 32> sceneRight{};
    const auto sceneMorphBlock = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, sceneIngress, sceneTimeline,
        scenePerformance, scenePanel, 64, sceneLeft.data(), sceneRight.data(),
        sceneLeft.size(), true);
    assert(sceneMorphBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(sceneMorphBlock.eventsProcessed == 2);
    assert(sceneMorphBlock.rejectedEvents == 0);
    assert(sceneIngress.emptyApprox() && sceneTimeline.empty());
    const auto sceneSnapshot = scenePanel.snapshot();
    assert(sceneSnapshot.sceneLocked);
    assert(sceneSnapshot.activeScene == 0xfe);
    assert(sceneSnapshot.sceneMorphValue == 96);
    assert(sceneSnapshot.knobValues[0] > 64 &&
           sceneSnapshot.knobValues[0] < 96);
    assert(scenePerformance.layers[0].ampEgAttackRaw == 80);

    // Returning to Live clears the scene latch. CC1 is then explicitly
    // rejected until normal Performance Mod Wheel transfer curves exist;
    // it must not mutate the inactive XG Multi state.
    assert(scenePanel.queuePanelControl(sceneIngress, 96, "scene", 2));
    assert(scenePanel.queuePanelModulation(sceneIngress, 104, 80));
    std::array<float, 32> liveSceneLeft{};
    std::array<float, 32> liveSceneRight{};
    const auto liveSceneBlock = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, sceneIngress, sceneTimeline,
        scenePerformance, scenePanel, 96, liveSceneLeft.data(),
        liveSceneRight.data(), liveSceneLeft.size(), true);
    assert(liveSceneBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(liveSceneBlock.eventsProcessed == 2);
    assert(liveSceneBlock.rejectedEvents == 1);
    assert(!scenePanel.sceneLocked());
    assert(scenePerformance.layers[0].ampEgAttackRaw == 64);

    // Data List/Edit Matrix + Data Encoder must travel through the same
    // timestamped SPSC ingress used by UI/AU events, update the actual
    // decoded Performance bytes, and publish the exact LCD/edit snapshot.
    realtimePanel.attachVoiceDispatcher(&realtimeDispatcher);
    const auto lfoSpeedBeforeEdit = realtimePerformance.layers[0].lfoSpeedRaw;
    assert(realtimePanel.queuePanelControl(
        producerIngress, 112, "data_parameter", 30)); // LFO Speed
    assert(realtimePanel.queuePanelControl(
        producerIngress, 120, "data_encoder_up", 3));
    std::array<float, 32> dataEditorLeft{};
    std::array<float, 32> dataEditorRight{};
    const auto dataEditorBlock = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, producerIngress, audioTimeline,
        realtimePerformance, realtimePanel, 112, dataEditorLeft.data(),
        dataEditorRight.data(), dataEditorLeft.size(), true);
    assert(dataEditorBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(dataEditorBlock.ingressEventsTransferred == 2);
    assert(dataEditorBlock.eventsProcessed == 2);
    assert(dataEditorBlock.rejectedEvents == 0);
    assert(realtimePerformance.layers[0].lfoSpeedRaw ==
           static_cast<std::uint8_t>(lfoSpeedBeforeEdit + 3));
    auto dataEditorState = realtimePanel.editSnapshot();
    assert(dataEditorState.mode ==
           static_cast<std::uint8_t>(Cs1xPanelMode::Performance));
    assert(dataEditorState.selectedLayer == 0);
    assert(dataEditorState.parameterOffset == 30);
    assert(dataEditorState.parameterValue ==
           realtimePerformance.layers[0].lfoSpeedRaw);

    // Switching the selected layer, selecting AEG Attack and turning the
    // encoder down must update Layer 2 only and refresh the LCD owner/value.
    // Read the raw Data List byte through the edit snapshot: the current
    // Attack knob is +16, so realtimePerformance holds the effective voice
    // byte rather than the unmodulated raw value shown by the LCD.
    assert(realtimePanel.selectLayer(1));
    assert(realtimePanel.selectDataParameter(19) == Cs1xPanelStatus::Applied);
    const auto layerTwoRawAttackBefore = realtimePanel.editSnapshot().parameterValue;
    assert(realtimePanel.selectLayer(0));
    assert(realtimePanel.selectDataParameter(30) == Cs1xPanelStatus::Applied);
    assert(realtimePanel.queuePanelControl(
        producerIngress, 144, "layer", 1));
    assert(realtimePanel.queuePanelControl(
        producerIngress, 148, "data_parameter", 19));
    assert(realtimePanel.queuePanelControl(
        producerIngress, 152, "data_encoder_down", 2));
    std::array<float, 32> layerEditorLeft{};
    std::array<float, 32> layerEditorRight{};
    const auto layerEditorBlock = renderSwp00RealtimePanelMidiBlock(
        *realtimeSwp, realtimeDispatcher, producerIngress, audioTimeline,
        realtimePerformance, realtimePanel, 144, layerEditorLeft.data(),
        layerEditorRight.data(), layerEditorLeft.size(), true);
    assert(layerEditorBlock.status == Swp00MidiBlockStatus::Rendered);
    assert(layerEditorBlock.ingressEventsTransferred == 3);
    assert(layerEditorBlock.eventsProcessed == 3);
    assert(layerEditorBlock.rejectedEvents == 0);
    dataEditorState = realtimePanel.editSnapshot();
    assert(dataEditorState.selectedLayer == 1);
    assert(dataEditorState.parameterOffset == 19);
    assert(layerTwoRawAttackBefore == 64);
    assert(dataEditorState.parameterValue == 62);
    assert(realtimePerformance.layers[1].ampEgAttackRaw == 78);
    assert(realtimePerformance.layers[1].raw[19] == 62);
    assert(realtimePerformance.layers[0].ampEgAttackRaw == 80);

    // If the audio timeline is full, the consumer leaves the next ingress
    // packet untouched for a later block instead of dropping it.
    Swp00MidiEventSpscQueue backpressureIngress;
    Swp00MidiEventQueue fullAudioTimeline;
    Swp00ScheduledMidiEvent futureEvent{};
    futureEvent.type = Swp00MidiEventType::NoteOn;
    futureEvent.midiChannel = 0;
    futureEvent.note = 60;
    futureEvent.value = 100;
    for (std::size_t i = 0; i < Swp00MidiEventQueue::kCapacity; ++i) {
        futureEvent.absoluteFrame = 1000 + i;
        assert(fullAudioTimeline.enqueue(futureEvent));
    }
    futureEvent.absoluteFrame = 2000;
    assert(backpressureIngress.enqueue(futureEvent));
    std::array<float, 8> backpressureLeft{};
    std::array<float, 8> backpressureRight{};
    const auto backpressured = renderSwp00RealtimeMidiBlock(
        *realtimeSwp, realtimeDispatcher, backpressureIngress,
        fullAudioTimeline, performance(), 100, backpressureLeft.data(),
        backpressureRight.data(), backpressureLeft.size(), true);
    assert(backpressured.status == Swp00MidiBlockStatus::Rendered);
    assert(backpressured.ingressEventsTransferred == 0);
    assert(backpressured.ingressBackpressured);
    assert(backpressureIngress.sizeApprox() == 1);

    assertPreparedPerformanceBlockHasNoHeapAllocations();
    assertPreparedMultiBlockHasNoHeapAllocations();
    assertPreparedSpscPerformanceBlockHasNoHeapAllocations();
    assertPreparedSpscMultiBlockHasNoHeapAllocations();
    assertPreparedFourElementSpscMultiBlockHasNoHeapAllocations();
    assertPanelModeSwitchRoutesWithinOneAudioBlock();
    assertCrossModeNoteOffUsesGlobalFifo();
    assertUnifiedResetAllControllersClearsBothEngines();
    assertUnifiedOmniChannelModeMessagesAreAllNotesOff();
    assertModeAwareProgramChangeDoesNotMutateInactiveEngine();
    assertPreparedMegEffectApplyHasNoHeapAllocations();
    assertSwp00RenderEffectsHaveNoHeapAllocations();

    std::cout << "SWP00 MIDI block processor tests passed.\n";
    return 0;
}

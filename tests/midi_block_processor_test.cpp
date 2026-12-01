#include "cs1x/swp00_midi_block_processor.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace cs1x;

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

void addZone(Awm2VoiceMap& voices) {
    Awm2VoiceZone zone;
    zone.id = "midi-block-zone";
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = 1;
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
} // namespace

int main() {
    using namespace cs1x;

    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSample(samples, bus);

    Awm2VoiceMap voices;
    addZone(voices);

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

    Swp00EnvelopeStatus envelope{};
    std::string error;
    assert(readSwp00VoiceEnvelopeStatus(swp, 0, envelope, &error));
    assert(envelope.mode == 2);

    std::cout << "SWP00 MIDI block processor tests passed.\n";
    return 0;
}

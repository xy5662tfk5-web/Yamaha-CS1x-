#include "cs1x/swp00_audio_host.hpp"

#include <algorithm>
#include <atomic>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <thread>
#include <utility>
#include <vector>

namespace {
using namespace cs1x;

void addSyntheticSample(Awm2SampleMap& samples, Swp00WaveBusMap& bus) {
    std::string error;
    assert(bus.addWindow({
        WaveRomChip::WaveRom1_32Mbit, 0x000000, 0x000000,
        0x400000, WaveMapEvidence::Hypothesis,
        "synthetic audio-host fixture; not CS1x ROM wiring"
    }, &error));

    Awm2SampleRecord sample;
    sample.id = "host-test-sample";
    sample.name = "Synthetic PCM audio-host test";
    sample.dataAddress = 0;
    sample.encodedByteLength = 0x100;
    sample.loopAnchorAddress = 0x80;
    sample.preLoopSamples = 64;
    sample.loopSamples = 0;
    sample.format = Swp00SampleFormat::Pcm16;
    sample.formatControl = 0;
    sample.evidence = WaveMapEvidence::Hypothesis;
    sample.sourceNote = "test-only PCM fixture; not Yamaha sample data";
    assert(samples.add(sample, bus, true).valid());
}

void addSyntheticVoice(Awm2VoiceMap& voices) {
    Awm2VoiceZone zone;
    zone.id = "host-test-zone";
    zone.bankMsb = 63;
    zone.bankLsb = 0;
    zone.programNumber = 1;
    zone.keyLow = 0;
    zone.keyHigh = 127;
    zone.velocityLow = 1;
    zone.velocityHigh = 127;
    zone.rootKey = 60;
    zone.rootPitchWord = 0x0f00;
    zone.sampleId = "host-test-sample";
    zone.evidence = WaveMapEvidence::Hypothesis;
    zone.sourceNote = "test-only voice zone; not a recovered CS1x preset";

    Awm2VoiceControlBlock controls;
    controls.registers = {{
        0x27, 0xff, 0x00, 0x00, 0x80, 0x00, 0xff, 0x00,
        0x00, 0x00, 0xff, 0x00, 0xff, 0xff, 0x00, 0x00
    }};
    controls.evidence = WaveMapEvidence::Hypothesis;
    controls.sourceNote = "test-only SWP00 register profile; not measured CS1x data";
    zone.swp00Controls = controls;

    std::string error;
    assert(voices.addZone(zone, &error) == Awm2VoiceMapStatus::Prepared);
}

std::vector<std::uint8_t> syntheticPcmRom() {
    std::vector<std::uint8_t> rom(0x100, 0xff);
    for (std::size_t i = 0; i < 128; ++i) {
        const std::int16_t sample = (i & 8U) ? 12000 : -12000;
        rom[i * 2] = static_cast<std::uint8_t>(sample & 0xff);
        rom[i * 2 + 1] = static_cast<std::uint8_t>(
            (static_cast<std::uint16_t>(sample) >> 8) & 0xff);
    }
    return rom;
}

DecodedPerformance testPerformance() {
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
    layer.panRaw = 0x00;
    layer.detuneRaw = {{0x08, 0x00}};
    layer.raw[21] = 0x10;
    return performance;
}

void setUnityDryEffectPath(Swp00& swp) {
    swp.write_register(0x200 + 0xbe * 2, 0x00);
    swp.write_register(0x200 + 0xbe * 2 + 1, 0x80);
    swp.write_register(0x200 + 0x01 * 2, 0x00);
    swp.write_register(0x200 + 0x01 * 2 + 1, 0x80);
}
} // namespace

int main() {
    Swp00 swp;
    swp.set_wave_rom(syntheticPcmRom());
    setUnityDryEffectPath(swp);

    Awm2SampleMap samples;
    Swp00WaveBusMap bus;
    addSyntheticSample(samples, bus);

    Awm2VoiceMap voices;
    addSyntheticVoice(voices);
    Swp00VoiceDispatcher dispatcher(swp, voices, samples, bus);

    auto performance = testPerformance();
    MultiModeState multi;
    Cs1xPanelBinding panel(performance, multi);
    panel.attachVoiceDispatcher(&dispatcher);

    const std::array<std::uint8_t, 4> releaseByLayer{{0x35, 0, 0, 0}};
    const std::array<std::uint8_t, 16> releaseByPart{};
    Cs1xSwp00AudioHost host(
        swp, dispatcher, performance, multi, panel,
        releaseByLayer, releaseByPart, true);
    assert(host.prepare(2, 4));
    assert(host.isPrepared());

    assert(host.enqueueMidiAtFrameOffsetNonBlocking(0x90, 60, 100, 8) ==
           Swp00HostInputStatus::Accepted);
    std::array<float, 32 * 2> output{};
    const auto on = host.renderInterleaved(output.data(), 32);
    assert(on.status == Swp00MidiBlockStatus::Rendered);
    assert(on.outputFrames == 32);
    assert(on.eventsProcessed == 1);
    assert(on.rejectedEvents == 0);
    assert(host.renderedFrameCount() == 32);

    // The timestamped Note On begins exactly at frame 8. The prior samples
    // remain silent and the first segment is rendered before SWP00 Key On.
    for (std::size_t i = 0; i < 8; ++i) {
        assert(std::abs(output[i * 2]) < 0.000001f);
        assert(std::abs(output[i * 2 + 1]) < 0.000001f);
    }
    bool leftAudible = false;
    bool rightAudible = false;
    for (std::size_t i = 8; i < 32; ++i) {
        leftAudible = leftAudible || std::abs(output[i * 2]) > 0.00001f;
        rightAudible = rightAudible || std::abs(output[i * 2 + 1]) > 0.00001f;
    }
    assert(leftAudible && rightAudible);

    assert(host.enqueueMidiAtFrameOffsetNonBlocking(0x80, 60, 0, 16) ==
           Swp00HostInputStatus::Accepted);
    const auto off = host.renderInterleaved(output.data(), 32);
    assert(off.status == Swp00MidiBlockStatus::Rendered);
    assert(off.outputFrames == 32);
    assert(off.eventsProcessed == 1);
    assert(off.rejectedEvents == 0);
    assert(host.renderedFrameCount() == 64);

    // Host buffer sizes larger than the fixed scratch chunk are rendered as
    // independent SWP00 blocks without callback-time allocation.
    std::array<float, (Cs1xSwp00AudioHost::maxRenderChunkFrames + 37) * 2> large{};
    const auto next = host.renderInterleaved(
        large.data(), Cs1xSwp00AudioHost::maxRenderChunkFrames + 37);
    assert(next.status == Swp00MidiBlockStatus::Rendered);
    assert(next.outputFrames == large.size() / 2);
    assert(host.renderedFrameCount() ==
           64 + Cs1xSwp00AudioHost::maxRenderChunkFrames + 37);

    // The producer does not read the mutable Performance/Multi mode.
    // Timestamped rendering rejects a Multi-only CC while Performance is active.
    assert(host.enqueueMidi(0xb0, 7, 100) ==
           Swp00HostInputStatus::Accepted);
    const auto unsupportedCc = host.renderInterleaved(output.data(), 1);
    assert(unsupportedCc.status == Swp00MidiBlockStatus::Rendered);
    assert(unsupportedCc.eventsProcessed == 1);
    assert(unsupportedCc.rejectedEvents == 1);

    assert(host.enqueueMidi(0xd0, 32, 0) ==
           Swp00HostInputStatus::Accepted);
    const auto unsupportedAftertouch =
        host.renderInterleaved(output.data(), 1);
    assert(unsupportedAftertouch.status == Swp00MidiBlockStatus::Rendered);
    assert(unsupportedAftertouch.rejectedEvents == 1);

    assert(host.enqueueMidi(0x90, 60, 0x80) ==
           Swp00HostInputStatus::InvalidMessage);

    // Stress the multi-producer serialization while the audio callback drains
    // the single-consumer SPSC queue. One producer models the WebKit keyboard,
    // the other a CoreMIDI input callback. Neither producer touches SWP00.
    std::atomic<unsigned> producersFinished{0};
    std::atomic<unsigned> acceptedConcurrentEvents{0};
    std::atomic<unsigned> producerErrors{0};
    const auto producer = [&](std::uint8_t note) {
        for (unsigned i = 0; i < 8; ++i) {
            const auto onStatus = host.enqueueMidi(0x90, note, 92);
            if (onStatus == Swp00HostInputStatus::Accepted)
                acceptedConcurrentEvents.fetch_add(1, std::memory_order_relaxed);
            else
                producerErrors.fetch_add(1, std::memory_order_relaxed);

            const auto offStatus = host.enqueueMidi(0x80, note, 0);
            if (offStatus == Swp00HostInputStatus::Accepted)
                acceptedConcurrentEvents.fetch_add(1, std::memory_order_relaxed);
            else
                producerErrors.fetch_add(1, std::memory_order_relaxed);
        }
        producersFinished.fetch_add(1, std::memory_order_release);
    };

    std::thread webKitProducer(producer, 60);
    std::thread coreMidiProducer(producer, 64);
    std::size_t concurrentEventsProcessed = 0;
    std::size_t concurrentRejectedEvents = 0;
    unsigned drainBlocks = 0;
    while (producersFinished.load(std::memory_order_acquire) != 2 ||
           concurrentEventsProcessed <
               acceptedConcurrentEvents.load(std::memory_order_relaxed)) {
        const auto block = host.renderInterleaved(output.data(), 32);
        assert(block.status == Swp00MidiBlockStatus::Rendered);
        concurrentEventsProcessed += block.eventsProcessed;
        concurrentRejectedEvents += block.rejectedEvents;
        // Give producer threads a scheduling opportunity instead of allowing
        // this tight render loop to monopolize a loaded CI runner.
        std::this_thread::yield();
        assert(++drainBlocks < 100000);
    }
    webKitProducer.join();
    coreMidiProducer.join();
    assert(producerErrors.load(std::memory_order_relaxed) == 0);
    assert(acceptedConcurrentEvents.load(std::memory_order_relaxed) == 32);
    assert(concurrentEventsProcessed == 32);
    assert(concurrentRejectedEvents == 0);

    // AU parameter callbacks retain an exact in-buffer sample offset.
    const auto frameBeforePanel = host.renderedFrameCount();
    assert(host.enqueuePanelControlAtFrameOffset("attack", 72, 4) ==
           Swp00HostInputStatus::Accepted);
    const auto panelAttack = host.renderInterleaved(output.data(), 8);
    assert(panelAttack.status == Swp00MidiBlockStatus::Rendered);
    assert(panelAttack.eventsProcessed == 1);
    assert(panelAttack.outputFrames == 8);
    assert(host.renderedFrameCount() == frameBeforePanel + 8);

    // Audio-thread parameter automation uses a non-blocking producer path.
    assert(host.enqueuePanelControlAtFrameOffsetNonBlocking(
        "cutoff", 88, 2) == Swp00HostInputStatus::Accepted);
    const auto panelCutoff = host.renderInterleaved(output.data(), 4);
    assert(panelCutoff.status == Swp00MidiBlockStatus::Rendered);
    assert(panelCutoff.eventsProcessed == 1);
    assert(panelCutoff.outputFrames == 4);

    // Panel controls share the exact same frame-sorted queue.
    assert(host.enqueuePanelControl("mode", 1) ==
           Swp00HostInputStatus::Accepted);
    const auto mode = host.renderInterleaved(output.data(), 1);
    assert(mode.status == Swp00MidiBlockStatus::Rendered);
    assert(panel.audioMode() == Cs1xPanelMode::Multi);

    std::cout << "SWP00 shared audio-host tests passed.\n";
    return 0;
}

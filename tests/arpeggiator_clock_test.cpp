#include "cs1x/arpeggiator_clock.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string_view>

using namespace cs1x;

int main() {
    constexpr std::array<std::string_view, 10> names{{
        "3/8", "1/4", "3/16", "1/6", "1/8",
        "3/32", "1/12", "1/16", "1/24", "1/32"
    }};
    constexpr std::array<std::uint8_t, 10> ticks{{
        36, 24, 18, 16, 12, 9, 8, 6, 4, 3
    }};
    for (std::uint8_t selector = 0; selector < 10; ++selector) {
        const auto* info = findCs1xArpeggiatorSubdivisionInfo(selector);
        assert(info != nullptr);
        assert(info->selectorValue == selector);
        assert(info->noteValue == names[selector]);
        assert(info->midiClockTicksPerStep == ticks[selector]);
    }
    assert(findCs1xArpeggiatorSubdivisionInfo(10) == nullptr);
    assert(findCs1xArpeggiatorSubdivisionInfo(0x7f) == nullptr);

    // At 120 BPM and 44.1 kHz, a 1/16-note step lasts 5512.5 frames.
    // Integer rational phase alternates exact 5513/5512 frame intervals.
    Cs1xArpeggiatorClock internal;
    assert(internal.configureInternal(7, 120, 44100));
    assert(internal.isConfigured());
    assert(!internal.isRunning());
    assert(internal.source() == Cs1xArpeggiatorClockSource::InternalTempo);
    assert(internal.midiClockTicksPerStep() == 6);
    assert(internal.tempoBpm() == 120);
    assert(internal.sampleRate() == 44100);
    internal.start();

    Cs1xArpeggiatorStepBatch batch;
    assert(internal.processInternalBlock(0, 11025, batch));
    assert(batch.count == 2);
    assert(batch.boundaries[0].absoluteFrame == 5513);
    assert(batch.boundaries[1].absoluteFrame == 11025);
    assert(internal.processInternalBlock(11025, 5513, batch));
    assert(batch.count == 1);
    assert(batch.boundaries[0].absoluteFrame == 16538);

    // Pause freezes the partial phase; Continue resumes rather than restarting.
    Cs1xArpeggiatorClock paused;
    assert(paused.configureInternal(7, 120, 48000)); // 6000 frames per step
    paused.start();
    assert(paused.processInternalBlock(100, 3000, batch));
    assert(batch.count == 0);
    paused.stop();
    assert(paused.processInternalBlock(3100, 9000, batch));
    assert(batch.count == 0);
    paused.continuePlayback();
    assert(paused.processInternalBlock(12100, 3000, batch));
    assert(batch.count == 1);
    assert(batch.boundaries[0].absoluteFrame == 15100);

    // External clock is counted in exact MIDI Clock pulses. Start resets,
    // Stop freezes and Continue resumes the partial subdivision.
    Cs1xArpeggiatorClock external;
    assert(external.configureMidiClock(7)); // six pulses per 1/16 step
    assert(external.source() == Cs1xArpeggiatorClockSource::MidiClock);
    assert(external.tempoBpm() == 0);
    assert(external.sampleRate() == 0);
    external.start();

    Cs1xArpeggiatorStepBoundary boundary{};
    for (std::uint64_t pulse = 0; pulse < 5; ++pulse)
        assert(!external.onMidiClockPulse(1000 + pulse * 10, boundary));
    assert(external.onMidiClockPulse(1050, boundary));
    assert(boundary.absoluteFrame == 1050);

    external.stop();
    assert(!external.onMidiClockPulse(1060, boundary));
    external.continuePlayback();
    for (std::uint64_t pulse = 0; pulse < 5; ++pulse)
        assert(!external.onMidiClockPulse(1070 + pulse * 10, boundary));
    assert(external.onMidiClockPulse(1120, boundary));
    assert(boundary.absoluteFrame == 1120);

    for (std::uint64_t pulse = 0; pulse < 3; ++pulse)
        assert(!external.onMidiClockPulse(1200 + pulse * 10, boundary));
    external.start(); // MIDI Start resets the partially accumulated step.
    for (std::uint64_t pulse = 0; pulse < 5; ++pulse)
        assert(!external.onMidiClockPulse(1300 + pulse * 10, boundary));
    assert(external.onMidiClockPulse(1350, boundary));
    assert(boundary.absoluteFrame == 1350);

    // Invalid settings are rejected without replacing a working setup.
    assert(!internal.configureInternal(10, 120, 44100));
    assert(!internal.configureInternal(7, 39, 44100));
    assert(!internal.configureInternal(7, 241, 44100));
    assert(!internal.configureInternal(7, 120, 7999));
    assert(!internal.configureInternal(7, 120, 768001));
    assert(internal.tempoBpm() == 120);
    assert(internal.subdivision() == 7);

    // Invalid blocks are rejected without advancing the existing phase.
    assert(!internal.processInternalBlock(
        16538, Cs1xArpeggiatorClock::kMaximumInternalBlockFrames + 1, batch));
    assert(batch.count == 0);
    assert(!internal.processInternalBlock(
        std::numeric_limits<std::uint64_t>::max() - 1, 2, batch));
    assert(batch.count == 0);
    assert(internal.processInternalBlock(16538, 5512, batch));
    assert(batch.count == 1);
    assert(batch.boundaries[0].absoluteFrame == 22050);

    Cs1xArpeggiatorClock unconfigured;
    assert(!unconfigured.processInternalBlock(0, 64, batch));
    assert(!unconfigured.onMidiClockPulse(0, boundary));

    std::cout << "CS1x arpeggiator clock tests passed.\n";
    return 0;
}

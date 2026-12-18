#include "cs1x/arpeggiator_engine.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

using namespace cs1x;

namespace {
void addNote(Cs1xArpeggiatorEngine& engine,
             std::uint64_t frame,
             std::uint8_t note,
             std::uint8_t velocity,
             Cs1xArpeggiatorMidiBatch& output) {
    const auto result = engine.noteOn(frame, engine.midiChannel(),
                                      note, velocity, output);
    assert(result.accepted());
    assert(result.disposition == Cs1xArpeggiatorInputDisposition::Arpeggiated);
}

void assertEvent(const Cs1xArpeggiatorMidiBatch& batch,
                 std::size_t index,
                 Swp00MidiEventType type,
                 std::uint64_t frame,
                 std::uint8_t note,
                 std::uint8_t velocity) {
    assert(index < batch.count);
    const auto& event = batch.events[index];
    assert(event.type == type);
    assert(event.absoluteFrame == frame);
    assert(event.note == note);
    assert(event.value == velocity);
}
} // namespace

int main() {
    Cs1xArpeggiatorMidiBatch output;

    // Ascending: note order is pitch-sorted, not input arrival order.
    Cs1xArpeggiatorEngine up(0);
    assert(up.configureInternalClock(9, 240, 8000)); // 1/32: 250 frames
    assert(up.setPatternSelector(0)); // UpOct1
    addNote(up, 0, 72, 110, output);
    addNote(up, 0, 60, 80, output);
    addNote(up, 0, 64, 95, output);
    assert(output.count == 0); // Arpeggiated notes wait for a clock boundary.
    up.start();
    assert(up.processInternalBlock(0, 750, output));
    assert(output.count == 5);
    assertEvent(output, 0, Swp00MidiEventType::NoteOn, 250, 60, 80);
    assertEvent(output, 1, Swp00MidiEventType::NoteOff, 500, 60, 0);
    assertEvent(output, 2, Swp00MidiEventType::NoteOn, 500, 64, 95);
    assertEvent(output, 3, Swp00MidiEventType::NoteOff, 750, 64, 0);
    assertEvent(output, 4, Swp00MidiEventType::NoteOn, 750, 72, 110);

    // Every generated event can be fed straight into the existing sample-frame
    // event queue without translation or loss of absolute frame.
    Swp00MidiEventQueue queue;
    for (std::size_t index = 0; index < output.count; ++index)
        assert(queue.enqueue(output.events[index]));
    Swp00ScheduledMidiEvent queued{};
    assert(queue.popNextEventInBlock(250, 1, queued));
    assert(queued.type == Swp00MidiEventType::NoteOn);
    assert(queued.absoluteFrame == 250);
    // Events at 500 are retrieved from the next half-open frame interval.
    assert(queue.popNextEventInBlock(500, 1, queued));
    assert(queued.type == Swp00MidiEventType::NoteOff);
    assert(queued.absoluteFrame == 500);
    assert(queue.popNextEventInBlock(500, 1, queued));
    assert(queued.type == Swp00MidiEventType::NoteOn);
    assert(queued.absoluteFrame == 500);

    // Descending: start from the highest pitch.
    Cs1xArpeggiatorEngine down(0);
    assert(down.configureInternalClock(9, 240, 8000));
    assert(down.setPatternSelector(3)); // DwOct1
    addNote(down, 0, 60, 80, output);
    addNote(down, 0, 72, 110, output);
    addNote(down, 0, 64, 95, output);
    output.clear();
    down.start();
    assert(down.processInternalBlock(0, 250, output));
    assert(output.count == 1);
    assertEvent(output, 0, Swp00MidiEventType::NoteOn, 250, 72, 110);

    // Two-octave Up expands notes in pitch order; values outside MIDI range
    // are skipped rather than wrapped into a different note.
    Cs1xArpeggiatorEngine twoOctaves(0);
    assert(twoOctaves.configureInternalClock(9, 240, 8000));
    assert(twoOctaves.setPatternSelector(1)); // UpOct2
    addNote(twoOctaves, 0, 60, 90, output);
    addNote(twoOctaves, 0, 64, 100, output);
    output.clear();
    twoOctaves.start();
    assert(twoOctaves.processInternalBlock(0, 1000, output));
    const std::array<std::uint8_t, 4> expected{{60, 64, 72, 76}};
    assert(output.count == 7);
    assert(output.events[0].type == Swp00MidiEventType::NoteOn);
    assert(output.events[0].note == expected[0]);
    assert(output.events[2].type == Swp00MidiEventType::NoteOn);
    assert(output.events[2].note == expected[1]);
    assert(output.events[4].type == Swp00MidiEventType::NoteOn);
    assert(output.events[4].note == expected[2]);
    assert(output.events[6].note == expected[3]);

    // Random selection is deterministic for the same seed and avoids an
    // immediate repeated index when there is more than one candidate.
    Cs1xArpeggiatorEngine randomA(0);
    Cs1xArpeggiatorEngine randomB(0);
    for (auto* engine : {&randomA, &randomB}) {
        assert(engine->configureInternalClock(9, 240, 8000));
        assert(engine->setPatternSelector(12)); // RandmOct1
        engine->setRandomSeed(0x12345678);
        addNote(*engine, 0, 60, 80, output);
        addNote(*engine, 0, 64, 90, output);
        addNote(*engine, 0, 67, 100, output);
    }
    output.clear();
    randomA.start();
    randomB.start();
    Cs1xArpeggiatorMidiBatch other;
    assert(randomA.processInternalBlock(0, 1500, output));
    assert(randomB.processInternalBlock(0, 1500, other));
    assert(output.count == other.count);
    for (std::size_t index = 0; index < output.count; ++index) {
        assert(output.events[index].type == other.events[index].type);
        assert(output.events[index].note == other.events[index].note);
        assert(output.events[index].absoluteFrame == other.events[index].absoluteFrame);
    }
    std::uint8_t previousRandomNote = 0xff;
    for (std::size_t index = 0; index < output.count; ++index) {
        if (output.events[index].type != Swp00MidiEventType::NoteOn)
            continue;
        assert(output.events[index].note != previousRandomNote);
        previousRandomNote = output.events[index].note;
    }

    // Unsupported Up-Down and phrase patterns are rejected without replacing
    // the last supported pattern.
    assert(randomA.setPatternSelector(6) == false); // UpDwA is not inferred.
    assert(randomA.setPatternSelector(15) == false); // Techno-A is not guessed.
    assert(randomA.setPatternSelector(30) == false); // unnamed code
    assert(randomA.setPatternSelector(0)); // UpOct1 is supported.

    // Split keys produce direct Note On/Off messages; lower keys are captured
    // by the arpeggiator. The note disposition survives a split-point change.
    Cs1xArpeggiatorEngine split(2);
    assert(split.setSplitPointMidiNote(60));
    assert(split.setSplitEnabled(true));
    const auto directOn = split.noteOn(50, 2, 60, 99, output);
    assert(directOn.accepted());
    assert(directOn.disposition == Cs1xArpeggiatorInputDisposition::Direct);
    assert(output.count >= 1);
    assert(output.events[output.count - 1].type == Swp00MidiEventType::NoteOn);
    assert(output.events[output.count - 1].note == 60);
    const auto arpOn = split.noteOn(50, 2, 55, 80, output);
    assert(arpOn.accepted());
    assert(arpOn.disposition == Cs1xArpeggiatorInputDisposition::Arpeggiated);
    assert(split.setSplitPointMidiNote(50));
    const auto directOff = split.noteOff(60, 2, 60, output);
    assert(directOff.accepted());
    assert(directOff.disposition == Cs1xArpeggiatorInputDisposition::Direct);
    assert(output.events[output.count - 1].type == Swp00MidiEventType::NoteOff);

    // Hold keeps the chord after key release. New chord replaces the latch.
    Cs1xArpeggiatorEngine hold(0);
    assert(hold.configureInternalClock(9, 240, 8000));
    assert(hold.setPatternSelector(0));
    hold.setHoldEnabled(true);
    addNote(hold, 0, 60, 90, output);
    assert(hold.noteOff(1, 0, 60, output).accepted());
    output.clear();
    hold.start();
    assert(hold.processInternalBlock(0, 250, output));
    assert(output.count == 1);
    assertEvent(output, 0, Swp00MidiEventType::NoteOn, 250, 60, 90);

    // Releasing the last non-held arpeggiated key emits Note Off immediately.
    Cs1xArpeggiatorEngine release(0);
    assert(release.configureInternalClock(9, 240, 8000));
    assert(release.setPatternSelector(0));
    addNote(release, 0, 60, 90, output);
    release.start();
    assert(release.processInternalBlock(0, 250, output));
    const auto beforeRelease = output.count;
    assert(release.noteOff(260, 0, 60, output).accepted());
    assert(output.count == beforeRelease + 1);
    assert(output.events[output.count - 1].type == Swp00MidiEventType::NoteOff);
    assert(output.events[output.count - 1].absoluteFrame == 260);

    // All Notes Off releases both direct split notes and the generated note.
    Cs1xArpeggiatorEngine panic(0);
    assert(panic.configureInternalClock(9, 240, 8000));
    assert(panic.setPatternSelector(0));
    assert(panic.setSplitPointMidiNote(60));
    assert(panic.setSplitEnabled(true));
    assert(panic.noteOn(0, 0, 59, 88, output).accepted()); // arpeggiated
    assert(panic.noteOn(0, 0, 60, 100, output).accepted()); // direct
    panic.start();
    assert(panic.processInternalBlock(0, 250, output));
    const auto beforePanic = output.count;
    assert(panic.allNotesOff(251, output) == Cs1xArpeggiatorEngineStatus::Accepted);
    assert(output.count == beforePanic + 2); // direct off + generated off
    assert(output.events[beforePanic].type == Swp00MidiEventType::NoteOff);
    assert(output.events[beforePanic].note == 60);
    assert(output.events[beforePanic + 1].type == Swp00MidiEventType::NoteOff);
    assert(output.events[beforePanic + 1].note == 59);

    // A note-off to the wrong MIDI channel cannot affect the engine's state.
    assert(panic.noteOff(300, 1, 64, output).status ==
           Cs1xArpeggiatorEngineStatus::InvalidInput);

    std::cout << "CS1x arpeggiator engine tests passed.\n";
    return 0;
}

#include "cs1x/midi_keyboard_state.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    cs1x::MidiKeyboardState state;

    assert(!state.isActive(60));
    state.noteOn(0, 60, 100);
    assert(state.isActive(60));

    // The same note on two MIDI channels remains visibly held until both
    // channels have released it.
    state.noteOn(1, 60, 90);
    state.noteOff(0, 60);
    assert(state.isActive(60));
    state.noteOff(1, 60);
    assert(!state.isActive(60));

    // Repeated Note On on one channel is a single held-key state, not a count
    // which could leak when the matching Note Off arrives.
    state.noteOn(2, 64, 80);
    state.noteOn(2, 64, 110);
    state.noteOff(2, 64);
    assert(!state.isActive(64));

    // MIDI Note On with velocity zero is equivalent to Note Off.
    state.noteOn(3, 67, 96);
    state.noteOn(3, 67, 0);
    assert(!state.isActive(67));

    // Channel All Notes Off clears only that channel, preserving another
    // channel's overlapping note.
    state.noteOn(4, 72, 100);
    state.noteOn(5, 72, 100);
    state.noteOn(4, 74, 100);
    state.allNotesOff(4);
    assert(state.isActive(72));
    assert(!state.isActive(74));
    state.allNotesOff(5);
    assert(!state.isActive(72));

    // Snapshots are stable value objects suitable for a UI thread.
    state.noteOn(0, 0, 127);
    state.noteOn(15, 127, 127);
    const auto notes = state.snapshot();
    assert(notes[0] == 1 && notes[127] == 1);
    assert(notes[1] == 0 && notes[64] == 0);

    const auto bits = state.snapshotBits();
    assert((bits[0] & 1U) != 0);
    assert((bits[1] & (std::uint64_t{1} << 63U)) != 0);
    assert((bits[0] & (std::uint64_t{1} << 1U)) == 0);

    state.clearAll();
    assert(!state.isActive(0));
    assert(!state.isActive(127));

    // Out-of-range MIDI data is ignored safely.
    state.noteOn(16, 60, 100);
    state.noteOn(0, 128, 100);
    state.noteOff(16, 60);
    state.allNotesOff(16);
    assert(!state.isActive(60));

    std::cout << "MIDI keyboard activity tests passed.\n";
    return 0;
}

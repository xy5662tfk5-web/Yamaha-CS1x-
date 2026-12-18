#include "cs1x/arpeggiator_input_state.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

using namespace cs1x;

int main() {
    Cs1xArpeggiatorInputState state;
    Cs1xArpeggiatorNoteSnapshot snapshot;

    // A split point must be explicitly supplied by the caller. Notes below
    // it enter the arpeggiator; the split note itself and higher notes go direct.
    assert(!state.setSplitEnabled(true));
    assert(state.setSplitPointMidiNote(60));
    assert(state.setSplitEnabled(true));

    auto low = state.noteOn(0, 59, 91);
    assert(low.accepted());
    assert(low.disposition == Cs1xArpeggiatorInputDisposition::Arpeggiated);
    auto split = state.noteOn(0, 60, 100);
    assert(split.accepted());
    assert(split.disposition == Cs1xArpeggiatorInputDisposition::Direct);
    auto high = state.noteOn(0, 72, 110);
    assert(high.accepted());
    assert(high.disposition == Cs1xArpeggiatorInputDisposition::Direct);

    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 1);
    assert(snapshot.notes[0].note == 59);
    assert(snapshot.notes[0].velocity == 91);

    // Note Off retains the disposition that was assigned at Note On, even
    // when the Split point is changed while the key is physically held.
    assert(state.setSplitPointMidiNote(48));
    auto splitOff = state.noteOff(0, 60);
    assert(splitOff.accepted());
    assert(splitOff.disposition == Cs1xArpeggiatorInputDisposition::Direct);
    auto lowOff = state.noteOff(0, 59);
    assert(lowOff.accepted());
    assert(lowOff.disposition == Cs1xArpeggiatorInputDisposition::Arpeggiated);
    assert(!state.noteOff(0, 59).accepted());
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 0);

    // Duplicate key presses retain individual velocities and FIFO Note Off.
    assert(state.setSplitEnabled(false));
    assert(state.noteOn(1, 64, 70).accepted());
    assert(state.noteOn(1, 64, 115).accepted());
    assert(state.copyArpeggiatedNotes(1, snapshot));
    assert(snapshot.count == 2);
    assert(snapshot.notes[0].velocity == 70);
    assert(snapshot.notes[1].velocity == 115);
    auto firstOff = state.noteOff(1, 64);
    assert(firstOff.accepted());
    assert(state.copyArpeggiatedNotes(1, snapshot));
    assert(snapshot.count == 1);
    assert(snapshot.notes[0].velocity == 115);
    assert(state.noteOff(1, 64).accepted()); // release the remaining duplicate key

    // Hold retains the complete chord after all keys are released. A new
    // chord on the same input channel replaces the previous latched chord.
    assert(state.noteOn(0, 55, 80).accepted());
    assert(state.noteOn(0, 59, 90).accepted());
    state.setHoldEnabled(true);
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 2);
    assert(snapshot.notes[0].note == 55);
    assert(snapshot.notes[1].note == 59);

    assert(state.noteOff(0, 55).accepted());
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 2); // the first released key remains latched
    assert(state.noteOff(0, 59).accepted());
    assert(state.physicalArpeggiatedNoteCount(0) == 0);
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 2);

    assert(state.noteOn(0, 67, 100).accepted());
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 1);
    assert(snapshot.notes[0].note == 67);

    // Hold latches are isolated by MIDI channel; a new channel chord must
    // not erase a different channel's saved notes.
    assert(state.noteOn(1, 48, 88).accepted());
    assert(state.noteOff(1, 48).accepted());
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 1 && snapshot.notes[0].note == 67);
    assert(state.copyArpeggiatedNotes(1, snapshot));
    assert(snapshot.count == 1 && snapshot.notes[0].note == 48);

    // Turning Hold off discards latched-only notes but keeps keys still down.
    state.setHoldEnabled(false);
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 1 && snapshot.notes[0].note == 67);
    assert(state.copyArpeggiatedNotes(1, snapshot));
    assert(snapshot.count == 0);

    // All Notes Off clears both the physical and held chord for that channel.
    state.setHoldEnabled(true);
    assert(state.noteOn(0, 52, 96).accepted());
    assert(state.allNotesOff(0));
    assert(state.copyArpeggiatedNotes(0, snapshot));
    assert(snapshot.count == 0);
    assert(!state.allNotesOff(16));
    assert(!state.copyArpeggiatedNotes(16, snapshot));

    // Invalid MIDI input and fixed-capacity overflow are handled without
    // corrupting existing records.
    assert(state.noteOn(0, 60, 0).status ==
           Cs1xArpeggiatorInputStatus::InvalidMidiData);
    assert(state.noteOn(16, 60, 100).status ==
           Cs1xArpeggiatorInputStatus::InvalidMidiData);
    state.setHoldEnabled(false);
    state.setSplitEnabled(false);
    for (std::size_t index = 0; index < Cs1xArpeggiatorInputState::kCapacity; ++index)
        assert(state.noteOn(2, static_cast<std::uint8_t>(index % 128), 100).accepted());
    assert(state.noteOn(2, 60, 100).status ==
           Cs1xArpeggiatorInputStatus::CapacityExceeded);
    assert(state.noteOff(2, 0).accepted());
    assert(state.noteOn(2, 60, 100).accepted());

    state.clear();
    assert(state.copyArpeggiatedNotes(2, snapshot));
    assert(snapshot.count == 0);
    assert(state.noteOn(2, 60, 100).accepted()); // clear also resets insertion order

    std::cout << "CS1x arpeggiator input-state tests passed.\n";
    return 0;
}

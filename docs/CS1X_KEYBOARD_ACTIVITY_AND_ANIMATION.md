# CS1x keyboard press animation and MIDI activity

## Shared editor

The Standalone app and the AU Cocoa editor load the same `ui/cs1x-plugin-editor.html`.
The 61 transparent key hit targets are still positioned over the original CS1x panel
artwork, but their pressed state now has a short visual travel and illumination:

- white keys move down 5 CSS pixels;
- black keys move down 4 CSS pixels;
- the transition is about 65 ms and respects `prefers-reduced-motion`;
- pointer presses and external MIDI notes use the same visual state;
- the keyboard remains an overlay and does not replace/redraw the supplied panel art.

## Event flow

1. A pointer-down in the HTML editor updates its local held-note set immediately
   and sends MIDI Note On through the native host bridge.
2. A physical MIDI Note On/Off enters the same host's MIDI callback.
3. The host maintains a fixed-size `MidiKeyboardState`: 128 note entries, each
   storing the set of 16 MIDI channels that currently hold the note.
4. The WebKit editor requests a small note-state snapshot at 30 Hz.
5. Standalone replies from the CoreMIDI-facing host; AU replies using the private
   read-only `KYST` Audio Unit property. The JavaScript merges this host state
   with its own pointer state, so polling cannot cancel an immediate mouse press.

The state uses fixed-size atomics. It allocates no memory in the MIDI/audio event
path and adds no host-automatable parameters. The AU snapshot is two 64-bit words
and is read outside the audio render callback.

## Note lifecycle

- Note On with velocity zero is treated as Note Off.
- Repeated Note On for one channel/note stays one held state; it does not leak a
  counter if the matching Note Off arrives once.
- The same pitch held on two channels stays visually depressed until both
  channels release it.
- All Notes Off and All Sound Off clear that channel's visual held notes.
- Sustain affects the sounding envelope, not the physical key state: the key
  visually lifts on Note Off even if its sound continues through the sustain pedal.
- Losing WebKit focus sends Note Off for locally clicked keys.

## AU compatibility

The AU Cocoa view uses the same editor HTML as Standalone. Logic's MIDI events
update the AU's note-state bitmap; the editor polls that bitmap through the
read-only custom property `KYST`. The regular AU parameter list and preset API
are unchanged. The macOS Intel workflow builds both the AUv2 component and
Standalone app and verifies the shared editor resource is packaged in both.

## Tests

`cs1x_midi_keyboard_state_test` covers channel-overlap, repeated Note On,
velocity-zero Note On, channel All Notes Off, note 0/127 snapshots, and invalid
MIDI data. The macOS workflow also parses the embedded editor JavaScript before
building the AU and Standalone.

## Limitations

The visual keyboard mirrors MIDI events that reach this instrument. It does not
read physical key sensors from a CS1x hardware keyboard. The current panel is a
61-key front-panel representation and displays notes 36–96. Notes outside that
visible span still play normally but have no corresponding on-screen key.

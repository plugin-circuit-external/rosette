# rosette

A WCLAP port of [rosette](https://github.com/maddievision/rosette) by Maddie Lim (GPL-3.0 or later, version 0.0.1, its newest commit;
there is no release). It is not an official build.

Build: `scripts/build-port.sh ../rosette` in `circuit-forge`, after `git submodule update --init vendor/farbot`.

A tracker: keys enter notes into a sheet, which plays with the song. It needs a host that sends its position and tempo, and an
instrument behind it. Incoming notes pass through.

## What works

Tried by script in the kit's test page, in Chromium and WebKit: entering notes, offs and volumes with keys and by MIDI, deleting, the
switches and number boxes, playing, resizing, states with the editor open and after reopening, with the audio running and suspended,
damaged states.

The notes were compared with the original's, both built natively with the same JUCE: four sheets in 14 situations, at 44.1 to 192 kHz
with blocks of 1 to 1000 samples. They are the same but for the changes below.

## What was changed

In the engine:

- Every note that sounds gets its own note off when the song stops, jumps or loops, when the sheet changes and after a reset. The
  original sends only "all notes off" on channel 1, which is still sent.
- A step on the end of a block belongs to the next one. The original played it twice or outside the block.
- A step on the start of a loop plays, a loop behind the song's position is ignored, and editing doesn't repeat the last block's notes.
- A change of the tempo or of the block size isn't taken for a jump, which cut the notes off.
- The second instrument channel is channel 2. It was channel 1, like the first.
- Notes above 127, which the highest octaves reach, are left out.
- Sheets of any length play. The original stopped after 4096 events, half as many notes, and could leave some hanging.
- The audio thread doesn't allocate.
- Fractions of a beat are calculated with 64 bits, and damaged states give an empty sheet instead of a crash.

In the editor: a note that a key plays ends when the editor closes, and notes from before it opened aren't entered.

`createEditor()` returns nothing with `ROSETTE_HEADLESS`: `module.wasm` plays and has no editor, `ui.wasm` holds a second processor
that is only edited and shown. The silent audio output is left out. System exclusive messages don't reach the plugin.

The double flat and double sharp come from Noto Music: the editor's own font lacks them, and a page has no system fonts.
The switches Step Input, MIDI Input and Use Velocity are saved with the session, which the original doesn't do. Its states still load, and
it still loads the new ones. As in the original, there is one channel with three columns.

# Changelog

## v1.0.0 — 2026-12-31

Released Chance as v1.0.0. The build pin is now stock Open-XY main at `etcetc000/open-xy@c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd` (1.47). No feature changes; physical OP-XY hardware remains untested.

## First source snapshot

- Chance, an Open-XY note player (`chance`), written against SDK 1.28.
- Four controls: Chance (0-100%), Up (0-12 semitones), Down (0-12 semitones), and Octave (0-4). At the defaults (100, 0, 0, 0), notes pass through unchanged.
- Per-note rolls: the chance to sound, then a semitone choice among the note, Up, and Down, then an octave shift within the configured range. Results clamp to MIDI 0-127; velocity passes through.
- A silent repeat no longer swallows the release of a sounding note.
- The factory shows the octave shift on each carton and routes it by final pitch.
- Fixed a display bug on dense loops. New notes no longer erase moving cartons.

### Not yet verified

- Verification so far is limited to host tests and the emulator. Chance has not been tested on physical OP-XY hardware.
- Device controls, audio output, display behavior, save/load, and long-running sequencer use remain unverified on hardware.
- Availability in the Open-XY builder catalog has not been verified.

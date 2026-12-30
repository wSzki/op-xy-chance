# Chance

![Chance in emu-xy: the press stamps each carton with its octave shift before the belts sort it by pitch.](assets/chance.png)

Chance is a note player for the OP-XY, built with [Open-XY](https://github.com/etcetc000/open-xy/tree/c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd). It sits before the instrument on a track. Each time you play a note or a sequence repeats, Chance decides whether the note sounds and how far it moves. Each note in a chord gets its own roll.

## Try it

Select **Chance** as the track’s player and loop a single note. Set **Up** to `5`, **Down** to `7` and **Octave** to `1`, as in the screenshot. A C4 can stay on C4, move up to F4 or drop to F3. Chance then shifts that result up one octave, down one octave or not at all. Lower **Chance** to `75` to leave gaps in the rhythm.

## Controls

| Encoder | Range | Default | What it does |
| --- | --- | --- | --- |
| Chance | 0–100% | 100 | Sets the probability that a note sounds. |
| Up | 0–12 semitones | 0 | Adds one possible upward interval. |
| Down | 0–12 semitones | 0 | Adds one possible downward interval. |
| Octave | 0–4 octaves | 0 | Sets the range of the octave roll, from the negative value through zero to the positive value. |

At the defaults, every note passes through unchanged. The original pitch always stays in the semitone choices. A zero setting removes that direction from the roll. Chance keeps the velocity and limits the final pitch to MIDI notes 0–127.

## Reading the factory

The gauge shows the Chance setting. Rejected notes go to the shredder. The press stamps accepted cartons with the **octave roll**. The switches route each carton by its **final pitch** relative to the input: higher, unchanged or lower.

Those can tell different stories. A note that goes up five semitones and down one octave gets a `−1` stamp and leaves seven semitones lower.

The conveyor speeds up on dense patterns. Once a carton appears, it completes its trip. If more than 16 notes wait for the display, only the oldest waiting animations can drop. The animation never delays the music.

## Build and test

This repository contains the player, the display artwork and the tests. It contains no firmware. We tested Chance on the host and in [emu-xy](https://github.com/bagofwaffles/emu-xy). **Physical OP-XY hardware remains untested.**

The build pin is stock Open-XY main at [`etcetc000/open-xy@c588cf0f`](https://github.com/etcetc000/open-xy/tree/c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd). With the [Open-XY prerequisites](https://github.com/etcetc000/open-xy/tree/c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd#readme) installed, clone that pin and run the host tests from this repository:

```sh
git clone https://github.com/etcetc000/open-xy.git ../open-xy
git -C ../open-xy checkout c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd
python3 ../open-xy/sdk.py test --machine .
```

For a firmware build, fetch the pinned toolchain, then build with your own stock OS 1.2.1. Follow the [Open-XY build guide](https://github.com/etcetc000/open-xy/blob/c588cf0f2c00bd9d5f291b2de7b89b4eaa19eecd/docs/build.md) for layout preservation and installation.

```sh
python3 ../open-xy/sdk.py toolchain fetch
python3 ../open-xy/sdk.py build --machine . --stock-os ../stock-1.2.1/os.ldr --out ../builds/chance-001
```

The machine ID is `chance`.

[MIT license](LICENSE)

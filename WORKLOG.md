# Worklog

## 2026-12-31

Released Chance as v1.0.1. This is a documentation-only patch with no player or display changes. The owner confirmed that Chance works on a physical OP-XY.

Released Chance as v1.0.0 and moved the build pin to stock Open-XY main at `etcetc000/open-xy@c588cf0f` (1.47). The README test and firmware-build commands use that checkout. No feature changes.

## 2026-12-30

Pointed the tested SDK reference at `wSzki/open-xy@d519cf44`. The machine keeps its SDK 1.28 contract and standard player interface; sound and display are unchanged.

## 2026-12-29

Prepared the first public source snapshot of Chance.

- Separated the last 16 note decisions from the ten cartons that can travel at once. The belt speeds up when notes queue.
- Host tests tracked all 256 arrivals over 16 bars at both 120 and 180 BPM.
- In emu-xy, a full 16-step pattern at 120 BPM produced 96 attacks and 96 arrivals over six bars.
- The first snapshot’s test results covered the host and emulator only.

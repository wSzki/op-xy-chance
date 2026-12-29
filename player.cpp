#include <opxy/player.hpp>

// Chance rolls every note as it arrives, live or sequenced, before its
// instrument hears it. Each press asks two questions:
//
//   chance  the note's chance to sound at all, 0..100%. At 0 nothing sounds;
//           at 100 every note sounds. The roll is per press, so 50 lets
//           roughly one note in two through.
//   up      a step up, 0..12 semitones.
//   down    a step down, 0..12 semitones.
//   octave  the range of a random octave offset, 0..4 octaves: the note moves
//           by -octave, .. , 0, .. , +octave octaves, 0 included.
//
// A passing note is moved by one step taken at random from the set {0, +up,
// -down} - a step whose control is 0 is simply not in the set - and then by
// the random octave offset. The result is clamped to the MIDI range, so a low
// note with a downward step plays its lowest note rather than disappearing.
// At 100% with all three pitch controls at 0 the press is left to stock
// untouched, which makes the default state behave exactly as no player.
//
// Each valid press also records its result in a ring of the latest sixteen,
// in press order, for the drawn sorter page.
namespace chance {
using opxy::u8;
using opxy::u32;
using opxy::i32;
using opxy::player::Controls;
using opxy::player::Plan;

const u32 kPercentChoices = 101;   // 0..100 per cent, one choice per detent
const u32 kStepChoices = 13;       // 0..12 semitones
const u32 kOctaveChoices = 5;      // 0..4 octaves of range

// Route entries: where the press's final clamped note left its root.
const u32 kRouteStraight = 0;      // same pitch, including a stock identity press
const u32 kRouteUp = 1;            // final pitch above the root
const u32 kRouteDown = 2;          // final pitch below the root
const u32 kRouteDropped = 3;       // silent

// Zeroed at start. The roll state lives here, so a run is reproducible and
// costs no library call on the sequencer role.
struct State {
    u32 seed;
    u32 dropped[4];  // latest press of this root was silent
    u32 sounding[4]; // a sounding or stock-pass-through press still owns a release
    u8 routes[16];          // route of each of the latest valid presses, oldest retired
    signed char octaves[16];  // signed octave roll drawn by that press
    u32 serial;               // valid presses handled, wrapping; next write at serial & 15
};

namespace {

const u32 kRootWords = 4;  // 128 roots, one bit each per bitmap

// One roll: a step of a 32-bit linear congruential generator, kept in State.
// 16 bits is far more than the widest choice here needs.
u32 roll(State& state) {
    state.seed = state.seed * 1664525u + 1013904223u;
    return state.seed >> 16;
}

bool taken(const State& state, u32 note) {
    return (state.dropped[note >> 5] >> (note & 31)) & 1u;
}

void take(State& state, u32 note) { state.dropped[note >> 5] |= 1u << (note & 31); }

void pass(State& state, u32 note) {
    const u32 word = note >> 5, bit = 1u << (note & 31);
    state.dropped[word] &= ~bit;
    state.sounding[word] |= bit;
}

void record(State& state, u32 route, i32 octave = 0) {
    const u32 slot = state.serial & 15;
    state.routes[slot] = static_cast<u8>(route);
    state.octaves[slot] = static_cast<signed char>(octave);
    ++state.serial;
}

} // namespace

// A control's Q31 word as its chosen entry, the same bucket read the stock
// stepped encoders publish.
u32 steps(i32 value, u32 count) {
    const u32 v = value < 0 ? 0u : static_cast<u32>(value) >> 16;
    const u32 step = (v * count) >> 15;
    return step < count ? step : count - 1;
}

// A press either sounds one moved note or is taken silently; only the default
// state leaves it to stock. Every valid press adds one route entry.
bool press(State& state, const Controls& controls, u32 note, u32 velocity, Plan& plan) {
    if (note > 127) return false;
    const u32 percent = steps(controls.value[0], kPercentChoices);
    const u32 up = steps(controls.value[1], kStepChoices);
    const u32 down = steps(controls.value[2], kStepChoices);
    const u32 range = steps(controls.value[3], kOctaveChoices);
    if (percent == 100 && !up && !down && !range) {  // nothing to decide
        pass(state, note);
        record(state, kRouteStraight);
        return false;
    }
    const bool sounds = percent == 100 || (percent != 0 && ((roll(state) * 100u) >> 16) < percent);
    if (!sounds) {
        take(state, note);
        // SDK empty plans retain an earlier sounding root and its release.
        plan.count = 0;
        record(state, kRouteDropped);
        return true;
    }
    pass(state, note);
    i32 choices[3];
    u32 count = 0;
    choices[count++] = 0;
    if (up) choices[count++] = static_cast<i32>(up);
    if (down) choices[count++] = -static_cast<i32>(down);
    const i32 semitone = count == 1 ? 0 : choices[roll(state) % count];
    i32 octaves = 0;
    if (range) octaves = static_cast<i32>(roll(state) % (2 * range + 1)) - static_cast<i32>(range);
    i32 pitch = static_cast<i32>(note) + semitone + 12 * octaves;
    if (pitch < 0) pitch = 0;
    if (pitch > 127) pitch = 127;
    plan.count = 1;
    plan.tones[0].pitch = static_cast<u8>(pitch);
    plan.tones[0].velocity = static_cast<u8>(velocity > 127 ? 127 : velocity);
    plan.tones[0].delay = 0;
    const i32 root = static_cast<i32>(note);
    record(state, pitch > root ? kRouteUp : pitch < root ? kRouteDown : kRouteStraight, octaves);
    return true;
}

// Only a purely silent root can consume note-off. A silent repeat must still
// let stock release any outstanding sounding or pass-through press.
bool release(State& state, u32 note) {
    if (note > 127) return false;
    const u32 word = note >> 5, bit = 1u << (note & 31);
    const bool silent = taken(state, note) && !(state.sounding[word] & bit);
    state.dropped[word] &= ~bit;
    state.sounding[word] &= ~bit;
    return silent;
}

// Stock has reset or sent all-notes-off: no root owns a release any more.
// Keep the roll sequence and the press history.
void reset(State& state) {
    for (u32 i = 0; i < kRootWords; ++i) {
        state.dropped[i] = 0;
        state.sounding[i] = 0;
    }
}
} // namespace chance

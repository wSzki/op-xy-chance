// Chance's host tests: the rolls, the transposition, the release ownership of
// sounding and silent roots, and the route ring the page reads. Built and run
// by the SDK:
//   python3 ../open-xy/sdk.py test --machine .
// It includes the engine directly so a check can look inside State. The SDK's
// device build includes display.cpp after player.cpp; these tests do not need
// the display.
#include "../player.cpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using chance::State;
using opxy::player::Controls;
using opxy::player::Plan;

const opxy::i32 top = 0x7fffffff;  // a control held at its top

void require(bool ok, int line, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "Chance host test failed at line %d: %s\n", line, what);
    std::abort();
}
#define REQUIRE(expression) require(static_cast<bool>(expression), __LINE__, #expression)

// The ring entry written by valid press number `serial` (0-based).
opxy::u32 route_at(const State& state, opxy::u32 serial) {
    return state.routes[serial & 15];
}

opxy::u32 latest_route(const State& state) {
    REQUIRE(state.serial != 0u);
    return route_at(state, state.serial - 1u);
}

// The signed octave roll stored with the ring entry of press `serial`.
opxy::i32 octave_at(const State& state, opxy::u32 serial) {
    return static_cast<opxy::i32>(state.octaves[serial & 15]);
}

// The route a press must record from what it emitted.
opxy::u32 route_for(opxy::u32 note, bool taken, const Plan& plan) {
    if (!taken) return chance::kRouteStraight;  // stock identity in effect
    if (plan.count == 0u) return chance::kRouteDropped;
    const opxy::i32 pitch = plan.tones[0].pitch;
    const opxy::i32 root = static_cast<opxy::i32>(note);
    return pitch > root ? chance::kRouteUp
         : pitch < root ? chance::kRouteDown : chance::kRouteStraight;
}

struct Rig {
    State state;
    Controls controls;
    Plan plan;
    Rig() : state(), controls(), plan() {
        controls.value[0] = top;  // chance 100
        controls.value[1] = 0;    // up 0
        controls.value[2] = 0;    // down 0
        controls.value[3] = 0;    // octave 0
        controls.lowest_key = 60;
    }
};

// The bucket centre of a declared enum's choice, as the SDK's turn handler
// publishes it.
void choose(Controls& controls, opxy::u32 encoder, opxy::u32 pick, opxy::u32 count) {
    const opxy::i32 bucket = top / static_cast<opxy::i32>(count);
    controls.value[encoder] = static_cast<opxy::i32>(pick) * bucket + bucket / 2;
}

// Which choice the machine reads from a control word, derived here rather than
// from the engine so the engine's own bucket read is what is being checked.
opxy::u32 choice(const Controls& controls, opxy::u32 encoder, opxy::u32 count) {
    const opxy::u32 word = controls.value[encoder] < 0
        ? 0u : static_cast<opxy::u32>(controls.value[encoder]) >> 16;
    const opxy::u32 step = (word * count) >> 15;
    return step < count ? step : count - 1;
}

// The machine's own roll, mirrored so a test can predict a press.
opxy::u32 next(opxy::u32& seed) {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 16;
}

void defaults_pass_the_note_to_stock() {
    Rig rig;
    const opxy::u32 seed = rig.state.seed;
    REQUIRE(choice(rig.controls, 0, 101) == 100);
    REQUIRE(!chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == seed);  // nothing to decide, so nothing was rolled
    REQUIRE(rig.state.serial == 1u);  // the stock pass-through still records a straight route
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
}

void zero_chance_silences_every_note() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    for (opxy::u32 note = 0; note < 128; ++note) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, note, 100, rig.plan));
        REQUIRE(rig.plan.count == 0);
        REQUIRE(rig.state.serial == note + 1u);
        REQUIRE(latest_route(rig.state) == chance::kRouteDropped);
    }
    REQUIRE(rig.state.seed == 0);  // a note that cannot pass costs no roll
    for (opxy::u32 i = 0; i < 16; ++i) REQUIRE(rig.state.routes[i] == chance::kRouteDropped);
    for (opxy::u32 note = 0; note < 128; ++note) REQUIRE(chance::release(rig.state, note));
    REQUIRE(!chance::release(rig.state, 60));  // a silent key releases once
    REQUIRE(rig.state.serial == 128u);  // releases never record a route
}

void an_unpressed_note_is_not_the_players_to_release() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(!chance::release(rig.state, 61));
    REQUIRE(chance::release(rig.state, 60));
    REQUIRE(!chance::release(rig.state, 128));
    REQUIRE(!chance::release(rig.state, 0xffffffffu));
    const opxy::u32 serial = rig.state.serial;
    REQUIRE(serial == 1u);
    REQUIRE(!chance::press(rig.state, rig.controls, 128, 100, rig.plan));
    REQUIRE(!chance::press(rig.state, rig.controls, 0xffffffffu, 100, rig.plan));
    REQUIRE(rig.state.serial == serial);  // an invalid note is not a press at all
    REQUIRE(latest_route(rig.state) == chance::kRouteDropped);  // older entry untouched
}

void half_chance_rolls_every_press() {
    Rig rig;
    choose(rig.controls, 0, 50, 101);
    REQUIRE(choice(rig.controls, 0, 101) == 50);
    opxy::u32 seed = 0x20261112u, passed = 0;
    const opxy::u32 presses = 4000;
    for (opxy::u32 i = 0; i < presses; ++i) {
        rig.plan = Plan();
        rig.state.seed = seed;
        const bool sounded = chance::press(rig.state, rig.controls, 60, 100, rig.plan);
        const opxy::u32 expected = next(seed);  // one roll: 50% chance, no pitch choice
        REQUIRE(sounded);
        REQUIRE(rig.plan.count == ((expected * 100u) >> 16 < 50u ? 1u : 0u));
        REQUIRE(rig.state.seed == seed);
        REQUIRE(latest_route(rig.state) == (rig.plan.count ? chance::kRouteStraight
                                                           : chance::kRouteDropped));
        if (rig.plan.count) ++passed;
    }
    // A fair coin over 4000 presses; the band is far wider than its spread, so
    // the check is a smoke test on the roll, never a flaky statistic.
    REQUIRE(passed > 1700 && passed < 2300);
}

void full_chance_spends_no_roll_before_the_semitone_choice() {
    Rig rig;
    choose(rig.controls, 1, 5, 13);
    choose(rig.controls, 2, 7, 13);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == 1013904223u);  // seed 0 advanced exactly once
    REQUIRE(rig.plan.count == 1);
    REQUIRE(rig.plan.tones[0].pitch == 53);
    REQUIRE(latest_route(rig.state) == chance::kRouteDown);
}

void a_step_up_gives_the_note_or_the_step() {
    Rig rig;
    choose(rig.controls, 1, 5, 13);  // up 5
    bool stayed = false, moved = false;
    for (opxy::u32 i = 0; i < 400; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
        const opxy::u32 pitch = rig.plan.tones[0].pitch;
        REQUIRE(pitch == 60 || pitch == 65);
        stayed = stayed || pitch == 60;
        moved = moved || pitch == 65;
        REQUIRE(latest_route(rig.state) == (pitch == 60 ? chance::kRouteStraight : chance::kRouteUp));
    }
    REQUIRE(stayed && moved);
}

void steps_up_and_down_offer_three_targets() {
    Rig rig;
    choose(rig.controls, 1, 5, 13);   // up 5
    choose(rig.controls, 2, 7, 13);   // down 7
    bool stayed = false, up = false, down = false;
    for (opxy::u32 i = 0; i < 600; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
        const opxy::u32 pitch = rig.plan.tones[0].pitch;
        REQUIRE(pitch == 60 || pitch == 65 || pitch == 53);
        stayed = stayed || pitch == 60;
        up = up || pitch == 65;
        down = down || pitch == 53;
        REQUIRE(latest_route(rig.state) == (pitch == 60 ? chance::kRouteStraight
                                         : pitch == 65 ? chance::kRouteUp : chance::kRouteDown));
    }
    REQUIRE(stayed && up && down);
}

void the_octave_range_spans_its_offsets() {
    Rig rig;
    choose(rig.controls, 3, 1, 5);  // one octave of range
    REQUIRE(choice(rig.controls, 3, 5) == 1);
    bool lower = false, middle = false, higher = false;
    for (opxy::u32 i = 0; i < 600; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
        const opxy::u32 pitch = rig.plan.tones[0].pitch;
        REQUIRE(pitch == 48 || pitch == 60 || pitch == 72);
        lower = lower || pitch == 48;
        middle = middle || pitch == 60;
        higher = higher || pitch == 72;
        REQUIRE(latest_route(rig.state) == (pitch == 48 ? chance::kRouteDown
                                         : pitch == 72 ? chance::kRouteUp : chance::kRouteStraight));
    }
    REQUIRE(lower && middle && higher);
}

void every_step_and_octave_stays_in_the_midi_range() {
    for (opxy::u32 pick = 0; pick < 13; ++pick) {
        Rig rig;
        choose(rig.controls, 2, pick, 13);   // down pick
        choose(rig.controls, 3, 4, 5);        // four octaves of range
        bool clamped = false;
        for (opxy::u32 i = 0; i < 200; ++i) {
            rig.plan = Plan();
            REQUIRE(chance::press(rig.state, rig.controls, 0, 100, rig.plan));
            REQUIRE(rig.plan.count == 1);
            REQUIRE(rig.plan.tones[0].pitch <= 127);
            clamped = clamped || rig.plan.tones[0].pitch == 0;
        }
        REQUIRE(clamped);  // the lowest note with a downward step sits on 0
    }
    Rig rig;
    choose(rig.controls, 1, 12, 13);  // up 12
    choose(rig.controls, 3, 4, 5);    // four octaves of range
    bool clamped = false;
    for (opxy::u32 i = 0; i < 400; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 127, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
        REQUIRE(rig.plan.tones[0].pitch <= 127);
        clamped = clamped || rig.plan.tones[0].pitch == 127;
    }
    REQUIRE(clamped);
}

void the_velocity_of_the_press_is_kept() {
    Rig rig;
    choose(rig.controls, 1, 3, 13);
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 99, rig.plan));
    REQUIRE(rig.plan.count == 1);
    REQUIRE(rig.plan.tones[0].velocity == 99);
    REQUIRE(rig.plan.tones[0].delay == 0);
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 200, rig.plan));
    REQUIRE(rig.plan.tones[0].velocity == 127);
}

void a_dropped_press_then_a_passing_one_leaves_no_trace() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 64, 100, rig.plan));  // taken silently
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 1, 2, 13);
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 64, 100, rig.plan));  // now it sounds
    REQUIRE(rig.plan.count == 1);
    REQUIRE(!chance::release(rig.state, 64));  // stock holds the chord, so stock releases it
}

void the_untouched_state_frees_a_key_an_earlier_roll_silenced() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 57, 100, rig.plan));  // taken silently
    choose(rig.controls, 0, 100, 101);  // Chance 100, Up 0, Down 0, Octave 0
    REQUIRE(!chance::press(rig.state, rig.controls, 57, 100, rig.plan));  // stock plays it now
    REQUIRE(!chance::release(rig.state, 57));  // so stock, not the player, ends it
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 58, 100, rig.plan));
    REQUIRE(chance::release(rig.state, 58));     // a silent key releases once...
    REQUIRE(!chance::release(rig.state, 58));    // ...and a second release is stock's
}

void reset_forgets_all_roots_and_keeps_the_roll_and_ring() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 50, 100, rig.plan));
    choose(rig.controls, 0, 37, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 51, 100, rig.plan));
    REQUIRE(rig.plan.count == 1);  // seed 0's first chance roll passes 37%
    const opxy::u32 seed = rig.state.seed;
    REQUIRE(seed == 1013904223u);
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 51, 100, rig.plan));
    REQUIRE(rig.plan.count == 0);  // silent repeat of an outstanding sounding root
    choose(rig.controls, 0, 100, 101);
    REQUIRE(!chance::press(rig.state, rig.controls, 52, 100, rig.plan));  // identity root
    REQUIRE(rig.state.serial == 4u);
    REQUIRE(route_at(rig.state, 0) == chance::kRouteDropped);
    REQUIRE(route_at(rig.state, 1) == chance::kRouteStraight);  // sounding at the root pitch
    REQUIRE(route_at(rig.state, 2) == chance::kRouteDropped);
    REQUIRE(route_at(rig.state, 3) == chance::kRouteStraight);  // stock identity
    chance::reset(rig.state);
    REQUIRE(rig.state.seed == seed);
    REQUIRE(rig.state.serial == 4u);  // history and serial survive reset
    REQUIRE(route_at(rig.state, 1) == chance::kRouteStraight);
    for (opxy::u32 note = 50; note <= 52; ++note) REQUIRE(!chance::release(rig.state, note));
    choose(rig.controls, 0, 0, 101);
    for (opxy::u32 note = 50; note <= 52; ++note) {
        REQUIRE(chance::press(rig.state, rig.controls, note, 100, rig.plan));
        REQUIRE(rig.plan.count == 0);
        REQUIRE(chance::release(rig.state, note));  // no sounding ownership survived reset
    }
}

// Routes classify the press by its final clamped note, not by the step that
// was drawn. A clamped move that lands on the root is straight.
void ring_records_directions_from_the_final_clamped_pitch() {
    Rig rig;
    // Stock identity: 100% with no pitch controls returns false but is a press.
    REQUIRE(!chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);

    // Dropped press.
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(latest_route(rig.state) == chance::kRouteDropped);

    // Seed 2 rolls 15521, selecting the second of two choices.
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 1, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 72);
    REQUIRE(latest_route(rig.state) == chance::kRouteUp);

    // The same roll picks -down from {0, -down}.
    choose(rig.controls, 1, 0, 13);
    choose(rig.controls, 2, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 48);
    REQUIRE(latest_route(rig.state) == chance::kRouteDown);

    // Clamped at MIDI 0 or 127: the final note equals the root, so straight.
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 0, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 0);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
    choose(rig.controls, 2, 0, 13);
    choose(rig.controls, 1, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 127, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 127);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);

    // Octave shifting alone sets the direction, and a lower octave clamped to
    // 0 from root 0 is straight.
    choose(rig.controls, 1, 0, 13);
    choose(rig.controls, 3, 1, 5);
    bool saw_up = false, saw_down = false, saw_clamped = false;
    for (opxy::u32 seed = 0; seed < 200; ++seed) {
        rig.state.seed = seed;
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        const opxy::u32 pitch = rig.plan.tones[0].pitch;
        REQUIRE(pitch == 48 || pitch == 60 || pitch == 72);
        REQUIRE(latest_route(rig.state) ==
                (pitch > 60 ? chance::kRouteUp
               : pitch < 60 ? chance::kRouteDown : chance::kRouteStraight));
        saw_up = saw_up || pitch == 72;
        saw_down = saw_down || pitch == 48;
        rig.state.seed = seed;
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 0, 100, rig.plan));
        REQUIRE(rig.plan.tones[0].pitch <= 12);
        if (rig.plan.tones[0].pitch == 0) {
            REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
            saw_clamped = true;
        }
    }
    REQUIRE(saw_up && saw_down && saw_clamped);
}

// The latest sixteen valid presses stay in order: slot wrap, serial wrap and
// a reset in the middle of the history.
void ring_keeps_the_latest_sixteen_in_order() {
    Rig rig;
    // Alternate drop (3) and stock straight (0) for sixteen presses.
    for (opxy::u32 i = 0; i < 16; ++i) {
        choose(rig.controls, 0, (i & 1u) ? 100u : 0u, 101);
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan) == (i % 2u == 0u));
        REQUIRE(latest_route(rig.state) == ((i & 1u) ? chance::kRouteStraight : chance::kRouteDropped));
    }
    REQUIRE(rig.state.serial == 16u);
    // Four more drops overwrite slots 0..3 and leave the rest.
    choose(rig.controls, 0, 0, 101);
    for (opxy::u32 i = 0; i < 4; ++i) {
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        REQUIRE(rig.state.serial == 17u + i);
    }
    REQUIRE(rig.state.serial == 20u);
    for (opxy::u32 slot = 0; slot < 4; ++slot) REQUIRE(rig.state.routes[slot] == chance::kRouteDropped);
    for (opxy::u32 i = 4; i < 16; ++i)
        REQUIRE(rig.state.routes[i] == ((i & 1u) ? chance::kRouteStraight : chance::kRouteDropped));

    // A reset does not clear the ring or move the serial.
    const opxy::u32 serial = rig.state.serial;
    const opxy::u32 newest = rig.state.routes[(serial - 1u) & 15];
    chance::reset(rig.state);
    REQUIRE(rig.state.serial == serial);
    REQUIRE(rig.state.routes[(serial - 1u) & 15] == newest);

    // Serial wrap at 2^32: writes slot 15, then serial 0 writes slot 0.
    rig.state.serial = 0xffffffffu;
    choose(rig.controls, 0, 100, 101);  // stock identity, straight
    REQUIRE(!chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.serial == 0u);
    REQUIRE(rig.state.routes[15] == chance::kRouteStraight);
    choose(rig.controls, 0, 0, 101);  // drop
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.serial == 1u);
    REQUIRE(rig.state.routes[0] == chance::kRouteDropped);
}

// Several notes between frames each get their own ring entry, in press order.
void ring_keeps_every_press_between_frames() {
    Rig rig;
    opxy::u32 shown = rig.state.serial;
    // One burst: stock identity, drop, up, down, clamped-straight, drop.
    REQUIRE(!chance::press(rig.state, rig.controls, 60, 100, rig.plan));  // identity straight
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 61, 100, rig.plan));    // drop
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 1, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 62, 100, rig.plan));    // up 74
    choose(rig.controls, 1, 0, 13);
    choose(rig.controls, 2, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 63, 100, rig.plan));    // down 51
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 0, 100, rig.plan));     // down clamped to 0 straight
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 64, 100, rig.plan));    // drop
    const opxy::u32 expected[6] = {
        chance::kRouteStraight, chance::kRouteDropped, chance::kRouteUp,
        chance::kRouteDown, chance::kRouteStraight, chance::kRouteDropped,
    };
    REQUIRE(rig.state.serial - shown == 6u);
    for (opxy::u32 i = 0; i < 6; ++i) REQUIRE(route_at(rig.state, shown + i) == expected[i]);
    // A display frame reading from its old serial sees all six, including the
    // two notes that arrived within the same frame interval.
    shown = rig.state.serial;
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 2, 0, 13);
    choose(rig.controls, 3, 1, 5);
    for (opxy::u32 i = 0; i < 3; ++i) {
        rig.state.seed = 0;
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    }
    REQUIRE(rig.state.serial - shown == 3u);  // nothing coalesced
}

// The ring keeps the signed octave roll actually drawn for each press, not
// the net semitones left after its step and clamp. Dropped and pass-through
// presses draw no octave and store zero.
void ring_records_the_signed_octave_roll() {
    Rig rig;
    // Stock identity: no roll, straight route, octave 0.
    const opxy::u32 seed = rig.state.seed;
    REQUIRE(!chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == seed);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == 0);

    // Dropped with an octave range set: still no roll and octave 0.
    choose(rig.controls, 0, 0, 101);
    choose(rig.controls, 3, 4, 5);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == seed);
    REQUIRE(latest_route(rig.state) == chance::kRouteDropped);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == 0);

    // Opposite semitone and octave: up 5 with octave -1. Seed 2 rolls 15521
    // (picks +5) then 30144 (picks -1 of -1, 0, +1). The note lands at 53,
    // yet the stored octave is the drawn -1, not the net -7 semitones.
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 1, 5, 13);
    choose(rig.controls, 2, 0, 13);
    choose(rig.controls, 3, 1, 5);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 53);
    REQUIRE(latest_route(rig.state) == chance::kRouteDown);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == -1);

    // Opposite semitone cancelling the octave: +12 and -1 on root 60 leaves
    // the pitch straight, while the stored octave stays the drawn -1.
    choose(rig.controls, 1, 12, 13);
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 60);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == -1);

    // Low clamp: range 2, seed 0 rolls 15470, picking -2 of -2..+2. Root 0
    // clamps to 0 (straight route), and the stored octave is still -2.
    choose(rig.controls, 1, 0, 13);
    choose(rig.controls, 3, 2, 5);
    rig.state.seed = 0;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 0, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 0);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == -2);

    // High clamp: range 1, seed 0 rolls 15470, picking +1 of -1..+1. Root
    // 127 clamps to 127 (straight route), and the stored octave is +1.
    choose(rig.controls, 3, 1, 5);
    rig.state.seed = 0;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 127, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 127);
    REQUIRE(latest_route(rig.state) == chance::kRouteStraight);
    REQUIRE(octave_at(rig.state, rig.state.serial - 1u) == 1);

    // Ring slot wrap stores route and octave together: serial 0xffffffff
    // writes slot 15 with octave +1, then serial 0 writes slot 0 with -2.
    rig.state.serial = 0xffffffffu;
    rig.state.seed = 2;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 72);
    REQUIRE(rig.state.serial == 0u);
    REQUIRE(rig.state.routes[15] == static_cast<opxy::u8>(chance::kRouteUp));
    REQUIRE(octave_at(rig.state, 0xffffffffu) == 1);
    choose(rig.controls, 3, 2, 5);
    rig.state.seed = 0;
    rig.plan = Plan();
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.tones[0].pitch == 36);
    REQUIRE(rig.state.serial == 1u);
    REQUIRE(rig.state.routes[0] == static_cast<opxy::u8>(chance::kRouteDown));
    REQUIRE(octave_at(rig.state, 0u) == -2);
}

void pressing_the_same_key_twice_stays_consistent() {
    Rig rig;
    choose(rig.controls, 0, 0, 101);
    for (opxy::u32 i = 0; i < 20; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 62, 100, rig.plan));
        REQUIRE(rig.plan.count == 0);
    }
    REQUIRE(chance::release(rig.state, 62));
    choose(rig.controls, 0, 100, 101);
    choose(rig.controls, 1, 4, 13);
    for (opxy::u32 i = 0; i < 20; ++i) {
        rig.plan = Plan();
        REQUIRE(chance::press(rig.state, rig.controls, 62, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
    }
    REQUIRE(!chance::release(rig.state, 62));
}

void a_silent_repeat_preserves_the_sounding_roots_release() {
    Rig rig;
    choose(rig.controls, 1, 5, 13);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.count == 1);
    REQUIRE(rig.plan.tones[0].pitch == 60);
    choose(rig.controls, 0, 0, 101);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.plan.count == 0);
    REQUIRE(chance::press(rig.state, rig.controls, 61, 100, rig.plan));
    REQUIRE(chance::release(rig.state, 61));  // another silent root owns only its own release
    REQUIRE(!chance::release(rig.state, 60));  // stock still owns root 60's sounding note
    REQUIRE(!chance::release(rig.state, 60));
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(chance::release(rig.state, 60));  // the previous release cleared both kinds of ownership
}

void unchanged_probability_repeats_keep_the_sounding_roots_release() {
    Rig rig;
    choose(rig.controls, 0, 50, 101);
    for (opxy::u32 i = 0; i < 2; ++i) {
        REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
        REQUIRE(rig.plan.count == 1);
        REQUIRE(rig.plan.tones[0].pitch == 60);
    }
    REQUIRE(rig.state.seed == 1196435762u);
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == 3519870697u);
    REQUIRE(rig.plan.count == 0);
    REQUIRE(!chance::release(rig.state, 60));  // unchanged controls can roll sound -> silence too
    REQUIRE(chance::press(rig.state, rig.controls, 60, 100, rig.plan));
    REQUIRE(rig.state.seed == 2868466484u);
    REQUIRE(rig.plan.count == 0);
    REQUIRE(chance::release(rig.state, 60));  // this silent press has no older sounding owner
}

void every_root_preserves_sounding_and_identity_releases_across_silent_repeats() {
    for (opxy::u32 identity = 0; identity < 2; ++identity) {
        Rig rig;
        choose(rig.controls, 1, identity ? 0 : 5, 13);
        for (opxy::u32 note = 0; note < 128; ++note) {
            rig.plan = Plan();
            REQUIRE(chance::press(rig.state, rig.controls, note, 100, rig.plan) == !identity);
            REQUIRE(rig.plan.count == (identity ? 0u : 1u));
        }
        choose(rig.controls, 0, 0, 101);
        for (opxy::u32 note = 0; note < 128; ++note) {
            REQUIRE(chance::press(rig.state, rig.controls, note, 100, rig.plan));
            REQUIRE(rig.plan.count == 0);
        }
        REQUIRE(!chance::release(rig.state, 128));
        REQUIRE(!chance::release(rig.state, 0xffffffffu));
        for (opxy::u32 note = 0; note < 128; ++note) {
            REQUIRE(!chance::release(rig.state, note));
            REQUIRE(!chance::release(rig.state, note));
            REQUIRE(chance::press(rig.state, rig.controls, note, 100, rig.plan));
            REQUIRE(chance::release(rig.state, note));  // now purely silent, on every bitmap bit
        }
    }
}

// The set a press draws its semitone from: 0, plus one entry for each step
// whose control is not 0. Its size is what decides whether a roll is spent.
opxy::u32 step_set(opxy::i32 (&set)[3], opxy::u32 up, opxy::u32 down) {
    opxy::u32 count = 0;
    set[count++] = 0;
    if (up) set[count++] = static_cast<opxy::i32>(up);
    if (down) set[count++] = -static_cast<opxy::i32>(down);
    return count;
}

// The engine's own clamp, kept out of the checks that predict a pitch.
opxy::i32 clamped(opxy::i32 pitch) {
    if (pitch < 0) return 0;
    return pitch > 127 ? 127 : pitch;
}

// Every combination the four declared enums can hold, walked to the detent:
// 101 chance buckets, 13 up, 13 down, 5 octave buckets, four notes each. Every
// press is checked against what the contract allows, not against a sample.
void the_whole_control_grid_is_legal() {
    const opxy::u32 kNotes[4] = {0u, 60u, 125u, 127u};  // both clamp ends and two middles
    const opxy::u32 kVelocities[4] = {100u, 99u, 200u, 127u};  // pass through, then cap
    const opxy::u32 kPerBucket = 13u * 13u * 5u * 4u;  // presses inside one chance bucket
    const opxy::u32 kTotal = 101u * kPerBucket;
    Rig rig;
    opxy::u32 presses = 0, sounding = 0, silenced = 0, handed_to_stock = 0;
    opxy::u32 floor_hits = 0, ceiling_hits = 0;
    for (opxy::u32 percent = 0; percent < 101; ++percent) {
        opxy::u32 bucket_sounding = 0, bucket_silenced = 0;
        for (opxy::u32 up = 0; up < 13; ++up) {
            for (opxy::u32 down = 0; down < 13; ++down) {
                for (opxy::u32 octave = 0; octave < 5; ++octave) {
                    choose(rig.controls, 0, percent, 101);
                    choose(rig.controls, 1, up, 13);
                    choose(rig.controls, 2, down, 13);
                    choose(rig.controls, 3, octave, 5);
                    REQUIRE(choice(rig.controls, 0, 101) == percent);
                    REQUIRE(choice(rig.controls, 1, 13) == up);
                    REQUIRE(choice(rig.controls, 2, 13) == down);
                    REQUIRE(choice(rig.controls, 3, 5) == octave);
                    const bool identity = percent == 100u && !up && !down && !octave;
                    opxy::i32 set[3];
                    const opxy::u32 count = step_set(set, up, down);
                    for (opxy::u32 k = 0; k < 4; ++k) {
                        const opxy::u32 note = kNotes[k];
                        const opxy::u32 velocity = kVelocities[k];
                        rig.plan = Plan();
                        const opxy::u32 serial = rig.state.serial;
                        const bool taken = chance::press(rig.state, rig.controls, note, velocity, rig.plan);
                        ++presses;
                        REQUIRE(taken == !identity);
                        REQUIRE(rig.state.serial == serial + 1u);  // every valid press records once
                        REQUIRE(route_at(rig.state, serial) == route_for(note, taken, rig.plan));
                        if (identity) {
                            REQUIRE(rig.plan.count == 0u);  // the plan is left alone for stock
                            REQUIRE(route_at(rig.state, serial) == chance::kRouteStraight);
                            ++handed_to_stock;
                            continue;
                        }
                        REQUIRE(rig.plan.count <= 1u);
                        const bool quiet = rig.plan.count == 0u;
                        REQUIRE(quiet == (route_at(rig.state, serial) == chance::kRouteDropped));
                        if (quiet) {
                            REQUIRE(percent != 100u);  // a full chance never silences a note
                            ++silenced;
                            ++bucket_silenced;
                            continue;
                        }
                        REQUIRE(percent != 0u);  // a zero chance never sounds a note
                        ++sounding;
                        ++bucket_sounding;
                        const opxy::u32 pitch = rig.plan.tones[0].pitch;
                        REQUIRE(pitch <= 127u);
                        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].velocity) ==
                                (velocity > 127u ? 127u : velocity));
                        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].delay) == 0u);
                        bool reached = false, exact = false;
                        for (opxy::u32 c = 0; c < count; ++c) {
                            for (opxy::i32 o = -static_cast<opxy::i32>(octave);
                                 o <= static_cast<opxy::i32>(octave); ++o) {
                                const opxy::i32 moved = static_cast<opxy::i32>(note) + set[c] + 12 * o;
                                if (clamped(moved) != static_cast<opxy::i32>(pitch)) continue;
                                reached = true;
                                if (moved == static_cast<opxy::i32>(pitch)) exact = true;
                            }
                        }
                        REQUIRE(reached);  // a step and an octave from the legal sets, clamped
                        // Away from the clamp ends the pitch is the move itself.
                        if (pitch != 0u && pitch != 127u) REQUIRE(exact);
                        if (pitch == 0u) ++floor_hits;
                        if (pitch == 127u) ++ceiling_hits;
                    }
                }
            }
        }
        if (percent == 0u) REQUIRE(bucket_sounding == 0u && bucket_silenced == kPerBucket);
        else if (percent == 100u)  // the four default-state presses went to stock instead
            REQUIRE(bucket_silenced == 0u && bucket_sounding + 4u == kPerBucket);
        else REQUIRE(bucket_sounding > 0u && bucket_silenced > 0u);
    }
    REQUIRE(presses == kTotal);
    REQUIRE(sounding + silenced + handed_to_stock == kTotal);
    REQUIRE(handed_to_stock == 4u);  // only the default state is left to stock
    REQUIRE(floor_hits > 0u && ceiling_hits > 0u);
}

// The contract's roll budget: none in the identity case or at chance 0,
// a chance roll only at 1..99, then a semitone roll for multiple candidates
// and an octave roll for a nonzero range when the note sounds. Comparing the
// seed and pitch catches extra, missing and reordered rolls.
void every_press_consumes_the_pinned_number_of_rolls() {
    const opxy::u32 kNotes[4] = {0u, 60u, 125u, 127u};
    const opxy::u32 kVelocities[4] = {100u, 99u, 200u, 127u};
    const opxy::u32 kStart = 0x20261112u;  // pinned, so a failure reproduces
    Rig rig;
    opxy::u32 presses = 0, rolls = 0, sounded = 0, still = 0;
    for (opxy::u32 percent = 0; percent < 101; ++percent) {
        for (opxy::u32 up = 0; up < 13; ++up) {
            for (opxy::u32 down = 0; down < 13; ++down) {
                for (opxy::u32 octave = 0; octave < 5; ++octave) {
                    choose(rig.controls, 0, percent, 101);
                    choose(rig.controls, 1, up, 13);
                    choose(rig.controls, 2, down, 13);
                    choose(rig.controls, 3, octave, 5);
                    const bool identity = percent == 100u && !up && !down && !octave;
                    opxy::i32 set[3];
                    const opxy::u32 count = step_set(set, up, down);
                    for (opxy::u32 k = 0; k < 4; ++k) {
                        const opxy::u32 note = kNotes[k];
                        const opxy::u32 seed = kStart + percent;
                        rig.state.seed = seed;
                        opxy::u32 mirror = seed, spent = 0;
                        bool pass = false;
                        opxy::i32 semitone = 0, octaves = 0;
                        if (!identity && percent != 0u) {
                            pass = percent == 100u;
                            if (!pass) {
                                const opxy::u32 gate = next(mirror);
                                ++spent;
                                pass = ((gate * 100u) >> 16) < percent;
                            }
                            if (pass) {
                                if (count > 1u) { semitone = set[next(mirror) % count]; ++spent; }
                                if (octave) {
                                    const opxy::u32 span = 2u * octave + 1u;
                                    octaves = static_cast<opxy::i32>(next(mirror) % span)
                                            - static_cast<opxy::i32>(octave);
                                    ++spent;
                                }
                            }
                        }
                        const opxy::u32 budget = identity || percent == 0u
                            ? 0u : (percent < 100u ? 1u : 0u)
                                + ((pass && count > 1u) ? 1u : 0u) + ((pass && octave) ? 1u : 0u);
                        REQUIRE(spent == budget);
                        rig.plan = Plan();
                        const opxy::u32 serial = rig.state.serial;
                        const bool taken = chance::press(rig.state, rig.controls, note,
                                                         kVelocities[k], rig.plan);
                        ++presses;
                        rolls += spent;
                        REQUIRE(taken == !identity);
                        REQUIRE(rig.state.seed == mirror);  // exactly the pinned rolls
                        REQUIRE(rig.state.serial == serial + 1u);
                        if (!pass) {
                            REQUIRE(rig.plan.count == 0u);
                            REQUIRE(route_at(rig.state, serial) ==
                                    (identity ? chance::kRouteStraight : chance::kRouteDropped));
                            ++still;
                            continue;
                        }
                        REQUIRE(rig.plan.count == 1u);
                        ++sounded;
                        const opxy::u32 wanted = static_cast<opxy::u32>(
                            clamped(static_cast<opxy::i32>(note) + semitone + 12 * octaves));
                        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].pitch) == wanted);
                        REQUIRE(route_at(rig.state, serial) ==
                                (wanted > note ? chance::kRouteUp
                               : wanted < note ? chance::kRouteDown : chance::kRouteStraight));
                    }
                }
            }
        }
    }
    REQUIRE(presses == 101u * 13u * 13u * 5u * 4u);
    REQUIRE(sounded > 0u && still > 0u);
    REQUIRE(rolls > presses && rolls <= 3u * presses);  // one to three, never four
}

// Who owes a non-repeated key its release. The bridge reaches stock's note-off
// only when the player returns false. Empty plans retain any earlier sounding
// root, so the separate repeated-press checks above pin that ownership too.
enum Keeper { kFree = 0, kPlayer = 1, kStock = 2 };

// A stream of keyboard and sequencer events, pinned to a seed so a failure
// reproduces exactly. A key that is down is never pressed again: a keyboard
// holds the key in its scan map, so the chord store sees one note-on per press
// and one note-off per release.
struct Stream {
    Rig rig;
    bool down[128];
    opxy::u8 keeper[128];
    opxy::u32 seed;
    opxy::u32 held, retune_in, presses, releases, by_player, by_stock, highest_held;
    opxy::u32 routes[4];  // presses recorded for each route value
    explicit Stream(opxy::u32 start)
        : rig(), seed(start), held(0), retune_in(0), presses(0), releases(0),
          by_player(0), by_stock(0), highest_held(0), routes() {
        for (opxy::u32 i = 0; i < 128; ++i) { down[i] = false; keeper[i] = kFree; }
    }
    opxy::u32 roll() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 16;
    }
};

// New control settings, at the detent centres, now and then: every press then
// runs under a chance, a pair of steps and an octave range drawn at random.
void retune(Stream& stream) {
    choose(stream.rig.controls, 0, stream.roll() % 101u, 101u);
    choose(stream.rig.controls, 1, stream.roll() % 13u, 13u);
    choose(stream.rig.controls, 2, stream.roll() % 13u, 13u);
    choose(stream.rig.controls, 3, stream.roll() % 5u, 5u);
    stream.rig.controls.lowest_key = 36u + 12u * (stream.roll() % 8u);
}

// A note in the wanted state, random when one can be found quickly. 128 means
// no key is in that state at all.
opxy::u32 pick_note(Stream& stream, bool want_held) {
    opxy::u32 note = stream.roll() % 128u;
    for (opxy::u32 try_ = 0; try_ < 8 && stream.down[note] != want_held; ++try_)
        note = stream.roll() % 128u;
    if (stream.down[note] == want_held) return note;
    for (opxy::u32 n = 0; n < 128; ++n) if (stream.down[n] == want_held) return n;
    return 128u;
}

void press_a_key(Stream& stream, opxy::u32 note, opxy::u32 velocity) {
    Rig& rig = stream.rig;
    REQUIRE(!stream.down[note]);
    REQUIRE(stream.keeper[note] == kFree);
    REQUIRE(!chance::taken(rig.state, note));  // the key was owed to nobody
    rig.plan = Plan();
    const opxy::u32 serial = rig.state.serial;
    const bool taken = chance::press(rig.state, rig.controls, note, velocity, rig.plan);
    REQUIRE(rig.plan.count <= 1u);
    REQUIRE(rig.state.serial == serial + 1u);
    const opxy::u32 route = route_at(rig.state, serial);
    REQUIRE(route <= chance::kRouteDropped);
    REQUIRE(route == route_for(note, taken, rig.plan));
    if (route == chance::kRouteDropped) REQUIRE(rig.plan.count == 0u);
    else if (rig.plan.count == 1u) {
        const opxy::u32 pitch = rig.plan.tones[0].pitch;
        REQUIRE((pitch > note) == (route == chance::kRouteUp));
        REQUIRE((pitch < note) == (route == chance::kRouteDown));
    } else {
        REQUIRE(route == chance::kRouteStraight);  // stock identity
    }
    ++stream.routes[route];
    const opxy::u32 keeper = taken && rig.plan.count == 0u ? kPlayer : kStock;
    if (rig.plan.count) {
        REQUIRE(taken);  // a plan is only heard when the player took the key
        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].pitch) <= 127u);
        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].velocity) ==
                (velocity > 127u ? 127u : velocity));
        REQUIRE(static_cast<opxy::u32>(rig.plan.tones[0].delay) == 0u);
    }
    // The player's own bookkeeping agrees with who the release belongs to.
    REQUIRE(chance::taken(rig.state, note) == (keeper == kPlayer));
    stream.keeper[note] = static_cast<opxy::u8>(keeper);
    stream.down[note] = true;
    ++stream.held;
    ++stream.presses;
    if (stream.held > stream.highest_held) stream.highest_held = stream.held;
}

void release_a_key(Stream& stream, opxy::u32 note) {
    Rig& rig = stream.rig;
    REQUIRE(stream.down[note]);
    const opxy::u32 keeper = stream.keeper[note];
    const bool answered = chance::release(rig.state, note);
    REQUIRE(answered == (keeper == kPlayer));  // one owner, the right one
    REQUIRE(!chance::release(rig.state, note));  // and never the same one twice
    REQUIRE(!chance::taken(rig.state, note));
    stream.down[note] = false;
    stream.keeper[note] = static_cast<opxy::u8>(kFree);
    --stream.held;
    ++stream.releases;
    if (answered) ++stream.by_player; else ++stream.by_stock;
}

// Tens of thousands of presses and releases over the whole key bed under
// controls that keep changing. Every press's ring entry is checked in place.
void run_the_random_stream() {
    Stream stream(0x0c4e5ed2u);
    const opxy::u32 kPresses = 40000u, kReleases = 40000u, kSpins = 20000000u;
    opxy::u32 spins = 0;
    while ((stream.presses < kPresses || stream.releases < kReleases) && spins++ < kSpins) {
        if ((stream.retune_in++ & 31u) == 0u) retune(stream);
        const bool need_press = stream.presses < kPresses;
        const bool need_release = stream.releases < kReleases;
        bool press_now;
        if (!need_press) press_now = false;
        else if (!need_release) press_now = true;
        else press_now = (stream.roll() & 1u) != 0u;
        if (stream.held > 112u && need_release) press_now = false;  // keep room to press
        if (!press_now && stream.held == 0u && need_press) press_now = true;  // never stall
        const opxy::u32 note = pick_note(stream, !press_now);
        if (note == 128u) continue;
        if (press_now) press_a_key(stream, note, stream.roll() & 255u);
        else release_a_key(stream, note);
    }
    REQUIRE(stream.presses == kPresses && stream.releases == kReleases);
    REQUIRE(spins < kSpins);
    while (stream.held) {  // every key still down gets its release
        const opxy::u32 note = pick_note(stream, true);
        REQUIRE(note != 128u);
        release_a_key(stream, note);
    }
    for (opxy::u32 note = 0; note < 128; ++note) {
        REQUIRE(!stream.down[note]);
        REQUIRE(stream.keeper[note] == kFree);
        REQUIRE(!chance::release(stream.rig.state, note));  // no key left the player's
    }
    REQUIRE(stream.by_player + stream.by_stock == stream.releases);
    REQUIRE(stream.by_player * 4u > stream.releases);   // a quarter of releases at least
    REQUIRE(stream.by_player * 4u < 3u * stream.releases);  // and at most three quarters
    REQUIRE(stream.highest_held > 40u);  // the key bed really filled out
    REQUIRE(stream.rig.state.serial == stream.presses);  // releases record nothing
    for (opxy::u32 route = 0; route <= chance::kRouteDropped; ++route)
        REQUIRE(stream.routes[route] > 0u);  // every shape of press occurred
}

void no_key_is_ever_hung() {
    run_the_random_stream();
}

} // namespace

int main() {
    defaults_pass_the_note_to_stock();
    zero_chance_silences_every_note();
    an_unpressed_note_is_not_the_players_to_release();
    half_chance_rolls_every_press();
    full_chance_spends_no_roll_before_the_semitone_choice();
    a_step_up_gives_the_note_or_the_step();
    steps_up_and_down_offer_three_targets();
    the_octave_range_spans_its_offsets();
    every_step_and_octave_stays_in_the_midi_range();
    the_velocity_of_the_press_is_kept();
    a_dropped_press_then_a_passing_one_leaves_no_trace();
    the_untouched_state_frees_a_key_an_earlier_roll_silenced();
    reset_forgets_all_roots_and_keeps_the_roll_and_ring();
    ring_records_directions_from_the_final_clamped_pitch();
    ring_keeps_the_latest_sixteen_in_order();
    ring_keeps_every_press_between_frames();
    ring_records_the_signed_octave_roll();
    pressing_the_same_key_twice_stays_consistent();
    a_silent_repeat_preserves_the_sounding_roots_release();
    unchanged_probability_repeats_keep_the_sounding_roots_release();
    every_root_preserves_sounding_and_identity_releases_across_silent_repeats();
    the_whole_control_grid_is_legal();
    every_press_consumes_the_pinned_number_of_rolls();
    no_key_is_ever_hung();
    std::puts("Chance host tests passed");
    return 0;
}

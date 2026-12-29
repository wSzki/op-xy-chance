#include "display.h"

namespace chance {
namespace {
using namespace opxy::draw;

// Horizontal pixels on the 2:1 grid. At normal speed one Q10 tick moves
// the whole line a quarter-pixel. Speed changes never change the geometry.
const int forkAt = 79, pressAt = 135, firstSwitch = 158, pitch = 50;
const int delivery = 85, shred = 58, spacing = 36, last = firstSwitch + 2 * pitch + delivery;
static_assert(carriers * spacing >= last, "Longest belt must fit between launches on one carrier");
const int firstBox = 37, boxParts = 11;
static_assert(firstBox + carriers * boxParts == Frame::node_count, "Parcel artwork budget");

void hideParts(Frame& f, int first, int count) {
    for (int i = 0; i < count; ++i) conceal(f, first + i);
}

// Each die has five fixed digit outlines followed by the two signs. The
// matrix shears their strokes onto the left face, without skewing the box.
void number(Frame& f, int first, int value, i32 x, i32 y) {
    hideParts(f, first, 7);
    Matrix m = {unit, unit / 2, 0, unit, x, y};
    if (value) {
        m.x -= 3 * unit;
        m.y -= 3 * unit / 2;
        affine(f, first + (value < 0 ? 5 : 6), m);
        m.x += 6 * unit;
        m.y += 3 * unit;
    }
    affine(f, first + (value < 0 ? -value : value), m);
}

void controlsAndDial(Frame& f, const Controls& controls) {
    const u32 choices[] = {kPercentChoices, kStepChoices, kStepChoices, kOctaveChoices};
    for (int i = 0; i < 4; ++i) {
        const u32 n = steps(controls.value[i], choices[i]);
        char* p = f.header[i];
        if (n == 100) *p++ = '1';
        if (n >= 10) *p++ = '0' + (n / 10) % 10;
        *p++ = '0' + n % 10;
        *p = 0;
        if (i == 0) {
            const Turn t = rotation(1450 + 25 * n);
            affine(f, 0, {t.cos * 91 / 100, t.sin + t.cos * 29 / 100,
                          -t.sin * 91 / 100, t.cos - t.sin * 29 / 100, 138 * unit, 55 * unit});
        }
    }
}

void mechanism(Frame& f, const DisplayState& d, int stroke, const int switches[3]) {
    // The three skirt paths use press-local coordinates, the cap its own center.
    for (int i = 1; i <= 3; ++i) affine(f, i, {unit,0,0,unit,256*unit,(73+stroke)*unit});
    affine(f, 4, {unit,0,0,unit,220*unit,(88+stroke)*unit});
    number(f, 5, d.stamp, 250 * unit, 63 * unit);
    for (int i = 12; i < 18; ++i)
        affine(f, i, {d.gate * unit,0,0,unit,163*unit,160*unit+unit/2});
    for (int i = 0; i < 3; ++i) {
        const int target = switches[i];
        const bool exit = target == i;
        const i32 x = (242 + 50*i)*unit, y = (109 + 25*i)*unit;
        affine(f, 18+2*i, {unit,0,0,unit,x,y}, exit ? 1 : 0, fill_and_stroke);
        affine(f, 19+2*i, {unit,0,0,target > i ? -unit : unit,x,y},
               exit ? 0 : target > i ? 1 : 2, opxy::draw::stroke);
    }
    // Slide the chevrons along the eight belt runs, never across a junction.
    const i32 offset = d.phase * unit / 4 - 6 * unit;
    for (int i = 24; i <= 36; ++i) {
        const bool southeast = i == 30 || i == 31 || i == 34 || i == 35;
        const i32 x = i == 36 ? -offset : offset;
        affine(f, i, {unit,0,0,unit,x,southeast ? x/2 : -x/2});
    }
}

int lane(const Parcel& p) {
    return p.route == kRouteUp ? 0 : p.route == kRouteDown ? 2 : 1;
}

void package(Frame& f, int index, const Parcel& p) {
    const int node = firstBox + index * boxParts;
    const int junction = firstSwitch + pitch * lane(p);
    const int distance = p.age * (unit / 4);
    // Start at the feeder. At each bend the slope reverses. Boxes keep the
    // same dimensions, even as they enter the mouth of a receiving dock.
    i32 x = 84*unit + distance, y = 111*unit + distance/2;
    if (distance >= forkAt * unit) {
        if (p.route == kRouteDropped) {
            x -= 2*(distance - forkAt*unit);
            y += clamp(distance - (forkAt+44)*unit, 0, 14*unit) / 2;
        } else {
            y -= distance - forkAt*unit;
            y += clamp(distance - firstSwitch*unit, 0, (junction-firstSwitch)*unit);
        }
    }
    for (int j = 0; j < 4; ++j) affine(f, node+j, {unit,0,0,unit,x,y});
    if (p.route != kRouteDropped && distance >= pressAt * unit)
        number(f, node+4, p.octave, x - 7*unit, y - 3*unit - unit/2);
    else hideParts(f, node+4, 7);
}

int beltEnd(const Parcel& p) {
    return 4 * (p.route == kRouteDropped ? forkAt + shred
                                         : firstSwitch + pitch * lane(p) + delivery);
}

// A note owns its history slot only until launch. Copy its route and stamp
// onto a carrier so player history can wrap without erasing moving boxes.
int advance(DisplayState& d, const State& player, int dt) {
    const u32 serial = player.serial;
    if (!d.initialized) {
        d.seen = serial;
        d.initialized = 1;
    }
    const u32 pending = serial - d.seen;
    if (pending > 16) d.seen = serial - 16;

    // A single note keeps the normal speed. Each additional waiting note
    // adds 25%, up to 3x. Moving a full box spacing per frame would make
    // a line of identical cartons look stationary under sustained load.
    const int gap = spacing * 4;
    const int pressure = clamp(int(serial - d.seen) - 1, 0, 8);
    int travel = clamp(dt + dt * pressure / 4, 0, (spacing - 4)*4);
    // Show every arrival within the final 12 pixels of its dock. Limit
    // the whole belt, not one carton, or the following carton catches up.
    for (const Parcel& p : d.parcels) {
        if (p.age < 0) continue;
        const int remaining = beltEnd(p) - p.age;
        if (remaining > 12*4 && remaining <= travel) travel = remaining - 1;
    }
    for (Parcel& p : d.parcels) {
        if (p.age < 0) continue;
        p.age += travel;
        if (p.age >= beltEnd(p)) p.age = -1;
    }
    if (!pending || d.parcels[d.next].age >= 0) return travel;

    const int previous = d.parcels[d.next ? d.next-1 : carriers-1].age;
    if (previous >= 0 && previous < gap) return travel;
    // Carry the fraction of a frame past the launch point into the new
    // position. Rounding every launch up to a frame loses throughput.
    const int offset = previous >= gap && previous - gap < travel ? previous - gap : 0;
    const u32 slot = d.seen & 15u;
    d.parcels[d.next] = {offset, player.routes[slot], player.octaves[slot]};
    if (++d.next == carriers) d.next = 0;
    ++d.seen;
    return travel;
}
} // namespace

inline void display_reset(DisplayState& d) {
    d.initialized = d.next = 0;
    d.seen = 0;
    d.phase = 24;
    d.stamp = 0;
    d.destination = -1;
    d.gate = 1;
    for (auto& p : d.parcels) p.age = -1;
}

inline void display(DisplayState& d, const State& player, const Controls& controls,
                    const opxy::draw::Input& input, Frame& frame) {
    using namespace opxy::draw;
    controlsAndDial(frame, controls);
    const int dt = clamp(input.elapsed, 0, 102);
    const int travel = advance(d, player, dt);
    int count = 0, plunge = 0;
    int switches[] = {-1,-1,-1};
    int index = d.next;
    for (int i = 0; i < carriers; ++i) {
        const Parcel& p = d.parcels[index];
        if (++index == carriers) index = 0;
        if (p.age < 0) continue;
        const bool reject = p.route == kRouteDropped;
        const int target = lane(p);
        package(frame, count++, p);
        const int pos = p.age / 4;
        if (pos >= forkAt-16 && pos < forkAt+20) d.gate = reject ? -1 : 1;
        if (reject) continue;
        if (pos >= pressAt-15 && pos < pressAt+21) {
            d.stamp = p.octave;
            const int offset = pos - pressAt;
            plunge = clamp(6 - (offset < 0 ? -offset : offset)/2, 0, 6);
        }
        if (pos >= firstSwitch-12) d.destination = target;
        // Keep a switch under a passing box independent of the next box.
        for (int k = 0; k <= target; ++k) {
            const int offset = pos - (firstSwitch + k*pitch);
            if (offset >= -12 && offset < 24) switches[k] = target;
        }
    }
    for (int k = 0; k < 3; ++k) if (switches[k] < 0) switches[k] = d.destination;
    hideParts(frame, firstBox + count*boxParts, (carriers-count)*boxParts);
    if (count) d.phase = (d.phase + travel) % 48;
    mechanism(frame, d, plunge, switches);
}
} // namespace chance

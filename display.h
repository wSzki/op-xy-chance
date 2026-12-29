#pragma once
#include <opxy/draw.hpp>

namespace chance {
using Frame = opxy::draw::AffineFrame<0, 0, 147, 0, 3>;
constexpr int carriers = 10;
struct Parcel {
    opxy::i32 age;  // Belt travel in quarter-pixels; negative means free.
    opxy::u8 route;
    signed char octave;
};
struct DisplayState {
    opxy::u32 seen;  // Next unread press, independent of the carrier ring.
    opxy::u8 next, initialized;
    opxy::i32 phase, gate, stamp, destination;
    Parcel parcels[carriers];
};
} // namespace chance

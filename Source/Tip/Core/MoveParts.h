// Small helpers shared by the parts that run on every player's machine. Only for Mirror, Motion, Aids and Hands (.cpp).
#pragma once

#include <cstddef>

namespace tip::moveparts {

constexpr double HALF_TURN = 3.141592653589793, QUARTER_TURN = 1.5707963267948966;

inline std::size_t nth(int i) { return static_cast<std::size_t>(i); }
double limited(double v, double lo, double hi);
double between(double a, double b, double share);   // share 0 = a, 1 = b
double ease(double dt, double speed);               // share of the way to go in this frame: the same at every frame rate
double turned(double from, double to, double share);               // angles, the short way round

} // namespace tip::moveparts

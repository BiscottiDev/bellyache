#include "MoveParts.h"
#include "JsMath.h"

#include "FpStrictBegin.h"

namespace tip::moveparts {

double limited(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

double between(double a, double b, double share) { return a + (b - a) * share; }

double ease(double dt, double speed) { return 1 - js::exp(-dt * speed); }

double turned(double from, double to, double share) {
    double d = js::rem(to - from, 6.2831853);
    if (d > 3.14159265) d -= 6.2831853;
    if (d < -3.14159265) d += 6.2831853;
    return from + d * share;
}

} // namespace tip::moveparts

#include "FpStrictEnd.h"

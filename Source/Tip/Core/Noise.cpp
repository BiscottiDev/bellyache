#include "Noise.h"
#include "JsMath.h"

#include <cmath>
#include <cstdint>

#include "FpStrictBegin.h"

namespace tip {

double Rng::next() {
    const std::uint32_t a = static_cast<std::uint32_t>(state_) + 0x6d2b79f5u;
    state_ = static_cast<std::int32_t>(a);
    std::uint32_t t = (a ^ (a >> 15)) * (1u | a);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
}

double Rng::range(double lo, double hi) { return lo + (hi - lo) * next(); }

int Rng::whole(int lo, int hi) { return lo + static_cast<int>(std::floor((hi - lo + 1) * next())); }

double hash3(std::int32_t x, std::int32_t y, std::int32_t z, std::int32_t seed) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u
        + static_cast<std::uint32_t>(z) * 1274126177u + static_cast<std::uint32_t>(seed) * 974711u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<double>(h ^ (h >> 16)) / 4294967296.0;
}

double valueNoise(double x, double y, double z, std::int32_t seed) {
    const double fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const std::int32_t xi = js::toInt32(fx), yi = js::toInt32(fy), zi = js::toInt32(fz);
    double u = x - fx, v = y - fy, w = z - fz;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    w = w * w * (3 - 2 * w);
    const double a = hash3(xi, yi, zi, seed), b = hash3(xi + 1, yi, zi, seed);
    const double c = hash3(xi, yi + 1, zi, seed), d = hash3(xi + 1, yi + 1, zi, seed);
    const double e = hash3(xi, yi, zi + 1, seed), f = hash3(xi + 1, yi, zi + 1, seed);
    const double g = hash3(xi, yi + 1, zi + 1, seed), h = hash3(xi + 1, yi + 1, zi + 1, seed);
    const double x1 = a + (b - a) * u, x2 = c + (d - c) * u, x3 = e + (f - e) * u, x4 = g + (h - g) * u;
    const double y1 = x1 + (x2 - x1) * v, y2 = x3 + (x4 - x3) * v;
    return (y1 + (y2 - y1) * w) * 2 - 1;
}

} // namespace tip

#include "FpStrictEnd.h"

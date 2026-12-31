// Small deterministic random numbers and value noise. From shared/noise.js.
#pragma once

#include <cstdint>

namespace tip {

class Rng {
public:
    explicit Rng(std::int32_t seed = 0) : state_(seed) {}
    double next();                                  // 0 <= x < 1
    double range(double lo, double hi);
    int whole(int lo, int hi);                      // lo and hi included
    std::int32_t state() const { return state_; }
private:
    std::int32_t state_;
};

double hash3(std::int32_t x, std::int32_t y, std::int32_t z, std::int32_t seed);          // 0 <= x < 1
double valueNoise(double x, double y, double z, std::int32_t seed);                       // -1 .. 1

} // namespace tip

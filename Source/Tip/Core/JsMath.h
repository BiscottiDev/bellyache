// The arithmetic of the browser version, bit for bit.
//
// The iceberg, its treasures and all prices come out of formulas that were tuned (and saved) in JavaScript. Add, multiply
// and square root agree everywhere, but sine, exponential and friends differ in the last digit between C runtimes, and
// that would grow a slightly different iceberg from the same seed. These are ports of the functions the JavaScript engine
// uses, so every compiler gives the same result. The rules only use these, never the ones from <cmath>.
#pragma once

#include <cstdint>
#include <string>

namespace tip::js {

double sin(double x);
double cos(double x);
double asin(double x);
double acos(double x);
double atan(double x);
double atan2(double y, double x);
double exp(double x);
double log(double x);
double log10(double x);
double pow(double x, double y);
double cbrt(double x);
double hypot(double x, double y);
double hypot(double x, double y, double z);

double round(double x);                             // Math.round: halves go up, also below zero
double rem(double x, double y);                     // x % y, has the sign of x
double r2(double x);                                // rounded to two decimals, used wherever numbers are shared or saved
double fixed2(double x);                            // +x.toFixed(2): like r2, but halves are decided by the exact value
std::int32_t toInt32(double x);                     // x | 0
inline std::int32_t mul32(std::int32_t a, std::int32_t b) {   // Math.imul
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(a) * static_cast<std::uint32_t>(b));
}

std::string toFixed(double x, int digits);          // x.toFixed(digits)
std::string toText(double x);                       // String(x): the shortest text that reads back as the same number

} // namespace tip::js

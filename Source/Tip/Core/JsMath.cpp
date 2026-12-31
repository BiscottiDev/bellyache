// The functions in here are the ones the JavaScript engine V8 uses. Most of them come from FreeBSD's msun:
//
// ====================================================
// Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
//
// Developed at SunSoft, a Sun Microsystems, Inc. business.
// Permission to use, copy, modify, and distribute this
// software is freely granted, provided that this notice
// is preserved.
// ====================================================
//
// The order of every single addition matters. Do not tidy up the formulas.
#include "JsMath.h"

#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include "FpStrictBegin.h"

namespace tip::js {
namespace {

using u32 = std::uint32_t;
using i32 = std::int32_t;
using u64 = std::uint64_t;

i32 highWord(double x) { return static_cast<i32>(std::bit_cast<u64>(x) >> 32); }
u32 lowWord(double x) { return static_cast<u32>(std::bit_cast<u64>(x)); }
double fromWords(u32 high, u32 low) { return std::bit_cast<double>((static_cast<u64>(high) << 32) | low); }
double withHigh(double x, u32 high) { return fromWords(high, lowWord(x)); }
double withLow(double x, u32 low) { return fromWords(static_cast<u32>(highWord(x)), low); }
double notANumber() { return std::numeric_limits<double>::quiet_NaN(); }

// ---- sine and cosine ----

double kernelSin(double x, double y, bool hasTail) {
    constexpr double S1 = -1.66666666666666324348e-01, S2 = 8.33333333332248946124e-03, S3 = -1.98412698298579493134e-04,
                     S4 = 2.75573137070700676789e-06, S5 = -2.50507602534068634195e-08, S6 = 1.58969099521155010221e-10;
    const i32 ix = highWord(x) & 0x7fffffff;
    if (ix < 0x3e400000 && static_cast<int>(x) == 0) return x;
    const double z = x * x, v = z * x;
    const double r = S2 + z * (S3 + z * (S4 + z * (S5 + z * S6)));
    if (!hasTail) return x + v * (S1 + z * r);
    return x - ((z * (0.5 * y - v * r) - y) - v * S1);
}

double kernelCos(double x, double y) {
    constexpr double C1 = 4.16666666666666019037e-02, C2 = -1.38888888888741095749e-03, C3 = 2.48015872894767294178e-05,
                     C4 = -2.75573143513906633035e-07, C5 = 2.08757232129817482790e-09, C6 = -1.13596475577881948265e-11;
    const i32 ix = highWord(x) & 0x7fffffff;
    if (ix < 0x3e400000 && static_cast<int>(x) == 0) return 1.0;
    const double z = x * x;
    const double r = z * (C1 + z * (C2 + z * (C3 + z * (C4 + z * (C5 + z * C6)))));
    if (ix < 0x3fd33333) return 1.0 - (0.5 * z - (z * r - x * y));
    const double qx = ix > 0x3fe90000 ? 0.28125 : fromWords(static_cast<u32>(ix - 0x00200000), 0);
    const double iz = 0.5 * z - qx, a = 1.0 - qx;
    return a - (iz - (z * r - x * y));
}

// 2/pi in pieces of 24 bits, enough for any double
constexpr i32 TWO_OVER_PI[] = {
    0xA2F983, 0x6E4E44, 0x1529FC, 0x2757D1, 0xF534DD, 0xC0DB62, 0x95993C, 0x439041, 0xFE5163, 0xABDEBB, 0xC561B7, 0x246E3A,
    0x424DD2, 0xE00649, 0x2EEA09, 0xD1921C, 0xFE1DEB, 0x1CB129, 0xA73EE8, 0x8235F5, 0x2EBB44, 0x84E99C, 0x7026B4, 0x5F7E41,
    0x3991D6, 0x398353, 0x39F49C, 0x845F8B, 0xBDF928, 0x3B1FF8, 0x97FFDE, 0x05980F, 0xEF2F11, 0x8B5A0A, 0x6D1F6D, 0x367ECF,
    0x27CB09, 0xB74F46, 0x3F669E, 0x5FEA2D, 0x7527BA, 0xC7EBE5, 0xF17B3D, 0x0739F7, 0x8A5292, 0xEA6BFB, 0x5FB11F, 0x8D5D08,
    0x560330, 0x46FC7B, 0x6BABF0, 0xCFBC20, 0x9AF436, 0x1DA9E3, 0x91615E, 0xE61B08, 0x659985, 0x5F14A0, 0x68408D, 0xFFD880,
    0x4D7327, 0x310606, 0x1556CA, 0x73A8C9, 0x60E27B, 0xC08C6B};

// High words of n * pi/2 for n = 1..32: there the quick way loses digits
constexpr i32 NPIO2_HIGH[] = {
    0x3FF921FB, 0x400921FB, 0x4012D97C, 0x401921FB, 0x401F6A7A, 0x4022D97C, 0x4025FDBB, 0x402921FB, 0x402C463A, 0x402F6A7A, 0x4031475C,
    0x4032D97C, 0x40346B9C, 0x4035FDBB, 0x40378FDB, 0x403921FB, 0x403AB41B, 0x403C463A, 0x403DD85A, 0x403F6A7A, 0x40407E4C, 0x4041475C,
    0x4042106C, 0x4042D97C, 0x4043A28C, 0x40446B9C, 0x404534AC, 0x4045FDBB, 0x4046C6CB, 0x40478FDB, 0x404858EB, 0x404921FB};

// The reduction for huge angles: multiplies by 2/pi with as many digits as it takes
int kernelRemPio2(const double* x, double* y, int e0, int nx) {
    constexpr double PIO2[] = {1.57079625129699707031e+00, 7.54978941586159635335e-08, 5.39030252995776476554e-15, 3.28200341580791294123e-22,
                               1.27065575308067607349e-29, 1.22933308981111328932e-36, 2.73370053816464559624e-44, 2.16741683877804819444e-51};
    constexpr double two24 = 1.67772160000000000000e+07, twon24 = 5.96046447753906250000e-08;
    constexpr int jk = 4, jp = jk;
    double f[20] = {}, fq[20] = {}, q[20] = {};
    i32 iq[20] = {};

    const int jx = nx - 1;
    const int jv = e0 - 3 < 0 ? 0 : (e0 - 3) / 24;
    int q0 = e0 - 24 * (jv + 1);
    for (int i = 0, j = jv - jx; i <= jx + jk; i++, j++) f[i] = j < 0 ? 0.0 : static_cast<double>(TWO_OVER_PI[j]);
    for (int i = 0; i <= jk; i++) {
        double fw = 0.0;
        for (int j = 0; j <= jx; j++) fw += x[j] * f[jx + i - j];
        q[i] = fw;
    }

    int jz = jk, n = 0, ih = 0;
    double z = 0;
    for (;;) {
        z = q[jz];
        for (int i = 0, j = jz; j > 0; i++, j--) {
            const double fw = static_cast<double>(static_cast<i32>(twon24 * z));
            iq[i] = static_cast<i32>(z - two24 * fw);
            z = q[j - 1] + fw;
        }
        z = std::scalbn(z, q0);
        z -= 8.0 * std::floor(z * 0.125);
        n = static_cast<i32>(z);
        z -= static_cast<double>(n);
        ih = 0;
        if (q0 > 0) {
            const int i = iq[jz - 1] >> (24 - q0);
            n += i;
            iq[jz - 1] -= i << (24 - q0);
            ih = iq[jz - 1] >> (23 - q0);
        } else if (q0 == 0) {
            ih = iq[jz - 1] >> 23;
        } else if (z >= 0.5) {
            ih = 2;
        }
        if (ih > 0) {
            n += 1;
            int carry = 0;
            for (int i = 0; i < jz; i++) {
                const int j = iq[i];
                if (carry == 0) {
                    if (j != 0) {
                        carry = 1;
                        iq[i] = 0x1000000 - j;
                    }
                } else {
                    iq[i] = 0xffffff - j;
                }
            }
            if (q0 == 1) iq[jz - 1] &= 0x7fffff;
            else if (q0 == 2) iq[jz - 1] &= 0x3fffff;
            if (ih == 2) {
                z = 1.0 - z;
                if (carry != 0) z -= std::scalbn(1.0, q0);
            }
        }
        if (z != 0.0) break;
        int rest = 0;
        for (int i = jz - 1; i >= jk; i--) rest |= iq[i];
        if (rest != 0) break;
        int k = 1;                                  // all digits cancelled: more of them, please
        while (jk >= k && iq[jk - k] == 0) k++;
        for (int i = jz + 1; i <= jz + k; i++) {
            f[jx + i] = static_cast<double>(TWO_OVER_PI[jv + i]);
            double fw = 0.0;
            for (int j = 0; j <= jx; j++) fw += x[j] * f[jx + i - j];
            q[i] = fw;
        }
        jz += k;
    }

    if (z == 0.0) {
        jz -= 1;
        q0 -= 24;
        while (iq[jz] == 0) {
            jz--;
            q0 -= 24;
        }
    } else {
        z = std::scalbn(z, -q0);
        if (z >= two24) {
            const double fw = static_cast<double>(static_cast<i32>(twon24 * z));
            iq[jz] = static_cast<i32>(z - two24 * fw);
            jz += 1;
            q0 += 24;
            iq[jz] = static_cast<i32>(fw);
        } else {
            iq[jz] = static_cast<i32>(z);
        }
    }
    double fw = std::scalbn(1.0, q0);
    for (int i = jz; i >= 0; i--) {
        q[i] = fw * iq[i];
        fw *= twon24;
    }
    for (int i = jz; i >= 0; i--) {
        fw = 0.0;
        for (int k = 0; k <= jp && k <= jz - i; k++) fw += PIO2[k] * q[i + k];
        fq[jz - i] = fw;
    }
    fw = 0.0;
    for (int i = jz; i >= 0; i--) fw += fq[i];
    y[0] = ih == 0 ? fw : -fw;
    fw = fq[0] - fw;
    for (int i = 1; i <= jz; i++) fw += fq[i];
    y[1] = ih == 0 ? fw : -fw;
    return n & 7;
}

// x = n * pi/2 + y[0] + y[1]
int remPio2(double x, double* y) {
    constexpr double two24 = 1.67772160000000000000e+07, invpio2 = 6.36619772367581382433e-01,
                     pio2_1 = 1.57079632673412561417e+00, pio2_1t = 6.07710050650619224932e-11, pio2_2 = 6.07710050630396597660e-11,
                     pio2_2t = 2.02226624879595063154e-21, pio2_3 = 2.02226624871116645580e-21, pio2_3t = 8.47842766036889956997e-32;
    const i32 hx = highWord(x), ix = hx & 0x7fffffff;
    if (ix <= 0x3fe921fb) {
        y[0] = x;
        y[1] = 0;
        return 0;
    }
    if (ix < 0x4002d97c) {
        const bool closeToPio2 = ix == 0x3ff921fb;
        if (hx > 0) {
            double z = x - pio2_1;
            if (closeToPio2) z -= pio2_2;
            const double t = closeToPio2 ? pio2_2t : pio2_1t;
            y[0] = z - t;
            y[1] = (z - y[0]) - t;
            return 1;
        }
        double z = x + pio2_1;
        if (closeToPio2) z += pio2_2;
        const double t = closeToPio2 ? pio2_2t : pio2_1t;
        y[0] = z + t;
        y[1] = (z - y[0]) + t;
        return -1;
    }
    if (ix <= 0x413921fb) {
        double t = std::fabs(x);
        const i32 n = static_cast<i32>(t * invpio2 + 0.5);
        const double fn = static_cast<double>(n);
        double r = t - fn * pio2_1, w = fn * pio2_1t;
        y[0] = r - w;
        if (!(n < 32 && ix != NPIO2_HIGH[n - 1])) {
            const int j = ix >> 20;
            if (j - ((highWord(y[0]) >> 20) & 0x7ff) > 16) {
                t = r;
                w = fn * pio2_2;
                r = t - w;
                w = fn * pio2_2t - ((t - r) - w);
                y[0] = r - w;
                if (j - ((highWord(y[0]) >> 20) & 0x7ff) > 49) {
                    t = r;
                    w = fn * pio2_3;
                    r = t - w;
                    w = fn * pio2_3t - ((t - r) - w);
                    y[0] = r - w;
                }
            }
        }
        y[1] = (r - y[0]) - w;
        if (hx < 0) {
            y[0] = -y[0];
            y[1] = -y[1];
            return -n;
        }
        return n;
    }
    if (ix >= 0x7ff00000) {
        y[0] = y[1] = x - x;
        return 0;
    }
    const int e0 = (ix >> 20) - 1046;
    double z = fromWords(static_cast<u32>(ix) - (static_cast<u32>(e0) << 20), lowWord(x)), tx[3];
    for (int i = 0; i < 2; i++) {
        tx[i] = static_cast<double>(static_cast<i32>(z));
        z = (z - tx[i]) * two24;
    }
    tx[2] = z;
    int nx = 3;
    while (nx > 0 && tx[nx - 1] == 0.0) nx--;
    const int n = kernelRemPio2(tx, y, e0, nx);
    if (hx < 0) {
        y[0] = -y[0];
        y[1] = -y[1];
        return -n;
    }
    return n;
}

} // namespace

double sin(double x) {
    const i32 ix = highWord(x) & 0x7fffffff;
    if (ix <= 0x3fe921fb) return kernelSin(x, 0.0, false);
    if (ix >= 0x7ff00000) return x - x;
    double y[2];
    switch (remPio2(x, y) & 3) {
        case 0: return kernelSin(y[0], y[1], true);
        case 1: return kernelCos(y[0], y[1]);
        case 2: return -kernelSin(y[0], y[1], true);
        default: return -kernelCos(y[0], y[1]);
    }
}

double cos(double x) {
    const i32 ix = highWord(x) & 0x7fffffff;
    if (ix <= 0x3fe921fb) return kernelCos(x, 0.0);
    if (ix >= 0x7ff00000) return x - x;
    double y[2];
    switch (remPio2(x, y) & 3) {
        case 0: return kernelCos(y[0], y[1]);
        case 1: return -kernelSin(y[0], y[1], true);
        case 2: return -kernelCos(y[0], y[1]);
        default: return kernelSin(y[0], y[1], true);
    }
}

// ---- arcs ----

double atan(double x) {
    constexpr double atanhi[] = {4.63647609000806093515e-01, 7.85398163397448278999e-01, 9.82793723247329054082e-01, 1.57079632679489655800e+00};
    constexpr double atanlo[] = {2.26987774529616870924e-17, 3.06161699786838301793e-17, 1.39033110312309984516e-17, 6.12323399573676603587e-17};
    constexpr double aT[] = {3.33333333333329318027e-01,  -1.99999999998764832476e-01, 1.42857142725034663711e-01,  -1.11111104054623557880e-01,
                             9.09088713343650656196e-02,  -7.69187620504482999495e-02, 6.66107313738753120669e-02,  -5.83357013379057348645e-02,
                             4.97687799461593236017e-02,  -3.65315727442169155270e-02, 1.62858201153657823623e-02};
    const i32 hx = highWord(x), ix = hx & 0x7fffffff;
    if (ix >= 0x44100000) {
        if (x != x) return x + x;
        return hx > 0 ? atanhi[3] + atanlo[3] : -atanhi[3] - atanlo[3];
    }
    int id = -1;
    if (ix < 0x3fdc0000) {
        if (ix < 0x3e400000) return x;
    } else {
        x = std::fabs(x);
        if (ix < 0x3ff30000) {
            if (ix < 0x3fe60000) {
                id = 0;
                x = (2.0 * x - 1.0) / (2.0 + x);
            } else {
                id = 1;
                x = (x - 1.0) / (x + 1.0);
            }
        } else if (ix < 0x40038000) {
            id = 2;
            x = (x - 1.5) / (1.0 + 1.5 * x);
        } else {
            id = 3;
            x = -1.0 / x;
        }
    }
    const double z = x * x, w = z * z;
    const double s1 = z * (aT[0] + w * (aT[2] + w * (aT[4] + w * (aT[6] + w * (aT[8] + w * aT[10])))));
    const double s2 = w * (aT[1] + w * (aT[3] + w * (aT[5] + w * (aT[7] + w * aT[9]))));
    if (id < 0) return x - x * (s1 + s2);
    const double r = atanhi[id] - ((x * (s1 + s2) - atanlo[id]) - x);
    return hx < 0 ? -r : r;
}

double atan2(double y, double x) {
    constexpr double tiny = 1.0e-300, pio4 = 7.8539816339744827900e-01, pio2 = 1.5707963267948965580e+00, pi = 3.1415926535897931160e+00,
                     piLo = 1.2246467991473531772e-16;
    if (x != x || y != y) return x + y;
    const i32 hx = highWord(x), hy = highWord(y), ix = hx & 0x7fffffff, iy = hy & 0x7fffffff;
    if (x == 1.0) return atan(y);
    const int m = ((hy >> 31) & 1) | ((hx >> 30) & 2);
    if (y == 0.0) {
        if (m <= 1) return y;
        return m == 2 ? pi + tiny : -pi - tiny;
    }
    if (x == 0.0) return hy < 0 ? -pio2 - tiny : pio2 + tiny;
    if (ix == 0x7ff00000) {
        if (iy == 0x7ff00000) {
            switch (m) {
                case 0: return pio4 + tiny;
                case 1: return -pio4 - tiny;
                case 2: return 3.0 * pio4 + tiny;
                default: return -3.0 * pio4 - tiny;
            }
        }
        switch (m) {
            case 0: return 0.0;
            case 1: return -0.0;
            case 2: return pi + tiny;
            default: return -pi - tiny;
        }
    }
    if (iy == 0x7ff00000) return hy < 0 ? -pio2 - tiny : pio2 + tiny;
    const int k = (iy - ix) >> 20;
    double z;
    int quadrant = m;
    if (k > 60) {
        z = pio2 + 0.5 * piLo;
        quadrant &= 1;
    } else if (hx < 0 && k < -60) {
        z = 0.0;
    } else {
        z = atan(std::fabs(y / x));
    }
    switch (quadrant) {
        case 0: return z;
        case 1: return -z;
        case 2: return pi - (z - piLo);
        default: return (z - piLo) - pi;
    }
}

namespace {
// the rational approximation shared by asin and acos
double arcRatio(double t) {
    constexpr double pS0 = 1.66666666666666657415e-01, pS1 = -3.25565818622400915405e-01, pS2 = 2.01212532134862925881e-01,
                     pS3 = -4.00555345006794114027e-02, pS4 = 7.91534994289814532176e-04, pS5 = 3.47933107596021167570e-05,
                     qS1 = -2.40339491173441421878e+00, qS2 = 2.02094576023350569471e+00, qS3 = -6.88283971605453293030e-01,
                     qS4 = 7.70381505559019352791e-02;
    const double p = t * (pS0 + t * (pS1 + t * (pS2 + t * (pS3 + t * (pS4 + t * pS5)))));
    const double q = 1.0 + t * (qS1 + t * (qS2 + t * (qS3 + t * qS4)));
    return p / q;
}
constexpr double PIO2_HI = 1.57079632679489655800e+00, PIO2_LO = 6.12323399573676603587e-17;
} // namespace

double asin(double x) {
    constexpr double pio4Hi = 7.85398163397448278999e-01;
    const i32 hx = highWord(x), ix = hx & 0x7fffffff;
    if (ix >= 0x3ff00000) return std::fabs(x) == 1.0 ? x * PIO2_HI + x * PIO2_LO : notANumber();
    if (ix < 0x3fe00000) {
        if (ix < 0x3e400000) return x;
        return x + x * arcRatio(x * x);
    }
    double t = (1.0 - std::fabs(x)) * 0.5;
    const double r = arcRatio(t), s = std::sqrt(t);
    if (ix >= 0x3fef3333) {
        t = PIO2_HI - (2.0 * (s + s * r) - PIO2_LO);
    } else {
        const double w = withLow(s, 0), c = (t - w * w) / (s + w);
        const double p = 2.0 * s * r - (PIO2_LO - 2.0 * c), q = pio4Hi - 2.0 * w;
        t = pio4Hi - (p - q);
    }
    return hx > 0 ? t : -t;
}

double acos(double x) {
    constexpr double pi = 3.14159265358979311600e+00;
    const i32 hx = highWord(x), ix = hx & 0x7fffffff;
    if (ix >= 0x3ff00000) {
        if (std::fabs(x) == 1.0) return hx > 0 ? 0.0 : pi + 2.0 * PIO2_LO;
        return notANumber();
    }
    if (ix < 0x3fe00000) {
        if (ix <= 0x3c600000) return PIO2_HI + PIO2_LO;
        const double r = arcRatio(x * x);
        return PIO2_HI - (x - (PIO2_LO - x * r));
    }
    if (hx < 0) {
        const double z = (1.0 + x) * 0.5, s = std::sqrt(z), r = arcRatio(z);
        const double w = r * s - PIO2_LO;
        return pi - 2.0 * (s + w);
    }
    const double z = (1.0 - x) * 0.5, s = std::sqrt(z), df = withLow(s, 0);
    const double c = (z - df * df) / (s + df), r = arcRatio(z), w = r * s + c;
    return 2.0 * (df + w);
}

// ---- exponential and logarithms ----

double exp(double x) {
    constexpr double ln2Hi = 6.93147180369123816490e-01, ln2Lo = 1.90821492927058770002e-10, invln2 = 1.44269504088896338700e+00,
                     P1 = 1.66666666666666019037e-01, P2 = -2.77777777770155933842e-03, P3 = 6.61375632143793436117e-05,
                     P4 = -1.65339022054652515390e-06, P5 = 4.13813679705723846039e-08, twom1000 = 9.33263618503218878990e-302,
                     two1023 = 8.988465674311579539e307;
    if (x != x) return x + x;
    const bool negative = highWord(x) < 0;
    const u32 hx = static_cast<u32>(highWord(x)) & 0x7fffffff;
    if (hx >= 0x40862e42) {
        if (x > 7.09782712893383973096e+02) return std::numeric_limits<double>::infinity();
        if (x < -7.45133219101941108420e+02) return 0.0;
    }
    double hi = 0.0, lo = 0.0;
    int k = 0;
    if (hx > 0x3fd62e42) {
        if (hx < 0x3ff0a2b2) {
            if (x == 1.0) return 2.718281828459045;
            hi = negative ? x + ln2Hi : x - ln2Hi;
            lo = negative ? -ln2Lo : ln2Lo;
            k = negative ? -1 : 1;
        } else {
            k = static_cast<int>(invln2 * x + (negative ? -0.5 : 0.5));
            const double t = k;
            hi = x - t * ln2Hi;
            lo = t * ln2Lo;
        }
        x = hi - lo;
    } else if (hx < 0x3e300000) {
        return 1.0 + x;
    }
    const double t = x * x;
    const double twopk = fromWords(0x3ff00000u + (static_cast<u32>(k >= -1021 ? k : k + 1000) << 20), 0);
    const double c = x - t * (P1 + t * (P2 + t * (P3 + t * (P4 + t * P5))));
    if (k == 0) return 1.0 - ((x * c) / (c - 2.0) - x);
    const double y = 1.0 - ((lo - (x * c) / (2.0 - c)) - hi);
    if (k >= -1021) return k == 1024 ? y * 2.0 * two1023 : y * twopk;
    return y * twopk * twom1000;
}

double log(double x) {
    constexpr double ln2Hi = 6.93147180369123816490e-01, ln2Lo = 1.90821492927058770002e-10, two54 = 1.80143985094819840000e+16,
                     Lg1 = 6.666666666666735130e-01, Lg2 = 3.999999999940941908e-01, Lg3 = 2.857142874366239149e-01,
                     Lg4 = 2.222219843214978396e-01, Lg5 = 1.818357216161805012e-01, Lg6 = 1.531383769920937332e-01,
                     Lg7 = 1.479819860511658591e-01;
    if (x == 0.0) return -std::numeric_limits<double>::infinity();
    if (x < 0.0) return notANumber();
    i32 hx = highWord(x), k = 0;
    if (hx < 0x00100000) {
        k -= 54;
        x *= two54;
        hx = highWord(x);
    }
    if (hx >= 0x7ff00000) return x + x;
    k += (hx >> 20) - 1023;
    hx &= 0x000fffff;
    i32 i = (hx + 0x95f64) & 0x100000;
    x = withHigh(x, static_cast<u32>(hx | (i ^ 0x3ff00000)));
    k += i >> 20;
    const double f = x - 1.0, dk = static_cast<double>(k);
    if ((0x000fffff & (2 + hx)) < 3) {
        if (f == 0.0) return k == 0 ? 0.0 : dk * ln2Hi + dk * ln2Lo;
        const double R = f * f * (0.5 - 0.33333333333333333 * f);
        return k == 0 ? f - R : dk * ln2Hi - ((R - dk * ln2Lo) - f);
    }
    const double s = f / (2.0 + f), z = s * s, w = z * z;
    i = (hx - 0x6147a) | (0x6b851 - hx);
    const double t1 = w * (Lg2 + w * (Lg4 + w * Lg6)), t2 = z * (Lg1 + w * (Lg3 + w * (Lg5 + w * Lg7))), R = t2 + t1;
    if (i > 0) {
        const double hfsq = 0.5 * f * f;
        return k == 0 ? f - (hfsq - s * (hfsq + R)) : dk * ln2Hi - ((hfsq - (s * (hfsq + R) + dk * ln2Lo)) - f);
    }
    return k == 0 ? f - s * (f - R) : dk * ln2Hi - ((s * (f - R) - dk * ln2Lo) - f);
}

double log10(double x) {
    constexpr double two54 = 1.80143985094819840000e+16, ivln10 = 4.34294481903251816668e-01, log10_2hi = 3.01029995663611771306e-01,
                     log10_2lo = 3.69423907715893078616e-13;
    if (x == 0.0) return -std::numeric_limits<double>::infinity();
    if (x < 0.0) return notANumber();
    i32 hx = highWord(x), k = 0;
    if (hx < 0x00100000) {
        k -= 54;
        x *= two54;
        hx = highWord(x);
    }
    if (hx >= 0x7ff00000) return x + x;
    if (x == 1.0) return 0.0;
    k += (hx >> 20) - 1023;
    const i32 i = k < 0 ? 1 : 0;
    hx = (hx & 0x000fffff) | ((0x3ff - i) << 20);
    const double y = k + i;
    x = withHigh(x, static_cast<u32>(hx));
    const double z = y * log10_2lo + ivln10 * log(x);
    return z + y * log10_2hi;
}

double pow(double x, double y) {
    constexpr double bp[] = {1.0, 1.5}, dpH[] = {0.0, 5.84962487220764160156e-01}, dpL[] = {0.0, 1.35003920212974897128e-08};
    constexpr double two53 = 9007199254740992.0, L1 = 5.99999999999994648725e-01, L2 = 4.28571428578550184252e-01,
                     L3 = 3.33333329818377432918e-01, L4 = 2.72728123808534006489e-01, L5 = 2.30660745775561754067e-01,
                     L6 = 2.06975017800338417784e-01, P1 = 1.66666666666666019037e-01, P2 = -2.77777777770155933842e-03,
                     P3 = 6.61375632143793436117e-05, P4 = -1.65339022054652515390e-06, P5 = 4.13813679705723846039e-08,
                     lg2 = 6.93147180559945286227e-01, lg2H = 6.93147182464599609375e-01, lg2L = -1.90465429995776804525e-09,
                     ovt = 8.0085662595372944372e-0017, cp = 9.61796693925975554329e-01, cpH = 9.61796700954437255859e-01,
                     cpL = -7.02846165095275826516e-09, ivln2 = 1.44269504088896338700e+00, ivln2H = 1.44269502162933349609e+00,
                     ivln2L = 1.92596299112661746887e-08;
    const double inf = std::numeric_limits<double>::infinity();
    const i32 hx = highWord(x), hy = highWord(y);
    const u32 lx = lowWord(x), ly = lowWord(y);
    i32 ix = hx & 0x7fffffff;
    const i32 iy = hy & 0x7fffffff;
    if (y == 0.0) return 1.0;
    if (x != x || y != y) return x + y;

    int yIsInt = 0;                                 // 1 odd, 2 even; only needed for x < 0
    if (hx < 0) {
        if (iy >= 0x43400000) {
            yIsInt = 2;
        } else if (iy >= 0x3ff00000) {
            const int k = (iy >> 20) - 0x3ff;
            if (k > 20) {
                const u32 j = ly >> (52 - k);
                if ((j << (52 - k)) == ly) yIsInt = 2 - static_cast<int>(j & 1);
            } else if (ly == 0) {
                const i32 j = iy >> (20 - k);
                if ((j << (20 - k)) == iy) yIsInt = 2 - (j & 1);
            }
        }
    }
    if (ly == 0) {
        if (iy == 0x7ff00000) {
            if (std::fabs(x) == 1.0) return notANumber();              // unlike in C
            if (ix >= 0x3ff00000) return hy >= 0 ? y : 0.0;
            return hy < 0 ? -y : 0.0;
        }
        if (iy == 0x3ff00000) return hy < 0 ? 1.0 / x : x;
        if (hy == 0x40000000) return x * x;
        if (hy == 0x3fe00000 && hx >= 0) return std::sqrt(x);
    }
    double ax = std::fabs(x);
    if (lx == 0 && (ix == 0x7ff00000 || ix == 0 || ix == 0x3ff00000)) {
        double z = ax;
        if (hy < 0) z = 1.0 / z;
        if (hx < 0) {
            if (((ix - 0x3ff00000) | yIsInt) == 0) z = notANumber();
            else if (yIsInt == 1) z = -z;
        }
        return z;
    }
    if (hx < 0 && yIsInt == 0) return notANumber();
    const double sign = hx < 0 && yIsInt == 1 ? -1.0 : 1.0;

    double t1, t2;
    if (iy > 0x41e00000) {
        if (iy > 0x43f00000) {
            if (ix <= 0x3fefffff) return hy < 0 ? inf : 0.0;
            if (ix >= 0x3ff00000) return hy > 0 ? inf : 0.0;
        }
        if (ix < 0x3fefffff) return hy < 0 ? sign * inf : sign * 0.0;
        if (ix > 0x3ff00000) return hy > 0 ? sign * inf : sign * 0.0;
        const double t = ax - 1.0, w = (t * t) * (0.5 - t * (0.3333333333333333333333 - t * 0.25));
        const double u = ivln2H * t, v = t * ivln2L - w * ivln2;
        t1 = withLow(u + v, 0);
        t2 = v - (t1 - u);
    } else {
        int n = 0;
        if (ix < 0x00100000) {
            ax *= two53;
            n -= 53;
            ix = highWord(ax);
        }
        n += (ix >> 20) - 0x3ff;
        const i32 j = ix & 0x000fffff;
        ix = j | 0x3ff00000;
        int k = 0;
        if (j <= 0x3988e) {
            k = 0;
        } else if (j < 0xbb67a) {
            k = 1;
        } else {
            n += 1;
            ix -= 0x00100000;
        }
        ax = withHigh(ax, static_cast<u32>(ix));
        double u = ax - bp[k], v = 1.0 / (ax + bp[k]);
        const double ss = u * v, sH = withLow(ss, 0);
        double tH = fromWords(static_cast<u32>(((ix >> 1) | 0x20000000) + 0x00080000 + (k << 18)), 0);
        double tL = ax - (tH - bp[k]);
        const double sL = v * ((u - sH * tH) - sH * tL);
        double s2 = ss * ss;
        double r = s2 * s2 * (L1 + s2 * (L2 + s2 * (L3 + s2 * (L4 + s2 * (L5 + s2 * L6)))));
        r += sL * (sH + ss);
        s2 = sH * sH;
        tH = withLow(3.0 + s2 + r, 0);
        tL = r - ((tH - 3.0) - s2);
        u = sH * tH;
        v = sL * tH + tL * ss;
        const double pH = withLow(u + v, 0), pL = v - (pH - u);
        const double zH = cpH * pH, zL = cpL * pH + pL * cp + dpL[k];
        const double t = static_cast<double>(n);
        t1 = withLow(((zH + zL) + dpH[k]) + t, 0);
        t2 = zL - (((t1 - t) - dpH[k]) - zH);
    }

    const double y1 = withLow(y, 0), pL = (y - y1) * t1 + y * t2;
    double pH = y1 * t1, z = pL + pH;
    i32 j = highWord(z);
    const i32 i = static_cast<i32>(lowWord(z));
    if (j >= 0x40900000) {
        if (((j - 0x40900000) | i) != 0 || pL + ovt > z - pH) return sign * inf;
    } else if ((j & 0x7fffffff) >= 0x4090cc00) {
        if (((j - static_cast<i32>(0xc090cc00u)) | i) != 0 || pL <= z - pH) return sign * 0.0;
    }
    int n = 0;
    if ((j & 0x7fffffff) > 0x3fe00000) {
        int k = ((j & 0x7fffffff) >> 20) - 0x3ff;
        n = j + (0x00100000 >> (k + 1));
        k = ((n & 0x7fffffff) >> 20) - 0x3ff;
        const double t = fromWords(static_cast<u32>(n & ~(0x000fffff >> k)), 0);
        n = ((n & 0x000fffff) | 0x00100000) >> (20 - k);
        if (j < 0) n = -n;
        pH -= t;
    }
    double t = withLow(pL + pH, 0);
    const double u = t * lg2H, v = (pL - (t - pH)) * lg2 + t * lg2L;
    z = u + v;
    const double w = v - (z - u);
    t = z * z;
    t1 = z - t * (P1 + t * (P2 + t * (P3 + t * (P4 + t * P5))));
    // The original divides by (t1 - 2) only and subtracts the rest afterwards. V8 has the parentheses here, and so must we.
    const double r = (z * t1) / ((t1 - 2.0) - (w + z * w));
    z = 1.0 - (r - z);
    j = highWord(z) + static_cast<i32>(static_cast<u32>(n) << 20);
    if ((j >> 20) <= 0) z = std::scalbn(z, n);
    else z = withHigh(z, static_cast<u32>(j));
    return sign * z;
}

double cbrt(double x) {
    constexpr u32 B1 = 715094163, B2 = 696219795;
    constexpr double P0 = 1.87595182427177009643, P1 = -1.88497979543377169875, P2 = 1.621429720105354466140, P3 = -0.758397934778766047437,
                     P4 = 0.145996192886612446982;
    u32 hx = static_cast<u32>(highWord(x));
    const u32 sign = hx & 0x80000000u;
    hx ^= sign;
    if (hx >= 0x7ff00000u) return x + x;
    double t;
    if (hx < 0x00100000u) {
        if (x == 0.0) return x;
        t = fromWords(0x43500000u, 0) * x;
        t = fromWords(sign | ((static_cast<u32>(highWord(t)) & 0x7fffffffu) / 3 + B2), 0);
    } else {
        t = fromWords(sign | (hx / 3 + B1), 0);
    }
    double r = (t * t) * (t / x);
    t = t * ((P0 + r * (P1 + r * P2)) + ((r * r) * r) * (P3 + r * P4));
    t = std::bit_cast<double>((std::bit_cast<u64>(t) + 0x80000000u) & 0xffffffffc0000000ull);
    const double s = t * t;
    r = x / s;
    const double w = t + t;
    r = (r - t) / (w + r);
    return t + t * r;
}

// ---- the rest of Math ----

namespace {
double hypotOf(const double* v, int count) {
    double max = 0;
    for (int i = 0; i < count; i++) if (std::fabs(v[i]) > max) max = std::fabs(v[i]);
    if (max == std::numeric_limits<double>::infinity()) return max;
    for (int i = 0; i < count; i++) if (v[i] != v[i]) return notANumber();
    if (max == 0) return 0;
    double sum = 0, compensation = 0;
    for (int i = 0; i < count; i++) {
        const double n = std::fabs(v[i]) / max, summand = n * n - compensation, next = sum + summand;
        compensation = (next - sum) - summand;
        sum = next;
    }
    return std::sqrt(sum) * max;
}
} // namespace

double hypot(double x, double y) {
    const double v[] = {x, y};
    return hypotOf(v, 2);
}

double hypot(double x, double y, double z) {
    const double v[] = {x, y, z};
    return hypotOf(v, 3);
}

double round(double x) {
    const double up = std::ceil(x);
    return up - 0.5 > x ? up - 1.0 : up;
}

double rem(double x, double y) { return std::fmod(x, y); }

double r2(double x) { return round(x * 100) / 100; }

std::int32_t toInt32(double x) {
    if (x >= -2147483648.0 && x <= 2147483647.0) return static_cast<i32>(x);
    if (!std::isfinite(x)) return 0;
    const double m = std::fmod(std::trunc(x), 4294967296.0);
    return static_cast<i32>(static_cast<u32>(static_cast<std::int64_t>(m)));
}

// ---- numbers as text ----

namespace {
struct Decimal { double whole; u64 part; };         // whole + part / scale

// a >= 0 is whole + f / 2^k exactly. Rounds halves up on the exact value; scale can be up to 1000 (it has to fit into 64 bits)
Decimal roundExactly(double a, u64 scale) {
    Decimal out{std::floor(a), 0};
    if (const double rest = a - out.whole; rest > 0) {
        int e = 0;
        const u64 f = static_cast<u64>(std::ldexp(std::frexp(rest, &e), 53));
        const int k = 53 - e;                       // e <= 0
        if (k < 64) {
            const u64 n = f * scale, half = u64{1} << (k - 1);
            out.part = (n >> k) + ((n & (half * 2 - 1)) >= half ? 1 : 0);
        }
    }
    if (out.part >= scale) {
        out.part -= scale;
        out.whole += 1;
    }
    return out;
}
} // namespace

std::string toFixed(double x, int digits) {
    if (!std::isfinite(x) || std::fabs(x) >= 1e21) return toText(x);
    u64 scale = 1;
    for (int i = 0; i < digits; i++) scale *= 10;
    const Decimal d = roundExactly(std::fabs(x), scale);
    char text[64];
    const auto end = std::to_chars(text, text + sizeof text, d.whole, std::chars_format::fixed, 0).ptr;
    std::string out(text, end);
    if (digits > 0) {
        std::string tail = std::to_string(d.part);
        out += '.';
        out.append(static_cast<std::size_t>(digits) - tail.size(), '0');
        out += tail;
    }
    if (x < 0) out.insert(out.begin(), '-');
    return out;
}

double fixed2(double x) {
    if (!(std::fabs(x) < 1e13)) return x;           // no digits left to round
    const Decimal d = roundExactly(std::fabs(x), 100);
    const double v = (d.whole * 100 + static_cast<double>(d.part)) / 100;
    return x < 0 ? -v : v;
}

std::string toText(double x) {
    if (x != x) return "NaN";
    if (x == 0) return "0";
    if (!std::isfinite(x)) return x > 0 ? "Infinity" : "-Infinity";
    char text[64];
    const auto end = std::to_chars(text, text + sizeof text, std::fabs(x), std::chars_format::scientific).ptr;
    std::string digits;                             // "1.25e+02" -> "125", 2
    int exponent = 0;
    for (const char* p = text; p != end; p++) {
        if (*p == 'e') {
            const char* q = p + 1;
            if (*q == '+') q++;
            std::from_chars(q, end, exponent);
            break;
        }
        if (*p != '.') digits += *p;
    }
    const int k = static_cast<int>(digits.size()), n = exponent + 1;
    std::string out;
    if (k <= n && n <= 21) {
        out = digits + std::string(static_cast<std::size_t>(n - k), '0');
    } else if (0 < n && n <= 21) {
        out = digits.substr(0, static_cast<std::size_t>(n)) + "." + digits.substr(static_cast<std::size_t>(n));
    } else if (-6 < n && n <= 0) {
        out = "0." + std::string(static_cast<std::size_t>(-n), '0') + digits;
    } else {
        out = digits.substr(0, 1);
        if (k > 1) out += "." + digits.substr(1);
        out += n - 1 < 0 ? "e-" : "e+";
        out += std::to_string(n - 1 < 0 ? 1 - n : n - 1);
    }
    return x < 0 ? "-" + out : out;
}

} // namespace tip::js

#include "FpStrictEnd.h"

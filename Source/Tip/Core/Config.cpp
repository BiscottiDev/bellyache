#include "Config.h"
#include "JsMath.h"

#include "FpStrictBegin.h"

namespace tip {

int layerAtDepth(double depth) {
    int i = LAYER_COUNT - 1;
    while (i > 0 && depth < LAYERS[static_cast<std::size_t>(i)].top) i--;
    return i;
}

int layerAtLocalY(double localY) { return layerAtDepth(PEAK_Y - localY); }

int riseForMelted(double melted) {
    int n = 0;
    while (n + 1 < RISE_COUNT && melted >= RISES[static_cast<std::size_t>(n + 1)].need) n++;
    return n;
}

bool isNight(double clock) { return js::sin((js::rem(clock, DAY_LENGTH) / DAY_LENGTH) * 6.2831853) < -0.53; }

double waveHeight(double x, double z, double clock, double swell) {
    double h = 0;
    for (const Wave& w : WAVES) h += w.amplitude * js::sin((x * w.dirX + z * w.dirZ) * (6.2831853 / w.length) + clock * w.speed);
    return h * swell;
}

double shipBob(double shipX, double clock, double swell) { return waveHeight(shipX, 0, clock, swell) * 0.55; }

} // namespace tip

#include "FpStrictEnd.h"

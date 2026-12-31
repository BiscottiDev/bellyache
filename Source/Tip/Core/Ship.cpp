#include "Ship.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

std::vector<Box> shipBoxes(int cannonLevel) {
    std::vector<Box> out(SHIP_BOXES, SHIP_BOXES + SHIP_BOX_COUNT);
    const double r = cannonLevel > 0 ? 0.6 : 0.68, z = SHIP::cannonZ;
    out.push_back({-r, SHIP::deckY, z - r, r, SHIP::deckY + (cannonLevel > 0 ? 1.75 : 1.18), z + r, false});
    return out;
}

double hullWidth(double z) { return z < 3 ? 1 : js::pow(std::max(0.0, 1 - js::pow((z - 3) / 8.3, 2)), 0.72); }

double railHeight(double z) { return 0.55 + js::pow(std::max(0.0, z - 3), 2) * 0.019; }

Vec3 relicSlot(RelicId id) {
    const int i = isValid(id) ? num(id) : 0;
    return {-1.72 + (i % 4) * 0.67, SHIP::deckY + 0.6 + (i / 4) * 0.66, -6.35 + 2.17};
}

bool atBar(double sx, double y, double z) {
    return std::fabs(sx - SHIP::bottlerX) < 2.5 && std::fabs(z - SHIP::bottlerZ) < 2.3 && y > 0.6 && y < 5;
}

} // namespace tip

#include "FpStrictEnd.h"

#include "Items.h"

#include <cmath>
#include <string>

#include "FpStrictBegin.h"

namespace tip {

std::string iconOf(const Item& item) {
    switch (item.kind) {
        case ItemKind::Loot: return key(item.loot());
        case ItemKind::Relic: return key(item.relic());
        case ItemKind::Crew: return "crew" + std::to_string(item.type);
        case ItemKind::Hat: return std::string("hat_") + key(item.hat());
        default: return key(item.kind);
    }
}

bool isSane(const Item& item) {
    int types = 1;
    switch (item.kind) {
        case ItemKind::Invalid: case ItemKind::Count: return false;
        case ItemKind::Loot: types = countOf<LootId>(); break;
        case ItemKind::Relic: types = countOf<RelicId>(); break;
        case ItemKind::Crew: types = CREW_COUNT; break;
        case ItemKind::Note: types = NOTE_COUNT; break;
        case ItemKind::Hat: types = countOf<HatId>(); break;
        case ItemKind::Chime: types = 3; break;
        default: types = 1000; break;               // the rest has no types, the number is not used
    }
    if (!isValid(item.kind) || item.type < 0 || item.type >= types || item.layer < 0 || item.layer >= LAYER_COUNT) return false;
    const auto within = [](double v, double lo, double hi) { return v >= lo && v <= hi; };          // false for NaN
    return within(item.x, 0, NX * VS) && within(item.y, 0, NY * VS) && within(item.z, 0, NZ * VS) && within(item.r, 0.01, 20)
        && std::isfinite(item.yaw) && within(item.nx, -2, 2) && within(item.ny, -2, 2) && within(item.nz, -2, 2);
}

} // namespace tip

#include "FpStrictEnd.h"

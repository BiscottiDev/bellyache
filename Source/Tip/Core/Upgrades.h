// The team shop: every purchase is shared by everybody, for ever. And the way numbers are written.
// From shared/upgrades.js; the tables live in UpgradesData.cpp (generated).
#pragma once

#include "Config.h"
#include "Ids.h"
#include "Items.h"

#include <array>
#include <cstdint>
#include <string>

namespace tip {

constexpr int TOOL_COUNT = 7;
struct ToolInfo {
    const char* name;
    double heat, radius, range;
    const char* blurb;
};
extern const std::array<ToolInfo, TOOL_COUNT> TOOLS;

constexpr int BRAND_COUNT = 21;
extern const std::array<const char*, BRAND_COUNT> BRANDS;          // the name on the bottle, by level of Price

enum class UpgradeId : std::int8_t {
    Invalid = -1, Tool, Heat, Radius, Range, Crack, Tank, Price, Hose, Flippers, Cannon, Jet, Crew, Goggles, Burrito, Count
};
enum class UpgradeCat : std::int8_t { Invalid = -1, Heat, Water, Move, Crew, Count };
struct UpgradeInfo {
    UpgradeCat cat;
    const char* name;
    int max;                                        // highest level
    double base, growth;                            // cost = base * growth ^ level, rounded to two digits
    std::array<double, 6> costs;                    // Tool has a price list instead
};
const char* key(UpgradeId id);
const char* key(UpgradeCat id);
const char* name(UpgradeCat id);                    // "Heat", "Water", "Moving", "Crew & gear"
const UpgradeInfo& info(UpgradeId id);

using Levels = PerId<UpgradeId, int>;

double upgradeCost(UpgradeId id, int level);        // price of the next level when you own `level`; infinity when maxed
std::string upgradeDesc(UpgradeId id, int level);   // what the next level does
std::string upgradeShow(UpgradeId id, int level);   // the value at this level, "x1.23" or "40 L"

double heatMul(int level);
double radMul(int level);
double tankSize(int level);
double priceMul(int level);
double hoseRate(int level);                         // share of the tank per second
double cannonSpeed(int level);                      // m/s, 0 = no cannon yet
double steamMax(int level);                         // seconds of jetpack, 0 = none yet
double crewShare(int level);                        // heat of a crew penguin compared to yours
double goggleDepth(int level);                      // how deep you can look into the ice, metres
double burritoRadius(int level);                    // metres, 0 = none yet
double burritoCooldown(int level);                  // seconds, before perks

// the numbers behind the pace
namespace TUNE {
constexpr double rate = 0.33;                       // m3/s of fresh snowcap for a bare hair dryer
constexpr double surge = 4, burrito = 11;           // one bite, in seconds of plain melting
constexpr double crew = 0.06, crewStep = 0.015;
constexpr double voyageHard = 3, voyagePrice = 1.1; // per whale you have freed (you also get +100% heat and price)
}

// Melt strength (density * 16 per operation) that yields `power` m3/s on open ice
double opStrength(double power, double radius, double opsPerSecond);

// ---- how numbers are written ----
std::string fmt(double n, int digits = 3);          // 950, 1.23K, 45.6M
std::string money(double n);                        // "$" + fmt(n)
std::string litres(double n);                       // "850 L", "1.2k L" (as in the shop)
std::string percent(double share);                  // 0.123 -> "12%"
std::string duration(double seconds);               // "2 h 5 min", "3 min 20 s", "40 s" (statistics)
std::string countdown(double seconds);              // "1:05", "42 s" (running effects)
std::string withArticle(const std::string& name);   // "a Blue Slush", "an Arctic Highball"

} // namespace tip

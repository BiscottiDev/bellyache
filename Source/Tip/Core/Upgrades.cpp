#include "Upgrades.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

#include "FpStrictBegin.h"

namespace tip {

// ------------------------------------------------------- how numbers look ----

std::string fmt(double n, int digits) {
    constexpr const char* SUFFIX[] = {"", "K", "M", "B", "T", "Qa", "Qi"};
    if (!std::isfinite(n)) return "--";
    const std::string sign = n < 0 ? "-" : "";
    n = std::fabs(n);
    if (n < 1000) return sign + (n < 10 && js::rem(n, 1) != 0 ? js::toFixed(n, 1) : js::toFixed(std::floor(n), 0));
    std::size_t i = 0;
    while (n >= 999.5 && i < std::size(SUFFIX) - 1) {
        n /= 1000;
        i++;
    }
    return sign + (n >= 100 ? js::toFixed(n, 0) : n >= 10 ? js::toFixed(n, 1) : js::toFixed(n, digits - 1)) + SUFFIX[i];
}

std::string money(double n) { return "$" + fmt(n); }

std::string litres(double n) {
    return n >= 1000 ? js::toFixed(n / 1000, n < 10000 ? 1 : 0) + "k L" : js::toText(js::round(n)) + " L";
}

std::string percent(double share) { return js::toText(js::round(share * 100)) + "%"; }

std::string duration(double seconds) {
    const long long s = static_cast<long long>(std::min(1e15, std::max(0.0, js::round(seconds)))), hours = s / 3600, minutes = (s % 3600) / 60;
    if (hours != 0) return std::to_string(hours) + " h " + std::to_string(minutes) + " min";
    if (minutes != 0) return std::to_string(minutes) + " min" + (s % 60 != 0 ? " " + std::to_string(s % 60) + " s" : "");
    return std::to_string(s) + " s";
}

std::string countdown(double seconds) {
    if (!(seconds >= 60)) return js::toText(std::ceil(seconds)) + " s";
    const std::string rest = js::toText(std::floor(js::rem(seconds, 60)));
    return js::toText(std::floor(seconds / 60)) + ":" + (rest.size() < 2 ? "0" : "") + rest;
}

std::string withArticle(const std::string& name) {
    const bool vowel = !name.empty() && std::string("AEIOU").find(name.front()) != std::string::npos;
    return (vowel ? "an " : "a ") + name;
}

// ------------------------------------------------------------ the formulas ----

double heatMul(int level) { return js::pow(1.11, level); }
double radMul(int level) { return js::pow(1.05, level); }
double tankSize(int level) { return 30 * js::pow(1.32, level); }
double priceMul(int level) { return js::pow(1.15, level); }
double hoseRate(int level) { return level > 0 ? 0.012 * js::pow(1.55, level - 1) : 0; }
double cannonSpeed(int level) { return level > 0 ? 21 + level * 5 : 0; }
double steamMax(int level) { return level > 0 ? 0.7 + level * 0.75 : 0; }
double crewShare(int level) { return TUNE::crew + level * TUNE::crewStep; }
double goggleDepth(int level) { return 1.6 + level * 0.75; }
double burritoRadius(int level) { return level > 0 ? 2.1 + level * 0.32 : 0; }
double burritoCooldown(int level) { return std::max(7.0, 19 - level * 1.4); }

double upgradeCost(UpgradeId id, int level) {
    if (!isValid(id) || level < 0 || level >= info(id).max) return std::numeric_limits<double>::infinity();
    const UpgradeInfo& u = info(id);
    const double c = u.costs[0] > 0 ? u.costs[static_cast<std::size_t>(level)] : u.base * js::pow(u.growth, level);
    const double unit = js::pow(10, std::max(0.0, std::floor(js::log10(c)) - 1));    // two digits are enough
    return js::round(c / unit) * unit;
}

double opStrength(double power, double radius, double opsPerSecond) {
    const double perSecond = power / (1.35 * radius * radius * radius);              // share of the density at the centre
    return std::max(1.0, js::round((perSecond * 255 * 16) / opsPerSecond));
}

// ------------------------------------------------------- texts of the shop ----

std::string upgradeDesc(UpgradeId id, int level) {
    switch (id) {
        case UpgradeId::Tool: {
            if (level + 1 >= TOOL_COUNT) return "You are holding a star.";
            const ToolInfo& next = TOOLS[static_cast<std::size_t>(std::max(0, level + 1))];
            return std::string(next.name) + ": " + next.blurb;
        }
        case UpgradeId::Heat: return "+11% melting power.";
        case UpgradeId::Radius: return "+5% melt radius, +10% power.";
        case UpgradeId::Range: return "+1.5 m of range.";
        case UpgradeId::Crack: return "A chance for the ice to CRACK and give way in one big bite.";
        case UpgradeId::Tank: return "+32% tank size.";
        case UpgradeId::Price: return std::string("Rebrand as \"") + BRANDS[static_cast<std::size_t>(std::clamp(level + 1, 0, BRAND_COUNT - 1))] + "\". +15% price.";
        case UpgradeId::Hose: return level > 0 ? "Pumps more of your tank straight to the ship." : "Your tank slowly drains to the ship by itself, wherever you are.";
        case UpgradeId::Flippers: return "+9% walking and swimming speed.";
        case UpgradeId::Cannon: return level > 0 ? "More gunpowder, more altitude." : "Mounts a cannon on the bow. You are the ammunition.";
        case UpgradeId::Jet: return level > 0 ? "More steam, longer flights." : "Hold SPACE in the air. Penguins can fly now.";
        case UpgradeId::Crew: return "Thawed penguins melt harder. Thaw more to grow the crew.";
        case UpgradeId::Goggles: return "See deeper into the ice. Spot the good stuff.";
        case UpgradeId::Burrito: return level > 0 ? "Hotter filling, bigger blast." : "Press G to throw. Frozen outside, molten inside.";
        default: return "";
    }
}

std::string upgradeShow(UpgradeId id, int level) {
    switch (id) {
        case UpgradeId::Tool: return TOOLS[static_cast<std::size_t>(std::clamp(level, 0, TOOL_COUNT - 1))].name;
        case UpgradeId::Heat: return "x" + js::toFixed(heatMul(level), 2);
        case UpgradeId::Radius: return "+" + percent(radMul(level) - 1);
        case UpgradeId::Range: return "+" + js::toFixed(level * 1.5, 1) + " m";
        case UpgradeId::Crack: return level > 0 ? js::toFixed(level * 2.5, 1) + "% /s" : "none";
        case UpgradeId::Tank: return litres(tankSize(level));
        case UpgradeId::Price: return std::string("\"") + BRANDS[static_cast<std::size_t>(std::clamp(level, 0, BRAND_COUNT - 1))] + "\"";
        case UpgradeId::Hose: return level > 0 ? percent(hoseRate(level)) + " tank/s" : "none";
        case UpgradeId::Flippers: return "+" + std::to_string(level * 9) + "%";
        case UpgradeId::Cannon: return level > 0 ? js::toFixed(cannonSpeed(level), 0) + " m/s" : "none";
        case UpgradeId::Jet: return level > 0 ? js::toFixed(steamMax(level), 1) + " s" : "none";
        case UpgradeId::Crew: return percent(crewShare(level)) + " each";
        case UpgradeId::Goggles: return js::toFixed(goggleDepth(level), 1) + " m";
        case UpgradeId::Burrito: return level > 0 ? js::toFixed(burritoRadius(level), 1) + " m blast" : "none";
        default: return "";
    }
}

} // namespace tip

#include "FpStrictEnd.h"

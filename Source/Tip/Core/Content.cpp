#include "Content.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace contentparts {
std::size_t at(int layer) { return static_cast<std::size_t>(layer); }
}

// ------------------------------------------------------------------ blends ----

double mixTotal(const Mix& mix) {
    double sum = 0;
    for (const double v : mix) sum += v;
    return sum;
}

int finestLayer(const Mix& mix) {
    const double total = mixTotal(mix);
    for (int i = LAYER_COUNT - 1; i > 0; i--) if (mix[contentparts::at(i)] > total * 0.1) return i;
    return 0;
}

BlendMatch blendOf(const Mix& mix) {
    BlendMatch out;
    const double total = mixTotal(mix);
    if (!(total >= 5)) return out;
    double best = BLEND_TOLERANCE;
    for (const BlendId id : each<BlendId>()) {
        const Mix& want = info(id).mix;
        double d = 0;
        for (std::size_t i = 0; i < want.size() && d < best; i++) d = std::max(d, std::fabs(mix[i] / total - want[i]));
        if (d >= best) continue;
        best = d;
        out.id = id;
    }
    if (!isValid(out.id)) return out;
    out.q = 1 - best / BLEND_TOLERANCE;
    out.perfect = best <= BLEND_PERFECT;
    return out;
}

LitreValue litreValue(const Mix& mix, double blendBonus, double perfectBonus) {
    LitreValue out;
    const double total = mixTotal(mix);
    if (!(total > 0)) return out;
    double average = 0;
    for (std::size_t i = 0; i < mix.size(); i++) average += (mix[i] / total) * LAYERS[i].price;
    out.value = average;
    out.blend = blendOf(mix);
    if (!isValid(out.blend.id)) return out;
    // the cheap ice in a cocktail counts as better than it is
    const double rich = (average + LAYERS[contentparts::at(finestLayer(mix))].price) / 2;
    out.value = rich * (1 + info(out.blend.id).bonus * (0.5 + 0.5 * out.blend.q) * blendBonus) * (out.blend.perfect ? perfectBonus : 1);
    return out;
}

MixAdvice mixAdvice(const Mix& mix, BlendId recipe, double tankSize) {
    MixAdvice out;
    if (!isValid(recipe)) return out;
    const Mix& want = info(recipe).mix;
    const double total = mixTotal(mix);
    double goal = total, alien = 0;                 // litres the finished drink would have; litres that do not belong in it
    for (std::size_t i = 0; i < mix.size(); i++) {
        if (want[i] > 0) {
            const double v = mix[i] / want[i];
            if (v > goal) {
                goal = v;
                out.worst = static_cast<int>(i);
            }
        } else {
            alien += mix[i];
        }
    }
    goal = std::max(goal, alien / 0.09);
    for (std::size_t i = 0; i < mix.size(); i++) {
        if (!(want[i] > 0)) continue;
        const double missing = want[i] * goal - mix[i];
        if (missing > out.need) {
            out.need = missing;
            out.add = static_cast<int>(i);
        }
    }
    out.over = goal > tankSize * 1.04;
    if (total > 0) {
        out.off = 0;
        for (std::size_t i = 0; i < mix.size(); i++) out.off = std::max(out.off, std::fabs(mix[i] / total - want[i]));
    }
    return out;
}

std::string blendParts(BlendId id, BiomeId biome) {
    std::string out;
    if (!isValid(id)) return out;
    const Mix& mix = info(id).mix;
    for (int i = 0; i < LAYER_COUNT; i++) {
        const double share = mix[contentparts::at(i)];
        if (!(share > 0)) continue;
        if (!out.empty()) out += ", ";
        out += percent(share) + " " + layerInfo(biome, i).name;
    }
    return out;
}

// ----------------------------------------------------- research and perks ----

bool canResearch(ResearchId id, const Research& have) {
    return isValid(id) && !have.has(id) && (!isValid(info(id).need) || have.has(info(id).need));
}

void PerkCards::set(PerkId id, int n) {
    if (!isValid(id)) return;
    if (n > 0) order_.add(id);
    n_[id] = std::max(0, n);
}

std::vector<PerkCards::Card> PerkCards::list() const {
    std::vector<Card> out;
    for (const PerkId id : order_) if (n_[id] > 0) out.push_back({id, n_[id]});
    return out;
}

int gadgetMax(GadgetId id, const Research& research) {
    if (!isValid(id) || !research.has(info(id).node)) return 0;
    return info(id).n + (research.has(ResearchId::G4) ? 1 : 0);
}

const char* weatherIcon(WeatherId id) {
    switch (id) {
        case WeatherId::Blizzard: return "blizzard";
        case WeatherId::Aurora: return "aurora";
        case WeatherId::Meteors: return "meteor";
        case WeatherId::Heatwave: return "sun";
        default: return "";
    }
}

// ------------------------------------------------------------------ orders ----

bool isSane(const Order& o) {
    if (!isValid(o.kind) || o.id <= 0 || o.id >= MOST_THINGS || !(o.n > 0) || o.who < 0 || o.who >= CUSTOMER_COUNT) return false;
    if (o.kind == OrderKind::Water) return o.key >= 0 && o.key < LAYER_COUNT;
    return o.kind != OrderKind::Blend || (o.key >= 0 && o.key < countOf<BlendId>());
}

std::string orderText(const Order& order, BiomeId biome) {
    const std::string n = fmt(order.n);
    switch (order.kind) {
        case OrderKind::Water: return "Deliver " + n + " L of " + layerInfo(biome, order.key).name;
        case OrderKind::Blend: return "Pour " + n + " L of " + info(idAt<BlendId>(order.key)).name;
        case OrderKind::Finds: return "Free " + n + " frozen things";
        case OrderKind::Chunk: return "Break off " + n + " m\xC2\xB3 in one piece";
        case OrderKind::Floe: return "Harvest " + n + " L from floating ice";
        case OrderKind::Dive: return "Jump into the sea from " + n + " m up";
        case OrderKind::Boom: return "Blow up " + n + " burritos";
        case OrderKind::Slap: return "Slap friends " + n + " times. For science";
        case OrderKind::Slide: return "Belly-slide " + n + " m";
        case OrderKind::Vent: return "Set off a steam pocket";
        default: return "";
    }
}

// ---------------------------------------------------------------- icebergs ----

BergMods bergMods(BiomeId biome, const std::vector<TraitId>& traits, int voyage) {
    BergMods m;
    const auto mixIn = [&m](const BergMods& o) {
        m.vents *= o.vents;
        m.embers *= o.embers;
        m.hard *= o.hard;
        m.price *= o.price;
        m.crystals *= o.crystals;
        m.finds *= o.finds;
        m.caves *= o.caves;
        m.brittle *= o.brittle;
        m.storm *= o.storm;
        m.orders += o.orders;
        m.night += o.night;
        m.soft += o.soft;
    };
    if (isValid(biome)) mixIn(info(biome).mods);
    for (const TraitId t : traits) if (isValid(t)) mixIn(info(t).mods);
    // every voyage goes to older waters: harder ice, richer customers
    m.hard *= js::pow(TUNE::voyageHard, voyage);
    m.price *= js::pow(TUNE::voyagePrice, voyage);
    return m;
}

BiomeLayer layerInfo(BiomeId biome, int layer) {
    const std::size_t i = contentparts::at(std::clamp(layer, 0, LAYER_COUNT - 1));
    const BergLayer& look = info(biome).layers[i];
    return {look.name, look.vintage, look.lit, look.deep, look.hue, look.glow, LAYERS[i].top, LAYERS[i].hard, LAYERS[i].price};
}

std::uint32_t layerHue(BiomeId biome, int layer) {
    const std::uint32_t hue = layerInfo(biome, layer).hue;
    return hue == 0xDFF6FF ? 0xC4ECFF : hue;
}

// ------------------------------------------------------------- the numbers ----

JobId Progress::jobOf(int crew) const {
    const JobId job = crew >= 0 && crew < CREW_COUNT ? jobs[contentparts::at(crew)] : JobId::Invalid;
    return isValid(job) ? job : JobId::Melt;
}
bool Progress::hasCrew(int crew) const { return std::find(crewIds.begin(), crewIds.end(), crew) != crewIds.end(); }
bool Progress::hasNote(int note) const { return std::find(notes.begin(), notes.end(), note) != notes.end(); }
bool Progress::canWear(HatId hat) const { return isValid(hat) && (info(hat).free || hats.has(hat)); }

// The order of the factors counts: it decides about the last digit, and that about the ice.
TeamStats teamStats(const Progress& p) {
    const auto level = [&p](UpgradeId id) { return p.levels[id]; };
    const auto has = [&p](ResearchId id) { return p.research.has(id); };
    const auto with = [&p](ResearchId id, double factor) { return p.research.has(id) ? factor : 1.0; };
    PerId<BonusKind, double> bonus;
    bonus.fill(1);
    for (const RelicId id : p.relics) bonus[info(id).bonus] *= info(id).factor;
    const ToolInfo& tool = TOOLS[contentparts::at(std::clamp(level(UpgradeId::Tool), 0, TOOL_COUNT - 1))];
    const double star = 1 + p.voyage;               // each freed whale adds +100%
    const double wide = radMul(level(UpgradeId::Radius)) * bonus[BonusKind::Radius] * with(ResearchId::Hb, 1.1);

    TeamStats st;
    st.tool = level(UpgradeId::Tool);
    st.power = TUNE::rate * tool.heat * heatMul(level(UpgradeId::Heat)) * wide * wide * bonus[BonusKind::Heat] * star
        * with(ResearchId::Core, 1.1) * with(ResearchId::H1, 1.2) * with(ResearchId::H4, 1.5);
    st.radius = tool.radius * wide;
    st.range = tool.range + level(UpgradeId::Range) * 1.5;
    st.crack = level(UpgradeId::Crack) * 0.025;
    st.tank = tankSize(level(UpgradeId::Tank)) * bonus[BonusKind::Tank] * with(ResearchId::Ba, 1.3);
    st.price = priceMul(level(UpgradeId::Price)) * bonus[BonusKind::Price] * star * with(ResearchId::Core, 1.1) * with(ResearchId::B4, 1.5);
    st.brand = BRANDS[contentparts::at(std::clamp(level(UpgradeId::Price), 0, BRAND_COUNT - 1))];
    st.hose = hoseRate(level(UpgradeId::Hose));
    st.speed = 1 + level(UpgradeId::Flippers) * 0.09;
    st.cannon = cannonSpeed(level(UpgradeId::Cannon));
    st.steam = steamMax(level(UpgradeId::Jet)) * (level(UpgradeId::Jet) > 0 ? bonus[BonusKind::Steam] : 1);
    st.crewPower = st.power * crewShare(level(UpgradeId::Crew)) * bonus[BonusKind::Crew] * with(ResearchId::C2, 1.4) * with(ResearchId::C4, 2);
    st.goggles = goggleDepth(level(UpgradeId::Goggles));
    st.burrito = burritoRadius(level(UpgradeId::Burrito));
    st.cruise = bonus[BonusKind::Cruise];
    st.blend = with(ResearchId::B1, 1.25);
    st.perfect = with(ResearchId::B2, 1.4) * 1.1;
    st.pour = with(ResearchId::Ba, 2);
    st.finds = with(ResearchId::La, 1.6);
    st.deep = has(ResearchId::Sa) ? 5 : 0;
    st.floe = with(ResearchId::S2, 1.5);
    st.floeLife = with(ResearchId::S2, 2);
    st.gadget = with(ResearchId::G4, 2);
    st.surge = has(ResearchId::H2) ? (has(ResearchId::H4) ? 1.5 : 1) : 0;
    st.glow = has(ResearchId::Ha);
    st.huddle = has(ResearchId::H3);
    st.special = has(ResearchId::Bb);
    st.happy = has(ResearchId::B3);
    st.jobs = has(ResearchId::C1);
    st.buddy = has(ResearchId::C3);
    st.sonar = has(ResearchId::S1);
    st.hook = has(ResearchId::S3);

    // the iceberg, the crew's jobs and the host's speed setting
    st.mods = bergMods(p.biome, p.traits, p.voyage);
    double bar = 0, fix = 0;
    for (const int i : p.crewIds) {
        const JobId job = p.jobOf(i);
        const bool favourite = FAVOURITE_JOB[contentparts::at(i)] == job;
        if (job == JobId::Bar) bar += favourite ? 0.1 : 0.05;
        if (job == JobId::Fix) fix += favourite ? 0.5 : 0.25;
    }
    st.power /= st.mods.hard;
    st.crewPower /= st.mods.hard;
    st.price *= st.mods.price * (1 + bar);
    st.gadget *= 1 + fix;
    st.power *= p.pace;
    st.crewPower *= p.pace;
    return st;
}

PlayerStats personalStats(const TeamStats& team, const PerkCards& perks) {
    PlayerStats me;
    static_cast<TeamStats&>(me) = team;
    double heat = 1, tank = 1, radius = 1, speed = 1, blend = 1, finds = 1, crack = 1, steam = 1, burritoCd = 1, addCrack = 0, addDeep = 0;
    for (const PerkCards::Card& card : perks.list()) {
        const PerkInfo& p = info(card.id);
        heat *= js::pow(p.heat, card.n);
        tank *= js::pow(p.tank, card.n);
        radius *= js::pow(p.radius, card.n);
        speed *= js::pow(p.speed, card.n);
        blend *= js::pow(p.blend, card.n);
        finds *= js::pow(p.finds, card.n);
        crack *= js::pow(p.crack, card.n);
        steam *= js::pow(p.steam, card.n);
        burritoCd *= js::pow(p.burritoCd, card.n);
        addCrack += p.addCrack * card.n;
        addDeep += p.addDeep * card.n;
    }
    me.power = team.power * heat * radius * radius;
    me.radius = team.radius * radius;
    me.tank = team.tank * tank;
    me.speed = team.speed * speed;
    me.steam = team.steam * steam;
    me.crack = std::min(0.6, (team.crack + addCrack) * crack);
    me.blend = team.blend * blend;
    me.finds = team.finds * finds;
    me.deep = team.deep + addDeep;
    me.burritoCd = burritoCd;
    return me;
}

double burritoWait(const Progress& progress, const PlayerStats& me) {
    return burritoCooldown(progress.levels[UpgradeId::Burrito]) * me.burritoCd;
}

} // namespace tip

#include "FpStrictEnd.h"

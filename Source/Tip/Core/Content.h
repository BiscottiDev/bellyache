// What makes melting more than holding a button: cocktails, orders, research, perks, gadgets, crew jobs, weather and the
// different icebergs you can sail to. From shared/content.js; the tables live in ContentData.cpp (generated).
#pragma once

#include "Config.h"
#include "Ids.h"
#include "Items.h"
#include "Upgrades.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace tip {

// Litres (or shares) of each ice layer, 0 snowcap ... 5 starlit
using Mix = std::array<double, LAYER_COUNT>;
double mixTotal(const Mix& mix);
int finestLayer(const Mix& mix);                    // the finest ice that makes up more than a tenth

// ------------------------------------------------------------------ blends ----
// Pour the right mix and the whole tank sells as something much fancier.
enum class BlendId : std::int8_t {
    Invalid = -1, Slush, Highball, Mint, Fizz, Lagoon, Violet, Nightcap, Aurora, Seasons, Blush, Sunset, Garden, Parfait,
    Cosmo, Milky, Nebula, Deep, Full, Count
};
struct BlendInfo {
    const char* name;
    Mix mix;                                        // shares, together 1
    double bonus;                                   // +30% = 0.3
    const char* text;
    int top;                                        // finest layer in it: shown once that layer has been seen
    int parts;                                      // number of different ices
};
const char* key(BlendId id);
const BlendInfo& info(BlendId id);
constexpr double BLEND_TOLERANCE = 0.12, BLEND_PERFECT = 0.035;

struct BlendMatch {
    BlendId id = BlendId::Invalid;                  // Invalid = just a mix
    double q = 0;                                   // 0..1 how well mixed
    bool perfect = false;
};
BlendMatch blendOf(const Mix& mix);
struct LitreValue {
    double value = 0;                               // dollars a litre before shop prices
    BlendMatch blend;
};
LitreValue litreValue(const Mix& mix, double blendBonus = 1, double perfectBonus = 1.1);

// How far a mix is from a recipe, and which ice to add next to get there
struct MixAdvice {
    int add = -1;                                   // layer to add, -1 = nothing missing
    double need = 0;                                // litres of it
    bool over = false;                              // cannot work any more in a tank of this size ...
    int worst = 0;                                  // ... because there is too much of this layer
    double off = 1;                                 // largest difference in shares, 0 = perfect
};
MixAdvice mixAdvice(const Mix& mix, BlendId recipe, double tankSize);

// ---------------------------------------------------------------- research ----
// The snowflake: six arms, bought with snowflakes, kept for ever.
constexpr int ARM_COUNT = 6;
struct ArmInfo {
    const char* id;
    const char* name;
    std::uint32_t color;
};
extern const std::array<ArmInfo, ARM_COUNT> ARMS;

enum class ResearchId : std::int8_t {
    Invalid = -1, Core,
    H1, H2, Ha, Hb, H3, H4,                         // Heat
    B1, B2, Ba, Bb, B3, B4,                         // The Bar
    G1, G2, Ga, Gb, G3, G4,                         // Gadgets
    C1, C2, Ca, Cb, C3, C4,                         // Crew
    S1, S2, Sa, Sb, S3, S4,                         // Sea & sky
    L1, L2, La, Lb, L3, L4,                         // Fortune
    Count
};
// where it sits on the snowflake: T1..T4 along the arm, A and B are side branches that start at T2
enum class SlotId : std::int8_t { Invalid = -1, Core, T1, T2, A, B, T3, T4, Count };
struct ResearchInfo {
    int arm;                                        // 0..5, -1 for the core
    SlotId slot;
    int cost;                                       // snowflakes
    const char* name;
    const char* text;
    const char* icon;
    ResearchId need;                                // has to be there first; Invalid for the core
    const char* how;                                // which key to press for a new ability, "" if there is none
};
const char* key(ResearchId id);
const ResearchInfo& info(ResearchId id);
using Research = IdSet<ResearchId>;
bool canResearch(ResearchId id, const Research& have);             // not there yet, and what it needs is (cost not checked)

// ------------------------------------------------------------------- perks ----
// Personal, for this iceberg only: pick one of three cards every few rises.
constexpr int PERK_RISE_COUNT = 11;
extern const std::array<int, PERK_RISE_COUNT> PERK_RISES;
enum class PerkId : std::int8_t {
    Invalid = -1, Hot, Belly, Wide, Swift, Mixer, Magpie, Shock, Belt, Rocket, Owl, Bestie, Loner, Tips, Skate, Bomb, Slap,
    Echo, Lungs, Count
};
struct PerkInfo {
    const char* name;
    int rare;                                       // RARITY
    int max;                                        // how many times you can take it
    const char* text;
    const char* icon;
    UpgradeId need;                                 // only offered when the team has this upgrade; Invalid = always
    // multipliers per card, 1 = nothing
    double heat, tank, radius, speed, blend, finds, crack, steam, burritoCd;
    // added per card, 0 = nothing
    double addCrack, addDeep;
};
struct RarityInfo {
    const char* name;                               // "Handy", "Fancy", "Ridiculous"
    std::uint32_t color;
    double weight;
};
constexpr int RARITY_COUNT = 3;
extern const std::array<RarityInfo, RARITY_COUNT> RARITY;
const char* key(PerkId id);
const PerkInfo& info(PerkId id);

// The cards one penguin has picked, in the order of the first pick (the order counts, see IdSet)
class PerkCards {
public:
    struct Card { PerkId id; int n; };
    int count(PerkId id) const { return isValid(id) ? n_[id] : 0; }
    void set(PerkId id, int n);
    void add(PerkId id) { set(id, count(id) + 1); }
    void clear() { *this = PerkCards(); }
    int kinds() const { return order_.size(); }
    std::vector<Card> list() const;
    const IdSet<PerkId>& order() const { return order_; }
private:
    IdSet<PerkId> order_;
    PerId<PerkId, int> n_{};
};

// ----------------------------------------------------------------- gadgets ----
enum class GadgetId : std::int8_t { Invalid = -1, Lamp, Zip, Jelly, Pump, Mole, Count };
struct GadgetInfo {
    int key;                                        // number key that picks it up
    const char* name;
    ResearchId node;                                // the research that unlocks it
    int n;                                          // how many the team can have standing
    double r;
    const char* text;
};
const char* key(GadgetId id);
const GadgetInfo& info(GadgetId id);
int gadgetMax(GadgetId id, const Research& research);              // 0 = not unlocked
constexpr double PUMP_R = 7, LAMP_R = 5.5, MOLE_LEN = 15;

// --------------------------------------------------------------- crew jobs ----
enum class JobId : std::int8_t { Invalid = -1, Melt, Find, Bar, Fix, Count };
struct JobInfo {
    const char* name;
    const char* text;
    const char* fav;                                // what somebody who dreams of this job does better
    ResearchId node;                                // Invalid = from the start
};
const char* key(JobId id);
const JobInfo& info(JobId id);
extern const std::array<JobId, CREW_COUNT> FAVOURITE_JOB;          // what each crew member secretly wants to be

// ----------------------------------------------------------------- weather ----
enum class WeatherId : std::int8_t { Invalid = -1, Blizzard, Aurora, Meteors, Heatwave, Count };
struct WeatherInfo {
    const char* name;
    double secs, heat, price, weight;
    int when;                                       // 0 always, 1 only by day, 2 only at night
    const char* text;
    std::uint32_t color;
};
const char* key(WeatherId id);
const WeatherInfo& info(WeatherId id);
const char* weatherIcon(WeatherId id);              // "blizzard", "aurora", "meteor", "sun"

// ------------------------------------------------------------------ orders ----
constexpr int CUSTOMER_COUNT = 12;
struct CustomerInfo {
    const char* name;
    const char* quote;
};
extern const std::array<CustomerInfo, CUSTOMER_COUNT> CUSTOMERS;
enum class OrderKind : std::int8_t { Invalid = -1, Water, Blend, Finds, Chunk, Floe, Dive, Boom, Slap, Slide, Vent, Count };
const char* key(OrderKind id);
const char* icon(OrderKind id);
struct Order {
    int id = 0;
    OrderKind kind = OrderKind::Invalid;
    double have = 0, n = 0;                         // done so far, wanted
    int who = 0;                                    // CUSTOMERS
    int key = -1;                                   // Water: ice layer. Blend: BlendId. Otherwise -1
    double cash = 0;
    int flakes = 0;
    double until = 0;                               // rush orders: gone after this moment; 0 = no hurry
};
bool isSane(const Order& order);                    // everything it names exists: for files and messages
constexpr int MOST_THINGS = 1000000000;             // orders and gadgets are numbered below this, so there is always a next one

// ---------------------------------------------------------------- icebergs ----
enum class BiomeId : std::int8_t { Invalid = -1, Classic, Ember, Midnight, Sherbet, Hollow, Count };
enum class TraitId : std::int8_t { Invalid = -1, Dense, Brittle, Stormy, Rich, Popular, Caves, Steamy, Count };

// The quirks of an iceberg: biome * traits * voyage. The first nine multiply, the last three add up.
struct BergMods {
    double vents = 1, embers = 1, hard = 1, price = 1, crystals = 1, finds = 1, caves = 1, brittle = 1, storm = 1;
    double orders = 0;                              // extra snowflakes per order
    double night = 0;                               // > 0: the sun never comes up
    double soft = 0;
};
struct BergLayer {                                  // how a layer looks and is called on this iceberg
    const char* name;
    std::uint32_t lit, deep, hue;                   // near light, in the deep, flat colour for the interface
    double glow;                                    // how much it shines by itself, 0 .. 0.75
    const char* vintage;
};
enum class SkyMood : std::int8_t { Classic, Dusk, Night, Pastel, Mist };
struct BiomeInfo {
    const char* name;
    const char* text;
    BergMods mods;
    SkyMood sky;
    std::array<BergLayer, LAYER_COUNT> layers;      // for Classic these are the plain LAYERS
};
struct TraitInfo {
    const char* name;
    const char* text;
    BergMods mods;
};
const char* key(BiomeId id);
const BiomeInfo& info(BiomeId id);
const char* key(TraitId id);
const TraitInfo& info(TraitId id);
BergMods bergMods(BiomeId biome, const std::vector<TraitId>& traits, int voyage);

// name, vintage and colours of this iceberg, hardness and price of the layer
struct BiomeLayer {
    const char* name;
    const char* vintage;
    std::uint32_t lit, deep, hue;
    double glow, top, hard, price;
};
BiomeLayer layerInfo(BiomeId biome, int layer);
std::uint32_t layerHue(BiomeId biome, int layer);   // for the interface: like hue, but fresh snow is never white on white

// ------------------------------------------------------------- the numbers ----
// Shop + relics + research + iceberg + crew jobs = what the whole team works with.
struct TeamStats {
    int tool = 0;                                   // TOOLS
    double power = 0;                               // m3/s
    double radius = 0, range = 0;                   // metres
    double crack = 0;                               // chance per second of a thermal crack
    double tank = 0;                                // litres
    double price = 0;                               // factor on every litre
    const char* brand = "";
    double hose = 0;                                // share of the tank per second
    double speed = 1;
    double cannon = 0;                              // m/s
    double steam = 0;                               // seconds
    double crewPower = 0;
    double goggles = 0;                             // metres
    double burrito = 0;                             // blast radius, 0 = none
    double cruise = 1;
    double blend = 1, perfect = 1.1, pour = 1, finds = 1;
    double deep = 0;                                // how many metres under water a tool works
    double floe = 1, floeLife = 1, gadget = 1;
    double surge = 0;                               // 0 = not unlocked
    bool glow = false, huddle = false, special = false, happy = false, jobs = false, buddy = false, sonar = false, hook = false;
    BergMods mods;
};
// Team stats + your perk cards = what your own flippers can do.
struct PlayerStats : TeamStats {
    double burritoCd = 1;                           // factor on the waiting time
};

// What the team owns together. The host's world and every mirror keep one of these.
constexpr std::size_t MOST_CREW = 32;               // in crewIds, doubles included

struct Progress {
    int voyage = 0;                                 // icebergs behind us
    double pace = 1;                                // the host's speed setting
    BiomeId biome = BiomeId::Classic;
    std::vector<TraitId> traits;
    Levels levels{};
    IdSet<RelicId> relics;
    std::vector<int> crewIds;                       // CREW numbers, in the order they were thawed. Version 1 of the game could
                                                    // thaw the same one twice; such a save keeps both
    std::array<JobId, CREW_COUNT> jobs = {JobId::Invalid, JobId::Invalid, JobId::Invalid, JobId::Invalid, JobId::Invalid,
                                          JobId::Invalid, JobId::Invalid, JobId::Invalid, JobId::Invalid, JobId::Invalid};
    std::vector<int> notes;                         // NOTES numbers, in the order they were found
    IdSet<HatId> hats;                              // found hats (the free ones are not in here)
    Research research;

    JobId jobOf(int crew) const;                    // Melt unless somebody gave them another one
    bool hasCrew(int crew) const;
    bool hasNote(int note) const;
    bool canWear(HatId hat) const;                  // free or found
};
TeamStats teamStats(const Progress& progress);      // includes the pace
PlayerStats personalStats(const TeamStats& team, const PerkCards& perks);
double burritoWait(const Progress& progress, const PlayerStats& me);   // seconds between two burritos

// ------------------------------------------------------------------- texts ----
std::string orderText(const Order& order, BiomeId biome);          // "Deliver 45 L of Fresh Snowcap"
std::string blendParts(BlendId id, BiomeId biome);                 // "50% Fresh Snowcap, 50% Blue Ice"

} // namespace tip

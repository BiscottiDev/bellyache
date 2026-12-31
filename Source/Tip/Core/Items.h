// Everything that can be frozen in the ice. From shared/items.js; the texts live in ItemsData.cpp (generated).
#pragma once

#include "Config.h"
#include "Ids.h"

#include <array>
#include <cstdint>
#include <string>

namespace tip {

enum class ItemKind : std::int8_t { Invalid = -1, Loot, Relic, Crew, Note, Hat, Vent, Ember, Flake, Chime, Count };
const char* key(ItemKind id);

// ---- loot: worth so many "tankfuls of the ice it was found in", so finds stay exciting from start to end ----
enum class LootId : std::int8_t { Invalid = -1, Herring, Boot, Tuna, Gem, Chest, Crystal, Count };
struct LootInfo {
    const char* name;
    double tanks;
    double r;                                       // radius in metres
};
const char* key(LootId id);
const LootInfo& info(LootId id);

// ---- ice that does something (item kinds Vent, Ember, Flake, Chime) ----
struct LivingInfo {
    const char* name;                               // "Steam Pocket", "Ember Heart", "Frost Core", "Ice Bell"
    double r;
    std::array<int, LAYER_COUNT> counts;            // per layer; bells come in threes
    const char* text;
};
const LivingInfo& livingInfo(ItemKind kind);        // only for those four kinds

// ---- relics: one of each, a permanent bonus for the whole team and a place on the trophy shelf ----
enum class RelicId : std::int8_t {
    Invalid = -1, Duck, Toaster, Anchor, Boombox, Moai, Fridge, Disco, Mammoth, Submarine, Ufo, Meteor, Goldryer, Count
};
enum class BonusKind : std::int8_t { Invalid = -1, Heat, Tank, Price, Crew, Radius, Steam, Cruise, Count };
struct RelicInfo {
    int layer;
    double r;
    const char* name;
    BonusKind bonus;                                // what it multiplies ...
    double factor;                                  // ... and by how much
    const char* perk;                               // "+12% water price"
    const char* text;
};
const char* key(RelicId id);
const RelicInfo& info(RelicId id);

// ---- frozen penguins: thaw them and they join the crew ----
constexpr int CREW_COUNT = 10;
struct CrewInfo {
    const char* id;
    int layer;
    const char* name;
    std::uint32_t color, balloon;                   // 0xRRGGBB; the scarf has the colour of the balloon
    const char* text;
};
extern const std::array<CrewInfo, CREW_COUNT> CREW;

// ---- messages in bottles ----
constexpr int NOTE_COUNT = 10;
struct NoteInfo {
    int layer;
    int day;
    const char* text;
};
extern const std::array<NoteInfo, NOTE_COUNT> NOTES;
extern const char* const NOTE_AUTHOR;

// ---- hats ----
enum class HatId : std::int8_t {
    Invalid = -1, NoHat, Beanie, Party, Headphones, Viking, Propeller, Tophat, Pirate, Crown, Astronaut, Count
};
struct HatInfo {
    const char* name;
    bool free;                                      // everybody has it from the start
    int layer;                                      // where it is frozen otherwise
};
const char* key(HatId id);                          // NoHat is "none"
const HatInfo& info(HatId id);

// how much loot is hidden per layer: herring, boot, tuna, gem, chest
extern const std::array<std::array<int, 5>, LAYER_COUNT> LOOT_COUNTS;

// ---- penguin colours, chosen by number ----
constexpr int COLOR_COUNT = 8;
extern const std::array<std::uint32_t, COLOR_COUNT> COLORS;        // 0xRRGGBB
extern const std::array<std::uint32_t, COLOR_COUNT> CHAT_COLORS;   // the same, bright enough for text on dark glass

// ---- one thing in the ice ----
struct Item {
    int id = 0;                                     // = its place in the list
    ItemKind kind = ItemKind::Loot;
    int type = 0;                                   // Loot: LootId. Relic: RelicId. Hat: HatId. Crew, Note: number. Chime: 0..2 (pitch)
    double x = 0, y = 0, z = 0;                     // berg-local metres
    double r = 0;
    double yaw = 0;
    int layer = 0;
    int trio = -1;                                  // Chime: bells with the same number belong together
    bool onWall = false;                            // cave crystals grow out of a wall ...
    double nx = 0, ny = 0, nz = 0;                  // ... in this direction (towards the middle of the cave)
    bool free = false;                              // out of the ice

    // host only
    double rung = -99;                              // Chime: when it was last rung
    double skip = 0;                                // a prospector gave up on it until then

    LootId loot() const { return idAt<LootId>(kind == ItemKind::Loot ? type : -1); }
    RelicId relic() const { return idAt<RelicId>(kind == ItemKind::Relic ? type : -1); }
    HatId hat() const { return idAt<HatId>(kind == ItemKind::Hat ? type : -1); }
};
std::string iconOf(const Item& item);               // "herring", "duck", "crew3", "hat_viking", "note", "vent" ...
bool isSane(const Item& item);                      // its type exists and its numbers are possible: for files and messages

} // namespace tip

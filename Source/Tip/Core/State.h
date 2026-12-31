// Plain pieces of game state that the host keeps, sends to everybody and saves.
// All moments ("until", "t0", "next", "at") are times of the shared clock, see Mirror::clock.
#pragma once

#include "Content.h"

#include <cstdint>
#include <vector>

namespace tip {

// Everything the team has ever done; carried along to every new iceberg.
struct Stats {
    double earned = 0;                              // dollars
    double litres = 0;                              // melted (10 litres = 1 cubic metre)
    double played = 0;                              // seconds
    double calved = 0;                              // big pieces that broke off
    double biggest = 0;                             // cubic metres of the biggest one
    double burritos = 0, slaps = 0, flakes = 0, orders = 0;
    double blends = 0;                              // different recipes poured
    double perfect = 0;                             // perfect pours
    double vents = 0, chords = 0, stars = 0, gadgets = 0;
};

struct Whale {
    double progress = 0;                            // 0..1: how far it has been dug out
    bool freed = false;
    double t0 = 0;                                  // when it woke up
};
struct Cruise { double until = 0, len = 0; };                          // a ship full of thirsty tourists: price x2
struct Sky { WeatherId id = WeatherId::Invalid; double t0 = 0, until = 0; };       // Invalid = ordinary weather
struct Special { BlendId id = BlendId::Invalid; double until = 0; };   // the bar's blend of the moment: pays double
struct Happy { double until = 0, next = 0; };                          // happy hour, and when the bell works again

struct ChartEntry {                                 // an iceberg you could sail to
    BiomeId biome = BiomeId::Classic;
    std::vector<TraitId> traits;
    int seed = 1;
};
struct LogEntry {                                   // an iceberg behind you
    BiomeId biome = BiomeId::Classic;
    std::vector<TraitId> traits;
};

struct BlendBook {                                  // recipes the team has poured at least once
    IdSet<BlendId> known;
    PerId<BlendId, double> litres{};
};

struct Gadget {
    int id = 0;
    GadgetId type = GadgetId::Lamp;
    int by = 0;                                     // player who put it there
    bool onShip = false;                            // x, y, z in ship space; otherwise berg-local
    double x = 0, y = 0, z = 0, yaw = 0;
    double pitch = 0;                               // Mole only
};
bool isSane(const Gadget& gadget);                  // for files and messages

struct OpenVent { int id = 0; double until = 0; };                     // item id of a steam pocket that is blowing
struct FallenStar { int id = 0; double x = 0, y = 0, z = 0, until = 0; };          // a meteorite lying on the ice; berg-local
struct FallingStar { int id = 0; double x = 0, y = 0, z = 0; double dx = 0, dy = 1, dz = 0; double at = 0; };
                                                    // hits x, y, z (berg-local) at that moment, comes from direction d

// Small moving things, new in every snapshot
struct FloeInfo { int id = 0; double x = 0, z = 0; double r = 1; double share = 1; double left = 0; };
                                                    // broken-off ice worth melting; world place, share and seconds left
struct CoreHeat { int id = 0; double k = 0; };      // a frost core being heated: item id, 0..1
struct LampAim { int id = 0; double yaw = 0, pitch = 0, dist = 0; };               // where a heat lamp shines
struct MoleSpot { int id = 0; double x = 0, y = 0, z = 0; };           // id 0 = no mole at work; berg-local

// Everything that moves, for the unreliable messages. Not rounded yet.
struct Snapshot {
    struct Player { int id = 0; double x = 0, y = 0, z = 0, yaw = 0, pitch = 0; int flags = 0, look = 0; double tank = 0; int layer = 0; double heat = 1, fx = 0, fy = 0, fz = 0; };
    struct Mate { int i = 0; double x = 0, y = 0, z = 0, yaw = 0; bool thaw = false, fire = false; double tx = 0, ty = 0, tz = 0; };
    std::uint32_t tick = 0;                         // counts up; older ones that arrive late are dropped
    double time = 0, w = 0, shipX = 0;
    int rise = 0;
    double melted = 0, money = 0, income = 0, meltRate = 0, whale = 0;
    int flakes = 0;
    std::vector<Player> players;
    std::vector<Mate> crew;
    std::vector<FloeInfo> floes;
    std::vector<CoreHeat> cores;
    MoleSpot mole;
    bool hasLamps = false;                          // lamps only come along every second time
    std::vector<LampAim> lamps;
};

} // namespace tip

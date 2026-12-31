// World constants shared by the host, the players' machines and the mesh workers. From shared/config.js.
//
// Coordinates: metres, y up, sea level at y = 0.
//   world space       the berg's axis stands at x = z = 0
//   berg-local space  what is frozen into the ice; the axis is at x = z = AXIS (32), the summit at y = PEAK_Y (107).
//                     world = local - (AXIS, PEAK_Y - w, AXIS), where w = metres of berg above the water right now
//   ship space        world, with x measured from shipX and y from the rocking deck (see waveHeight)
// A direction of yaw a is (sin a, cos a) in (x, z). Angles are radians, times are seconds of the shared clock.
// The ship lies east of the berg (+x) with its bow towards +z; the ice is on its -x side.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tip {

using Bytes = std::vector<std::uint8_t>;

struct Vec3 {
    double x = 0.0, y = 0.0, z = 0.0;
};

constexpr int PROTOCOL = 5;                         // raised whenever messages change; both sides must agree

// ---- voxel volume (berg-local space) ----
constexpr double VS = 0.5;                          // voxel size in metres
constexpr int NX = 128, NY = 224, NZ = 128;         // voxels
constexpr int VOXELS = NX * NY * NZ;                // = size of the ice in bytes (3 670 016)
constexpr int CHUNK = 16;                           // voxels per mesh chunk
constexpr int CNX = NX / CHUNK, CNY = NY / CHUNK, CNZ = NZ / CHUNK;
constexpr int CHUNKS = CNX * CNY * CNZ;             // 896
constexpr double AXIS = (NX * VS) / 2;              // berg axis at local x = z = AXIS
constexpr double PEAK_Y = 107;                      // local height of the summit
constexpr double START_W = 10;                      // metres of berg above the sea in a new world
constexpr double ISO = 127.5;                       // the surface: a voxel is ice from 128 up
constexpr double VOXEL_M3 = VS * VS * VS;
constexpr double LITRES_PER_M3 = 10;                // "litres" are a friendly game unit

// ---- simulation ----
constexpr int TICK_HZ = 20;
constexpr int MELT_EVERY = 2;                       // melting happens every second tick
constexpr int MAX_PLAYERS = 12;

// ---- ice layers, by depth below the summit ----
constexpr int LAYER_COUNT = 6;
struct LayerInfo {
    const char* id;
    const char* name;
    double top;                                     // depth in metres where this layer starts
    double hard;                                    // how much harder than snow
    double price;                                   // what a litre is worth
    const char* vintage;
    std::uint32_t hue;                              // 0xRRGGBB
};
extern const std::array<LayerInfo, LAYER_COUNT> LAYERS;   // of the first iceberg; for others see layerInfo() in Content.h

int layerAtDepth(double depth);                     // 0 (snow) .. 5 (starlit)
int layerAtLocalY(double localY);

// per voxel row, used by the melting
extern const std::array<std::uint8_t, NY> ROW_LAYER;
extern const std::array<double, NY> ROW_HARD;

// ---- the big idea: the more you melt, the more iceberg comes out of the sea ----
struct Rise {
    double need;                                    // cubic metres melted in total before this rise happens
    double w;                                       // metres of berg above the water once it has happened
};
constexpr int RISE_COUNT = 33;                      // 0 = the start, 32 = fully surfaced
extern const std::array<Rise, RISE_COUNT> RISES;
int riseForMelted(double melted);

// ---- the sleeper at the heart of the berg ----
namespace WHALE { constexpr double depth = 86, length = 25, radius = 4.1; }

// ---- ship (ship space: +z is the bow, -x faces the ice). Collision boxes are in Ship.h ----
namespace SHIP {
constexpr double halfW = 3.4, halfL = 9.5, deckY = 1.35, gap = 1.7;
constexpr double bottlerX = 0.9, bottlerZ = -0.2;   // the copper machine: stand next to it to sell
constexpr double shopX = 1.9, shopZ = 3.1;
constexpr double cannonX = 0, cannonZ = 7.0;
}

constexpr double SEA_FLOOR = -90;
constexpr double WORLD_RADIUS = 150;

// ---- player movement ----
namespace MOVE {
constexpr double radius = 0.36, height = 1.12, eye = 0.98;
constexpr double walk = 5.2, accel = 46, airAccel = 14, friction = 9;
constexpr double gravity = 19, jump = 7.6;
constexpr double slideFriction = 0.35, slideMax = 34, slideSteer = 2.6;
constexpr double swim = 6.6, leap = 9.4;
}

// What a penguin is doing: 16 bits in the position message, passed on untouched to everybody else.
namespace FLAG {
constexpr int FIRE = 1, SLIDE = 2, SWIM = 4, JET = 8, GROUND = 16, CANNON = 32, DIVE = 64;
constexpr int CHARGE = 128, MENU = 256, TYPING = 512, HANG = 1024, SPRINT = 2048;
}

// ---- day and night: one sun for everybody, from the shared clock ----
constexpr double DAY_LENGTH = 900;                  // seconds
bool isNight(double clock);

// ---- gentle ocean swell, the same in the rules and in the water material ----
struct Wave {
    double dirX, dirZ, amplitude, length, speed;    // height = amplitude * sin((x*dirX + z*dirZ) * 2pi / length + clock * speed)
};
extern const std::array<Wave, 4> WAVES;
// `swell` is 1 on a normal day; storms make it grow to nearly 2 (see Aids::swell)
double waveHeight(double x, double z, double clock, double swell);
// the ship rides the waves: add this to every height on board
double shipBob(double shipX, double clock, double swell);

} // namespace tip

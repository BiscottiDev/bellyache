// The ship as far as the rules care: what is solid, and where things are. Ship space (see Config.h).
// The boxes come from client/gfx/ship.js and live in ShipData.cpp (generated).
#pragma once

#include "Config.h"
#include "Items.h"

#include <vector>

namespace tip {

struct Box {
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    bool rail = false;                              // a railing: low enough to hop over
};
extern const Box SHIP_BOXES[];
extern const int SHIP_BOX_COUNT;
// all boxes, with the one at the bow: a crate, or the cannon once somebody bought it
std::vector<Box> shipBoxes(int cannonLevel);

double hullWidth(double z);                         // 0..1 of halfW along the ship, for drawing the hull around the boxes
double railHeight(double z);                        // above the deck
Vec3 relicSlot(RelicId id);                         // place on the trophy shelf

constexpr double MAST_X = 0, MAST_Y = SHIP::deckY + 4.12, MAST_Z = 5.0;          // where the ropes end
constexpr double POST_Y = 2.15;                     // height of the hook on a rope's post on the ice
constexpr double HANG = 1.52;                       // how far below the rope a penguin's feet are

// near the copper machine: this is where water is sold. sx = x - shipX
bool atBar(double sx, double y, double z);

} // namespace tip

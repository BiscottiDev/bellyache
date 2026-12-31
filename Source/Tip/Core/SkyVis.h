// Volumes around the ice for light and shade. Order of the cells: [y + NY' * (x + NX' * z)], like the voxels, so a volume
// texture has its width along y, its height along x and its depth along z.
//
//   IceVolumes  a coarse density and the moment each spot last melted (from client/gfx/volume.js), and the height of the
//               topmost ice over every spot (from client/gfx/weather.js: keeps snow out of caves)
//   SkyVis      how much of the sky each spot can see. New in this version; the browser only had shading per vertex.
#pragma once

#include "Config.h"
#include "Field.h"
#include "Mirror.h"

#include <array>
#include <cstdint>
#include <vector>

namespace tip {

struct CellBox {                                    // first and last cell, empty if x1 < x0
    int x0 = 0, y0 = 0, z0 = 0, x1 = -1, y1 = -1, z1 = -1;
    bool empty() const { return x1 < x0 || y1 < y0 || z1 < z0; }
};

class IceVolumes {
public:
    static constexpr int CX = NX / 4, CY = NY / 4, CZ = NZ / 4;    // 2 m cells
    static constexpr int MX = NX / 2, MY = NY / 2, MZ = NZ / 2;    // 1 m cells

    void load(const Field& field);                  // everything, after Welcome; then updateRoof(field, w, NZ) once
    CellBox changed(const Field& field, const VoxelBox& box);      // from Mirror::takeTouched(); returns the coarse cells
    CellBox melted(double lx, double ly, double lz, double r, double clock);   // berg-local; returns the melt cells
    std::vector<std::uint8_t> coarse;               // average density, CY * CX * CZ
    std::vector<float> meltTime;                    // clock when it last melted, -1000 = never; MY * MX * MZ

    // topmost ice in every column, in voxels: roof[z * NX + x], 0 = none above the sea
    std::vector<std::uint8_t> roof;
    bool updateRoof(const Field& field, double w, int rows = 8);   // a few rows per frame; true if something changed
    bool underIce(double x, double y, double z, double w) const;   // world; is there ice somewhere above this point?
private:
    int row_ = 0;
};

// How open the sky is above every spot, on a grid of 1 m cells: 1 on the summit, about a half next to a tall wall, 0 deep
// in a cave. Light falls in along 13 directions and is stopped by ice; the sea and the ship do not count.
//
//   game thread   sky.collect(field, box)   for every box from Mirror::takeTouched(): copies what changed
//   any thread    CellBox b = sky.solve()   brings the volume up to date; upload the cells in b
// collect() and solve() must not run at the same time.
class SkyVis {
public:
    static constexpr int MX = NX / 2, MY = NY / 2, MZ = NZ / 2;
    static constexpr int DIRECTIONS = 13;

    SkyVis();
    void collectAll(const Field& field);            // after Welcome
    void collect(const Field& field, const VoxelBox& box);
    bool pending() const { return !dirty_.empty(); }
    CellBox solve();
    double at(double lx, double ly, double lz) const;              // 0..1, berg-local, smooth; 1 outside the volume
    const std::vector<std::uint8_t>& data() const { return sky_; } // 0..255 per cell

private:
    void sweep(int direction, const CellBox& start, CellBox& changed);
    std::vector<std::uint8_t> clear_;               // how much light one cell lets through
    std::vector<std::vector<std::uint8_t>> light_;  // per direction, how much of it gets there
    std::vector<std::uint16_t> total_;              // the weighted sum of them ...
    std::vector<std::uint8_t> sky_;                 // ... / 256
    std::vector<CellBox> dirty_;
};

} // namespace tip

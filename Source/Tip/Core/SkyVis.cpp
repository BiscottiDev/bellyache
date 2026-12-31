#include "SkyVis.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace volumeparts {

constexpr std::size_t cellNo(int i) { return static_cast<std::size_t>(i); }
int clampInt(double v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : static_cast<int>(v); }

void grow(CellBox& box, int x, int y, int z) {
    if (box.empty()) {
        box = {x, y, z, x, y, z};
        return;
    }
    box = {std::min(box.x0, x), std::min(box.y0, y), std::min(box.z0, z), std::max(box.x1, x), std::max(box.y1, y), std::max(box.z1, z)};
}
CellBox around(const CellBox& a, const CellBox& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::min(a.z0, b.z0), std::max(a.x1, b.x1), std::max(a.y1, b.y1), std::max(a.z1, b.z1)};
}
int cells(const CellBox& b) { return b.empty() ? 0 : (b.x1 - b.x0 + 1) * (b.y1 - b.y0 + 1) * (b.z1 - b.z0 + 1); }

// the cells of `size` voxels that a box of voxels touches
CellBox cellsOf(const VoxelBox& box, int size) {
    const VoxelBox b = {std::max(0, box.x0), std::max(0, box.y0), std::max(0, box.z0), std::min(NX - 1, box.x1), std::min(NY - 1, box.y1), std::min(NZ - 1, box.z1)};
    if (b.x1 < b.x0 || b.y1 < b.y0 || b.z1 < b.z0) return {};
    return {b.x0 / size, b.y0 / size, b.z0 / size, b.x1 / size, b.y1 / size, b.z1 / size};
}

} // namespace volumeparts

using namespace volumeparts;

// ------------------------------------------------------------ IceVolumes ----

void IceVolumes::load(const Field& field) {
    coarse.assign(cellNo(CX * CY * CZ), std::uint8_t{0});
    changed(field, {0, 0, 0, NX - 1, NY - 1, NZ - 1});
    meltTime.assign(cellNo(MX * MY * MZ), -1000.0f);
    roof.assign(cellNo(NX * NZ), std::uint8_t{0});
    row_ = 0;
}

CellBox IceVolumes::changed(const Field& field, const VoxelBox& box) {
    const CellBox c = cellsOf(box, 4);
    if (coarse.empty()) return {};
    for (int z = c.z0; z <= c.z1; z++) {
        for (int x = c.x0; x <= c.x1; x++) {
            for (int y = c.y0; y <= c.y1; y++) {
                int sum = 0;
                for (int k = 0; k < 4; k++) {
                    for (int i = 0; i < 4; i++) {
                        const std::uint8_t* const p = field.d.data() + voxelIndex(x * 4 + i, y * 4, z * 4 + k);
                        sum += p[0] + p[1] + p[2] + p[3];
                    }
                }
                coarse[cellNo(y + CY * (x + CX * z))] = static_cast<std::uint8_t>(sum >> 6);
            }
        }
    }
    return c;
}

// Writes "melted now" into a ball; cells just outside get a recent-ish time, so the wet edge fades smoothly
CellBox IceVolumes::melted(double lx, double ly, double lz, double r, double clock) {
    if (meltTime.empty() || !std::isfinite(lx + ly + lz + r + clock)) return {};
    const double reach = r + 1.6;
    const CellBox b = {clampInt(std::floor(lx - reach), 0, MX - 1), clampInt(std::floor(ly - reach), 0, MY - 1), clampInt(std::floor(lz - reach), 0, MZ - 1),
                       clampInt(std::ceil(lx + reach), 0, MX - 1), clampInt(std::ceil(ly + reach), 0, MY - 1), clampInt(std::ceil(lz + reach), 0, MZ - 1)};
    for (int z = b.z0; z <= b.z1; z++) {
        for (int x = b.x0; x <= b.x1; x++) {
            for (int y = b.y0; y <= b.y1; y++) {
                const double d = js::hypot(x + 0.25 - lx, y + 0.25 - ly, z + 0.25 - lz), when = clock - std::max(0.0, d - r * 0.75) * 26;
                float& cell = meltTime[cellNo(y + MY * (x + MX * z))];
                if (d < reach + 1 && when > cell) cell = static_cast<float>(when);
            }
        }
    }
    return b;
}

bool IceVolumes::updateRoof(const Field& field, double w, int rows) {
    if (roof.empty()) return false;
    const int low = std::max(1, static_cast<int>(std::floor((PEAK_Y - w) * 2)) - 3);
    bool changed = false;
    for (int n = std::min(rows, NZ); n > 0; n--) {
        const int z = row_;
        for (int x = 0; x < NX; x++) {
            const std::uint8_t* const column = field.d.data() + voxelIndex(x, 0, z);
            int y = NY - 1;
            while (y > low && column[y] < 128) y--;
            std::uint8_t& height = roof[cellNo(z * NX + x)];
            const auto now = static_cast<std::uint8_t>(y > low ? y : 0);
            changed = changed || height != now;
            height = now;
        }
        row_ = (z + 1) % NZ;
    }
    return changed;
}

bool IceVolumes::underIce(double x, double y, double z, double w) const {
    const double i = js::round((x + AXIS) * 2), k = js::round((z + AXIS) * 2);
    if (roof.empty() || !(i >= 0 && k >= 0 && i < NX && k < NZ)) return false;
    return roof[cellNo(static_cast<int>(k) * NX + static_cast<int>(i))] * 0.5 - (PEAK_Y - w) > y + 0.6;
}

// ---------------------------------------------------------------- SkyVis ----
//
// Light comes from 13 directions: straight down, six at about 50 degrees above the horizon, six at about 20. For each one
// there is a volume that says how much of it arrives in a cell: what arrived in the cells one step closer to the sky,
// times what this cell lets through. One step goes exactly one cell along the axis the direction follows most, so the
// other two offsets are smaller than a cell and the light is mixed from four neighbours. Everything is done in whole
// numbers, so updating a small part gives exactly the same volume as starting from scratch.

namespace volumeparts {

struct Ray {
    int axis, towardsSky;                           // 0 x, 1 y, 2 z; +1 or -1
    int du, dv;                                     // sixteenths of a cell per step along the other two axes
    int weight;                                     // together 256
};
// the other two axes: for y they are x and z, for x they are y and z, for z they are y and x
constexpr Ray RAYS[SkyVis::DIRECTIONS] = {
    {1, 1, 0, 0, 28},
    {1, 1, 13, 0, 21}, {1, 1, 7, 11, 21}, {1, 1, -7, 11, 21}, {1, 1, -13, 0, 21}, {1, 1, -7, -11, 21}, {1, 1, 7, -11, 21},
    {0, 1, 7, 9, 17}, {0, 1, 7, -9, 17}, {0, -1, 7, 9, 17}, {0, -1, 7, -9, 17}, {2, 1, 6, 0, 17}, {2, -1, 6, 0, 17},
};
constexpr int CELLS = SkyVis::MX * SkyVis::MY * SkyVis::MZ;
constexpr int SIZE[3] = {SkyVis::MX, SkyVis::MY, SkyVis::MZ}, STRIDE[3] = {SkyVis::MY, 1, SkyVis::MY * SkyVis::MX};
constexpr std::size_t MOST_BOXES = 24;

// Snow and thin crusts still let light through, a cell of solid ice nothing
std::uint8_t clearness(const Field& field, int x, int y, int z) {
    int sum = 0;
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 2; i++) {
            const std::uint8_t* const p = field.d.data() + voxelIndex(x * 2 + i, y * 2, z * 2 + k);
            sum += p[0] + p[1];
        }
    }
    return static_cast<std::uint8_t>(std::clamp((160 - sum / 8) * 2, 0, 255));
}

} // namespace volumeparts

SkyVis::SkyVis()
    : clear_(cellNo(CELLS), std::uint8_t{255}), light_(cellNo(DIRECTIONS), std::vector<std::uint8_t>(cellNo(CELLS), std::uint8_t{255})), total_(cellNo(CELLS), std::uint16_t{255 * 256}),
      sky_(cellNo(CELLS), std::uint8_t{255}) {}

void SkyVis::collectAll(const Field& field) { collect(field, {0, 0, 0, NX - 1, NY - 1, NZ - 1}); }

void SkyVis::collect(const Field& field, const VoxelBox& box) {
    const CellBox c = cellsOf(box, 2);
    CellBox changed;                                // most melting only makes a cell a little less solid
    for (int z = c.z0; z <= c.z1; z++) {
        for (int x = c.x0; x <= c.x1; x++) {
            for (int y = c.y0; y <= c.y1; y++) {
                std::uint8_t& cell = clear_[cellNo(y + MY * (x + MX * z))];
                const std::uint8_t now = clearness(field, x, y, z);
                if (cell == now) continue;
                cell = now;
                grow(changed, x, y, z);
            }
        }
    }
    if (changed.empty()) return;
    // boxes that are close to each other become one, so nothing is worked out twice
    for (std::size_t i = 0; i < dirty_.size();) {
        const CellBox both = around(dirty_[i], changed);
        if (cells(both) > 2 * (cells(dirty_[i]) + cells(changed)) && dirty_.size() < MOST_BOXES) {
            i++;
            continue;
        }
        changed = both;
        dirty_.erase(dirty_.begin() + static_cast<std::ptrdiff_t>(i));
        i = 0;
    }
    dirty_.push_back(changed);
}

CellBox SkyVis::solve() {
    CellBox changed;
    for (const CellBox& box : dirty_) for (int i = 0; i < DIRECTIONS; i++) sweep(i, box, changed);
    dirty_.clear();
    return changed;
}

// Goes through the volume slice by slice, away from the sky, starting where cells changed. Behind them only what is in
// their shadow has to be done, and the sweep ends as soon as nothing differs any more.
void SkyVis::sweep(int direction, const CellBox& start, CellBox& changed) {
    const Ray& ray = RAYS[direction];
    const int axis = ray.axis, uAxis = axis == 1 ? 0 : 1, vAxis = axis == 2 ? 0 : 2;
    const int lo[3] = {start.x0, start.y0, start.z0}, hi[3] = {start.x1, start.y1, start.z1};
    const int nu = SIZE[uAxis], nv = SIZE[vAxis], su = STRIDE[uAxis], sv = STRIDE[vAxis];
    const int iu = ray.du >= 0 ? 0 : -1, iv = ray.dv >= 0 ? 0 : -1, fu = ray.du - 16 * iu, fv = ray.dv - 16 * iv;                   // whole cells and sixteenths
    const int w00 = (16 - fu) * (16 - fv), w10 = fu * (16 - fv), w01 = (16 - fu) * fv, w11 = fu * fv;
    std::uint8_t* const light = light_[cellNo(direction)].data();

    int u0 = 0, u1 = -1, v0 = 0, v1 = -1;           // what changed in the slice before
    for (int a = ray.towardsSky > 0 ? hi[axis] : lo[axis]; a >= 0 && a < SIZE[axis]; a -= ray.towardsSky) {
        const bool inStart = a >= lo[axis] && a <= hi[axis];
        int ru0 = nu, ru1 = -1, rv0 = nv, rv1 = -1;
        if (u1 >= u0) {                             // cells that look at them
            ru0 = u0 - iu - 1;
            ru1 = u1 - iu;
            rv0 = v0 - iv - 1;
            rv1 = v1 - iv;
        } else if (!inStart) {
            break;
        }
        if (inStart) {
            ru0 = std::min(ru0, lo[uAxis]);
            ru1 = std::max(ru1, hi[uAxis]);
            rv0 = std::min(rv0, lo[vAxis]);
            rv1 = std::max(rv1, hi[vAxis]);
        }
        ru0 = std::max(ru0, 0);
        rv0 = std::max(rv0, 0);
        ru1 = std::min(ru1, nu - 1);
        rv1 = std::min(rv1, nv - 1);
        u0 = nu;
        u1 = -1;
        v0 = nv;
        v1 = -1;
        const int above = a + ray.towardsSky;
        const std::uint8_t* const up = above >= 0 && above < SIZE[axis] ? light + above * STRIDE[axis] : nullptr;
        const auto look = [&](int u, int v) { return up == nullptr || u < 0 || v < 0 || u >= nu || v >= nv ? 255 : static_cast<int>(up[u * su + v * sv]); };
        for (int v = rv0; v <= rv1; v++) {
            for (int u = ru0; u <= ru1; u++) {
                const int pu = u + iu, pv = v + iv, i = a * STRIDE[axis] + u * su + v * sv;
                int sum = 0;
                if (up != nullptr && pu >= 0 && pv >= 0 && pu < nu - 1 && pv < nv - 1) {
                    const std::uint8_t* const p = up + pu * su + pv * sv;
                    sum = p[0] * w00 + p[su] * w10 + p[sv] * w01 + p[su + sv] * w11;
                } else {
                    sum = look(pu, pv) * w00 + look(pu + 1, pv) * w10 + look(pu, pv + 1) * w01 + look(pu + 1, pv + 1) * w11;
                }
                const int now = (((sum + 128) >> 8) * (clear_[cellNo(i)] + 1)) >> 8, before = light[i];
                if (now == before) continue;
                light[i] = static_cast<std::uint8_t>(now);
                u0 = std::min(u0, u);
                u1 = std::max(u1, u);
                v0 = std::min(v0, v);
                v1 = std::max(v1, v);
                std::uint16_t& total = total_[cellNo(i)];
                total = static_cast<std::uint16_t>(total + ray.weight * (now - before));
                const auto sky = static_cast<std::uint8_t>((total + 128) >> 8);
                if (sky_[cellNo(i)] == sky) continue;
                sky_[cellNo(i)] = sky;
                int place[3] = {};
                place[axis] = a;
                place[uAxis] = u;
                place[vAxis] = v;
                grow(changed, place[0], place[1], place[2]);
            }
        }
    }
}

double SkyVis::at(double lx, double ly, double lz) const {
    // the middle of cell 0 is at 0.25 m: it covers the voxels at 0 and 0.5
    const double x = lx - 0.25, y = ly - 0.25, z = lz - 0.25;
    if (!(x > -1 && y > -1 && z > -1 && x < MX && y < MY && z < MZ)) return 1;
    const int xi = static_cast<int>(x + 1) - 1, yi = static_cast<int>(y + 1) - 1, zi = static_cast<int>(z + 1) - 1;
    const double u = x - xi, v = y - yi, w = z - zi;
    const auto cell = [this](int i, int j, int k) {
        return i < 0 || j < 0 || k < 0 || i >= MX || j >= MY || k >= MZ ? 255.0 : static_cast<double>(sky_[cellNo(j + MY * (i + MX * k))]);
    };
    const auto mix = [](double a, double b, double t) { return a + (b - a) * t; };
    const double low = mix(mix(cell(xi, yi, zi), cell(xi + 1, yi, zi), u), mix(cell(xi, yi + 1, zi), cell(xi + 1, yi + 1, zi), u), v);
    const double high = mix(mix(cell(xi, yi, zi + 1), cell(xi + 1, yi, zi + 1), u), mix(cell(xi, yi + 1, zi + 1), cell(xi + 1, yi + 1, zi + 1), u), v);
    return mix(low, high, w) / 255;
}

} // namespace tip

#include "FpStrictEnd.h"

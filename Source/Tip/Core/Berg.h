// The deterministic iceberg generator: a cluster of faceted ice crystals plus noise, and the placement of everything
// frozen inside it. From shared/berg.js. The same seed gives the same iceberg as the browser version, voxel for voxel.
#pragma once

#include "Config.h"
#include "Content.h"
#include "Field.h"
#include "Items.h"

#include <array>
#include <cstdint>
#include <vector>

namespace tip {

// The untouched outside of an iceberg as a distance function. It never changes, so every machine can tell
// weathered skin from freshly cut inside with nothing but the seed.
class BergShape {
public:
    explicit BergShape(std::int32_t seed);
    double sdf(double lx, double ly, double lz) const;             // metres to the surface, negative inside; berg-local

private:
    struct Plane { double x, y, z, d; };
    struct Crystal {
        double cx, cz;
        std::vector<Plane> planes;
        double leanX, leanZ, midY, rMax, top, bot;
    };
    // space split into irregular cells with a tilted plane each: flat blocks with crisp steps between them
    struct Facets {
        Facets(std::int32_t seed, int n, double cellX, double cellY, double cellZ, double slope0, double slope1, double step, double limit);
        double at(double x, double y, double z) const;
        int n;
        double cellX, cellY, cellZ, limit;
        std::vector<double> pts;
    };
    std::vector<Crystal> crystals_;
    Facets fine_, coarse_;
    std::int32_t noiseSeed_;
};

struct Cave {
    double x, y, z;                                 // middle, berg-local
    double r, h;                                    // radius sideways and up
    int layer;
};

struct Berg {
    Field field;
    std::vector<Item> items;                        // items[i].id == i
    std::vector<Cave> caves;
};

// About half a second of work: do it on another thread or behind a loading screen.
Berg generateBerg(std::int32_t seed, const BergMods& mods);
Field generateField(std::int32_t seed);             // only the ice, without caves

} // namespace tip

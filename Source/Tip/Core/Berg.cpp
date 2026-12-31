#include "Berg.h"
#include "JsMath.h"
#include "Noise.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace bergparts {

constexpr double TURN = 6.2831853;
constexpr double WHALE_Y = PEAK_Y - WHALE::depth;

struct Ring { double r, depth; };                   // of a crystal's outline: radius and metres below the summit

std::int32_t mixSeed(std::int32_t seed, std::uint32_t salt) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(seed) ^ salt); }
int wrap(int v, int n) { return (v % n + n) % n; }
double square(double v) { return v * v; }

std::uint8_t densityFromSdf(double d) {
    const double v = ISO - (d / VS) * 100;
    return static_cast<std::uint8_t>(v <= 0 ? 0 : v >= 255 ? 255 : js::round(v));
}

// noise can pinch off floating crumbs
void dropCrumbs(Field& field) {
    for (int i = 0; i < 3; i++) {
        const std::vector<Calver::Loose> loose = Calver(&field).find();
        if (loose.empty()) break;
        for (const Calver::Loose& p : loose) extractPiece(field, p.seed, nullptr);
    }
}

} // namespace bergparts

// --------------------------------------------------------------- the shape ----

BergShape::Facets::Facets(std::int32_t seed, int count, double sizeX, double sizeY, double sizeZ, double slope0, double slope1, double step, double lim)
    : n(count), cellX(sizeX), cellY(sizeY), cellZ(sizeZ), limit(lim), pts(static_cast<std::size_t>(count * count * count * 7)) {
    Rng random(bergparts::mixSeed(seed, 0x2f6e));
    for (std::size_t i = 0; i < pts.size(); i += 7) {
        const double a = random.next() * bergparts::TURN, y = random.next() * 1.5 - 0.55;
        const double h = std::sqrt(std::max(0.05, 1 - y * y * 0.6)), slope = slope0 + random.next() * (slope1 - slope0);
        for (std::size_t k = 0; k < 3; k++) pts[i + k] = random.next();              // where in its cell ...
        pts[i + 3] = js::cos(a) * h * slope;                                         // ... and which way it tilts
        pts[i + 4] = y * slope;
        pts[i + 5] = js::sin(a) * h * slope;
        pts[i + 6] = (random.next() - 0.5) * step;
    }
}

double BergShape::Facets::at(double x, double y, double z) const {
    x /= cellX;
    y /= cellY;
    z /= cellZ;
    const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y)), zi = static_cast<int>(std::floor(z));
    double best = 9, bx = 0, by = 0, bz = 0;
    const double* closest = pts.data();
    for (int k = -1; k < 2; k++) {
        const int cz = bergparts::wrap(zi + k, n);
        for (int i = -1; i < 2; i++) {
            const int cx = bergparts::wrap(xi + i, n);
            for (int j = -1; j < 2; j++) {
                const double* const p = pts.data() + (cx + n * (bergparts::wrap(yi + j, n) + n * cz)) * 7;
                const double dx = xi + i + p[0] - x, dy = yi + j + p[1] - y, dz = zi + k + p[2] - z, d = dx * dx + dy * dy + dz * dz;
                if (d >= best) continue;
                best = d;
                closest = p;
                bx = dx;
                by = dy;
                bz = dz;
            }
        }
    }
    const double v = -(bx * cellX * closest[3] + by * cellY * closest[4] + bz * cellZ * closest[5]) + closest[6];
    return v < -limit ? -limit : v > limit ? limit : v;
}

BergShape::BergShape(std::int32_t seed)
    : fine_(seed, 32, 3.4, 2.7, 3.4, 0.16, 0.42, 0.8, 0.95),
      coarse_(static_cast<std::int32_t>(static_cast<std::uint32_t>(seed) + 7u), 14, 10, 8, 10, 0.16, 0.46, 3.0, 2.7),
      noiseSeed_(seed & 0xffff) {
    Rng random(bergparts::mixSeed(seed, 0x51ab));

    // a convex crystal from its outline, seen from `sides` directions
    const auto add = [&](double cx, double cz, int sides, const std::vector<bergparts::Ring>& outline, double lean) {
        Crystal c{};
        const double off = random.next() * 6.283, la = random.next() * 6.283, lk = lean * (0.5 + random.next() * 0.5);
        for (int k = 0; k < sides; k++) {
            const double a = off + ((k + (random.next() - 0.5) * 0.62) / sides) * bergparts::TURN;
            const double ca = js::cos(a), sa = js::sin(a), stretch = 0.84 + random.next() * 0.26, dy = (random.next() - 0.5) * 3;
            for (std::size_t i = 0; i + 1 < outline.size(); i++) {
                const double r0 = outline[i].r * stretch, y0 = PEAK_Y - outline[i].depth + (i != 0 ? dy : 0);
                const double r1 = outline[i + 1].r * stretch, y1 = PEAK_Y - outline[i + 1].depth + dy;
                double nr = y0 - y1, ny = r1 - r0;
                const double l = std::sqrt(nr * nr + ny * ny);
                nr /= l;
                ny /= l;
                c.planes.push_back({nr * ca, ny, nr * sa, nr * r0 + ny * y0});
            }
        }
        const double top = PEAK_Y - outline.front().depth, bot = PEAK_Y - outline.back().depth;
        const double tilt = (random.next() - 0.5) * 0.7, ta = random.next() * 6.283, tl = std::sqrt(1 + tilt * tilt);
        c.planes.push_back({(js::cos(ta) * tilt) / tl, 1 / tl, (js::sin(ta) * tilt) / tl, top / tl});
        c.planes.push_back({0, -1, 0, -bot});
        double rMax = 0;
        for (const bergparts::Ring& ring : outline) rMax = std::max(rMax, ring.r);
        c.cx = cx;
        c.cz = cz;
        c.leanX = js::cos(la) * lk;
        c.leanZ = js::sin(la) * lk;
        c.midY = PEAK_Y - outline[outline.size() - 2].depth;
        c.rMax = rMax * 1.15 + 3 + lk * (top - bot) * 0.6;
        c.top = top + 3;
        c.bot = bot - 3;
        crystals_.push_back(std::move(c));
    };

    // the tip you start on: a leaning peak with a smaller sibling
    add(0.4, 0, 5, {{0.6, 0}, {3.3, 4.8}, {5.6, 11.5}, {5, 26}}, 0.14);
    const double ta = 2.0 + random.next() * 1.6;
    add(js::cos(ta) * 4.6, js::sin(ta) * 4.6, 5, {{0.5, 4.2}, {2.7, 9}, {4.0, 14.5}, {3, 27}}, 0.2);
    add(js::cos(ta + 2.5) * 4.2, js::sin(ta + 2.5) * 4.2, 4, {{0.9, 7.2}, {2.7, 10.6}, {3.9, 16}, {3, 27}}, 0.2);
    // the bodies hiding underneath
    add(0, 0, 6, {{2.6, 9.5}, {7, 17}, {10.6, 29}, {9, 52}}, 0.1);
    add(1.0, -1.2, 7, {{4.5, 23}, {11, 34}, {18, 48}, {15, 80}}, 0.1);
    add(-0.5, 0.8, 8, {{8, 41}, {18, 52}, {25.6, 69}, {21.5, 88}, {8, 105}}, 0.05);
    // spires that surface around you as the berg climbs (kept away from the ship's side)
    struct Spire { double off, top, r, mid; };
    constexpr Spire SPIRES[] = {{10.2, 13.2, 3.5, 29}, {12.8, 20, 4.4, 38}, {15.2, 27.5, 4.8, 46}, {18.2, 34, 5.4, 55},
                                {20.4, 43, 5.6, 64}, {21.4, 52, 5.4, 72}, {21.8, 61, 5.0, 80}};
    double a = 0.95 + random.next() * 0.5;
    for (const Spire& s : SPIRES) {
        const int sides = 4 + random.whole(0, 2);
        add(js::cos(a) * s.off, js::sin(a) * s.off, sides, {{0.45, s.top}, {s.r * 0.62, s.top + (s.mid - s.top) * 0.45}, {s.r, s.mid}, {s.r * 0.6, s.mid + 20}}, 0.13);
        a += 1.3 + random.next() * 0.8;
        if (a > 5.35) a = 0.95 + random.next() * 0.7;
    }
}

double BergShape::sdf(double lx, double ly, double lz) const {
    const double x0 = lx - AXIS, z0 = lz - AXIS;
    double best = 1e9;
    for (const Crystal& c : crystals_) {
        const double up = ly - c.midY, x = x0 - c.cx - c.leanX * up, z = z0 - c.cz - c.leanZ * up;
        const double outside = std::max({std::sqrt(x * x + z * z) - c.rMax, ly - c.top, c.bot - ly});
        if (outside > best) continue;
        double m = -1e9;
        for (const Plane& p : c.planes) {
            const double v = p.x * x + p.y * ly + p.z * z - p.d;
            if (v > m) m = v;
        }
        if (m < best) best = m;
    }
    if (best > 4.9 || best < -40) return best;
    double k = (PEAK_Y - ly - 7) / 26;              // big cliffs only further down
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    const double rim = std::sqrt(x0 * x0 + z0 * z0) - 30.4;        // stay inside the volume
    const double d = best + coarse_.at(lx, ly, lz) * (0.2 + 0.8 * k) + fine_.at(lx, ly, lz) + valueNoise(lx * 0.45, ly * 0.4, lz * 0.45, noiseSeed_ + 9) * 0.2;
    return d > rim ? d : rim;
}

namespace bergparts {

Field freeze(const BergShape& shape) {
    constexpr int B = 4;                            // blocks that are surely full or empty are filled in one go
    constexpr double half = (B * VS) / 2, reach = half * 1.7320508 + 4;
    Field field;
    for (int bz = 0; bz < NZ; bz += B) for (int bx = 0; bx < NX; bx += B) for (int by = 0; by < NY; by += B) {
        const double c = shape.sdf(bx * VS + half, by * VS + half, bz * VS + half);
        if (c > reach) continue;
        const bool full = c < -reach;
        for (int z = bz; z < bz + B; z++) for (int x = bx; x < bx + B; x++) {
            std::uint8_t* const column = field.d.data() + voxelIndex(x, 0, z);
            for (int y = by; y < by + B; y++) column[y] = full ? std::uint8_t{255} : densityFromSdf(shape.sdf(x * VS, y * VS, z * VS));
        }
    }
    // keep an empty border so the surface always closes
    for (int z = 0; z < NZ; z++) for (int x = 0; x < NX; x++) {
        std::uint8_t* const column = field.d.data() + voxelIndex(x, 0, z);
        if (x == 0 || z == 0 || x == NX - 1 || z == NZ - 1) std::fill(column, column + NY, std::uint8_t{0});
        else column[0] = column[NY - 1] = 0;
    }
    dropCrumbs(field);
    return field;
}

// Bubbles in the ice, lined with crystals. The outer shape (BergShape) never changes, so every machine can still tell
// skin from inside with nothing but the seed.
std::vector<Cave> carveCaves(std::int32_t seed, const BergShape& shape, Field& field, double factor) {
    constexpr int COUNTS[LAYER_COUNT] = {0, 2, 3, 4, 3, 2};
    Rng random(mixSeed(seed, 0x3c6ef372));
    std::vector<Cave> caves;
    const std::int32_t noise = seed & 0xffff;
    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        const double count = js::round(COUNTS[layer] * factor), top = LAYERS[static_cast<std::size_t>(layer)].top;
        const double bottom = layer + 1 < LAYER_COUNT ? LAYERS[static_cast<std::size_t>(layer + 1)].top : 96;
        for (int i = 0, tries = 0; i < count && tries < 500; tries++) {
            const double big = random.next(), r = 1.7 + big * big * (1.4 + layer * 0.35), h = r * random.range(0.55, 0.85);
            const double d = random.range(top + h + 0.5, bottom - h * 0.5), y = PEAK_Y - d, a = random.next() * TURN, off = random.next() * 24;
            const double x = AXIS + js::cos(a) * off, z = AXIS + js::sin(a) * off;
            if (shape.sdf(x, y, z) > -(r + 1.3)) continue;         // keep a proper roof on it
            const double dz = std::max(0.0, std::fabs(z - AXIS) - WHALE::length / 2);
            if (js::hypot(x - AXIS, y - WHALE_Y, dz) < WHALE::radius + r + 2.5) continue;
            const bool taken = std::any_of(caves.begin(), caves.end(), [&](const Cave& c) { return js::hypot(c.x - x, c.y - y, c.z - z) < c.r + r + 1.2; });
            if (taken) continue;
            caves.push_back({x, y, z, r, h, layer});
            i++;
        }
    }
    for (const Cave& c : caves) {
        const double m = c.r + 1.5;
        const auto from = [&](double v) { return std::max(1, static_cast<int>(std::floor((v - m) / VS))); };
        const auto to = [&](double v, int last) { return std::min(last, static_cast<int>(std::ceil((v + m) / VS))); };
        for (int z = from(c.z); z <= to(c.z, NZ - 2); z++) for (int x = from(c.x); x <= to(c.x, NX - 2); x++) for (int y = from(c.y); y <= to(c.y, NY - 2); y++) {
            const double dx = (x * VS - c.x) / c.r, dy = (y * VS - c.y) / c.h, dz = (z * VS - c.z) / c.r, l = std::sqrt(dx * dx + dy * dy + dz * dz);
            const double inside = (1 - l) * std::min(c.r, c.h) + (valueNoise(x * 0.55, y * 0.55, z * 0.55, noise + 31) - 0.5) * 0.9;
            const std::uint8_t v = densityFromSdf(inside);
            std::uint8_t& voxel = field.d[static_cast<std::size_t>(voxelIndex(x, y, z))];
            if (v < voxel) voxel = v;
        }
    }
    if (!caves.empty()) dropCrumbs(field);
    return caves;
}

// ------------------------------------------------- everything frozen inside ----

struct Span { double from, to; };

class Placer {
public:
    Placer(std::int32_t seed, const BergShape& shape, const Field& field) : random_(mixSeed(seed, 0x7f4a7c15)), shape_(shape), field_(field) {}
    std::vector<Item> run(const BergMods& mods, const std::vector<Cave>& caves);

private:
    static Span depthOf(int layer) {
        return {layer == 0 ? 1.6 : LAYERS[static_cast<std::size_t>(layer)].top + 0.8, layer + 1 < LAYER_COUNT ? LAYERS[static_cast<std::size_t>(layer + 1)].top - 0.4 : 98};
    }

    // not inside the whale and not inside something else
    bool isClear(double x, double y, double z, double r) const {
        const double dz = std::max(0.0, std::fabs(z - AXIS) - WHALE::length / 2);
        if (std::sqrt(square(x - AXIS) + square(y - WHALE_Y) + dz * dz) < WHALE::radius + r + 1.5) return false;
        for (const Item& o : items_) if (square(o.x - x) + square(o.y - y) + square(o.z - z) < square(o.r + r + 0.5)) return false;
        return true;
    }

    bool isBuried(double x, double y, double z, double r) const {
        constexpr double SIDES[11][3] = {{0, 0, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
                                         {0.6, 0.6, 0.6}, {-0.6, 0.6, -0.6}, {0.6, -0.6, -0.6}, {-0.6, -0.6, 0.6}};
        for (const auto& s : SIDES) if (field_.sample(x + s[0] * r, y + s[1] * r, z + s[2] * r) < 150) return false;
        return true;
    }

    // from the outside towards the axis: where the ice starts at this height and direction
    double surface(double y, double ca, double sa) const {
        double s = 31;
        while (s > 0 && shape_.sdf(AXIS + ca * s, y, AXIS + sa * s) > 0) s -= 0.4;
        return s;
    }

    Item& push(ItemKind kind, int type, int layer, double x, double y, double z, double r) {
        Item it;
        it.id = static_cast<int>(items_.size());
        it.kind = kind;
        it.type = type;
        it.x = js::fixed2(x);
        it.y = js::fixed2(y);
        it.z = js::fixed2(z);
        it.r = r;
        it.yaw = js::fixed2(random_.next() * 6.283);
        it.layer = layer;
        items_.push_back(it);
        return items_.back();
    }

    bool place(ItemKind kind, int type, int layer, double r, Span deep, Span depth) {
        for (int tries = 0; tries < 400; tries++) {
            const double d = random_.range(depth.from, depth.to), y = PEAK_Y - d, a = random_.next() * TURN, ca = js::cos(a), sa = js::sin(a);
            const double s = surface(y, ca, sa);
            if (s <= 0.5) continue;
            const double bury = r + random_.range(deep.from, deep.to) * (tries > 200 ? 0.5 : 1), rr = s - bury;
            if (rr < 0.2) continue;
            const double x = AXIS + ca * rr, z = AXIS + sa * rr;
            if (shape_.sdf(x, y, z) > -(r + 0.12) || !isClear(x, y, z, r) || !isBuried(x, y, z, r * 0.95)) continue;
            push(kind, type, layer, x, y, z, r);
            return true;
        }
        return false;
    }
    bool place(ItemKind kind, int type, int layer, double r, Span deep) { return place(kind, type, layer, r, deep, depthOf(layer)); }

    // three bells within shouting distance of each other
    void placeBells(int layer) {
        const double r = livingInfo(ItemKind::Chime).r;
        if (!place(ItemKind::Chime, 0, layer, r, {0.25, 0.9})) return;
        const std::size_t start = items_.size() - 1;
        items_[start].trio = trios_;
        const Item first = items_[start];
        for (int tries = 0; tries < 900 && items_.size() - start < 3; tries++) {
            const double a = js::atan2(first.z - AXIS, first.x - AXIS) + (random_.next() - 0.5) * 1.5, y = first.y + (random_.next() - 0.5) * 6;
            const double ca = js::cos(a), sa = js::sin(a), s = surface(y, ca, sa);
            const double rr = s - r - random_.range(0.25, 0.9), x = AXIS + ca * rr, z = AXIS + sa * rr;
            if (rr < 1 || y < 2 || y > PEAK_Y - 2) continue;
            const bool wrongDistance = std::any_of(items_.begin() + static_cast<std::ptrdiff_t>(start), items_.end(), [&](const Item& o) {
                const double d = js::hypot(o.x - x, o.y - y, o.z - z);
                return d < 3 || d > 9.5;
            });
            if (wrongDistance || !isClear(x, y, z, r) || !isBuried(x, y, z, r * 0.95)) continue;
            const int pitch = static_cast<int>(items_.size() - start);
            push(ItemKind::Chime, pitch, layer, x, y, z, r).trio = trios_;
        }
        if (items_.size() - start < 3) items_.resize(start);       // no room: forget about it
        else trios_++;
    }

    int some(int n, double factor) {
        const double v = n * factor, whole = std::floor(v);
        return static_cast<int>(whole) + (random_.next() < js::rem(v, 1) ? 1 : 0);
    }

    void placeCrystals(const Cave& c, double factor) {
        const double r = info(LootId::Crystal).r;
        double left = js::round((4 + c.r * 2.2) * std::min(1.5, factor));
        for (int t = 0; left > 0 && t < 200; t++) {
            const double dy = random_.next() * 1.7 - 0.85, h = std::sqrt(1 - dy * dy), a = random_.next() * TURN, dx = js::cos(a) * h, dz = js::sin(a) * h;
            const double hit = field_.raycast(c.x, c.y, c.z, dx, dy, dz, c.r + 2.5, 0.12);
            if (hit <= 0) continue;
            const double x = c.x + dx * (hit + 0.1), y = c.y + dy * (hit + 0.1), z = c.z + dz * (hit + 0.1);
            if (!isClear(x, y, z, r * 0.75)) continue;
            Item& it = push(ItemKind::Loot, num(LootId::Crystal), c.layer, x, y, z, r);
            it.onWall = true;
            it.nx = js::fixed2(-dx);
            it.ny = js::fixed2(-dy);
            it.nz = js::fixed2(-dz);
            left--;
        }
    }

    Rng random_;
    const BergShape& shape_;
    const Field& field_;
    std::vector<Item> items_;
    int trios_ = 0;
};

std::vector<Item> Placer::run(const BergMods& mods, const std::vector<Cave>& caves) {
    // big, important things first so they always find room
    for (const RelicId id : each<RelicId>()) {
        const RelicInfo& relic = info(id);
        place(ItemKind::Relic, num(id), relic.layer, relic.r, {0.5, 2.6}, id == RelicId::Duck ? Span{3, 8.5} : depthOf(relic.layer));
    }
    for (int i = 0; i < CREW_COUNT; i++) {
        const int layer = CREW[static_cast<std::size_t>(i)].layer;
        place(ItemKind::Crew, i, layer, 0.75, {0.4, 1.7}, i == 0 ? Span{4, 9} : depthOf(layer));
    }
    for (int i = 0; i < NOTE_COUNT; i++) {
        const int layer = NOTES[static_cast<std::size_t>(i)].layer;
        place(ItemKind::Note, i, layer, 0.5, {0.4, 2.2}, i == 0 ? Span{2.5, 8} : depthOf(layer));
    }
    for (const HatId id : each<HatId>()) if (!info(id).free) place(ItemKind::Hat, num(id), info(id).layer, 0.55, {0.5, 2.4});

    // ice that does something: placed before the small change so there is room for it
    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        const auto count = [&](ItemKind kind) { return livingInfo(kind).counts[static_cast<std::size_t>(layer)]; };
        for (int i = some(count(ItemKind::Vent), mods.vents); i > 0; i--) place(ItemKind::Vent, 0, layer, livingInfo(ItemKind::Vent).r, {0.7, 2.8});
        for (int i = some(count(ItemKind::Ember), mods.embers); i > 0; i--) place(ItemKind::Ember, 0, layer, livingInfo(ItemKind::Ember).r, {0.5, 2.6});
        for (int i = count(ItemKind::Flake); i > 0; i--) place(ItemKind::Flake, 0, layer, livingInfo(ItemKind::Flake).r, {0.4, 1.8});
        for (int i = some(count(ItemKind::Chime), mods.crystals); i > 0; i--) placeBells(layer);
    }
    // crystals grow on the walls of every cave
    for (const Cave& c : caves) placeCrystals(c, mods.crystals);

    for (int layer = 0; layer < LAYER_COUNT; layer++) {
        const std::array<int, 5>& row = LOOT_COUNTS[static_cast<std::size_t>(layer)];
        for (int t = 0; t < 5; t++) {
            for (double i = js::round(row[static_cast<std::size_t>(t)] * mods.finds); i > 0; i--) {
                const Span deep = random_.next() < 0.75 ? Span{0.25, 2.2} : Span{2, 7};
                place(ItemKind::Loot, t, layer, info(idAt<LootId>(t)).r, deep, layer == 0 ? Span{1.6, 10.5} : depthOf(layer));
            }
        }
    }
    return std::move(items_);
}

} // namespace bergparts

Field generateField(std::int32_t seed) { return bergparts::freeze(BergShape(seed)); }

Berg generateBerg(std::int32_t seed, const BergMods& mods) {
    const BergShape shape(seed);
    Berg berg;
    berg.field = bergparts::freeze(shape);
    berg.caves = bergparts::carveCaves(seed, shape, berg.field, mods.caves);
    berg.items = bergparts::Placer(seed, shape, berg.field).run(mods, berg.caves);
    return berg;
}

} // namespace tip

#include "FpStrictEnd.h"

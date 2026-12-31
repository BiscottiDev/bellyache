#include "Field.h"
#include "JsMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace fieldparts {

constexpr int NYX = NY * NX;                        // index step along z
constexpr int COLUMNS = NX * NZ;

std::size_t at(int i) { return static_cast<std::size_t>(i); }
int floorOf(double v) {                             // for numbers that fit into an int
    const int i = static_cast<int>(v);
    return i - (static_cast<double>(i) > v ? 1 : 0);
}

struct ChunkPlace { int cx, cy, cz; };
ChunkPlace placeOf(int chunk) { return {chunk % CNX, (chunk / CNX) % CNY, chunk / (CNX * CNY)}; }
bool isChunk(int chunk) { return chunk >= 0 && chunk < CHUNKS; }

// calls f(first index of a run of CHUNK voxels) for all 256 columns of a chunk
template <class F> void eachRun(int chunk, F f) {
    const ChunkPlace c = placeOf(chunk);
    for (int z = c.cz * CHUNK; z < (c.cz + 1) * CHUNK; z++)
        for (int x = c.cx * CHUNK; x < (c.cx + 1) * CHUNK; x++) f(voxelIndex(x, c.cy * CHUNK, z));
}

} // namespace fieldparts

// -------------------------------------------------------------- the volume ----

Field::Field(Bytes raw) : d(std::move(raw)) {
    if (d.size() != static_cast<std::size_t>(VOXELS)) d.assign(static_cast<std::size_t>(VOXELS), std::uint8_t{0});
}

double Field::sample(double lx, double ly, double lz) const {
    const double fx = lx / VS, fy = ly / VS, fz = lz / VS;
    if (!(fx >= -1 && fy >= -1 && fz >= -1 && fx < NX && fy < NY && fz < NZ)) return 0;     // also catches NaN
    const int x = fieldparts::floorOf(fx), y = fieldparts::floorOf(fy), z = fieldparts::floorOf(fz);
    const double u = fx - x, v = fy - y, w = fz - z;
    if (x >= 0 && y >= 0 && z >= 0 && x < NX - 1 && y < NY - 1 && z < NZ - 1) {
        const std::uint8_t* p = d.data() + voxelIndex(x, y, z);
        const std::uint8_t* s = p + fieldparts::NYX;
        const double a = p[0] + (p[1] - p[0]) * v;
        const double b = p[NY] + (p[NY + 1] - p[NY]) * v;
        const double c = s[0] + (s[1] - s[0]) * v;
        const double e = s[NY] + (s[NY + 1] - s[NY]) * v;
        const double m = a + (b - a) * u, q = c + (e - c) * u;
        return m + (q - m) * w;
    }
    const double a = at(x, y, z) * (1 - v) + at(x, y + 1, z) * v;
    const double b = at(x + 1, y, z) * (1 - v) + at(x + 1, y + 1, z) * v;
    const double c = at(x, y, z + 1) * (1 - v) + at(x, y + 1, z + 1) * v;
    const double e = at(x + 1, y, z + 1) * (1 - v) + at(x + 1, y + 1, z + 1) * v;
    const double m = a * (1 - u) + b * u, q = c * (1 - u) + e * u;
    return m * (1 - w) + q * w;
}

Vec3 Field::normal(double lx, double ly, double lz, double h) const {
    const double x = sample(lx - h, ly, lz) - sample(lx + h, ly, lz);
    const double y = sample(lx, ly - h, lz) - sample(lx, ly + h, lz);
    const double z = sample(lx, ly, lz - h) - sample(lx, ly, lz + h);
    const double l = std::sqrt(x * x + y * y + z * z);
    if (l < 1e-4) return {0, 1, 0};
    return {x / l, y / l, z / l};
}

double Field::raycast(double ox, double oy, double oz, double dx, double dy, double dz, double max, double step) const {
    if (sample(ox, oy, oz) > ISO) return 0;
    double before = 0;
    for (double t = step; t <= max; t += step) {
        if (sample(ox + dx * t, oy + dy * t, oz + dz * t) > ISO) {
            double a = before, b = t;
            for (int i = 0; i < 7; i++) {
                const double m = (a + b) / 2;
                if (sample(ox + dx * m, oy + dy * m, oz + dz * m) > ISO) b = m;
                else a = m;
            }
            return (a + b) / 2;
        }
        before = t;
    }
    return -1;
}

// ------------------------------------------------------- what to mesh again ----

void ChunkSet::add(int chunk) {
    if (!fieldparts::isChunk(chunk)) return;
    if (have_.empty()) have_.assign(static_cast<std::size_t>(CHUNKS), std::uint8_t{0});
    std::uint8_t& have = have_[static_cast<std::size_t>(chunk)];
    if (have != 0) return;
    have = 1;
    list_.push_back(chunk);
}

void ChunkSet::addBox(int x0, int y0, int z0, int x1, int y1, int z1) {
    // one voxel of slack: the mesh cells straddle the borders between chunks
    const int cx0 = std::max(0, (x0 - 1) / CHUNK), cx1 = std::min(CNX - 1, (x1 + 1) / CHUNK);
    const int cy0 = std::max(0, (y0 - 1) / CHUNK), cy1 = std::min(CNY - 1, (y1 + 1) / CHUNK);
    const int cz0 = std::max(0, (z0 - 1) / CHUNK), cz1 = std::min(CNZ - 1, (z1 + 1) / CHUNK);
    for (int z = cz0; z <= cz1; z++)
        for (int y = cy0; y <= cy1; y++)
            for (int x = cx0; x <= cx1; x++) add(chunkIndex(x, y, z));
}

void ChunkSet::addAll() { for (int i = 0; i < CHUNKS; i++) add(i); }

void ChunkSet::clear() {
    for (const int c : list_) have_[static_cast<std::size_t>(c)] = 0;
    list_.clear();
}

std::vector<int> ChunkSet::take() {
    std::vector<int> out = list_;
    clear();
    return out;
}

// ---------------------------------------------------------------- melting ----

double applyMelt(Field& field, const IceOp& op, LayerSums* perLayer, ChunkSet* dirty) {
    const std::int64_t cx = op.cx, cy = op.cy, cz = op.cz, r = op.r;
    if (r <= 0 || r > MAX_OP_RADIUS) return 0;
    const auto floor16 = [](std::int64_t v) { return v >> 4; };
    const auto ceil16 = [](std::int64_t v) { return (v + 15) >> 4; };
    const int x0 = static_cast<int>(std::max<std::int64_t>(1, ceil16(cx - r))), x1 = static_cast<int>(std::min<std::int64_t>(NX - 2, floor16(cx + r)));
    const int y0 = static_cast<int>(std::max<std::int64_t>(1, ceil16(cy - r))), y1 = static_cast<int>(std::min<std::int64_t>(NY - 2, floor16(cy + r)));
    const int z0 = static_cast<int>(std::max<std::int64_t>(1, ceil16(cz - r))), z1 = static_cast<int>(std::min<std::int64_t>(NZ - 2, floor16(cz + r)));

    const double strength = op.strength / 16.0;
    const double carved = static_cast<double>(r) / 16 - 0.7;       // radius of the smooth shell, in voxels
    const std::int64_t r2 = r * r;
    const double r2d = static_cast<double>(r2);
    const std::uint32_t seed = static_cast<std::uint32_t>(op.seed);
    LayerSums removed{};
    int total = 0;
    for (int z = z0; z <= z1; z++) {
        const std::int64_t dz = z * 16 - cz;
        for (int x = x0; x <= x1; x++) {
            const std::int64_t dx = x * 16 - cx, dxz = dx * dx + dz * dz;
            if (dxz >= r2) continue;
            const int column = voxelIndex(x, 0, z);
            std::uint8_t* const voxels = field.d.data() + column;
            for (int y = y0; y <= y1; y++) {
                const int v = voxels[y];
                if (v == 0) continue;
                const std::int64_t dy = y * 16 - cy, d2 = dxz + dy * dy;
                if (d2 >= r2) continue;
                // never undercut a smooth shell, so big tools still leave clean curves
                double lowest = ISO + (std::sqrt(static_cast<double>(d2)) / 16 - carved) * 100;
                if (lowest >= v) continue;
                if (lowest < 0) lowest = 0;
                std::uint32_t h = (static_cast<std::uint32_t>(column + y) ^ seed) * 0x9e3779b1u;
                h ^= h >> 15;
                const std::size_t row = static_cast<std::size_t>(y);
                const double cut = std::floor((strength * static_cast<double>(r2 - d2)) / r2d / ROW_HARD[row] + (h & 1023u) / 1024.0);
                if (cut <= 0) continue;
                double left = v - cut;
                if (left < lowest) left = std::floor(lowest);
                if (left >= v) continue;
                const int now = static_cast<int>(left);
                voxels[y] = static_cast<std::uint8_t>(now);
                total += v - now;
                removed[ROW_LAYER[row]] += v - now;
            }
        }
    }
    if (total == 0) return 0;
    if (perLayer != nullptr) for (std::size_t i = 0; i < removed.size(); i++) (*perLayer)[i] += removed[i];
    if (dirty != nullptr) dirty->addBox(x0, y0, z0, x1, y1, z1);
    return total;
}

// -------------------------------------------------------------- breaking off ----

Piece extractPiece(Field& field, int seed, ChunkSet* dirty) {
    Piece piece;
    if (seed < 0 || seed >= VOXELS || field.d[fieldparts::at(seed)] < 128) return piece;
    std::uint8_t* const d = field.d.data();
    piece.list.push_back(seed);
    piece.vals.push_back(d[seed]);
    d[seed] = 0;
    int x0 = NX, y0 = NY, z0 = NZ, x1 = 0, y1 = 0, z1 = 0;
    std::vector<std::int32_t> fringe;               // thin ice around it goes along
    const auto visit = [&](int j) {
        const std::uint8_t v = d[j];
        if (v >= 128) {
            piece.list.push_back(j);
            piece.vals.push_back(v);
            d[j] = 0;
        } else if (v > 0) {
            fringe.push_back(j);
        }
    };
    for (std::size_t h = 0; h < piece.list.size(); h++) {
        const int i = piece.list[h], y = i % NY, column = i / NY, x = column % NX, z = column / NX;
        x0 = std::min(x0, x); x1 = std::max(x1, x);
        y0 = std::min(y0, y); y1 = std::max(y1, y);
        z0 = std::min(z0, z); z1 = std::max(z1, z);
        if (y > 0) visit(i - 1);
        if (y < NY - 1) visit(i + 1);
        if (x > 0) visit(i - NY);
        if (x < NX - 1) visit(i + NY);
        if (z > 0) visit(i - fieldparts::NYX);
        if (z < NZ - 1) visit(i + fieldparts::NYX);
    }
    for (const std::int32_t j : fringe) {
        if (d[j] == 0) continue;
        piece.list.push_back(j);
        piece.vals.push_back(d[j]);
        d[j] = 0;
    }
    piece.x0 = x0 - 1; piece.y0 = y0 - 1; piece.z0 = z0 - 1;
    piece.x1 = x1 + 1; piece.y1 = y1 + 1; piece.z1 = z1 + 1;
    if (dirty != nullptr) dirty->addBox(piece.x0, piece.y0, piece.z0, piece.x1, piece.y1, piece.z1);
    return piece;
}

double pieceValue(const Piece& piece, LayerSums& perLayer) {
    perLayer.fill(0);
    double total = 0;
    for (std::size_t k = 0; k < piece.list.size(); k++) {
        const double v = piece.vals[k];
        perLayer[ROW_LAYER[static_cast<std::size_t>(piece.list[k] % NY)]] += v;
        total += v;
    }
    return total;
}

Calver::Calver(const Field* field)
    : field_(field), first_(fieldparts::at(fieldparts::COLUMNS + 1), 0), dirty_(fieldparts::at(fieldparts::COLUMNS), std::uint8_t{1}) {}

void Calver::touchBox(int x0, int z0, int x1, int z1) {
    for (int z = std::max(0, z0); z <= std::min(NZ - 1, z1); z++)
        for (int x = std::max(0, x0); x <= std::min(NX - 1, x1); x++) dirty_[fieldparts::at(x + NX * z)] = 1;
}

void Calver::touchAll() { std::fill(dirty_.begin(), dirty_.end(), std::uint8_t{1}); }

// writes down the solid spans of every column that changed; the others are copied
void Calver::scan() {
    constexpr std::uint64_t SOLID = 0x8080808080808080u;            // the bits that say 128 or more, in eight voxels at once
    static_assert(NY % 8 == 0);
    newSpans_.clear();
    newFirst_.resize(first_.size());
    for (int c = 0; c < fieldparts::COLUMNS; c++) {
        newFirst_[fieldparts::at(c)] = static_cast<int>(newSpans_.size());
        if (dirty_[fieldparts::at(c)] == 0) {
            newSpans_.insert(newSpans_.end(), spans_.begin() + first_[fieldparts::at(c)], spans_.begin() + first_[fieldparts::at(c + 1)]);
            continue;
        }
        dirty_[fieldparts::at(c)] = 0;
        const std::uint8_t* const column = field_->d.data() + c * NY;
        int start = -1;
        for (int block = 0; block < NY; block += 8) {
            std::uint64_t eight = 0;
            std::memcpy(&eight, column + block, sizeof eight);
            if ((eight & SOLID) == (start < 0 ? 0 : SOLID)) continue;       // nothing begins or ends here
            for (int y = block; y < block + 8; y++) {
                const bool solid = column[y] >= 128;
                if (solid && start < 0) {
                    start = y;
                } else if (!solid && start >= 0) {
                    newSpans_.push_back({static_cast<std::int16_t>(start), static_cast<std::int16_t>(y - 1)});
                    start = -1;
                }
            }
        }
        if (start >= 0) newSpans_.push_back({static_cast<std::int16_t>(start), static_cast<std::int16_t>(NY - 1)});
    }
    newFirst_.back() = static_cast<int>(newSpans_.size());
    spans_.swap(newSpans_);
    first_.swap(newFirst_);
}

int Calver::rootOf(int a) {
    while (parent_[fieldparts::at(a)] != a) {
        parent_[fieldparts::at(a)] = parent_[fieldparts::at(parent_[fieldparts::at(a)])];
        a = parent_[fieldparts::at(a)];
    }
    return a;
}

void Calver::link(int a, int b) {
    if (parent_[fieldparts::at(a)] == parent_[fieldparts::at(b)]) return;   // nearly always
    a = rootOf(a);
    b = rootOf(b);
    if (a == b) return;
    if (size_[fieldparts::at(a)] < size_[fieldparts::at(b)]) std::swap(a, b);
    parent_[fieldparts::at(b)] = a;
    size_[fieldparts::at(a)] += size_[fieldparts::at(b)];
}

// Joins spans that touch, column by column; whatever does not belong to the biggest body in the end is loose. The order
// matters: it decides where a loose piece begins, and that has to be the same as in the browser version.
std::vector<Calver::Loose> Calver::find() {
    scan();
    const int n = static_cast<int>(spans_.size());
    parent_.resize(spans_.size());
    size_.resize(spans_.size());
    for (int i = 0; i < n; i++) {
        parent_[fieldparts::at(i)] = i;
        size_[fieldparts::at(i)] = spans_[fieldparts::at(i)].to - spans_[fieldparts::at(i)].from + 1;
    }
    for (int z = 0; z < NZ; z++) for (int x = 0; x < NX; x++) {
        const int c = x + NX * z, mineEnd = first_[fieldparts::at(c + 1)];
        for (const int o : {x > 0 ? c - 1 : -1, z > 0 ? c - NX : -1}) {
            if (o < 0) continue;
            const int theirsEnd = first_[fieldparts::at(o + 1)];
            for (int i = first_[fieldparts::at(c)], j = first_[fieldparts::at(o)]; i < mineEnd && j < theirsEnd;) {
                const Span mine = spans_[fieldparts::at(i)], theirs = spans_[fieldparts::at(j)];
                if (mine.from <= theirs.to && theirs.from <= mine.to) link(i, j);
                if (mine.to < theirs.to) i++;
                else j++;
            }
        }
    }
    int big = -1;
    for (int i = 0; i < n; i++)
        if (parent_[fieldparts::at(i)] == i && (big < 0 || size_[fieldparts::at(i)] > size_[fieldparts::at(big)])) big = i;
    std::vector<Loose> out;
    for (int c = 0; c < fieldparts::COLUMNS; c++)
        for (int i = first_[fieldparts::at(c)]; i < first_[fieldparts::at(c + 1)]; i++)
            if (parent_[fieldparts::at(i)] == i && i != big) out.push_back({c * NY + spans_[fieldparts::at(i)].from, size_[fieldparts::at(i)]});
    return out;
}

int Calver::highestVoxel() const {
    int top = 0;
    for (const Span s : spans_) top = std::max(top, static_cast<int>(s.to));
    return top;
}

// ---------------------------------------------------------- compare, repair ----

std::uint32_t chunkHash(const Field& field, int chunk) {
    if (!fieldparts::isChunk(chunk)) return 0;
    std::uint32_t h = 2166136261u;
    fieldparts::eachRun(chunk, [&](int start) {
        const std::uint8_t* const p = field.d.data() + start;
        for (int k = 0; k < CHUNK; k++) h = (h ^ p[k]) * 16777619u;
    });
    return h;
}

Bytes readChunk(const Field& field, int chunk) {
    Bytes out;
    if (!fieldparts::isChunk(chunk)) return out;
    out.reserve(static_cast<std::size_t>(CHUNK_BYTES));
    fieldparts::eachRun(chunk, [&](int start) {
        const auto from = field.d.begin() + start;
        out.insert(out.end(), from, from + CHUNK);
    });
    return out;
}

bool writeChunk(Field& field, int chunk, const std::uint8_t* data, std::size_t size) {
    if (!fieldparts::isChunk(chunk) || size != static_cast<std::size_t>(CHUNK_BYTES)) return false;
    fieldparts::eachRun(chunk, [&](int start) {
        std::copy(data, data + CHUNK, field.d.begin() + start);
        data += CHUNK;
    });
    return true;
}

} // namespace tip

#include "FpStrictEnd.h"

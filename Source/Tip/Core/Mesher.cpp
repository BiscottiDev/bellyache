#include "Mesher.h"
#include "Berg.h"
#include "JsMath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "FpStrictBegin.h"

namespace tip {

namespace mesherparts {

constexpr int N = CHUNK + 2, NN = N * N;            // voxels -1 .. 16 of the chunk
constexpr int C = CHUNK + 1;                        // cells -1 .. 15: a cell has a voxel at each of its corners
constexpr int MARGIN = 12;                          // the farthest look from a chunk: 5 m into the ice, for the glow
constexpr int SIDE = CHUNK + 2 * MARGIN;

constexpr std::size_t slot(int i) { return static_cast<std::size_t>(i); }
int floorOf(double v) {                             // for numbers that fit into an int
    const int i = static_cast<int>(v);
    return i - (static_cast<double>(i) > v ? 1 : 0);
}
double lerp(double a, double b, double t) { return a + (b - a) * t; }
std::uint8_t toByte(double v) { return static_cast<std::uint8_t>(v < 0 ? 0 : v > 255 ? 255 : static_cast<int>(v)); }
std::int8_t toSigned(double v) { return static_cast<std::int8_t>(static_cast<int>(v * 127)); }
struct ChunkBase { int x, y, z; };                  // first voxel
ChunkBase baseOf(int chunk) { return {(chunk % CNX) * CHUNK, ((chunk / CNX) % CNY) * CHUNK, (chunk / (CNX * CNY)) * CHUNK}; }

} // namespace mesherparts

using namespace mesherparts;

// ------------------------------------------------------------------ skin ----

SkinVolume::SkinVolume(std::int32_t seed) : d_(slot(SX * SY * SZ)) {
    const BergShape shape(seed);
    std::size_t i = 0;
    for (int z = 0; z < SZ; z++)
        for (int x = 0; x < SX; x++)
            for (int y = 0; y < SY; y++) d_[i++] = static_cast<float>(std::max(-2.0, std::min(24.0, -shape.sdf(x, y, z))));
}

double SkinVolume::burial(double lx, double ly, double lz) const {
    const double x = std::max(0.0, std::min(SX - 1.01, lx)), y = std::max(0.0, std::min(SY - 1.01, ly)), z = std::max(0.0, std::min(SZ - 1.01, lz));
    const int xi = static_cast<int>(x), yi = static_cast<int>(y), zi = static_cast<int>(z);
    const double u = x - xi, v = y - yi, w = z - zi;
    const float* const p = d_.data() + yi + SY * (xi + SX * zi);
    constexpr int DX = SY, DZ = SY * SX;
    const double low = lerp(lerp(p[0], p[DX], u), lerp(p[1], p[DX + 1], u), v);
    const double high = lerp(lerp(p[DZ], p[DZ + DX], u), lerp(p[DZ + 1], p[DZ + DX + 1], u), v);
    return lerp(low, high, w);
}

void chunkCentre(int chunk, double& lx, double& ly, double& lz) {
    const ChunkBase b = baseOf(chunk);
    lx = (b.x + CHUNK / 2) * VS;
    ly = (b.y + CHUNK / 2) * VS;
    lz = (b.z + CHUNK / 2) * VS;
}

// ------------------------------------------------------------------- job ----

MeshJob MeshJob::take(const Field& field, int chunk) {
    MeshJob job;
    if (chunk < 0 || chunk >= CHUNKS) return job;
    const ChunkBase b = baseOf(chunk);
    job.chunk_ = chunk;
    job.bx_ = b.x - MARGIN;
    job.by_ = b.y - MARGIN;
    job.bz_ = b.z - MARGIN;
    job.d_.assign(slot(SIDE * SIDE * SIDE), std::uint8_t{0});        // stays 0 outside the volume
    const int y0 = std::max(0, job.by_), rows = std::min(NY, job.by_ + SIDE) - y0;
    for (int z = std::max(0, job.bz_); z < std::min(NZ, job.bz_ + SIDE); z++) {
        for (int x = std::max(0, job.bx_); x < std::min(NX, job.bx_ + SIDE); x++) {
            std::uint8_t* const to = job.d_.data() + (y0 - job.by_) + SIDE * ((x - job.bx_) + SIDE * (z - job.bz_));
            std::memcpy(to, field.d.data() + voxelIndex(x, y0, z), slot(rows));
        }
    }
    return job;
}

// Field::sample on the copy, with the same roundings
double MeshJob::sample(double lx, double ly, double lz) const {
    const double fx = lx / VS, fy = ly / VS, fz = lz / VS;
    if (!(fx >= -1 && fy >= -1 && fz >= -1 && fx < NX && fy < NY && fz < NZ)) return 0;
    const int x = floorOf(fx), y = floorOf(fy), z = floorOf(fz), i = x - bx_, j = y - by_, k = z - bz_;
    if (i < 0 || j < 0 || k < 0 || i >= SIDE - 1 || j >= SIDE - 1 || k >= SIDE - 1) return 0;       // the margin is wide enough
    const double u = fx - x, v = fy - y, w = fz - z;
    const std::uint8_t* const p = d_.data() + j + SIDE * (i + SIDE * k);
    const std::uint8_t* const s = p + SIDE * SIDE;
    if (x >= 0 && y >= 0 && z >= 0 && x < NX - 1 && y < NY - 1 && z < NZ - 1) {
        const double a = p[0] + (p[1] - p[0]) * v;
        const double b = p[SIDE] + (p[SIDE + 1] - p[SIDE]) * v;
        const double c = s[0] + (s[1] - s[0]) * v;
        const double e = s[SIDE] + (s[SIDE + 1] - s[SIDE]) * v;
        const double m = a + (b - a) * u, q = c + (e - c) * u;
        return m + (q - m) * w;
    }
    const double a = p[0] * (1 - v) + p[1] * v;
    const double b = p[SIDE] * (1 - v) + p[SIDE + 1] * v;
    const double c = s[0] * (1 - v) + s[1] * v;
    const double e = s[SIDE] * (1 - v) + s[SIDE + 1] * v;
    const double m = a * (1 - u) + b * u, q = c * (1 - u) + e * u;
    return m * (1 - w) + q * w;
}

// "Surface nets": one vertex in every cell that the surface passes through, one quad across every edge it cuts.
IceMesh MeshJob::run(const SkinVolume* skin) const {
    IceMesh mesh;
    mesh.chunk = chunk_;
    if (chunk_ < 0) return mesh;
    const ChunkBase base = baseOf(chunk_);

    std::array<std::uint8_t, slot(N * NN)> vox;       // the voxels of this chunk with one more on every side
    std::uint8_t lo = 255, hi = 0;
    std::size_t o = 0;
    for (int z = -1; z <= CHUNK; z++) {
        for (int x = -1; x <= CHUNK; x++) {
            const std::uint8_t* const from = d_.data() + (MARGIN - 1) + SIDE * ((x + MARGIN) + SIDE * (z + MARGIN));
            for (int y = 0; y < N; y++) {
                const std::uint8_t v = from[y];
                vox[o++] = v;
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
        }
    }
    if (hi < 128 || lo >= 128) return mesh;         // all air or all ice

    // ---- vertices ----
    std::vector<float>& pos = mesh.pos;
    pos.reserve(3 * 1200);
    std::array<std::int32_t, slot(C * C * C)> vertexOf;
    int count = 0;
    for (int z = 0; z < C; z++) {
        for (int x = 0; x < C; x++) {
            for (int y = 0; y < C; y++) {
                const std::uint8_t* const p = vox.data() + y + N * (x + N * z);
                const int corner[8] = {p[0], p[1], p[N], p[N + 1], p[NN], p[NN + 1], p[NN + N], p[NN + N + 1]};
                int solid = 0;
                for (const int c : corner) solid += c >= 128 ? 1 : 0;
                std::int32_t& vertex = vertexOf[slot(y + C * (x + C * z))];
                vertex = -1;
                if (solid == 0 || solid == 8) continue;
                // the average of all places where the surface cuts an edge of the cell
                double sx = 0, sy = 0, sz = 0;
                int n = 0;
                const auto edge = [&](int a, int b, int x0, int y0, int z0, int axis) {
                    const int from = corner[a], to = corner[b];
                    if ((from >= 128) == (to >= 128)) return;
                    const double t = (ISO - from) / (to - from);
                    sx += axis == 0 ? x0 + t : x0;
                    sy += axis == 1 ? y0 + t : y0;
                    sz += axis == 2 ? z0 + t : z0;
                    n++;
                };
                edge(0, 1, 0, 0, 0, 1); edge(2, 3, 1, 0, 0, 1); edge(4, 5, 0, 0, 1, 1); edge(6, 7, 1, 0, 1, 1);
                edge(0, 2, 0, 0, 0, 0); edge(1, 3, 0, 1, 0, 0); edge(4, 6, 0, 0, 1, 0); edge(5, 7, 0, 1, 1, 0);
                edge(0, 4, 0, 0, 0, 2); edge(1, 5, 0, 1, 0, 2); edge(2, 6, 1, 0, 0, 2); edge(3, 7, 1, 1, 0, 2);
                pos.push_back(static_cast<float>((base.x + x - 1 + sx / n) * VS));
                pos.push_back(static_cast<float>((base.y + y - 1 + sy / n) * VS));
                pos.push_back(static_cast<float>((base.z + z - 1 + sz / n) * VS));
                vertex = count++;
            }
        }
    }
    if (count == 0) return mesh;

    // ---- triangles ----
    std::vector<std::uint32_t>& index = mesh.index;
    index.reserve(slot(count) * 6);
    const auto distance2 = [&pos](int a, int b) {
        const float* const p = pos.data() + 3 * a;
        const float* const q = pos.data() + 3 * b;
        const double x = static_cast<double>(p[0]) - q[0], y = static_cast<double>(p[1]) - q[1], z = static_cast<double>(p[2]) - q[2];
        return x * x + y * y + z * z;
    };
    const auto quad = [&](int a, int b, int c, int e, bool flip) {
        if (a < 0 || b < 0 || c < 0 || e < 0) return;
        const bool ac = distance2(a, c) <= distance2(b, e);        // split along the shorter diagonal for nicer facets
        const int t[6] = {ac ? a : b, ac ? b : c, ac ? c : e, ac ? a : b, ac ? c : e, ac ? e : a};
        constexpr int SAME[6] = {0, 1, 2, 3, 4, 5}, TURNED[6] = {0, 2, 1, 3, 5, 4};
        for (int i = 0; i < 6; i++) index.push_back(static_cast<std::uint32_t>(t[flip ? TURNED[i] : SAME[i]]));
    };
    const auto cell = [&vertexOf](int x, int y, int z) { return vertexOf[slot(y + C * (x + C * z))]; };
    for (int z = 1; z <= CHUNK; z++) {
        for (int x = 1; x <= CHUNK; x++) {
            for (int y = 1; y <= CHUNK; y++) {
                const std::uint8_t* const p = vox.data() + y + N * (x + N * z);
                const bool solid = p[0] >= 128;
                if (solid != (p[N] >= 128)) quad(cell(x, y - 1, z - 1), cell(x, y, z - 1), cell(x, y, z), cell(x, y - 1, z), !solid);
                if (solid != (p[1] >= 128)) quad(cell(x - 1, y, z - 1), cell(x - 1, y, z), cell(x, y, z), cell(x, y, z - 1), !solid);
                if (solid != (p[NN] >= 128)) quad(cell(x - 1, y - 1, z), cell(x, y - 1, z), cell(x, y, z), cell(x - 1, y, z), !solid);
            }
        }
    }

    if (index.empty()) {                            // the surface only touches a corner that belongs to the next chunk
        pos.clear();
        return mesh;
    }

    // ---- light: normal, openness, glow, skin, ridges ----
    mesh.normal.resize(slot(count) * 4);
    mesh.aux.resize(slot(count) * 4);
    double mx = 0, my = 0, mz = 0, farthest = 0;
    chunkCentre(chunk_, mx, my, mz);
    for (int i = 0; i < count; i++) {
        const double x = pos[slot(i * 3)], y = pos[slot(i * 3 + 1)], z = pos[slot(i * 3 + 2)];
        farthest = std::max(farthest, (x - mx) * (x - mx) + (y - my) * (y - my) + (z - mz) * (z - mz));

        constexpr double H = 0.4;
        double a = sample(x - H, y, z) - sample(x + H, y, z), b = sample(x, y - H, z) - sample(x, y + H, z), c = sample(x, y, z - H) - sample(x, y, z + H);
        const double length = std::sqrt(a * a + b * b + c * c);
        if (length < 1e-4) {
            a = 0;
            b = 1;
            c = 0;
        } else {
            a /= length;
            b /= length;
            c /= length;
        }
        std::int8_t* const normal = mesh.normal.data() + 4 * i;
        std::uint8_t* const aux = mesh.aux.data() + 4 * i;
        normal[0] = toSigned(a);
        normal[1] = toSigned(b);
        normal[2] = toSigned(c);

        // two directions along the surface
        const bool slope = std::fabs(b) < 0.9;
        const double ux = slope ? -c : 1, uz = slope ? a : 0, ul = 1 / std::sqrt(ux * ux + uz * uz + 1e-6);
        const double tx = ux * ul, tz = uz * ul, wx = b * tz, wy = c * tx - a * tz, wz = -b * tx;

        // openness: a small cone of probes above the surface
        constexpr double LEAN[5][2] = {{0, 0}, {0.85, 0}, {-0.85, 0}, {0, 0.85}, {0, -0.85}};
        double around = 0;
        for (const auto& [p, q] : LEAN) {
            double dx = a + tx * p + wx * q, dy = b + wy * q, dz = c + tz * p + wz * q;
            const double l = 1 / std::sqrt(dx * dx + dy * dy + dz * dz);
            dx *= l;
            dy *= l;
            dz *= l;
            around += sample(x + dx * 0.75, y + dy * 0.75, z + dz * 0.75) * 0.42 + sample(x + dx * 1.9, y + dy * 1.9, z + dz * 1.9) * 0.33
                + sample(x + dx * 4.2, y + dy * 4.2, z + dz * 4.2) * 0.25;
        }
        aux[0] = toByte(255 - (around / 5) * 1.15);

        // how thin is the ice behind this point? Thin ice glows
        constexpr double DEPTHS[6] = {0.6, 1.1, 1.7, 2.5, 3.5, 5};
        constexpr std::uint8_t GLOW[7] = {194, 155, 118, 82, 52, 26, 10};          // 255 * exp(-depth * 0.45), 7 m for "thicker"
        int k = 0;
        while (k < 6 && !(sample(x - a * DEPTHS[k], y - b * DEPTHS[k], z - c * DEPTHS[k]) < ISO)) k++;
        aux[1] = GLOW[k];

        aux[2] = skin != nullptr ? toByte(skin->burial(x, y, z) * 21) : std::uint8_t{0};               // 0 .. 12 m

        // ridges catch light, creases do not: compare the ice around this point with a flat wall
        constexpr double Q = 0.8;
        const double ring = (sample(x + tx * Q, y, z + tz * Q) + sample(x - tx * Q, y, z - tz * Q) + sample(x + wx * Q, y + wy * Q, z + wz * Q)
            + sample(x - wx * Q, y - wy * Q, z - wz * Q)) / 4;
        aux[3] = toByte(128 + (ISO - ring) * 1.5);
    }
    mesh.radius = static_cast<float>(std::sqrt(farthest));
    return mesh;
}

// ---------------------------------------------------------------- pieces ----

std::vector<IceMesh> meshPiece(const Piece& piece, const SkinVolume* skin) {
    std::vector<IceMesh> out;
    if (piece.empty()) return out;
    Field alone;                                    // nothing but the piece
    ChunkSet chunks;
    for (std::size_t k = 0; k < piece.list.size(); k++) {
        const int i = piece.list[k];
        if (i < 0 || i >= VOXELS) continue;
        alone.d[slot(i)] = piece.vals[k];
        const int y = i % NY, x = (i / NY) % NX, z = i / (NY * NX);
        for (int a = std::max(0, x - 1); a <= x; a++)
            for (int b = std::max(0, y - 1); b <= y; b++)
                for (int c = std::max(0, z - 1); c <= z; c++) chunks.add(chunkIndex(a / CHUNK, b / CHUNK, c / CHUNK));
    }
    for (const int chunk : chunks.take()) {
        IceMesh mesh = MeshJob::take(alone, chunk).run(skin);
        if (!mesh.empty()) out.push_back(std::move(mesh));
    }
    return out;
}

} // namespace tip

#include "FpStrictEnd.h"

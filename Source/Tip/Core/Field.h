// The iceberg: one byte of density per half-metre voxel, plus the exact operations that change it. From shared/field.js.
//
// The host and every player's machine apply the same operations in the same order, so only a handful of numbers ever
// cross the network. Index of voxel (x, y, z) = y + NY * (x + NX * z): columns are contiguous.
// All positions here are berg-local metres.
#pragma once

#include "Config.h"

#include <array>
#include <cstdint>
#include <vector>

namespace tip {

constexpr int voxelIndex(int x, int y, int z) { return y + NY * (x + NX * z); }
constexpr int chunkIndex(int cx, int cy, int cz) { return cx + CNX * (cy + CNY * cz); }

class Field {
public:
    Field() : d(static_cast<std::size_t>(VOXELS), std::uint8_t{0}) {}
    explicit Field(Bytes raw);                      // anything that is not VOXELS bytes long gives an empty field

    int at(int x, int y, int z) const {             // 0 outside
        return x < 0 || y < 0 || z < 0 || x >= NX || y >= NY || z >= NZ ? 0 : d[static_cast<std::size_t>(voxelIndex(x, y, z))];
    }
    double sample(double lx, double ly, double lz) const;                     // smooth density 0..255; ice where > ISO
    bool solid(double lx, double ly, double lz) const { return sample(lx, ly, lz) > ISO; }
    Vec3 normal(double lx, double ly, double lz, double h = 0.35) const;      // points from the ice to the air
    // distance along the ray to the first ice, 0 when it starts inside, -1 when there is none
    double raycast(double ox, double oy, double oz, double dx, double dy, double dz, double max, double step = 0.2) const;

    Bytes d;
};

// A list of mesh chunks that need work. Adding one twice is fine.
class ChunkSet {
public:
    void add(int chunk);
    void addBox(int x0, int y0, int z0, int x1, int y1, int z1);              // voxels, with one voxel of slack
    void addAll();
    void clear();
    bool empty() const { return list_.empty(); }
    int size() const { return static_cast<int>(list_.size()); }
    std::vector<int> take();                        // the list so far; the set is empty afterwards
private:
    std::vector<int> list_;
    std::vector<std::uint8_t> have_;
};

// ---- changing the ice ----
enum class IceOpKind : std::uint8_t {
    Beam,                                           // a dryer, a lamp, the crew
    Bite,                                           // a surge, a thermal crack, the whale leaving
    Blast,                                          // burritos, steam pockets, meteorites, belly flops, bells
    Glow,                                           // afterglow and hot bellies: too small to make noise about
    BreakOff,                                       // the piece of ice that contains voxel `seed` comes loose
    Count
};
struct IceOp {
    std::int32_t cx = 0, cy = 0, cz = 0, r = 0;     // centre and radius in 1/16 voxel (metres * 32)
    std::int32_t strength = 0;                      // density removed at the centre * 16, before hardness
    std::int32_t seed = 0;                          // drives the rounding; for BreakOff the voxel to start from
    std::int32_t who = 0;                           // see `who` in Event.h
    IceOpKind kind = IceOpKind::Beam;
};

constexpr int MAX_OP_RADIUS = 1 << 12;              // 128 m; nothing in the game comes close, larger ones are ignored

using LayerSums = std::array<double, LAYER_COUNT>;

// Melts a ball. Returns the density units removed; adds them up per ice layer in `perLayer` (may be null).
double applyMelt(Field& field, const IceOp& op, LayerSums* perLayer, ChunkSet* dirty);

// A piece of ice that came loose: its voxels and what they were.
struct Piece {
    std::vector<std::int32_t> list;                 // voxel indices
    std::vector<std::uint8_t> vals;                 // their old densities
    int x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;   // box around it with one voxel of air, may stick out of the volume
    bool empty() const { return list.empty(); }
};
Piece extractPiece(Field& field, int seed, ChunkSet* dirty);     // empty if there is no ice at `seed`
double pieceValue(const Piece& piece, LayerSums& perLayer);      // density units in total and per layer

// Finds ice that no longer hangs together with the main berg.
class Calver {
public:
    explicit Calver(const Field* field);
    void touchBox(int x0, int z0, int x1, int z1);  // these columns changed
    void touchAll();
    struct Loose { int seed; int count; };
    std::vector<Loose> find();                      // every piece detached from the biggest body
    int highestVoxel() const;                       // of all columns, as of the last find(); 0 if there is nothing
private:
    struct Span { std::int16_t from, to; };         // solid voxels of a column that lie on top of each other
    void scan();
    int rootOf(int a);
    void link(int a, int b);
    const Field* field_;
    std::vector<Span> spans_;                       // of all columns, one column after the other
    std::vector<int> first_;                        // where the spans of a column begin, and behind the last column the end
    std::vector<std::uint8_t> dirty_;               // columns to read again
    std::vector<Span> newSpans_;                    // work space of find(), kept because it is always about as big
    std::vector<int> newFirst_, parent_, size_;
};

// ---- noticing and repairing differences between machines ----
constexpr int CHUNK_BYTES = CHUNK * CHUNK * CHUNK;
std::uint32_t chunkHash(const Field& field, int chunk);
Bytes readChunk(const Field& field, int chunk);
bool writeChunk(Field& field, int chunk, const std::uint8_t* data, std::size_t size);     // needs exactly CHUNK_BYTES

} // namespace tip

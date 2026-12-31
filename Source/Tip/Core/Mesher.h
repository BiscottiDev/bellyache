// Turns voxels into smooth, faceted surfaces: one mesh per chunk of 16^3 voxels (8 m), plus meshes for broken-off pieces.
// From client/gfx/mesher.js.
//
// The live field belongs to the game thread. MeshJob copies what one chunk needs (about 64 KB, a few microseconds);
// the job itself can then run on any thread.
#pragma once

#include "Config.h"
#include "Field.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace tip {

// "Metres below the original surface" on a 1 m grid: lets the shader tell carved walls from the weathered outside.
// Depends only on the iceberg's seed. Building takes about 0.15 s: do it once per iceberg on a worker, then share it,
// reading is safe from every thread.
class SkinVolume {
public:
    static constexpr int SX = NX / 2, SY = NY / 2, SZ = NZ / 2;
    explicit SkinVolume(std::int32_t seed);
    explicit SkinVolume(std::vector<float> burial) : d_(std::move(burial)) { d_.resize(static_cast<std::size_t>(SX * SY * SZ), -2.0f); }   // of something else
    double burial(double lx, double ly, double lz) const;          // -2 .. 24
    const std::vector<float>& data() const { return d_; }          // [y + SY * (x + SX * z)]
private:
    std::vector<float> d_;
};

struct IceMesh {
    int chunk = -1;
    bool empty() const { return index.empty(); }
    // per vertex
    std::vector<float> pos;                         // x, y, z in berg-local metres
    std::vector<std::int8_t> normal;                // x, y, z, 0 in 1/127
    std::vector<std::uint8_t> aux;                  // openness (255 = nothing around), glow (255 = thin ice), depth below the
                                                    // old surface (21 per metre), ridge (128 flat, more = edge, less = crease)
    std::vector<std::uint32_t> index;               // triangles, counter-clockwise from outside in a right-handed system
    float radius = 0;                               // around the middle of the chunk
};
void chunkCentre(int chunk, double& lx, double& ly, double& lz);

class MeshJob {
public:
    MeshJob() = default;
    static MeshJob take(const Field& field, int chunk);
    int chunk() const { return chunk_; }
    IceMesh run(const SkinVolume* skin) const;      // empty if there is no surface in this chunk
private:
    friend std::vector<IceMesh> meshPiece(const Piece& piece, const SkinVolume* skin);
    double sample(double lx, double ly, double lz) const;
    int chunk_ = -1;
    int bx_ = 0, by_ = 0, bz_ = 0;                  // first voxel of the copy
    Bytes d_;
};

// A broken-off piece as up to a few meshes in the berg's own coordinates (see FloeBody). Any thread.
std::vector<IceMesh> meshPiece(const Piece& piece, const SkinVolume* skin);

} // namespace tip

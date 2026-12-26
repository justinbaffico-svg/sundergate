// Naive surface nets over a u8 density grid, 10^3 cells at a time.
#pragma once
#include <vector>
#include "core/math.h"

namespace sg {
struct GridView { const u8 *den, *mat, *heat; int nx, ny, nz; };   ///< index = x + nx * (z + nz * y). Outside reads as air
struct TerrainVertex { Vec3 pos; u8 n[4]; u8 w0[4]; u8 w1[4]; };    ///< n: snorm normal, w = AO. w0/w1: material weights 0..6, heat
struct TuftInstance { Vec3 pos; u8 n[4]; u8 misc[4]; };             ///< n.w = random. misc: scale, kind, tint, AO
struct MeshOptions { Vec3 origin; float cell = 1; float rugged = 0; int tuftsPerCell = 0; };  ///< rugged: metres of cliff displacement
/// Meshes cells [cx*10, cx*10+10) etc. Vertices depend only on world samples, so neighbouring chunks meet exactly.
/// Appends; indices are absolute within `v`, so keep it under 65536 vertices.
void meshCells(const GridView& g, int cx, int cy, int cz, const MeshOptions& o, std::vector<TerrainVertex>& v, std::vector<u16>& idx, std::vector<TuftInstance>* tufts);
float valueNoise(Vec3 p, u32 seed);   ///< 0..1, C1
}  // namespace sg

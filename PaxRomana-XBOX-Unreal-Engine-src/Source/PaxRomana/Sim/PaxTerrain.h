// Heightfield terrain: a dense inner tile around the valley and a coarse outer ring out to the horizon.
// Meadow grass, bare earth on the roads and rock on the slopes are baked into vertex colours.
// Ported from Game/Terrain.cs of the C# edition (the static class Terrain is the namespace pax::Terrain here).
#pragma once
#include "PaxGeo.h"
#include <functional>

namespace pax
{
    namespace Terrain
    {
        // The analytic height of the land at (x, z), anywhere in the world.
        float HeightAt(float x, float z);

        // Large-scale variation of the meadow, 0 .. 1: sun-yellowed where it is low, lush where it is high.
        float MacroAt(float x, float z);

        // Height of the ground: bilinear on the inner grid, analytic outside it (and everywhere before Build).
        float GroundAt(float x, float z);

        // A stand-alone piece of ground for another level: a grid over the given height function, grass where it is
        // gentle and rock where it is steep. skip(x, z) leaves out the cell centred there (for a tunnel mouth).
        IndexedMesh Patch(float x0, float z0, float cell, int nx, int nz, const std::function<float(float, float)>& height,
            const std::function<bool(float, float)>& skip = nullptr);

        // Builds the height grid and returns the terrain tiles: 16 inner tiles (culled separately) and the outer ring.
        std::vector<IndexedMesh> Build();
    }
}

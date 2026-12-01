// Summer meadow grass that follows the player, three tree species and boulders. Trees and boulders are baked into
// static chunks (no instancing needed); foliage lighting is baked into vertex colours.
// Ported from Game/Vegetation.cs of the C# edition.
#pragma once
#include "PaxGeo.h"
#include <cstdint>
#include <map>
#include <vector>

namespace pax
{
    // The two graphics types the C# borrowed from MonoGame here, as plain data.
    struct VertexPositionColor { Vector3 Position; Color Colour; };
    struct BoundingSphere { Vector3 Center; float Radius = 0; };

    // The light rig, shared by the renderer and by anything that bakes lighting into vertex colours.
    namespace Lighting
    {
        extern const Vector3 Sun;               // high summer sun
        extern const Vector3 Sky;               // from straight above
        extern const Vector3 Bounce;            // off the grass, from the far side
        extern const Vector3 Ambient;
        extern const Vector3 BounceFrom;
        extern const Vector3 Fog;               // pale summer haze
        const float FogStart = 90, FogEnd = 3900;

        Vector3 Bake(Vector3 n);
    }

    struct VegChunk
    {
        Geo Trunk, Leaf, Rock;
        Vector3 Min = Vector3(1e9f), Max = Vector3(-1e9f);
        void Grow(Vector3 p, float r) { Min = Vector3::Min(Min, p - Vector3(r)); Max = Vector3::Max(Max, p + Vector3(r)); }
    };

    struct GrassCell
    {
        std::vector<VertexPositionColor> V;     // room for Cap tufts; the first N * Grass::TuftVerts are in use
        int N = 0, Draw = 0; bool Visible = false, Dirty = false; BoundingSphere Bs;
        int Cx = INT32_MIN, Cz = INT32_MIN;
    };

    class Grass
    {
    public:
        static constexpr int GC = 24, GN = 7;       // cell size (m) and cells per side of the window around the player
        static constexpr int TuftVerts = 15, TuftIndices = 27;
        const int Cap;
        std::vector<GrassCell> Cells;               // GN * GN of them, owned here

        explicit Grass(int count);

        // index pattern for one tuft, repeated for every tuft in a cell
        static std::vector<uint16_t> Indices(int cap);

        // Re-centres the meadow on (px, pz); refills at most `budget` cells per call, nearest first.
        void Update(float px, float pz, int budget = 1);

    private:
        void Fill(GrassCell& cell, int cx, int cz);
        std::vector<int> stale;
        std::vector<float> staleD;
        std::vector<int> staleCx, staleCz;
    };

    class Vegetation
    {
    public:
        // Chunks by grid cell. (A std::map walks them in key order; the C# Dictionary walked them in the order they
        // were first touched. Nothing in the game core depends on that order.)
        std::map<int64_t, VegChunk> Near, Far;
        std::vector<Solid*> Obstacles;
        pax::Grass* Grass = nullptr;

        // The vegetation of the valley; it lives for the program. Terrain::Build must have run first.
        static Vegetation* Build(int grassCount);
    };
}

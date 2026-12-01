// Ported from Game/Vegetation.cs of the C# edition.
// Summer meadow grass that follows the player, three tree species and boulders. Trees and boulders are baked into
// static chunks (no instancing needed); foliage lighting is baked into vertex colours.
//
// The layout comes from one seeded generator, so every call to it is made in the same order as in the C#. Where the
// C# drew two numbers inside one argument list (evaluated left to right there, in no promised order in C++), they
// are drawn into locals first.
#include "PaxVegetation.h"
#include "PaxTerrain.h"

namespace pax
{
    namespace Lighting
    {
        const Vector3 Sun = Vector3(0.94f, 0.88f, 0.76f);
        const Vector3 Sky = Vector3(0.20f, 0.27f, 0.40f);
        const Vector3 Bounce = Vector3(0.11f, 0.14f, 0.08f);
        const Vector3 Ambient = Vector3(0.27f, 0.30f, 0.36f);
        const Vector3 BounceFrom = Vector3::Normalize(Vector3(0.52f, -0.4f, -0.50f));
        const Vector3 Fog = M::Hex(0xbfd2e4);

        Vector3 Bake(Vector3 n)
        {
            return Ambient + Sun * M::Max(0, Vector3::Dot(n, Config::SUN_DIR)) + Sky * M::Max(0, n.Y) + Bounce * M::Max(0, Vector3::Dot(n, BounceFrom));
        }
    }

    namespace
    {
        const float VegNearCell = 150, VegFarCell = 700;

        struct VegSpecies { Geo Trunk, Leaf, LiteTrunk, LiteLeaf; Vector3 Tint; };

        struct VegTuftShape { Vector3 V[Grass::TuftVerts]; };

        VegTuftShape VegMakeTuft()
        {
            VegTuftShape s;
            for (int b = 0; b < 3; b++)
            {
                float a = (float)b * 2.1f + 0.3f, ca = M::Cos(a), sa = M::Sin(a), ox = M::Cos(a * 1.7f) * 0.07f, oz = M::Sin(a * 1.7f) * 0.07f;
                const float w = 0.032f;
                const float pts[5][3] = { { -w, 0, 0 }, { w, 0, 0 }, { -w * 0.7f, 0.5f, 0.06f }, { w * 0.7f, 0.5f, 0.06f }, { 0, 1, 0.24f } };
                for (int k = 0; k < 5; k++) s.V[b * 5 + k] = Vector3(pts[k][0] * ca - pts[k][2] * sa + ox, pts[k][1], pts[k][0] * sa + pts[k][2] * ca + oz);
            }
            return s;
        }

        const Vector3* VegTuft()
        {
            static const VegTuftShape shape = VegMakeTuft();
            return shape.V;
        }

        int VegMod(int a) { return ((a % Grass::GN) + Grass::GN) % Grass::GN; }

        VegChunk& VegChunkAt(std::map<int64_t, VegChunk>& chunks, float cell, float x, float z)
        {
            int64_t kx = (int64_t)std::floor((double)(x / cell));
            int kz = (int)std::floor((double)(z / cell));
            int64_t key = (int64_t)(((uint64_t)kx << 32) ^ (uint64_t)(uint32_t)kz);
            return chunks[key];         // a new, empty chunk the first time a cell is touched
        }

        // Foliage cards scattered around branch ends, with normals that puff outward from the canopy centre.
        Geo VegCards(Mulberry& rng, const std::vector<Vector3>& centres, int per, float size, float spread, Vector3 canopy, float squash, int kind)
        {
            Geo all;
            for (size_t ci = 0; ci < centres.size(); ci++)
            {
                Vector3 c = centres[ci];
                for (int i = 0; i < per; i++)
                {
                    float s = size * (0.75f + rng.Next() * 0.5f);
                    Geo g = Geo::Plane(s, s);
                    float ex = rng.Next() * M::Tau, ey = rng.Next() * M::Tau, ez = rng.Next() * M::Tau;
                    g.Rotate(Matrix::CreateRotationZ(ez) * Matrix::CreateRotationY(ey) * Matrix::CreateRotationX(ex));
                    float tx = c.X + (rng.Next() - 0.5f) * spread;
                    float ty = c.Y + (rng.Next() - 0.5f) * spread * squash;
                    float tz = c.Z + (rng.Next() - 0.5f) * spread;
                    g.Translate(tx, ty, tz);
                    for (size_t k = 0; k < g.P.size(); k++)
                    {
                        Vector3 p = g.P[k];
                        g.N[k] = Vector3::Normalize(Vector3(p.X - canopy.X, (p.Y - canopy.Y) * 1.2f + 0.6f, p.Z - canopy.Z));
                        g.T[k] = Vector2((g.T[k].X + (float)kind) / 4.0f, g.T[k].Y);
                    }
                    all.Add(g);
                }
            }
            return all;
        }

        Geo VegLimb(Vector3 a, Vector3 b, float r0, float r1, int seg = 6)
        {
            Vector3 d = b - a; float len = d.Length();
            Geo g = Geo::Cylinder(r1, r0, len, seg, true);
            for (size_t i = 0; i < g.T.size(); i++) g.T[i] = Vector2(g.T[i].X, g.T[i].Y * len * 0.5f);
            g.Rotate(Geo::FromUnitVectors(Vector3::Up(), d / len));
            g.Translate((a + b) * 0.5f);
            return g;
        }

        VegSpecies VegMakeSpecies(int kind, Mulberry& rng)
        {
            VegSpecies sp;
            Geo trunk; std::vector<Vector3> centres;
            if (kind == 0)          // birch-like broadleaf
            {
                trunk.Add(VegLimb(Vector3(0, -0.5f, 0), Vector3(0.2f, 3.6f, 0.1f), 0.42f, 0.3f, 8));
                sp.LiteTrunk = VegLimb(Vector3(0, -0.5f, 0), Vector3(0.2f, 5.5f, 0.1f), 0.42f, 0.2f, 5);
                for (int i = 0; i < 8; i++)
                {
                    float a = (float)i / 8.0f * M::Tau + rng.Next(), r = 1.6f + rng.Next() * 2.2f;
                    Vector3 c(M::Cos(a) * r, 5.2f + rng.Next() * 3.4f, M::Sin(a) * r);
                    centres.push_back(c);
                    trunk.Add(VegLimb(Vector3(0.2f, 3.3f, 0.1f), c, 0.2f, 0.05f, 5));
                }
                centres.push_back(Vector3(0, 8.6f, 0));
                sp.Leaf = VegCards(rng, centres, 8, 2.7f, 2.2f, Vector3(0, 6.5f, 0), 1, 0);
                sp.LiteLeaf = VegCards(rng, centres, 2, 3.9f, 2.2f, Vector3(0, 6.5f, 0), 1, 0);
                sp.Tint = Vector3(1.18f, 1.22f, 0.98f);
            }
            else if (kind == 1)     // umbrella pine
            {
                trunk.Add(VegLimb(Vector3(0, -0.5f, 0), Vector3(0.5f, 5, 0.2f), 0.34f, 0.26f, 7));
                trunk.Add(VegLimb(Vector3(0.5f, 5, 0.2f), Vector3(0.2f, 9.5f, 0), 0.26f, 0.18f, 7));
                sp.LiteTrunk = VegLimb(Vector3(0, -0.5f, 0), Vector3(0.3f, 9.8f, 0.1f), 0.34f, 0.16f, 5);
                for (int i = 0; i < 9; i++)
                {
                    float a = (float)i / 9.0f * M::Tau, r = i > 0 ? 1.5f + rng.Next() * 2.4f : 0.0f;
                    Vector3 c(0.2f + M::Cos(a) * r, 10.6f + rng.Next() * 0.9f, M::Sin(a) * r);
                    centres.push_back(c);
                    trunk.Add(VegLimb(Vector3(0.2f, 9.2f, 0), c, 0.12f, 0.04f, 4));
                }
                sp.Leaf = VegCards(rng, centres, 7, 2.5f, 1.9f, Vector3(0.2f, 9.8f, 0), 0.4f, 1);
                sp.LiteLeaf = VegCards(rng, centres, 2, 3.6f, 1.9f, Vector3(0.2f, 9.8f, 0), 0.4f, 1);
                sp.Tint = Vector3(0.92f, 1.04f, 0.86f);
            }
            else                    // cypress / spruce column
            {
                trunk.Add(VegLimb(Vector3(0, -0.5f, 0), Vector3(0, 3, 0), 0.2f, 0.14f, 6));
                for (int i = 0; i < 12; i++)
                {
                    Vector3 c(0, 1.6f + (float)i * 1.0f, 0);
                    std::vector<Vector3> one(1, c);
                    sp.Leaf.Add(VegCards(rng, one, 5, 1.9f - (float)i * 0.09f, 1.5f - (float)i * 0.1f, Vector3(0, c.Y - 1.5f, 0), 0.8f, 2));
                }
                sp.LiteTrunk = trunk; sp.LiteLeaf = sp.Leaf;
                sp.Tint = Vector3(0.84f, 0.98f, 0.82f);
            }
            sp.Trunk = trunk;
            return sp;
        }

        bool VegOk(float x, float z)
        {
            float h = Terrain::GroundAt(x, z);
            if (h < 1.8f) return false;
            if (M::Hypot(x, z) < 118) return false;
            if (M::Hypot(x - Config::CAMP_X, z - Config::CAMP_Z) < Config::CAMP_R + 26) return false;
            if (M::Abs(z - Config::RiverZ(x)) < 20) return false;
            if (M::DistToPath(x, z, Config::ROAD, Config::ROAD_N) < 7 || M::DistToPath(x, z, Config::ROAD2, Config::ROAD2_N) < 7) return false;
            if (x > -110 && x < 350 && z > 262 && z < Config::SPAWN_Z + 6) return false;    // keep sightlines from the ridge
            if (M::Hypot(x - Config::SPAWN_X, z - Config::SPAWN_Z) < 7) return false;
            const float e = 4;      // slope reject
            if (M::Abs(Terrain::GroundAt(x + e, z) - Terrain::GroundAt(x - e, z)) + M::Abs(Terrain::GroundAt(x, z + e) - Terrain::GroundAt(x, z - e)) > 7) return false;
            return true;
        }

        // What the C# kept in private fields of Vegetation while it was being built.
        struct VegBuilder
        {
            Vegetation& veg;
            std::vector<VegSpecies> defs;
            Mulberry rng;
            int placed = 0;

            explicit VegBuilder(Vegetation& target) : veg(target), rng(2024) {}

            void Place(int kind, float x, float z, float s, bool inner)
            {
                float y = inner ? Terrain::GroundAt(x, z) : Terrain::HeightAt(x, z);
                float yaw = rng.Next() * M::Tau, sy = s * (0.9f + rng.Next() * 0.25f);
                Matrix m = Matrix::CreateScale(s, sy, s) * Matrix::CreateRotationY(yaw) * Matrix::CreateTranslation(x, y, z);
                const VegSpecies& sp = defs[(size_t)kind];
                VegChunk& c = VegChunkAt(inner ? veg.Near : veg.Far, inner ? VegNearCell : VegFarCell, x, z);
                c.Grow(Vector3(x, y + 6 * s, z), 9 * s);
                c.Trunk.AddTransformed(inner ? sp.Trunk : sp.LiteTrunk, m, Color::White(), false);
                const Geo& leaf = inner ? sp.Leaf : sp.LiteLeaf;
                for (size_t i = 0; i < leaf.P.size(); i++)
                {
                    Vector3 n = Vector3::Normalize(Vector3::TransformNormal(leaf.N[i], m));
                    Vector3 l = Lighting::Bake(n) * sp.Tint;
                    c.Leaf.P.push_back(Vector3::Transform(leaf.P[i], m)); c.Leaf.N.push_back(n); c.Leaf.T.push_back(leaf.T[i]);
                    c.Leaf.HasC = true;
                    c.Leaf.C.push_back(M::Col(l.X, l.Y, l.Z));
                }
                if (inner) veg.Obstacles.push_back(Solid::Circle(x, z, (kind == 2 ? 0.3f : 0.5f) * s));
                placed++;
            }

            void Make(int grassCount)
            {
                defs.push_back(VegMakeSpecies(0, rng)); defs.push_back(VegMakeSpecies(1, rng)); defs.push_back(VegMakeSpecies(2, rng));
                float X0 = Config::INNER_X0, Z0 = Config::INNER_Z0, SZ = Config::INNER_SIZE, SX = Config::SPAWN_X, SPZ = Config::SPAWN_Z;
                // valley and hills inside the dense tile
                int tries = 0;
                while (placed < 1150 && tries++ < 40000)
                {
                    float x = X0 + rng.Next() * SZ, z = Z0 + rng.Next() * SZ;
                    float forest = Noise::Fbm((double)x * 0.006 + 7, (double)z * 0.006 + 3, 3, 44);
                    if (rng.Next() > M::Smoothstep(0.38f, 0.62f, forest) * 0.9f + 0.05f) continue;
                    if (!VegOk(x, z)) continue;
                    float k = rng.Next();
                    float size = 0.8f + rng.Next() * 0.6f;
                    Place(k < 0.62f ? 0 : k < 0.86f ? 1 : 2, x, z, size, true);
                }
                // an avenue along the roads, pines framing the nest
                const float (*roads[2])[2] = { Config::ROAD, Config::ROAD2 };
                const int roadN[2] = { Config::ROAD_N, Config::ROAD2_N };
                for (int ri = 0; ri < 2; ri++)
                {
                    const float (*road)[2] = roads[ri];
                    for (int i = 0; i < roadN[ri] - 1; i++)
                    {
                        float ax = road[i][0], az = road[i][1], bx = road[i + 1][0], bz = road[i + 1][1], len = M::Hypot(bx - ax, bz - az), nx = -(bz - az) / len, nz = (bx - ax) / len;
                        for (float d = 6; d < len; d += 13)
                            for (int side = 0; side < 2; side++)
                            {
                                float s = side == 0 ? -1.0f : 1.0f;
                                float x = ax + (bx - ax) * d / len + nx * s * 5.5f, z = az + (bz - az) * d / len + nz * s * 5.5f;
                                if (M::Hypot(x, z) < 62 || Terrain::GroundAt(x, z) < 2.2f || M::Hypot(x - Config::CAMP_X, z - Config::CAMP_Z) < Config::CAMP_R + 6) continue;
                                if (rng.Next() < 0.75f)
                                {
                                    float size = 0.9f + rng.Next() * 0.5f;
                                    Place(2, x, z, size, true);
                                }
                            }
                    }
                }
                Place(0, SX + 9, SPZ + 5, 1.5f, true);
                Place(1, SX - 13, SPZ + 9, 1.3f, true);
                Place(1, SX - 20, SPZ - 3, 1.1f, true);
                Place(2, SX + 16, SPZ - 6, 1.1f, true);
                // far forests on the outer hills
                for (int i = 0; i < 1500; i++)
                {
                    float a = rng.Next() * M::Tau, r = 620 + rng.Next() * 1500, x = 60 + M::Cos(a) * r, z = 190 + M::Sin(a) * r;
                    if (x > X0 && x < X0 + SZ && z > Z0 && z < Z0 + SZ) continue;
                    if (Noise::Fbm((double)x * 0.004, (double)z * 0.004, 2, 45) < 0.45f || Terrain::HeightAt(x, z) < 3) continue;
                    // no trees in the works yard; drawing the same three numbers a tree would keeps every later tree and boulder where it was
                    if (M::Hypot(x - Config::WORKS_X, z - Config::WORKS_Z) < 300) { rng.Next(); rng.Next(); rng.Next(); continue; }
                    int kind = rng.Next() < 0.7f ? 0 : 1;
                    float size = 1.2f + rng.Next() * 0.9f;
                    Place(kind, x, z, size, false);
                }

                // boulders
                Geo rg = Geo::Sphere(1, 10, 7);
                for (size_t i = 0; i < rg.P.size(); i++)
                {
                    Vector3 p = rg.P[i];
                    float k = 0.72f + Noise::Fbm((double)p.X * 1.7 + 5, (double)p.Y * 1.7 + (double)p.Z * 1.3, 3, 8) * 0.6f;
                    rg.P[i] = Vector3(p.X * k, p.Y * k * 0.7f, p.Z * k);
                    rg.T[i] = rg.T[i] * 2;
                }
                rg.FlatNormals();
                for (int i = 0; i < 420; i++)
                {
                    float x, z;
                    if (i < 150) { float a = rng.Next() * M::Tau, r = 64 + rng.Next() * 60; x = M::Cos(a) * r; z = M::Sin(a) * r; }
                    else if (i < 230) { float a = rng.Next() * M::Tau, r = 4 + rng.Next() * 80; x = SX + M::Cos(a) * r; z = SPZ + M::Sin(a) * r; }
                    else { x = X0 + rng.Next() * SZ; z = Z0 + rng.Next() * SZ; }
                    float s = i < 230 ? 0.4f + rng.Next() * 1.9f : 0.6f + rng.Next() * 3;
                    float ex = rng.Next() * 0.6f, ey = rng.Next() * M::Tau, ez = rng.Next() * 0.6f;
                    float y = Terrain::GroundAt(x, z) - s * 0.15f;
                    float sy = s * (0.6f + rng.Next() * 0.6f), sz = s * (0.7f + rng.Next() * 0.6f);
                    Matrix m = Matrix::CreateScale(s, sy, sz)
                        * Matrix::CreateRotationZ(ez) * Matrix::CreateRotationY(ey) * Matrix::CreateRotationX(ex) * Matrix::CreateTranslation(x, y, z);
                    VegChunk& c = VegChunkAt(veg.Near, VegNearCell, x, z);
                    c.Grow(Vector3(x, y, z), s * 1.6f);
                    c.Rock.AddTransformed(rg, m, Color::White(), false);
                    if (s >= 0.8f) veg.Obstacles.push_back(Solid::Circle(x, z, s * 0.8f));
                }

                veg.Grass = new Grass(grassCount);
                veg.Grass->Update(Config::SPAWN_X, Config::SPAWN_Z, 1000);
                veg.Grass->Update(Config::SPAWN_X, Config::SPAWN_Z, 0);
                defs.clear();
            }
        };
    }

    Grass::Grass(int count) : Cap(M::MaxI(200, count / 25))
    {
        Cells.resize((size_t)(GN * GN));
        for (size_t i = 0; i < Cells.size(); i++) Cells[i].V.resize((size_t)(Cap * TuftVerts));
        staleCx.assign((size_t)(GN * GN), 0); staleCz.assign((size_t)(GN * GN), 0);
    }

    std::vector<uint16_t> Grass::Indices(int cap)
    {
        std::vector<uint16_t> idx((size_t)(cap * TuftIndices));
        const int pat[9] = { 0, 1, 2, 1, 3, 2, 2, 3, 4 };
        for (int t = 0; t < cap; t++)
            for (int b = 0; b < 3; b++)
                for (int k = 0; k < 9; k++) idx[(size_t)(t * TuftIndices + b * 9 + k)] = (uint16_t)(t * TuftVerts + b * 5 + pat[k]);
        return idx;
    }

    // A cell always regrows the same tufts: the generator is seeded by the cell's coordinates.
    void Grass::Fill(GrassCell& cell, int cx, int cz)
    {
        Mulberry rng(((uint32_t)cx * 73856093u) ^ ((uint32_t)cz * 19349663u));
        const Vector3* tuft = VegTuft();
        int n = 0; float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < Cap; i++)
        {
            float x = ((float)cx + rng.Next()) * (float)GC, z = ((float)cz + rng.Next()) * (float)GC, r1 = rng.Next(), r2 = rng.Next(), r3 = rng.Next(), r4 = rng.Next(), r5 = rng.Next(), r6 = rng.Next();
            float h = Terrain::GroundAt(x, z);
            if (h < 1.0f) continue;                                                                   // river bed and shore
            if (M::Abs(x) < 64 && M::Abs(z) < 64 && M::Hypot(x, z) < 60) continue;                    // castle rock
            if (M::Hypot(x - Config::CAMP_X, z - Config::CAMP_Z) < Config::CAMP_R + 5) continue;      // trampled camp
            if (M::Hypot((Terrain::GroundAt(x + 0.8f, z) - h) / 0.8f, (Terrain::GroundAt(x, z + 0.8f) - h) / 0.8f) > 0.6f) continue;   // bare rock
            if (x > -10 && x < 185 && z > 30 && z < 310 && (M::DistToPath(x, z, Config::ROAD, Config::ROAD_N) < 3 || M::DistToPath(x, z, Config::ROAD2, Config::ROAD2_N) < 3)) continue;
            float patch = Noise::Fbm((double)x * 0.09, (double)z * 0.09, 2, 77);
            float yaw = r1 * M::Tau, cs = M::Cos(yaw), sn = M::Sin(yaw);
            float sx = 1 + r2 * 0.8f, sy = (0.30f + r3 * 0.38f) * (0.6f + patch * 1.2f), sz = 1 + r4 * 0.8f;
            float t = M::Smoothstep(0.3f, 0.7f, Terrain::MacroAt(x, z)), k = (0.8f + r5 * 0.45f) * 0.9f;
            float cr = 0.35f * M::Lerp(1.22f, 0.80f, t) * k, cg = 0.45f * M::Lerp(1.04f, 1.0f, t) * k, cb = 0.19f * M::Lerp(0.72f, 0.86f, t) * k;
            if (r6 < 0.05f) { cr = 0.62f * k; cg = 0.55f * k; cb = 0.26f * k; }      // dry straw
            // a few tufts carry a flower head: poppy, daisy or buttercup
            Vector3 bloom = r6 > 0.93f ? (r6 > 0.975f ? Vector3(0.86f, 0.12f, 0.08f) : r6 > 0.95f ? Vector3(0.95f, 0.94f, 0.88f) : Vector3(0.95f, 0.80f, 0.14f)) : Vector3::Zero();
            for (int v = 0; v < TuftVerts; v++)
            {
                Vector3 p = tuft[v];
                // dark at the root, sunlit towards the tip
                float px = p.X * sx, pz = p.Z * sz, shade = M::Lerp(0.55f, 1.25f, p.Y), tip = 0.25f * p.Y;
                Color col = M::Col(M::Lerp(cr * shade, 0.58f, tip), M::Lerp(cg * shade, 0.62f, tip), M::Lerp(cb * shade, 0.28f, tip));
                if (bloom.X > 0 && v == 4) col = M::Col(bloom.X, bloom.Y, bloom.Z);
                cell.V[(size_t)(n * TuftVerts + v)] = VertexPositionColor{ Vector3(x + px * cs + pz * sn, h - 0.03f + p.Y * sy, z - px * sn + pz * cs), col };
            }
            n++; lo = M::Min(lo, h); hi = M::Max(hi, h);
        }
        cell.Bs = BoundingSphere{ Vector3(((float)cx + 0.5f) * (float)GC, n > 0 ? (lo + hi) / 2 : 0.0f, ((float)cz + 0.5f) * (float)GC), M::Hypot((float)GC * 0.75f, n > 0 ? (hi - lo) / 2 + 1.5f : 0.0f) };
        cell.Cx = cx; cell.Cz = cz; cell.N = n; cell.Dirty = true;
    }

    // Re-centres the meadow on (px, pz); refills at most `budget` cells per call, nearest first.
    void Grass::Update(float px, float pz, int budget)
    {
        int pcx = (int)std::floor((double)(px / (float)GC)), pcz = (int)std::floor((double)(pz / (float)GC)), Hh = (GN - 1) / 2;
        stale.clear(); staleD.clear();
        for (int dz = -Hh; dz <= Hh; dz++)
            for (int dx = -Hh; dx <= Hh; dx++)
            {
                int cx = pcx + dx, cz = pcz + dz, slot = VegMod(cz) * GN + VegMod(cx);
                GrassCell& cell = Cells[(size_t)slot];
                float d = M::Hypot(((float)cx + 0.5f) * (float)GC - px, ((float)cz + 0.5f) * (float)GC - pz);
                if (cell.Cx != cx || cell.Cz != cz) { cell.Visible = false; stale.push_back(slot); staleD.push_back(d); staleCx[(size_t)slot] = cx; staleCz[(size_t)slot] = cz; continue; }
                cell.Draw = (int)((float)cell.N * (1 - 0.72f * M::Smoothstep(28, 80, d)));      // thin out with distance
                cell.Visible = cell.Draw > 0;
            }
        for (int done = 0; done < budget && !stale.empty(); done++)
        {
            size_t best = 0;
            for (size_t i = 1; i < stale.size(); i++) if (staleD[i] < staleD[best]) best = i;
            int slot = stale[best];
            Fill(Cells[(size_t)slot], staleCx[(size_t)slot], staleCz[(size_t)slot]);
            stale.erase(stale.begin() + (std::ptrdiff_t)best); staleD.erase(staleD.begin() + (std::ptrdiff_t)best);
        }
    }

    Vegetation* Vegetation::Build(int grassCount)
    {
        Vegetation* v = new Vegetation();
        VegBuilder builder(*v);
        builder.Make(grassCount);
        return v;
    }
}

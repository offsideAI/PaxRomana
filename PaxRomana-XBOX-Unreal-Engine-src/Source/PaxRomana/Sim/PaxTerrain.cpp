// Ported from Game/Terrain.cs of the C# edition.
// Heightfield terrain: a dense inner tile around the valley and a coarse outer ring out to the horizon.
// Meadow grass, bare earth on the roads and rock on the slopes are baked into vertex colours.
#include "PaxTerrain.h"

namespace pax
{
    namespace
    {
        const int TerN = Config::INNER_N;
        const float TerCell = Config::INNER_SIZE / (float)Config::INNER_N;
        std::vector<float> TerGrid;         // (TerN + 1) x (TerN + 1) heights of the inner tile; empty until Build has run

        // how much the ground at (x, z) is worn to bare earth: the castle rock, the camp, the roads, the works yard
        float TerTrodden(float x, float z)
        {
            float t = 0;
            float d = M::Hypot(x, z);
            t += (210.0f / 255) * (1 - M::Smoothstep(70 * 0.55f, 70, d));
            float rc = Config::CAMP_R + 14;
            t += (190.0f / 255) * (1 - M::Smoothstep(rc * 0.55f, rc, M::Hypot(x - Config::CAMP_X, z - Config::CAMP_Z)));
            if (x > -30 && x < 200 && z > 20 && z < 320)
            {
                float dr = M::Min(M::DistToPath(x, z, Config::ROAD, Config::ROAD_N), M::DistToPath(x, z, Config::ROAD2, Config::ROAD2_N));
                t += (60.0f / 255) * (1 - M::Smoothstep(3.0f, 5.5f, dr)) + (90.0f / 255) * (1 - M::Smoothstep(1.8f, 4.0f, dr)) + (110.0f / 255) * (1 - M::Smoothstep(0.6f, 2.6f, dr));
            }
            t += (200.0f / 255) * (1 - M::Smoothstep(230, 270, M::Hypot(x - Config::WORKS_X, z - Config::WORKS_Z)));
            return M::Clamp(t);
        }

        Color TerColourAt(float x, float z, float y, float ny)
        {
            float nb = Noise::Fbm((double)x * 0.05, (double)z * 0.05, 3, 91);
            float gB = 0.25f + 0.3f * nb;
            float macro = Terrain::MacroAt(x, z);
            // summer meadow: sun-yellowed in some places, lush in others, darker under the far forests
            Vector3 tint = Vector3::Lerp(Vector3(1.22f, 1.04f, 0.72f), Vector3(0.80f, 1.0f, 0.86f), M::Smoothstep(0.3f, 0.7f, macro));
            Vector3 grass = Vector3(0.31f, 0.39f, 0.17f) * (0.8f + gB * 0.5f) * tint;
            Vector3 earth = Vector3(0.50f, 0.41f, 0.29f) * (0.75f + gB * 0.7f);
            Vector3 rock = Vector3(0.52f, 0.49f, 0.44f) * (0.7f + nb * 0.6f);
            float slope = 1 - ny;
            float rockW = M::Max(M::Smoothstep(0.13f, 0.3f, slope + (gB - 0.3f) * 0.22f), M::Smoothstep(230, 400, y) * 0.85f);      // bare summits
            float shore = 1 - M::Smoothstep(0.2f, 1.8f, y);
            float dirtW = M::Clamp(TerTrodden(x, z) * 1.25f * (0.75f + gB) + shore);
            Vector3 c = Vector3::Lerp(grass, earth, dirtW);
            c = Vector3::Lerp(c, rock, rockW);
            return M::Col(c.X, c.Y, c.Z);
        }

        typedef std::function<float(float, float, int, int)> TerHeightFn;

        IndexedMesh TerGridMesh(float x0, float z0, float cell, int nx, int nz, const TerHeightFn& hf, const std::function<bool(int, int)>& skip, bool exactNormals)
        {
            int vw = nx + 1, count = vw * (nz + 1);
            IndexedMesh m;
            m.P.resize((size_t)count); m.N.resize((size_t)count); m.C.resize((size_t)count); m.T.resize((size_t)count);
            int k = 0;
            for (int j = 0; j <= nz; j++)
                for (int i = 0; i <= nx; i++)
                {
                    float x = x0 + (float)i * cell, z = z0 + (float)j * cell;
                    m.P[(size_t)k++] = Vector3(x, hf(x, z, i, j), z);
                }
            for (int j = 0; j <= nz; j++)
                for (int i = 0; i <= nx; i++)
                {
                    int il = M::MaxI(0, i - 1), ir = M::MinI(nx, i + 1), ju = M::MaxI(0, j - 1), jd = M::MinI(nz, j + 1);
                    float dx = (m.P[(size_t)(j * vw + ir)].Y - m.P[(size_t)(j * vw + il)].Y) / ((float)(ir - il) * cell);
                    float dz = (m.P[(size_t)(jd * vw + i)].Y - m.P[(size_t)(ju * vw + i)].Y) / ((float)(jd - ju) * cell);
                    Vector3 p = m.P[(size_t)(j * vw + i)];
                    if (exactNormals)
                    {
                        // sample the shared height grid, so neighbouring tiles agree along their common edge
                        dx = (Terrain::GroundAt(p.X + cell, p.Z) - Terrain::GroundAt(p.X - cell, p.Z)) / (2 * cell);
                        dz = (Terrain::GroundAt(p.X, p.Z + cell) - Terrain::GroundAt(p.X, p.Z - cell)) / (2 * cell);
                    }
                    Vector3 n = Vector3::Normalize(Vector3(-dx, 1, -dz));
                    m.N[(size_t)(j * vw + i)] = n;
                    m.C[(size_t)(j * vw + i)] = TerColourAt(p.X, p.Z, p.Y, n.Y);
                    m.T[(size_t)(j * vw + i)] = Vector2(p.X * 0.21f, p.Z * 0.21f);
                }
            m.Idx.reserve((size_t)(nx * nz * 6));
            for (int j = 0; j < nz; j++)
                for (int i = 0; i < nx; i++)
                {
                    if (skip && skip(i, j)) continue;
                    int a = j * vw + i, b = a + vw, c = a + 1, d = b + 1;
                    m.Idx.push_back((uint16_t)a); m.Idx.push_back((uint16_t)b); m.Idx.push_back((uint16_t)c);
                    m.Idx.push_back((uint16_t)b); m.Idx.push_back((uint16_t)d); m.Idx.push_back((uint16_t)c);
                }
            return m;
        }

        float TerEdge(float fixedCoord, int t, bool alongX, int per)
        {
            int a = t / per * per, b = M::MinI(TerN, a + per); float f = (float)(t - a) / (float)per;
            float pa = alongX ? Terrain::HeightAt(Config::INNER_X0 + (float)a * TerCell, fixedCoord) : Terrain::HeightAt(fixedCoord, Config::INNER_Z0 + (float)a * TerCell);
            float pb = alongX ? Terrain::HeightAt(Config::INNER_X0 + (float)b * TerCell, fixedCoord) : Terrain::HeightAt(fixedCoord, Config::INNER_Z0 + (float)b * TerCell);
            return M::Lerp(pa, pb, f);
        }
    }

    namespace Terrain
    {
        float HeightAt(float x, float z)
        {
            double h = ((double)Noise::Fbm((double)x * 0.0012 + 10, (double)z * 0.0012 + 10, 5, 1) - 0.5) * 110 + 22;
            h += ((double)Noise::Fbm((double)x * 0.011, (double)z * 0.011, 3, 2) - 0.5) * 5;
            float rv = M::Hypot(x - 60, z - 190);
            // open valley between the ridge and the castle
            float vm = 1 - M::Smoothstep(330, 720, rv);
            h = h + ((8 + (h - 22) * 0.12) - h) * (double)vm;
            // river
            float rm = 1 - M::Smoothstep(12, 46, M::Abs(z - Config::RiverZ(x)));
            h = h + (-3.2 - h) * (double)rm;
            // castle rock
            float d = M::Hypot(x, z);
            if (d < 150)
            {
                float hm = M::Pow(1 - M::Smoothstep(58, 150, d), 0.8f);
                float crag = (Noise::Fbm((double)x * 0.06, (double)z * 0.06, 3, 5) - 0.5f) * 7 * M::Smoothstep(60, 82, d) * hm;
                h = h + ((double)Config::PLATEAU - h) * (double)hm + (double)crag;
            }
            // garrison camp terrace
            float dc = M::Hypot(x - Config::CAMP_X, z - Config::CAMP_Z);
            if (dc < 100) h = h + ((double)Config::CAMP_H - h) * (double)(1 - M::Smoothstep(58, 100, dc));
            // sniper's ridge
            float ex = (x - 120) / 260, ez = (z - 435) / 105;
            h += 72 * std::exp(-1.2 * (double)(ex * ex + ez * ez));
            // distant mountains (the C# calls this one "far", which is a macro on Windows)
            float farM = M::Smoothstep(900, 2800, rv);
            if (farM > 0) h += (double)(farM * farM * Noise::Fbm((double)x * 0.0008 + 3, (double)z * 0.0008 + 9, 4, 9) * 380);
            // level ground for the enrichment works (outside the playable valley)
            float dw = M::Hypot(x - Config::WORKS_X, z - Config::WORKS_Z);
            if (dw < 380) h = h + ((double)Config::WORKS_H - h) * (double)(1 - M::Smoothstep(250, 380, dw));
            return (float)h;
        }

        float MacroAt(float x, float z) { return Noise::Fbm((double)x * 0.004 + 50, (double)z * 0.004 + 50, 3, 11); }

        // Height of the ground: bilinear on the inner grid, analytic outside it.
        float GroundAt(float x, float z)
        {
            if (TerGrid.empty()) return HeightAt(x, z);
            float gx = (x - Config::INNER_X0) / TerCell, gz = (z - Config::INNER_Z0) / TerCell;
            if (gx < 0 || gz < 0 || gx >= (float)TerN || gz >= (float)TerN) return HeightAt(x, z);
            int i = (int)gx, j = (int)gz; float fx = gx - (float)i, fz = gz - (float)j;
            float a = TerGrid[(size_t)(j * (TerN + 1) + i)], b = TerGrid[(size_t)(j * (TerN + 1) + i + 1)];
            float c = TerGrid[(size_t)((j + 1) * (TerN + 1) + i)], d = TerGrid[(size_t)((j + 1) * (TerN + 1) + i + 1)];
            return a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
        }

        // A stand-alone piece of ground for another level: a grid over the given height function, grass where it is
        // gentle and rock where it is steep. skip(x, z) leaves out the cell centred there (for a tunnel mouth).
        IndexedMesh Patch(float x0, float z0, float cell, int nx, int nz, const std::function<float(float, float)>& height, const std::function<bool(float, float)>& skip)
        {
            int vw = nx + 1, count = vw * (nz + 1);
            IndexedMesh m;
            m.P.resize((size_t)count); m.N.resize((size_t)count); m.C.resize((size_t)count); m.T.resize((size_t)count);
            for (int j = 0; j <= nz; j++)
                for (int i = 0; i <= nx; i++)
                {
                    float x = x0 + (float)i * cell, z = z0 + (float)j * cell, y = height(x, z);
                    float dx = (height(x + 1, z) - height(x - 1, z)) / 2, dz = (height(x, z + 1) - height(x, z - 1)) / 2;
                    Vector3 n = Vector3::Normalize(Vector3(-dx, 1, -dz));
                    float nb = Noise::Fbm((double)x * 0.05, (double)z * 0.05, 3, 91), gB = 0.25f + 0.3f * nb;
                    Vector3 grass = Vector3(0.31f, 0.39f, 0.17f) * (0.8f + gB * 0.5f), rock = Vector3(0.52f, 0.49f, 0.44f) * (0.7f + nb * 0.6f);
                    Vector3 c = Vector3::Lerp(grass, rock, M::Smoothstep(0.16f, 0.36f, 1 - n.Y + (gB - 0.3f) * 0.22f));
                    size_t k = (size_t)(j * vw + i);
                    m.P[k] = Vector3(x, y, z); m.N[k] = n; m.C[k] = M::Col(c.X, c.Y, c.Z); m.T[k] = Vector2(x * 0.21f, z * 0.21f);
                }
            m.Idx.reserve((size_t)(nx * nz * 6));
            for (int j = 0; j < nz; j++)
                for (int i = 0; i < nx; i++)
                {
                    if (skip && skip(x0 + ((float)i + 0.5f) * cell, z0 + ((float)j + 0.5f) * cell)) continue;
                    int a = j * vw + i, b = a + vw, c = a + 1, d = b + 1;
                    m.Idx.push_back((uint16_t)a); m.Idx.push_back((uint16_t)b); m.Idx.push_back((uint16_t)c);
                    m.Idx.push_back((uint16_t)b); m.Idx.push_back((uint16_t)d); m.Idx.push_back((uint16_t)c);
                }
            return m;
        }

        // Builds the height grid and returns the terrain tiles: 16 inner tiles (culled separately) and the outer ring.
        std::vector<IndexedMesh> Build()
        {
            // inner tile heights (edges snapped to the coarse grid so the seam is watertight)
            const int OC = 30; int per = (int)((float)OC / TerCell);
            TerGrid.clear();        // GroundAt is analytic while the grid is being worked out
            std::vector<float> g((size_t)((TerN + 1) * (TerN + 1)));
            for (int j = 0; j <= TerN; j++)
                for (int i = 0; i <= TerN; i++)
                {
                    float x = Config::INNER_X0 + (float)i * TerCell, z = Config::INNER_Z0 + (float)j * TerCell, h;
                    if (j == 0 || j == TerN) h = TerEdge(z, i, true, per);
                    else if (i == 0 || i == TerN) h = TerEdge(x, j, false, per);
                    else h = HeightAt(x, z);
                    g[(size_t)(j * (TerN + 1) + i)] = h;
                }
            TerGrid = std::move(g);
            std::vector<IndexedMesh> tiles;
            const int TILE = 100;
            for (int tj = 0; tj < TerN / TILE; tj++)
                for (int ti = 0; ti < TerN / TILE; ti++)
                {
                    int oi = ti * TILE, oj = tj * TILE;
                    tiles.push_back(TerGridMesh(Config::INNER_X0 + (float)oi * TerCell, Config::INNER_Z0 + (float)oj * TerCell, TerCell, TILE, TILE,
                        [=](float, float, int i, int j) { return TerGrid[(size_t)((oj + j) * (TerN + 1) + oi + i)]; }, nullptr, true));
                }
            const int ON = 240, i0 = 100; int span = (int)(Config::INNER_SIZE / (float)OC);
            tiles.push_back(TerGridMesh(Config::INNER_X0 - (float)(i0 * OC), Config::INNER_Z0 - (float)(i0 * OC), (float)OC, ON, ON,
                [](float x, float z, int, int) { return HeightAt(x, z); },
                [=](int i, int j) { return i >= i0 && i < i0 + span && j >= i0 && j < i0 + span; }, false));
            return tiles;
        }
    }
}

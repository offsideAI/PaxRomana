#include "PaxCore.h"
#include <chrono>

namespace pax
{
    namespace Config
    {
        const Vector3 SUN_DIR = Vector3::Normalize(Vector3(-0.52f, 0.66f, 0.50f));
        const Vector3 WIND = Vector3(0.5f, 0, 0.12f);
        const float ROAD[ROAD_N][2] = { { 0, 42 }, { 8, 60 }, { 30, 85 }, { 70, 108 }, { 115, 95 }, { 150, 72 }, { 170, 63 } };
        const float ROAD2[ROAD2_N][2] = { { 70, 108 }, { 62, 150 }, { 55, 185 }, { 55, 255 }, { 72, 300 } };
    }

    namespace M
    {
        static uint64_t RandState = 0;

        void Seed(uint32_t seed) { RandState = ((uint64_t)seed << 1) | 1u; }

        float Rand()
        {
            if (RandState == 0) RandState = ((uint64_t)std::chrono::steady_clock::now().time_since_epoch().count() << 1) | 1u;
            // xorshift64*
            RandState ^= RandState >> 12; RandState ^= RandState << 25; RandState ^= RandState >> 27;
            uint64_t r = RandState * 0x2545F4914F6CDD1Dull;
            return (float)((double)(r >> 40) / 16777216.0);
        }

        int RandInt(int n) { int k = (int)(Rand() * (float)n); return k >= n ? n - 1 : k; }

        float DistToPath(float x, float z, const float (*path)[2], int count)
        {
            float best = 1e9f;
            for (int i = 0; i < count - 1; i++)
            {
                float ax = path[i][0], az = path[i][1], bx = path[i + 1][0], bz = path[i + 1][1];
                float dx = bx - ax, dz = bz - az, t = Clamp(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz));
                best = Min(best, Hypot(x - ax - dx * t, z - az - dz * t));
            }
            return best;
        }
    }

    namespace Noise
    {
        double Hash2(int ix, int iy, int seed)
        {
            uint32_t h = ((uint32_t)ix * 374761393u) ^ ((uint32_t)iy * 668265263u) ^ (((uint32_t)seed + 1u) * 1274126177u);
            h = (h ^ (h >> 13)) * 1274126177u;
            h ^= h >> 16;
            return (double)h / 4294967296.0;
        }

        double V(double x, double y, int seed, int period)
        {
            int ix = (int)std::floor(x), iy = (int)std::floor(y);
            double fx = x - ix, fy = y - iy;
            double ux = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
            double uy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
            int x0 = ix, x1 = ix + 1, y0 = iy, y1 = iy + 1;
            if (period != 0)
            {
                x0 = ((x0 % period) + period) % period; x1 = ((x1 % period) + period) % period;
                y0 = ((y0 % period) + period) % period; y1 = ((y1 % period) + period) % period;
            }
            double a = Hash2(x0, y0, seed), b = Hash2(x1, y0, seed), c = Hash2(x0, y1, seed), d = Hash2(x1, y1, seed);
            return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
        }

        float Fbm(double x, double y, int oct, int seed, int period)
        {
            double a = 0.5, f = 1, s = 0, n = 0;
            for (int i = 0; i < oct; i++)
            {
                s += a * V(x * f, y * f, seed + i * 17, period != 0 ? (int)(period * f) : 0);
                n += a; a *= 0.5; f *= 2;
            }
            return (float)(s / n);
        }
    }

    namespace Collision
    {
        bool Resolve(Vector3& pos, float rad, const std::vector<Solid*>& solids)
        {
            bool hit = false;
            for (size_t i = 0; i < solids.size(); i++)
            {
                const Solid* s = solids[i];
                if (s->Off) continue;
                if (s->Kind == 0)
                {
                    float a = pos.X - (s->X0 - rad), b = (s->X1 + rad) - pos.X, c = pos.Z - (s->Z0 - rad), d = (s->Z1 + rad) - pos.Z;
                    if (a <= 0 || b <= 0 || c <= 0 || d <= 0) continue;
                    float m = M::Min(M::Min(a, b), M::Min(c, d));
                    if (m == a) pos.X = s->X0 - rad; else if (m == b) pos.X = s->X1 + rad; else if (m == c) pos.Z = s->Z0 - rad; else pos.Z = s->Z1 + rad;
                    hit = true;
                    continue;
                }
                float dx = pos.X - s->X, dz = pos.Z - s->Z;
                if (s->Kind == 2)
                {
                    float w = 0.35f + rad;
                    if (M::Abs(dx) > s->R + w || M::Abs(dz) > s->R + w) continue;
                    float dd = M::Hypot(dx, dz);
                    if (M::Abs(dd - s->R) >= w || dd < 1e-4f) continue;
                    if (M::Abs(M::Atan2(dx, dz)) < s->Gap) continue;          // through the gateway
                    float k = (s->R + (dd > s->R ? w : -w)) / dd;
                    pos.X = s->X + dx * k; pos.Z = s->Z + dz * k;
                    hit = true;
                    continue;
                }
                float r = s->R + rad;
                if (M::Abs(dx) >= r || M::Abs(dz) >= r) continue;
                float dist = M::Hypot(dx, dz);
                if (dist >= r) continue;
                if (dist < 1e-4f) { pos.X = s->X + r; hit = true; continue; }
                pos.X = s->X + dx / dist * r; pos.Z = s->Z + dz / dist * r;
                hit = true;
            }
            return hit;
        }
    }
}

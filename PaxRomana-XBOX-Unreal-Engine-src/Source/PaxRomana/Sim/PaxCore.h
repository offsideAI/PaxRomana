// Shared constants, maths helpers and deterministic noise. Ported from Game/Core.cs of the C# edition.
#pragma once
#include "PaxMath.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace pax
{
    namespace M
    {
        // (Named Pi, not PI: Unreal defines PI, HALF_PI and TWO_PI as macros.)
        constexpr float Pi = 3.14159265358979f, Tau = 6.28318530717959f, HalfPi = 1.5707963267949f;

        float Rand();                       // 0 <= x < 1, not seeded: differs from run to run
        void Seed(uint32_t seed);           // for tests that want a repeatable Rand
        int RandInt(int n);                 // 0 <= k < n

        inline float Sin(float a) { return (float)std::sin((double)a); }
        inline float Cos(float a) { return (float)std::cos((double)a); }
        inline float Tan(float a) { return (float)std::tan((double)a); }
        inline float Atan2(float y, float x) { return (float)std::atan2((double)y, (double)x); }
        inline float Sqrt(float a) { return (float)std::sqrt((double)a); }
        inline float Pow(float a, float b) { return (float)std::pow((double)a, (double)b); }
        inline float Exp(float a) { return (float)std::exp((double)a); }
        inline float Abs(float a) { return a < 0 ? -a : a; }
        inline float Floor(float a) { return (float)std::floor((double)a); }
        inline double Round(double a) { return std::nearbyint(a); }      // to the nearest, halves to even: what the C# Math.Round did
        inline float Min(float a, float b) { return a < b ? a : b; }
        inline float Max(float a, float b) { return a > b ? a : b; }
        inline int MinI(int a, int b) { return a < b ? a : b; }
        inline int MaxI(int a, int b) { return a > b ? a : b; }
        inline float Hypot(float a, float b) { return (float)std::sqrt((double)(a * a + b * b)); }
        inline float Clamp(float x, float a = 0, float b = 1) { return x < a ? a : (x > b ? b : x); }
        inline int ClampI(int x, int a, int b) { return x < a ? a : (x > b ? b : x); }
        inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
        inline float Smoothstep(float a, float b, float x) { float t = Clamp((x - a) / (b - a)); return t * t * (3 - 2 * t); }
        inline float Deg(float rad) { return rad * 57.29577951f; }
        inline float Rad(float deg) { return deg * 0.01745329252f; }
        inline Color Rgb(int hex) { return Color((hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
        inline Vector3 Hex(int hex) { return Vector3((float)((hex >> 16) & 255) / 255.0f, (float)((hex >> 8) & 255) / 255.0f, (float)(hex & 255) / 255.0f); }
        inline Color Col(float r, float g, float b, float a = 1)
        {
            return Color((int)(uint8_t)(Clamp(r) * 255 + 0.5f), (int)(uint8_t)(Clamp(g) * 255 + 0.5f), (int)(uint8_t)(Clamp(b) * 255 + 0.5f), (int)(uint8_t)(Clamp(a) * 255 + 0.5f));
        }
        // A path is a list of x, z pairs: x0, z0, x1, z1, ... (count = number of points).
        float DistToPath(float x, float z, const float (*path)[2], int count);
    }

    namespace Config
    {
        constexpr float PLATEAU = 30;                 // height of the castle rock
        constexpr float WALL_H = 13;                  // curtain wall height
        constexpr float WALK_Y = PLATEAU + WALL_H;
        constexpr float SPAWN_X = 120, SPAWN_Z = 412;
        constexpr float CAMP_X = 170, CAMP_Z = 10, CAMP_R = 52, CAMP_H = 9;
        constexpr float INNER_X0 = -540, INNER_Z0 = -410, INNER_SIZE = 1200;
        constexpr int INNER_N = 400;
        extern const Vector3 SUN_DIR;             // high summer sun, early afternoon
        // The U-235 enrichment works beyond the valley: scenery in Level Zero, the setting of the later levels.
        constexpr float WORKS_X = 450, WORKS_Z = -800, WORKS_H = 18;
        // While true, either level can be chosen from the title and pause menus (D-pad left / right). Set it to
        // false for a release build: Level One then opens only after Level Zero has been won in the same session.
        constexpr bool DEBUG_MODE = true;
        // true: the garrison flies the historical flag. false: a plain black cross on the white disc, for places
        // where showing the historical symbol is restricted.
        constexpr bool HISTORICAL_INSIGNIA = true;
        constexpr float MUZZLE_V = 880;
        constexpr float GRAVITY = 9.81f;
        extern const Vector3 WIND;                // lateral acceleration on projectiles (m/s^2)
        inline float RiverZ(float x) { return 210 + 30 * M::Sin(x * 0.006f); }
        constexpr int ROAD_N = 7, ROAD2_N = 5;
        extern const float ROAD[ROAD_N][2];
        extern const float ROAD2[ROAD2_N][2];
        constexpr float BRIDGE_X = 55, BRIDGE_Z0 = 180, BRIDGE_Z1 = 260, BRIDGE_Y = 3.4f;
    }

    namespace Noise
    {
        double Hash2(int ix, int iy, int seed = 0);
        double V(double x, double y, int seed = 0, int period = 0);
        float Fbm(double x, double y, int oct = 4, int seed = 0, int period = 0);
    }

    // Small seeded generator (mulberry32), so the world is laid out the same way on every run.
    class Mulberry
    {
        uint32_t a;
    public:
        explicit Mulberry(uint32_t seed) : a(seed) {}
        float Next()
        {
            a += 0x6D2B79F5u;
            uint32_t t = (a ^ (a >> 15)) * (1u | a);
            t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
            return (float)((double)(t ^ (t >> 14)) / 4294967296.0);
        }
    };

    // A 2D footprint the player cannot walk through: an axis-aligned box, a circle, or a ring with a gateway facing +z.
    // Solids are shared (a door and the list of solids point at the same one) and live as long as their world.
    struct Solid
    {
        int Kind = 0;                               // 0 box, 1 circle, 2 ring
        float X0 = 0, X1 = 0, Z0 = 0, Z1 = 0;       // box
        float X = 0, Z = 0, R = 0, Gap = 0;         // circle / ring (Gap = half-angle of the gateway)
        bool Off = false;                           // an open door
        static Solid* Box(float x0, float x1, float z0, float z1) { Solid* s = new Solid(); s->Kind = 0; s->X0 = x0; s->X1 = x1; s->Z0 = z0; s->Z1 = z1; return s; }
        static Solid* Circle(float x, float z, float r) { Solid* s = new Solid(); s->Kind = 1; s->X = x; s->Z = z; s->R = r; return s; }
        static Solid* Ring(float x, float z, float r, float gap) { Solid* s = new Solid(); s->Kind = 2; s->X = x; s->Z = z; s->R = r; s->Gap = gap; return s; }
    };

    namespace Collision
    {
        // Pushes pos (x, z) out of every solid it overlaps. Returns true if it touched anything.
        bool Resolve(Vector3& pos, float rad, const std::vector<Solid*>& solids);
    }
}

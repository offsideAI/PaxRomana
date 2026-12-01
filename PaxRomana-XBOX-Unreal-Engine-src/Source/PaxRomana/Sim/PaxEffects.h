// Particles (dust, chips, blood mist, water, smoke, explosions), drifting summer seeds and two flocks of birds over
// the valley. Simulation only: the platform layer turns these into camera-facing sprites.
// Ported from Game/Effects.cs of the C# edition.
#pragma once
#include "PaxCore.h"

namespace pax
{
    struct Particle
    {
        float X = 0, Y = 0, Z = 0, Vx = 0, Vy = 0, Vz = 0, Life = 0, T = 0, S0 = 0, S1 = 0, R = 0, G = 0, B = 0, A = 0, Grav = 0, Drag = 0;
        float Size = 0, Alpha = 0;      // current values, filled by Update
    };

    struct Bird { Vector3 Pos; float RotY = 0, Flap = 0, A = 0, W = 0, R = 0, Cx = 0, Cz = 0, H = 0, Ph = 0; };
    struct Shockwave { Vector3 Pos; float T = 1; bool Visible = false; float Scale = 0, Opacity = 0; };

    class Fx
    {
        struct Emitter { Vector3 Pos; float Scale = 0, Acc = 0; };
        std::vector<Emitter> emitters;
        bool outdoors;

    public:
        static constexpr int MAX = 1600, MOTES = 260;
        std::vector<Particle> P;
        int Count = 0;
        std::vector<Vector3> Motes;
        bool MotesVisible = true;
        std::vector<Bird> Birds;
        Shockwave Rings[3];
        Vector3 FlashPos; float FlashT = 0;         // explosion flash (0.4 s)

        // isOutdoors: seeds on the breeze and birds overhead. Underground there are neither.
        explicit Fx(bool isOutdoors = true);

        void Spawn(float x, float y, float z, float vx, float vy, float vz, float life, float s0, float s1, float r, float g, float b, float a, float grav = 0, float drag = 1);
        void Dust(Vector3 p, Vector3 n, const std::string& kind);
        void Blood(Vector3 p, Vector3 dir);
        void Splash(Vector3 p);
        // Fireball, smoke column, debris, a flash of light and a ground shockwave.
        void Explosion(Vector3 p);
        void AddSmoke(Vector3 pos, float scale);
        void Clear();
        void Update(float dt, Vector3 cam, float fov);
    };
}

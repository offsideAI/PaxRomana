// The garrison: a German infantryman of the Second World War (field-grey tunic, steel helmet, jackboots, belt kit
// and a slung rifle; the officer wears a peaked cap), built from primitives and animated procedurally, with
// head / torso / leg hit volumes, and the garrison's patrols. Ported from Game/Garrison.cs of the C# edition.
#pragma once
#include "PaxCastle.h"
#include <array>

namespace pax
{
    typedef std::vector<std::array<float, 2>> RoutePoints;

    class Route
    {
        RoutePoints pts; std::vector<float> cum;
        float fixedY = 0; bool hasY = false;
        void Init(const RoutePoints& p);

    public:
        bool Loop = false; float Total = 0;
        float X = 0, Z = 0, Tx = 0, Tz = 1;      // result of At()

        Route(const RoutePoints& p, bool loop = false) : Loop(loop) { Init(p); }                       // follows the ground
        Route(const RoutePoints& p, bool loop, float y) : fixedY(y), hasY(true), Loop(loop) { Init(p); }  // at a fixed height
        void At(float s);
        float YAt(float x, float z) const;

        // x0, z0, x1, z1, ...
        static RoutePoints Pts(std::initializer_list<float> xz);
    };

    struct SoldierHit { bool Hit = false, Head = false; float T = 0; };

    // One mesh per part: [0] soldier, [1] officer where they differ.
    typedef std::vector<std::array<Geo, 2>> SoldierPartSet;

    class Soldier
    {
        // pose
        float bodyY = 0.95f, bodyRx = 0, headRy = 0, headRx = 0, legL = 0, legR = 0, armLx = -0.25f, armLz = 0, armRx = -0.2f, armRz = 0, rifleRz = 0, kitRx = 0;
        // a helmet knocked off by a head shot flies on its own
        Vector3 helmetPos, helmetV, helmetSpin, helmetRot; float helmetFloor = 0; bool helmetFlying = false;

        void Place(float dt);
        void Dead(float dt);

    public:
        // parts drawn per soldier, in this order
        static constexpr int BODY = 0, HEAD = 1, HELMET = 2, ARM_L = 3, ARM_R = 4, KIT = 5, RIFLE = 6, LEG_L = 7, LEG_R = 8, PARTS = 9;

        class Route* Route = nullptr; float S = 0, Lat = 0, WalkSpeed = 0; bool Hold = false, Officer = false; int Dir = 1;
        bool Alive = true, Moving = false; float AlertT = 0, PauseT = 0, Phase = 0, Seed = 0, Yaw = 0, TargetYaw = 0, DeadT = 0;
        Vector3 Pos, Vel, FallDir, FallAxis = Vector3::UnitX();
        bool HelmetOff = false;

        Soldier(class Route* route, float s = 0, float lat = 0, bool hold = false, float face = 0, bool centurion = false, float speed = 1.25f);

        void Alert(float t);
        void Update(float dt, float time);
        // First hit along p0 -> p1. lead (seconds) moves the soldier along his velocity, for trajectory prediction.
        SoldierHit HitTest(Vector3 p0, Vector3 p1, float lead = 0) const;
        void Kill(Vector3 dir, bool head);
        // World matrices of the nine parts (m must have room for PARTS).
        void Matrices(Matrix* m) const;

        static SoldierPartSet BuildParts();
    };

    // The garrison: patrol routes on the wall-walks, the keep roof, the gate, the road, the bridge and the camp.
    class Garrison
    {
        std::vector<std::unique_ptr<Soldier>> ownedSoldiers;
        std::vector<std::unique_ptr<Route>> ownedRoutes;

    public:
        std::vector<Soldier*> Soldiers;
        float AlertLevel = 0, AlarmT = 0; bool Alarm = false; std::function<void()> OnAlarm; int Total = 0;

        // An empty garrison: the level posts its own soldiers with Add, then calls Seal.
        Garrison() {}
        explicit Garrison(const Castle* castle);
        void Seal() { Total = (int)Soldiers.size(); }

        // Routes belong to the garrison, so that several soldiers can share one.
        Route* MakeRoute(const RoutePoints& p, bool loop = false);
        Route* MakeRoute(const RoutePoints& p, bool loop, float y);
        Soldier* Add(Route* route, float s = 0, float lat = 0, bool hold = false, float face = 0, bool centurion = false, float speed = 1.25f);

        int AliveCount() const;
        void AlertAround(Vector3 p, float radius, float seconds, float raise);
        void Kill(Soldier* s, Vector3 dir, bool head);
        void Update(float dt, float time);
    };
}

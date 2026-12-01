// Scoped bolt-action rifle: first-person view model, scope, ammunition, and real projectile ballistics (muzzle
// velocity, gravity drop, wind drift, time of flight). Fires sniper rounds and, from the launcher under the barrel,
// explosive charges that fly the same trajectory and detonate on impact.
// Ported from Game/Weapon.cs of the C# edition.
#pragma once
#include "PaxGarrison.h"
#include "PaxPlayer.h"

namespace pax
{
    class GameSim;

    struct HitResult
    {
        std::string Type;               // soldier, stone, wood, dirt, water, none
        class Soldier* Soldier = nullptr; bool Head = false; Vector3 Normal, Point; float Dist = 0;
    };

    struct Bullet
    {
        Vector3 Pos, Vel, Origin; float T = 0; bool Done = false, Cam = false, Explosive = false;
        std::shared_ptr<HitResult> Result;      // set when the round lands
    };

    struct Predicted { class Soldier* Soldier = nullptr; bool Head = false; Vector3 Point; float T = 0; };

    class Weapon
    {
        GameSim* W; Player* player;
        std::shared_ptr<Bullet> Launch(bool explosive);
        void Step(Bullet* b, float dt);

    public:
        static constexpr int ZOOM_COUNT = 5, ZERO_COUNT = 6;
        static const int ZOOMS[ZOOM_COUNT];

        float Ads = 0, Cool = 0, ReloadT = 0, Recoil = 0, FlashT = 0, ScopeFlash = 0, LastCool = 1.25f;
        bool WantAds = false; int ZoomI = 2, ZeroI = 3, Mag = 5, Reserve = 40, Charges = 8;
        std::vector<std::shared_ptr<Bullet>> Bullets;
        int Shots = 0, Hits = 0, Heads = 0; float Longest = 0;
        std::function<void(bool)> OnFire; std::function<void()> OnDry;
        // view model pose, for the renderer
        bool ModelVisible = false, FlashVisible = false; Matrix ModelLocal, BoltLocal; float FlashRoll = 0;

        Weapon(GameSim* world, Player* thePlayer) : W(world), player(thePlayer) {}

        int Zoom() const { return ZOOMS[ZoomI]; }
        int Zero() const;
        bool Scoped() const { return Ads > 0.85f; }
        void CycleZoom(int d) { ZoomI = M::ClampI(ZoomI + d, 0, ZOOM_COUNT - 1); }
        void CycleZero(int d) { ZeroI = M::ClampI(ZeroI + d, 0, ZERO_COUNT - 1); }

        void Reload();
        // Fires an explosive charge. Returns the projectile, or null if it could not fire.
        std::shared_ptr<Bullet> FireExplosive();
        // Returns the bullet if a round was fired.
        std::shared_ptr<Bullet> Fire();
        // Dry-run the trajectory against (velocity-led) soldiers and the masonry to decide on a kill-cam.
        std::shared_ptr<Predicted> Predict(const Bullet* b);
        // dtReal drives the view model; dt (time-scaled) drives projectiles.
        void Update(float dtReal, float dt, bool visible);

        // view model geometry: the rifle and the sniper's arms, vertex coloured; the bolt is a separate piece
        static Geo BuildRifle();
        static Geo BuildBolt();
    };
}

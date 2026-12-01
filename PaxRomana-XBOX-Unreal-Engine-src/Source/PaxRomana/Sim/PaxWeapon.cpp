#include "PaxWeapon.h"
#include "PaxGameSim.h"
#include <algorithm>

namespace pax
{
    namespace
    {
        const Vector3 WpnHip(0.17f, -0.18f, -0.42f), WpnAds(0, -0.0635f, -0.2f);
        const int WpnZeros[Weapon::ZERO_COUNT] = { 100, 200, 300, 400, 500, 600 };

        Geo WpnZc(float r0, float r1, float len, float z, float y = 0, int seg = 16)
        {
            Geo g = Geo::Cylinder(r1, r0, len, seg);
            g.RotateX(-M::HalfPi).Translate(0, y, z - len / 2);
            return g;
        }
    }

    const int Weapon::ZOOMS[Weapon::ZOOM_COUNT] = { 4, 6, 8, 12, 16 };

    int Weapon::Zero() const { return WpnZeros[ZeroI]; }

    void Weapon::Reload()
    {
        if (ReloadT > 0 || Mag == 5 || Reserve == 0) return;
        ReloadT = 2.6f; WantAds = false; W->Audio->Reload();
    }

    std::shared_ptr<Bullet> Weapon::FireExplosive()
    {
        if (Cool > 0 || ReloadT > 0) return nullptr;
        if (Charges == 0) { W->Audio->Dry(); Cool = 0.3f; if (OnDry) OnDry(); return nullptr; }
        Charges--;
        return Launch(true);
    }

    std::shared_ptr<Bullet> Weapon::Fire()
    {
        if (Cool > 0 || ReloadT > 0) return nullptr;
        if (Mag == 0) { W->Audio->Dry(); Cool = 0.3f; if (OnDry) OnDry(); if (Reserve > 0) Reload(); return nullptr; }
        Mag--;
        return Launch(false);
    }

    std::shared_ptr<Bullet> Weapon::Launch(bool explosive)
    {
        Cool = explosive ? 1.5f : 1.25f; Shots++; LastCool = Cool;
        const Camera& cam = player->Cam;
        Vector3 dir = cam.Forward(), up = cam.Up(), right = cam.Right();
        if (!Scoped()) { float a = M::Rand() * M::Tau, s = M::Rand() * 0.022f; dir = Vector3::Normalize(dir + right * (M::Cos(a) * s) + up * (M::Sin(a) * s)); }
        // sight zero: launch slightly high so the round crosses the line of sight at the zero range
        float zero = (float)Zero();
        float tz = zero / Config::MUZZLE_V, elev = M::Atan2(0.5f * Config::GRAVITY * tz * tz, zero);
        dir = Vector3::Normalize(dir * M::Cos(elev) + up * M::Sin(elev));
        std::shared_ptr<Bullet> b = std::make_shared<Bullet>();
        b->Pos = cam.Pos() + dir * 0.6f; b->Vel = dir * Config::MUZZLE_V; b->Origin = cam.Pos(); b->Explosive = explosive;
        Bullets.push_back(b);
        Recoil = explosive ? 1.5f : 1.0f; FlashT = 0.06f; ScopeFlash = 1;
        player->Kick += (Scoped() ? 0.012f : 0.05f) * (explosive ? 1.8f : 1.0f); player->KickYaw += (M::Rand() - 0.5f) * 0.008f;
        if (explosive) W->Audio->Launch(); else { W->Audio->Shot(); W->Audio->Bolt(0.45f); }
        W->Garrison->AlertAround(cam.Pos(), 0, 0, explosive ? 6.0f : 3.0f);
        if (OnFire) OnFire(explosive);
        return b;
    }

    std::shared_ptr<Predicted> Weapon::Predict(const Bullet* b)
    {
        Vector3 p = b->Pos, v = b->Vel, q;
        const float dt = 1.0f / 200;
        std::shared_ptr<Predicted> hit;
        for (float t = 0; t < 1.6f && hit == nullptr; t += dt)
        {
            q = p;
            v.Y -= Config::GRAVITY * dt; v += W->World->Wind * dt;
            p += v * dt;
            if (p.Y < W->World->Arena->Ground(p.X, p.Z)) return nullptr;
            for (class Soldier* s : W->Garrison->Soldiers)
            {
                if (!s->Alive || M::Abs(s->Pos.X - p.X) + M::Abs(s->Pos.Z - p.Z) > 12) continue;
                SoldierHit h = s->HitTest(q, p, t);
                if (h.Hit)
                {
                    hit = std::make_shared<Predicted>();
                    hit->Soldier = s; hit->Head = h.Head; hit->Point = Vector3::Lerp(q, p, h.T); hit->T = t;
                    break;
                }
            }
        }
        if (hit == nullptr) return nullptr;
        // masonry in the way?
        const int steps = 5;
        Vector3 cur = b->Pos, vv = b->Vel, a0 = b->Pos; float st = hit->T / (float)steps;
        for (int i = 0; i < steps; i++)
        {
            vv.Y -= Config::GRAVITY * st; cur += vv * st;
            if (W->Colliders->Blocked(a0, cur, i == steps - 1 ? 0.6f : 0.0f)) return nullptr;
            a0 = cur;
        }
        return hit;
    }

    void Weapon::Step(Bullet* b, float dt)
    {
        Vector3 p0 = b->Pos;
        b->Vel.Y -= Config::GRAVITY * dt; b->Vel += W->World->Wind * dt;
        Vector3 p1 = b->Pos + b->Vel * dt;
        Vector3 d = p1 - p0; float len = d.Length(); d /= len;
        float best = 2; std::shared_ptr<HitResult> res;
        // soldiers
        for (class Soldier* s : W->Garrison->Soldiers)
        {
            if (!s->Alive || M::Abs(s->Pos.X - p0.X) + M::Abs(s->Pos.Z - p0.Z) > len + 6) continue;
            SoldierHit h = s->HitTest(p0, p1);
            if (h.Hit && h.T < best) { best = h.T; res = std::make_shared<HitResult>(); res->Type = "soldier"; res->Soldier = s; res->Head = h.Head; }
        }
        // masonry and timber
        float hd; Vector3 hn; bool wood;
        if (W->Colliders->Raycast(p0, d, len, hd, hn, wood) && hd / len < best)
        {
            best = hd / len;
            res = std::make_shared<HitResult>(); res->Type = wood ? "wood" : "stone"; res->Normal = hn;
        }
        // ground and water
        int steps = M::MaxI(1, (int)std::ceil(len / 2));
        for (int i = 1; i <= steps; i++)
        {
            float t = (float)i / (float)steps; if (t >= best) break;
            Vector3 v = p0 + d * (len * t);
            float gy = W->World->Arena->Ground(v.X, v.Z); bool water = W->World->Arena->Water;
            if (v.Y < (water ? M::Max(gy, 0) : gy))
            {
                best = M::Max(0, t - 0.5f / (float)steps);
                res = std::make_shared<HitResult>(); res->Type = water && gy < 0 ? "water" : "dirt"; res->Normal = Vector3::Up();
                break;
            }
        }
        b->T += dt;
        if (res == nullptr)
        {
            b->Pos = p1;
            if (b->T > 4) { b->Done = true; b->Result = std::make_shared<HitResult>(); b->Result->Type = "none"; }
            return;
        }
        b->Pos = p0 + d * (len * best);
        b->Done = true; b->Result = res; res->Point = b->Pos;
        float dist = Vector3::Distance(b->Pos, b->Origin), delay = b->Cam ? 0.0f : dist / 343;
        res->Dist = dist;
        if (b->Explosive) { W->Explode(b->Pos, dist, delay); return; }
        if (res->Type == "soldier")
        {
            Vector3 dir = Vector3::Normalize(b->Vel);
            W->Fx->Blood(b->Pos, dir);
            W->Garrison->Kill(res->Soldier, dir, res->Head);
            Hits++; if (res->Head) Heads++; Longest = M::Max(Longest, dist);
            W->Audio->Hit(res->Head); W->Audio->Impact("flesh", delay, dist);
            W->OnKill(*res);
        }
        else
        {
            if (res->Type == "water") W->Fx->Splash(b->Pos); else W->Fx->Dust(b->Pos, res->Normal, res->Type);
            W->Audio->Impact(res->Type == "stone" ? "stone" : "dirt", delay, dist);
            W->Garrison->AlertAround(b->Pos, 9, 9, 7);
            W->Mission->BulletHit(b->Pos);
        }
    }

    void Weapon::Update(float dtReal, float dt, bool visible)
    {
        Player* pl = player;
        for (size_t i = 0; i < Bullets.size(); i++)
        {
            std::shared_ptr<Bullet> b = Bullets[i];
            if (b->Done) continue;
            float rem = dt;
            while (rem > 1e-6f && !b->Done) { float h = M::Min(rem, 1.0f / 120); Step(b.get(), h); rem -= h; }
        }
        Bullets.erase(std::remove_if(Bullets.begin(), Bullets.end(), [](const std::shared_ptr<Bullet>& b) { return b->Done && !b->Cam; }), Bullets.end());

        Cool = M::Max(0, Cool - dtReal);
        if (ReloadT > 0)
        {
            ReloadT -= dtReal;
            if (ReloadT <= 0) { int n = M::MinI(5 - Mag, Reserve); Mag += n; Reserve -= n; }
        }
        float want = WantAds && ReloadT <= 0 && !pl->Sprinting ? 1.0f : 0.0f;
        Ads += (want - Ads) * M::Min(1, dtReal * 11);
        if (M::Abs(want - Ads) < 0.003f) Ads = want;
        pl->Scoped = Scoped(); pl->Zoom = (float)Zoom();

        float sFov = M::Deg(2 * (float)std::atan(std::tan((double)M::Rad(Player::BASE_FOV / 2)) / (double)Zoom()));
        float k = M::Smoothstep(0.55f, 0.9f, Ads);
        pl->Cam.Fov = M::Lerp(Player::BASE_FOV, sFov, k);
        pl->Cam.Near = Scoped() ? 1.4f : 0.25f;

        // view model
        Recoil *= M::Exp(-dtReal * 7);
        ScopeFlash *= M::Exp(-dtReal * 9);
        float t = pl->T;
        ModelVisible = visible && Ads < 0.8f;
        Vector3 mp = Vector3::Lerp(WpnHip, WpnAds, Ads);
        mp.X += M::Cos(pl->Bob) * 0.006f * pl->MoveAmt * (1 - Ads) + M::Sin(t * 0.8f) * 0.0015f;
        mp.Y += M::Sin(pl->Bob * 2) * 0.006f * pl->MoveAmt * (1 - Ads) + M::Sin(t * 1.1f) * 0.002f - (pl->Sprinting ? 0.05f : 0.0f);
        mp.Z += Recoil * 0.07f;
        float rx = Recoil * 0.09f - (pl->Sprinting ? 0.35f : 0.0f), ry = (pl->Sprinting ? 0.5f : 0.0f) + (1 - Ads) * 0.02f, rz = 0;
        if (ReloadT > 0) { float u = M::Sin(M::Min(1, (2.6f - ReloadT) / 2.6f) * M::Pi); rx -= u * 0.6f; rz = u * 0.5f; mp.Y -= u * 0.06f; }
        ModelLocal = Matrix::CreateRotationZ(rz) * Matrix::CreateRotationY(ry) * Matrix::CreateRotationX(rx) * Matrix::CreateTranslation(mp);
        // bolt cycle
        float c = LastCool - Cool, lift = 0, back = 0;
        if (Cool > 0 && c > 0.4f && c < 1.1f)
        {
            float u = (c - 0.4f) / 0.7f;
            lift = M::Sin(M::Min(1, u * 3) * M::HalfPi) * (u < 0.75f ? 1.0f : (1 - u) * 4);
            back = M::Sin(M::Clamp((u - 0.15f) / 0.7f) * M::Pi);
        }
        BoltLocal = Matrix::CreateRotationZ(lift * 1.1f) * Matrix::CreateTranslation(0, 0.014f, 0.07f + back * 0.07f);
        FlashT -= dtReal;
        FlashVisible = FlashT > 0;
        if (FlashVisible) FlashRoll = M::Rand() * 6;
    }

    Geo Weapon::BuildRifle()
    {
        const int CARBON = 0x5b3a22, STEEL = 0x2b2e34, BLACK = 0x17181b, CLOTH = 0x3a3d2c, GLOVE = 0x2a2018, LENS = 0x2a4f88;      // walnut stock, olive sleeves
        Geo g;
        // walnut stock: fore-end, wrist and butt
        g.Add(Geo::Box(0.036f, 0.043f, 0.45f).Translate(0, -0.0255f, -0.145f).Paint(CARBON));
        g.Add(Geo::Box(0.034f, 0.085f, 0.1f).RotateX(-0.35f).Translate(0, -0.052f, 0.118f).Paint(CARBON));
        g.Add(Geo::Box(0.036f, 0.105f, 0.3f).RotateX(-0.09f).Translate(0, -0.048f, 0.295f).Paint(CARBON));
        g.Add(WpnZc(0.018f, 0.018f, 0.24f, 0.1f, 0.014f).Paint(STEEL));            // receiver
        g.Add(WpnZc(0.012f, 0.0095f, 0.66f, -0.14f, 0.014f).Paint(STEEL));         // barrel
        g.Add(WpnZc(0.0125f, 0.0125f, 0.03f, -0.77f, 0.014f).Paint(BLACK));        // crown
        g.Add(WpnZc(0.017f, 0.017f, 0.26f, -0.2f, -0.022f).Paint(BLACK));          // under-barrel charge tube
        g.Add(WpnZc(0.019f, 0.019f, 0.02f, -0.455f, -0.022f).Paint(STEEL));
        g.Add(Geo::Box(0.03f, 0.04f, 0.07f).Translate(0, -0.06f, -0.01f).Paint(BLACK));     // magazine
        g.Add(Geo::Torus(0.024f, 0.003f, 6, 14, M::Pi).RotateY(M::HalfPi).RotateX(M::Pi).Translate(0, -0.05f, 0.075f).Paint(STEEL));
        // scope
        const float sy = 0.0635f;
        g.Add(WpnZc(0.0145f, 0.0145f, 0.3f, 0.1f, sy).Paint(BLACK));
        g.Add(WpnZc(0.0145f, 0.026f, 0.05f, -0.2f, sy).Paint(BLACK)); g.Add(WpnZc(0.026f, 0.026f, 0.07f, -0.25f, sy).Paint(BLACK));
        g.Add(WpnZc(0.021f, 0.0145f, 0.03f, 0.13f, sy).Paint(BLACK)); g.Add(WpnZc(0.021f, 0.021f, 0.05f, 0.18f, sy).Paint(BLACK));
        g.Add(Geo::Cylinder(0.011f, 0.011f, 0.028f, 12).Translate(0, sy + 0.02f, -0.05f).Paint(BLACK));
        g.Add(Geo::Cylinder(0.011f, 0.011f, 0.028f, 12).RotateZ(M::HalfPi).Translate(0.02f, sy, -0.05f).Paint(BLACK));
        g.Add(Geo::Box(0.022f, 0.034f, 0.02f).Translate(0, 0.04f, 0.02f).Paint(STEEL)); g.Add(Geo::Box(0.022f, 0.034f, 0.02f).Translate(0, 0.04f, -0.12f).Paint(STEEL));
        g.Add(Geo::Circle(0.0245f, 20).RotateY(M::Pi).Translate(0, sy, -0.318f).Paint(LENS));
        // arms
        g.Add(Geo::Capsule(Vector3(-0.2f, -0.26f, 0.22f), Vector3(-0.02f, -0.07f, -0.16f), 0.04f).Paint(CLOTH));
        g.Add(Geo::Sphere(0.042f, 12, 10).Scale(1.1f, 0.8f, 1.5f).Translate(-0.012f, -0.055f, -0.19f).Paint(GLOVE));
        g.Add(Geo::Capsule(Vector3(0.16f, -0.3f, 0.42f), Vector3(0.03f, -0.1f, 0.09f), 0.042f).Paint(CLOTH));
        g.Add(Geo::Sphere(0.04f, 12, 10).Scale(1, 1.25f, 1.1f).Translate(0.012f, -0.075f, 0.07f).Paint(GLOVE));
        return g;
    }

    Geo Weapon::BuildBolt()
    {
        Geo g;
        g.Add(Geo::Cylinder(0.0045f, 0.0045f, 0.05f, 8).RotateZ(M::HalfPi).Translate(0.035f, 0, 0).Paint(0x2b2e34));
        g.Add(Geo::Sphere(0.011f, 10, 8).Translate(0.062f, 0, 0).Paint(0x17181b));
        return g;
    }
}

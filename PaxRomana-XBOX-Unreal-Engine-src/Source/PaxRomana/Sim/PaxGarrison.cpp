#include "PaxGarrison.h"
#include "PaxTerrain.h"

namespace pax
{
    namespace
    {
        // closest approach between segment p0->p1 and segment q0->q1: distance, and position along p (0..1)
        void SolSegSeg(Vector3 p0, Vector3 p1, Vector3 q0, Vector3 q1, float& dist, float& s)
        {
            Vector3 d1 = p1 - p0, d2 = q1 - q0, r = p0 - q0;
            float a = Vector3::Dot(d1, d1), e = Vector3::Dot(d2, d2), f = Vector3::Dot(d2, r), t;
            if (a < 1e-12f) { s = 0; dist = (p0 - q0).Length(); return; }
            if (e < 1e-9f) { t = 0; s = M::Clamp(-Vector3::Dot(d1, r) / a); }
            else
            {
                float c = Vector3::Dot(d1, r), b = Vector3::Dot(d1, d2), den = a * e - b * b;
                s = den > 1e-9f ? M::Clamp((b * f - c * e) / den) : 0.0f;
                t = (b * s + f) / e;
                if (t < 0) { t = 0; s = M::Clamp(-c / a); }
                else if (t > 1) { t = 1; s = M::Clamp((b - c) / a); }
            }
            dist = ((p0 + d1 * s) - (q0 + d2 * t)).Length();
        }

        // ---- geometry: one vertex-coloured mesh per part ----
        const int SolSkin = 0xc08e70, SolTunic = 0x4f5a4a, SolTrouser = 0x555d50, SolLeather = 0x16130f, SolSteel = 0x3f4a40, SolBuckle = 0xa8a495, SolWood = 0x4a2f1b,
            SolGunmetal = 0x23262a, SolKit = 0x5d5a44, SolCollar = 0x2c3a2e, SolSilver = 0xb9bcc0, SolCapBand = 0x24352a;

        std::array<Geo, 2> SolOne(const Geo& g) { return std::array<Geo, 2>{ g, g }; }

        Geo SolBody(bool officer)
        {
            Geo p;
            p.Add(Geo::Cylinder(0.2f, 0.215f, 0.26f, 12).Scale(1, 1, 0.8f).Translate(0, -0.1f, 0).Paint(SolTunic));          // tunic skirt
            p.Add(Geo::Cylinder(0.215f, 0.195f, 0.5f, 14).Scale(1, 1, 0.76f).Translate(0, 0.29f, 0).Paint(SolTunic));         // chest
            for (int s : { -1, 1 })
            {
                float k = (float)s;
                p.Add(Geo::Sphere(0.1f).Scale(1.1f, 0.55f, 1.0f).Translate(k * 0.215f, 0.5f, 0).Paint(SolTunic));               // shoulder
                p.Add(Geo::Box(0.1f, 0.012f, 0.05f).Translate(k * 0.2f, 0.553f, 0).Paint(officer ? SolSilver : SolCollar));    // shoulder strap
                p.Add(Geo::Box(0.075f, 0.085f, 0.012f).Translate(k * 0.095f, 0.36f, 0.152f).Paint(SolCollar));                 // breast pocket flap
                p.Add(Geo::Box(0.03f, 0.5f, 0.012f).RotateZ(-k * 0.2f).Translate(k * 0.1f, 0.3f, 0.158f).Paint(SolLeather));   // Y-strap
            }
            p.Add(Geo::Cylinder(0.218f, 0.218f, 0.055f, 14).Scale(1, 1, 0.8f).Translate(0, 0.045f, 0).Paint(SolLeather));     // belt
            p.Add(Geo::Box(0.06f, 0.05f, 0.012f).Translate(0, 0.045f, 0.176f).Paint(SolBuckle));
            for (int i = 0; i < 5; i++) p.Add(Geo::Sphere(0.011f, 5, 4).Translate(0, 0.12f + (float)i * 0.085f, 0.158f).Paint(SolBuckle));   // buttons
            p.Add(Geo::Cylinder(0.05f, 0.058f, 0.09f, 8).Translate(0, 0.585f, 0).Paint(SolSkin));                              // neck
            p.Add(Geo::Torus(0.066f, 0.024f, 6, 12).RotateX(M::HalfPi).Translate(0, 0.56f, 0).Paint(SolCollar));               // collar
            if (officer)
            {
                p.Add(Geo::Box(0.07f, 0.11f, 0.04f).Translate(0.2f, -0.02f, 0.06f).Paint(SolLeather));                          // pistol holster
                p.Add(Geo::Box(0.028f, 0.5f, 0.012f).RotateZ(0.62f).Translate(0, 0.3f, 0.162f).Paint(SolLeather));               // cross strap
                p.Add(Geo::Box(0.03f, 0.03f, 0.012f).Translate(0, 0.52f, 0.165f).Paint(SolSilver));                            // medal at the throat
            }
            return p;
        }

        // The steel helmet: a round crown with a skirt flared over the ears and the neck, and a short peak.
        Geo SolHelmet()
        {
            Geo g;
            g.Add(Geo::Sphere(0.128f, 16, 8, 0, M::Tau, 0, M::Pi * 0.5f).Scale(1, 0.95f, 1.08f).Translate(0, 0.118f, -0.004f).Paint(SolSteel));
            g.Add(Geo::Cylinder(0.129f, 0.158f, 0.06f, 16, true, M::HalfPi, M::Pi).Scale(1, 1, 1.08f).Translate(0, 0.09f, -0.004f).Paint(SolSteel));     // skirt: sides and back
            g.Add(Geo::Cylinder(0.129f, 0.142f, 0.028f, 16, true, -M::HalfPi, M::Pi).Scale(1, 1, 1.08f).Translate(0, 0.106f, -0.004f).Paint(SolSteel));   // peak: front
            g.Add(Geo::Box(0.012f, 0.1f, 0.012f).Translate(0.1f, 0.03f, 0.03f).Paint(SolLeather));
            g.Add(Geo::Box(0.012f, 0.1f, 0.012f).Translate(-0.1f, 0.03f, 0.03f).Paint(SolLeather));
            return g;
        }

        // The officer's peaked cap.
        Geo SolCap()
        {
            Geo g;
            g.Add(Geo::Cylinder(0.118f, 0.112f, 0.05f, 16).Translate(0, 0.165f, 0).Paint(SolCapBand));
            g.Add(Geo::Cylinder(0.158f, 0.12f, 0.055f, 16).Scale(1, 1, 1.05f).RotateX(-0.16f).Translate(0, 0.215f, 0.004f).Paint(SolTunic));
            g.Add(Geo::Cylinder(0.158f, 0.158f, 0.012f, 16).Scale(1, 1, 1.05f).RotateX(-0.16f).Translate(0, 0.247f, 0.0f).Paint(SolTunic));
            g.Add(Geo::Cylinder(0.13f, 0.13f, 0.01f, 12, false, -0.9f, 1.8f).Scale(1, 1, 1.25f).RotateX(0.3f).Translate(0, 0.142f, 0.012f).Paint(SolLeather));   // visor
            g.Add(Geo::Box(0.03f, 0.025f, 0.01f).Translate(0, 0.225f, 0.13f).Paint(SolSilver));
            return g;
        }
    }

    // ---- Route ---------------------------------------------------------------------------------------------------
    void Route::Init(const RoutePoints& p)
    {
        pts = p;
        if (Loop) pts.push_back(p[0]);
        cum.assign(pts.size(), 0.0f);
        for (size_t i = 1; i < pts.size(); i++) cum[i] = cum[i - 1] + M::Hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]);
        Total = cum[cum.size() - 1];
    }

    void Route::At(float s)
    {
        s = Loop ? std::fmod(std::fmod(s, Total) + Total, Total) : M::Clamp(s, 0, Total);
        size_t i = 1;
        while (i < cum.size() - 1 && cum[i] < s) i++;
        const std::array<float, 2>& a = pts[i - 1]; const std::array<float, 2>& b = pts[i];
        float len = cum[i] - cum[i - 1]; if (len == 0) len = 1;
        float t = (s - cum[i - 1]) / len;
        X = a[0] + (b[0] - a[0]) * t; Z = a[1] + (b[1] - a[1]) * t;
        Tx = (b[0] - a[0]) / len; Tz = (b[1] - a[1]) / len;
    }

    float Route::YAt(float x, float z) const { return hasY ? fixedY : Terrain::GroundAt(x, z); }

    RoutePoints Route::Pts(std::initializer_list<float> xz)
    {
        RoutePoints p;
        const float* v = xz.begin();
        for (size_t i = 0; i + 1 < xz.size(); i += 2) p.push_back(std::array<float, 2>{ v[i], v[i + 1] });
        return p;
    }

    // ---- Soldier -------------------------------------------------------------------------------------------------
    Soldier::Soldier(class Route* route, float s, float lat, bool hold, float face, bool centurion, float speed)
    {
        Route = route; S = s; Lat = lat; Hold = hold; WalkSpeed = speed; Officer = centurion;
        PauseT = hold ? 0.0f : M::Rand() * 2; Phase = M::Rand() * 6; Seed = M::Rand() * 100; Yaw = face; TargetYaw = face;
        if (route != nullptr) Place(0);
    }

    void Soldier::Place(float dt)
    {
        Route->At(S);
        float nx = Route->X + Route->Tz * Lat, nz = Route->Z - Route->Tx * Lat;
        float ny = Route->YAt(nx, nz);
        if (dt > 0) Vel = Vector3((nx - Pos.X) / dt, 0, (nz - Pos.Z) / dt); else Vel = Vector3::Zero();
        Pos = Vector3(nx, ny, nz);
        if (Moving) TargetYaw = M::Atan2(Route->Tx * (float)Dir, Route->Tz * (float)Dir);
    }

    void Soldier::Alert(float t) { if (Alive) { AlertT = M::Max(AlertT, t); PauseT = M::Min(PauseT, 0.25f + M::Rand() * 0.5f); } }

    void Soldier::Update(float dt, float time)
    {
        if (!Alive) { Dead(dt); return; }
        AlertT = M::Max(0, AlertT - dt);
        bool alerted = AlertT > 0;
        Moving = false;
        if (Route != nullptr && (!Hold || alerted))
        {
            if (PauseT > 0) PauseT -= dt;
            else
            {
                Moving = true;
                float sp = alerted ? 3.3f + std::fmod(Seed, 1.0f) * 0.8f : WalkSpeed;
                S += (float)Dir * sp * dt;
                if (Route->Loop) S = std::fmod(S + Route->Total, Route->Total);
                else if (S <= 0 || S >= Route->Total)
                {
                    S = M::Clamp(S, 0, Route->Total);
                    Dir *= -1;
                    PauseT = alerted ? 0.2f + M::Rand() * 0.6f : 2 + M::Rand() * 5;
                }
            }
            Place(dt);
        }
        else Vel = Vector3::Zero();
        if (!Moving) Vel = Vector3::Zero();

        float dy = TargetYaw - Yaw;
        dy = M::Atan2(M::Sin(dy), M::Cos(dy));
        Yaw += dy * M::Min(1, dt * 5);

        float run = alerted ? 1.6f : 1.0f;
        if (Moving)
        {
            Phase += dt * (alerted ? 11.0f : 5.6f);
            float sw = M::Sin(Phase) * 0.5f * run;
            legL = sw; legR = -sw;
            armLx = -sw * 0.25f - 0.25f; armRx = sw * 0.25f - 0.2f;
            bodyY = 0.95f + M::Abs(M::Cos(Phase)) * 0.03f;
            bodyRx = alerted ? 0.16f : 0.03f;
            headRy *= 0.9f;
        }
        else
        {
            legL *= 0.85f; legR *= 0.85f;
            armLx = -0.25f; armRx = -0.2f;
            bodyY = 0.95f + M::Sin(time * 1.2f + Seed) * 0.004f;
            bodyRx = 0;
            float look = alerted ? M::Sin(time * 3.1f + Seed) * 0.9f : M::Sin(time * 0.45f + Seed) * 0.6f + M::Sin(time * 0.17f + Seed * 2) * 0.3f;
            headRy += (look - headRy) * M::Min(1, dt * 3);
        }
    }

    void Soldier::Dead(float dt)
    {
        if (helmetFlying)
        {
            helmetV.Y -= 9.81f * dt;
            helmetPos += helmetV * dt;
            helmetRot.X += helmetSpin.X * dt; helmetRot.Z += helmetSpin.Z * dt;
            if (helmetPos.Y < helmetFloor) { helmetPos.Y = helmetFloor; helmetFlying = false; }
        }
        if (DeadT >= 1.3f) return;
        DeadT = M::Min(1.3f, DeadT + dt);
        float t = M::Min(1, DeadT / 0.85f), e = t * t;
        legL = e * 0.5f; legR = -e * 0.25f;
        armLz = -e * 1.1f; armRz = e * 0.9f; armRx = -0.2f - e * 0.8f;
        rifleRz = -e * 1.2f; kitRx = e * 0.5f;
        headRx = -e * 0.4f;
    }

    SoldierHit Soldier::HitTest(Vector3 p0, Vector3 p1, float lead) const
    {
        SoldierHit best;
        if (!Alive) return best;
        float px = Pos.X + Vel.X * lead, py = Pos.Y, pz = Pos.Z + Vel.Z * lead;
        float d, t;
        Vector3 a(px, py + 1.67f, pz);
        SolSegSeg(p0, p1, a, a, d, t);
        if (d < 0.155f) { best.Hit = true; best.Head = true; best.T = t; }
        SolSegSeg(p0, p1, Vector3(px, py + 0.98f, pz), Vector3(px, py + 1.46f, pz), d, t);
        if (d < 0.25f && (!best.Hit || t < best.T - 0.02f)) { best.Hit = true; best.Head = false; best.T = t; }
        SolSegSeg(p0, p1, Vector3(px, py + 0.1f, pz), Vector3(px, py + 0.95f, pz), d, t);
        if (d < 0.17f && !best.Hit) { best.Hit = true; best.Head = false; best.T = t; }
        return best;
    }

    void Soldier::Kill(Vector3 dir, bool head)
    {
        Alive = false; Vel = Vector3::Zero();
        FallDir = Vector3(dir.X, 0, dir.Z);
        if (FallDir.LengthSquared() < 1e-6f) FallDir = Vector3(0, 0, 1);
        FallDir.Normalize();
        FallAxis = Vector3::Normalize(Vector3::Cross(Vector3::Up(), FallDir));
        if (head)
        {
            // the helmet is knocked clean off
            Matrix m[PARTS];
            Matrices(m);
            helmetPos = m[HEAD].Translation(); helmetRot = Vector3(0, Yaw, 0);
            helmetFloor = Pos.Y - 0.05f;
            float jx = (M::Rand() - 0.5f) * 2, jz = (M::Rand() - 0.5f) * 2;
            helmetV = Vector3(dir.X * 3 + jx, 4.2f, dir.Z * 3 + jz);
            helmetSpin = Vector3(8 + M::Rand() * 6, 0, 5);
            HelmetOff = true; helmetFlying = true;
        }
    }

    void Soldier::Matrices(Matrix* m) const
    {
        Matrix root;
        if (Alive) root = Matrix::CreateRotationY(Yaw) * Matrix::CreateTranslation(Pos);
        else
        {
            float t = M::Min(1, DeadT / 0.85f), e = t * t;
            Vector3 p = Pos + FallDir * (e * 0.35f);
            p.Y += M::Sin(e * M::Pi) * 0.05f + e * 0.14f;
            root = Matrix::CreateRotationY(Yaw) * Matrix::CreateFromAxisAngle(FallAxis, e * 1.5f) * Matrix::CreateTranslation(p);
        }
        Matrix body = Matrix::CreateRotationX(bodyRx) * Matrix::CreateTranslation(0, bodyY, 0) * root;
        Matrix head = Matrix::CreateRotationY(headRy) * Matrix::CreateRotationX(headRx) * Matrix::CreateTranslation(0, 0.62f, 0) * body;
        m[BODY] = body; m[HEAD] = head;
        m[HELMET] = HelmetOff
            ? Matrix::CreateRotationZ(helmetRot.Z) * Matrix::CreateRotationY(helmetRot.Y) * Matrix::CreateRotationX(helmetRot.X) * Matrix::CreateTranslation(helmetPos)
            : head;
        m[ARM_L] = Matrix::CreateRotationZ(armLz) * Matrix::CreateRotationX(armLx) * Matrix::CreateTranslation(-0.265f, 0.5f, 0) * body;
        m[ARM_R] = Matrix::CreateRotationZ(armRz) * Matrix::CreateRotationX(armRx) * Matrix::CreateTranslation(0.265f, 0.5f, 0) * body;
        m[KIT] = Matrix::CreateRotationX(-kitRx * 0.3f) * body;                                                      // belt kit, worn on the back of the hips
        m[RIFLE] = Matrix::CreateRotationZ(rifleRz) * Matrix::CreateTranslation(0.2f, -0.42f, -0.17f) * body;        // slung behind the right shoulder
        m[LEG_L] = Matrix::CreateRotationX(legL) * Matrix::CreateTranslation(-0.09f, 0.93f, 0) * root;
        m[LEG_R] = Matrix::CreateRotationX(legR) * Matrix::CreateTranslation(0.09f, 0.93f, 0) * root;
    }

    SoldierPartSet Soldier::BuildParts()
    {
        SoldierPartSet g((size_t)PARTS);
        g[BODY] = std::array<Geo, 2>{ SolBody(false), SolBody(true) };
        g[HEAD] = SolOne(Geo().Add(Geo::Sphere(0.105f, 14, 10).Translate(0, 0.1f, 0).Paint(SolSkin)).Add(Geo::Box(0.03f, 0.04f, 0.03f).Translate(0, 0.085f, 0.105f).Paint(SolSkin)));
        g[HELMET] = std::array<Geo, 2>{ SolHelmet(), SolCap() };
        Geo arm;
        arm.Add(Geo::Cylinder(0.066f, 0.058f, 0.6f, 8).Translate(0, -0.28f, 0).Paint(SolTunic));
        arm.Add(Geo::Cylinder(0.06f, 0.06f, 0.05f, 8).Translate(0, -0.56f, 0).Paint(SolCollar));
        arm.Add(Geo::Sphere(0.046f, 8, 6).Translate(0, -0.63f, 0).Paint(SolSkin));
        g[ARM_L] = SolOne(arm); g[ARM_R] = SolOne(arm);
        // belt kit on the back of the hips: gas-mask canister, bread bag, canteen and a rolled shelter quarter
        Geo kit;
        kit.Add(Geo::Cylinder(0.062f, 0.062f, 0.27f, 10).RotateZ(M::HalfPi + 0.25f).Translate(0.02f, 0.0f, -0.2f).Paint(SolSteel));
        kit.Add(Geo::Box(0.2f, 0.19f, 0.07f).Translate(-0.14f, -0.14f, -0.17f).Paint(SolKit));
        kit.Add(Geo::Sphere(0.07f, 8, 6).Scale(1, 1.25f, 0.6f).Translate(0.14f, -0.15f, -0.18f).Paint(0x3a3324));
        kit.Add(Geo::Cylinder(0.05f, 0.05f, 0.34f, 8).RotateZ(M::HalfPi).Translate(0, 0.2f, -0.2f).Paint(SolKit));
        kit.Add(Geo::Box(0.07f, 0.1f, 0.05f).Translate(-0.12f, 0.03f, 0.185f).Paint(SolLeather));
        kit.Add(Geo::Box(0.07f, 0.1f, 0.05f).Translate(0.12f, 0.03f, 0.185f).Paint(SolLeather));
        g[KIT] = SolOne(kit);
        // bolt-action rifle, muzzle up, tilted a little across the back
        Geo rifle;
        rifle.Add(Geo::Box(0.05f, 0.34f, 0.11f).Translate(0, 0.17f, -0.012f).Paint(SolWood));               // butt
        rifle.Add(Geo::Box(0.045f, 0.5f, 0.055f).Translate(0, 0.58f, 0).Paint(SolWood));                     // fore-end
        rifle.Add(Geo::Cylinder(0.011f, 0.013f, 0.72f, 6).Translate(0, 0.74f, 0.02f).Paint(SolGunmetal));    // barrel
        rifle.Add(Geo::Box(0.03f, 0.12f, 0.05f).Translate(0, 0.38f, 0.01f).Paint(SolGunmetal));             // action
        rifle.Add(Geo::Cylinder(0.008f, 0.008f, 0.07f, 5).RotateZ(M::HalfPi).Translate(0.04f, 0.4f, 0.01f).Paint(SolGunmetal));
        rifle.Add(Geo::Box(0.012f, 0.86f, 0.03f).Translate(0, 0.52f, 0.06f).Paint(SolLeather));             // sling
        g[RIFLE] = SolOne(rifle.RotateZ(0.14f));
        Geo leg;
        leg.Add(Geo::Cylinder(0.082f, 0.062f, 0.5f, 8).Translate(0, -0.26f, 0).Paint(SolTrouser));
        leg.Add(Geo::Cylinder(0.064f, 0.06f, 0.4f, 8).Translate(0, -0.68f, 0).Paint(SolLeather));           // jackboot
        leg.Add(Geo::Box(0.09f, 0.07f, 0.25f).Translate(0, -0.895f, 0.05f).Paint(SolLeather));
        g[LEG_L] = SolOne(leg); g[LEG_R] = SolOne(leg);
        return g;
    }

    // ---- Garrison ------------------------------------------------------------------------------------------------
    Route* Garrison::MakeRoute(const RoutePoints& p, bool loop) { ownedRoutes.push_back(std::make_unique<Route>(p, loop)); return ownedRoutes.back().get(); }
    Route* Garrison::MakeRoute(const RoutePoints& p, bool loop, float y) { ownedRoutes.push_back(std::make_unique<Route>(p, loop, y)); return ownedRoutes.back().get(); }

    Soldier* Garrison::Add(Route* route, float s, float lat, bool hold, float face, bool centurion, float speed)
    {
        ownedSoldiers.push_back(std::make_unique<Soldier>(route, s, lat, hold, face, centurion, speed));
        Soldiers.push_back(ownedSoldiers.back().get());
        return Soldiers.back();
    }

    Garrison::Garrison(const Castle* castle)
    {
        float W = Config::WALK_Y, CX = Config::CAMP_X, CZ = Config::CAMP_Z, CR = Config::CAMP_R;
        auto roadSlice = [](int from, int to) { RoutePoints r; for (int i = from; i < to; i++) r.push_back(std::array<float, 2>{ Config::ROAD[i][0], Config::ROAD[i][1] }); return r; };
        // wall-walks
        Add(MakeRoute(Route::Pts({ -36, 34.5f, -17.5f, 34.5f }), false, W), 6);
        Add(MakeRoute(Route::Pts({ 17.5f, 34.5f, 36, 34.5f }), false, W), 2);
        Add(MakeRoute(Route::Pts({ 17.5f, 34.5f, 36, 34.5f }), false, W), 16);
        Add(MakeRoute(Route::Pts({ 15, 45.5f, 39, 45.5f })), 4);                                // foot of the south wall
        Add(MakeRoute(roadSlice(4, Config::ROAD_N)), 10);                                       // camp road
        Add(MakeRoute(Route::Pts({ -36, -34.5f, -7.5f, -34.5f }), false, W), 12);
        Add(MakeRoute(Route::Pts({ 7.5f, -34.5f, 36, -34.5f }), false, W), 3);
        // gatehouse roof and ground guards (they only move once alarmed)
        float gt = castle->GateTop;
        Add(MakeRoute(Route::Pts({ -4, 38.4f, -0.8f, 38.4f }), false, gt), 1.28f, 0, true, 0);
        Add(MakeRoute(Route::Pts({ 0.8f, 38.4f, 4, 38.4f }), false, gt), 1.97f, 0, true, 0);
        Add(MakeRoute(Route::Pts({ -3.6f, 42, -3.6f, 47 })), 0, 0, true, 0);
        Add(MakeRoute(Route::Pts({ 3.6f, 42, 3.6f, 47 })), 0, 0, true, 0);
        // keep roof
        float kx = castle->KeepX, kz = castle->KeepZ, o = castle->KeepHalf - 1.6f;
        Route* loop = MakeRoute(Route::Pts({ kx - o, kz + o, kx + o, kz + o, kx + o, kz - o, kx - o, kz - o }), true, castle->KeepTop);
        Add(loop, 3, 0, false, 0, false, 1.0f); Add(loop, 3 + loop->Total / 2, 0, false, 0, false, 1.0f);
        // road patrol (pair)
        Route* road = MakeRoute(roadSlice(0, 5));
        Add(road, 30, 0.7f); Add(road, 30, -0.7f);
        // bridge sentry
        Add(MakeRoute(Route::Pts({ Config::BRIDGE_X, Config::BRIDGE_Z0 + 14, Config::BRIDGE_X, Config::BRIDGE_Z1 - 14 }), false, Config::BRIDGE_Y), 10);
        // a section drilling around the camp, the officer at its head
        RoutePoints ring;
        for (int i = 0; i < 48; i++) { float a = -((float)i / 48.0f) * M::Tau; ring.push_back(std::array<float, 2>{ CX + M::Sin(a) * (CR + 13), CZ + M::Cos(a) * (CR + 13) }); }
        Route* drill = MakeRoute(ring, true);
        Add(drill, 104.5f, 0, false, 0, true, 1.35f);
        for (int r = 0; r < 3; r++) for (float lat : { -0.75f, 0.75f }) Add(drill, 102 - (float)r * 1.7f, lat, false, 0, false, 1.35f);
        // watchtower lookout
        float tx = CX + 26, tz = CZ + 34;
        Add(MakeRoute(Route::Pts({ tx - 1.1f, tz + 1.1f, tx + 1.1f, tz + 1.1f }), false, Terrain::GroundAt(tx, tz) + 7.12f), 1, 0, true, 0.3f);
        // camp: two by the fire, one walking the main lane
        Add(MakeRoute(Route::Pts({ CX + 7.6f, CZ + 7.5f, CX + 12, CZ + 16 })), 0, 0, true, -2.3f);
        Add(MakeRoute(Route::Pts({ CX + 4.6f, CZ + 4.6f, CX - 3, CZ + 20 })), 0, 0, true, 0.8f);
        Add(MakeRoute(Route::Pts({ CX, CZ + 40, CX, CZ - 30 })), 20);
        // inside the walls: a sentry crossing the courtyard and the guard outside the vault in the keep
        Add(MakeRoute(Route::Pts({ -24, 26, 24, 26 })), 14);
        Add(MakeRoute(Route::Pts({ 4.5f, -6.5f, -3, -6.5f })), 0, 0, true, 0);
        Total = (int)Soldiers.size();
    }

    int Garrison::AliveCount() const { int n = 0; for (const Soldier* s : Soldiers) if (s->Alive) n++; return n; }

    void Garrison::AlertAround(Vector3 p, float radius, float seconds, float raise)
    {
        for (Soldier* s : Soldiers) if (s->Alive && Vector3::Distance(s->Pos, p) < radius) s->Alert(seconds);
        AlertLevel = M::Min(100, AlertLevel + raise);
        if (AlertLevel >= 100 && !Alarm)
        {
            Alarm = true; AlarmT = 45;
            for (Soldier* s : Soldiers) s->Alert(45);
            if (OnAlarm) OnAlarm();
        }
    }

    void Garrison::Kill(Soldier* s, Vector3 dir, bool head)
    {
        s->Kill(dir, head);
        AlertAround(s->Pos, 16, 14, head ? 9.0f : 14.0f);
    }

    void Garrison::Update(float dt, float time)
    {
        for (Soldier* s : Soldiers) s->Update(dt, time);
        if (Alarm)
        {
            AlarmT -= dt;
            if (AlarmT <= 0) { Alarm = false; AlertLevel = 55; }
        }
        else AlertLevel = M::Max(0, AlertLevel - dt * 1.6f);
    }
}

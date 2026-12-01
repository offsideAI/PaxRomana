#include "PaxLevelOne.h"
#include "PaxGarrison.h"
#include "PaxPlayer.h"
#include "PaxHud.h"
#include "PaxTerrain.h"

namespace pax
{
    namespace
    {
        const int ActNone = 0, ActPick = 1, ActDrop = 2, ActMirror = 3, ActDoor = 4, ActDetonate = 5;

        Geo FacDisc(float r, float h) { Geo g = Geo::Cylinder(r, r, h, 24); g.Translate(0, h / 2, 0); return g; }
        float SabFlat(Vector3 a, float x, float z) { return M::Hypot(a.X - x, a.Z - z); }
    }

    const Vector3 Facility::EmitterPos = Vector3(-8.6f, Facility::FY + 1.3f, -30);
    const Vector3 Facility::ReceiverPos = Vector3(-8.6f, Facility::FY + 1.3f, -42);

    const std::vector<std::string>& Facility::Keys()
    {
        static const std::vector<std::string> keys = { "panel", "floor", "ceiling", "steel", "concrete", "rock", "dark", "iron", "hazard" };
        return keys;
    }

    float Facility::Outside(float x, float z)
    {
        float n = Noise::Fbm((double)x * 0.02 + 3, (double)z * 0.02 + 7, 3, 71) - 0.5f;
        if (x >= MouthX)
        {
            float d = x - MouthX;
            return FY + 12 - 0.2f * M::Max(0, d - 30) - 0.0006f * M::Max(0, d - 30) * M::Max(0, d - 30) + n * 6 * M::Smoothstep(24, 90, d);
        }
        float up = MouthX - x, ridge = M::Exp(-((z + 130) / 320) * ((z + 130) / 320));
        return FY + 12 + M::Min(up, 26) * 1.6f + 150 * (1 - M::Exp(-M::Max(0, up - 26) / 110)) * (0.35f + 0.65f * ridge) + n * 14 * M::Smoothstep(8, 60, up);
    }

    float Facility::FloorAt(float x, float z)
    {
        if (x > MouthX) return Outside(x, z);
        if (x > 23 && M::Abs(z - TunnelZ) < 3.5f) return TunnelFloor(x);
        if (z > -100 && z < -90 && M::Abs(x) < 9.5f) return FY - 9;         // the gap in the fourth interlock
        return FY;
    }

    // ---- building ----
    void Facility::Run(bool alongX, float a, float b, float c0, float c1, float y0, float y1, const std::vector<Gap>& gaps, const std::string& key)
    {
        float cur = a;
        for (const Gap& g : gaps)
        {
            Seg(alongX, cur, g.At - g.W / 2, c0, c1, y0, y1, true, key);
            Seg(alongX, g.At - g.W / 2, g.At + g.W / 2, c0, c1, FY + g.H, y1, false, key);      // lintel
            cur = g.At + g.W / 2;
        }
        Seg(alongX, cur, b, c0, c1, y0, y1, true, key);
    }

    void Facility::Seg(bool alongX, float u0, float u1, float c0, float c1, float ya, float yb, bool solid, const std::string& key)
    {
        if (u1 - u0 < 0.01f || yb - ya < 0.01f) return;
        float cm = (c0 + c1) / 2, um = (u0 + u1) / 2, ym = (ya + yb) / 2;
        if (alongX) B.Box(key, u1 - u0, yb - ya, c1 - c0, um, ym, cm); else B.Box(key, c1 - c0, yb - ya, u1 - u0, cm, ym, um);
        if (solid) Solids.push_back(alongX ? Solid::Box(u0, u1, c0, c1) : Solid::Box(c0, c1, u0, u1));
    }

    void Facility::Room(float x0, float x1, float z0, float z1, float h, const std::vector<Gap>& n, const std::vector<Gap>& s, const std::vector<Gap>& e, const std::vector<Gap>& w, bool floor)
    {
        float cx = (x0 + x1) / 2, cz = (z0 + z1) / 2, wx = x1 - x0 + 2 * T, wz = z1 - z0 + 2 * T;
        if (floor) B.Box("floor", wx, 0.6f, wz, cx, FY - 0.3f, cz, 0, 3);
        B.Box("ceiling", wx, 0.6f, wz, cx, FY + h + 0.3f, cz, 0, 3);
        Run(true, x0 - T, x1 + T, z0 - T, z0, FY, FY + h, n, "panel");
        Run(true, x0 - T, x1 + T, z1, z1 + T, FY, FY + h, s, "panel");
        Run(false, z0, z1, x0 - T, x0, FY, FY + h, w, "panel");
        Run(false, z0, z1, x1, x1 + T, FY, FY + h, e, "panel");
        // a dark skirting line and a band under the ceiling give the white panels some scale
        B.Box("dark", x1 - x0, 0.12f, 0.04f, cx, FY + 0.06f, z0 + 0.02f); B.Box("dark", x1 - x0, 0.12f, 0.04f, cx, FY + 0.06f, z1 - 0.02f);
        B.Box("dark", 0.04f, 0.12f, z1 - z0, x0 + 0.02f, FY + 0.06f, cz); B.Box("dark", 0.04f, 0.12f, z1 - z0, x1 - 0.02f, FY + 0.06f, cz);
        int nx = M::MaxI(1, (int)M::Round((double)((x1 - x0) / 9))), nz = M::MaxI(1, (int)M::Round((double)((z1 - z0) / 9)));
        for (int i = 0; i < nx; i++)
            for (int j = 0; j < nz; j++)
            {
                float lx = x0 + ((float)i + 0.5f) * (x1 - x0) / (float)nx, lz = z0 + ((float)j + 0.5f) * (z1 - z0) / (float)nz;
                B.Box("lamp", 1.6f, 0.08f, 0.5f, lx, FY + h - 0.05f, lz);
                Lamps.push_back(Vector3(lx, FY + h - 0.3f, lz));
            }
    }

    Door* Facility::DoorAt(const std::string& name, float z, bool isAuto)
    {
        const float HP = M::HalfPi, W = 1.2f;
        Door* d = AddDoor(name, true, 3.2f, -W, W, z - 0.3f, z + 0.3f, { { -W, z, W, 0, HP }, { W, z, W, M::Pi, HP } }, FY);
        d->Auto = isAuto;
        return d;
    }

    struct Prop* Facility::AddProp(const Geo& shape, const Matrix& world, bool lit)
    {
        struct Prop* p = new struct Prop();
        p->Shape = shape; p->World = world; p->Lit = lit;
        Props.push_back(p);
        return p;
    }

    Facility* Facility::Build()
    {
        Facility* f = new Facility();
        f->Make();
        return f;
    }

    void Facility::Make()
    {
        const std::vector<Gap> none;
        const std::vector<Gap> dn = { Gap(0, 2.4f, 3.2f) };

        // ---- the service lock, where the agent arrives ----
        Room(-6, 6, 0, 12, 5, dn, none, none, none);
        B.Add("steel", Geo::Torus(1.5f, 0.07f, 6, 40).RotateX(M::HalfPi).Translate(0, FY + 0.05f, 8));
        ArrivalPad = AddProp(FacDisc(1.4f, 0.03f), Matrix::CreateTranslation(0, FY + 0.01f, 8), false);
        for (int s : { -1, 1 }) B.Box("steel", 0.5f, 2.2f, 1.6f, (float)s * 5.6f, FY + 1.1f, 4);           // lockers
        LockDoor = DoorAt("the lock door", -1, false);

        // ---- interlock 1: weight on the plate ----
        Room(-9, 9, -22, -2, 6, dn, dn, none, none);
        Plates[0] = new Plate(); Plates[0]->X = 5; Plates[0]->Z = -8;
        Crates[0] = new Crate(); Crates[0]->Home = Vector3(-6, FY, -18);
        B.Box("hazard", 2.6f, 0.02f, 2.6f, 5, FY + 0.011f, -8);
        Interlock[0] = DoorAt("the first interlock", -23, true);

        // ---- interlock 2: the beam ----
        Room(-9, 9, -46, -24, 6, dn, dn, none, none);
        Mirrors[0] = new Mirror(); Mirrors[0]->X = 4; Mirrors[0]->Z = -30; Mirrors[0]->Kind = 0;
        Mirrors[1] = new Mirror(); Mirrors[1]->X = 4; Mirrors[1]->Z = -42; Mirrors[1]->Kind = 1;
        for (Mirror* m : Mirrors)
        {
            B.Cyl("steel", 0.28f, 0.36f, 0.9f, m->X, FY + 0.45f, m->Z, 12, 2);
            Solids.push_back(Solid::Circle(m->X, m->Z, 0.55f));
        }
        B.Box("steel", 0.5f, 0.7f, 0.7f, -8.75f, EmitterPos.Y, EmitterPos.Z); B.Box("steel", 0.5f, 0.7f, 0.7f, -8.75f, ReceiverPos.Y, ReceiverPos.Z);
        Emitter = AddProp(Geo::Sphere(0.16f, 10, 8), Matrix::CreateTranslation(EmitterPos), false); Emitter->Colour = Vector3(1.0f, 0.25f, 0.2f);
        Receiver = AddProp(Geo::Sphere(0.2f, 10, 8), Matrix::CreateTranslation(ReceiverPos), false);
        Interlock[1] = DoorAt("the second interlock", -47, true);

        // ---- interlock 3: three targets at once ----
        Room(-9, 9, -78, -48, 7, dn, dn, none, none);
        Targets[0] = new Target(); Targets[0]->Pos = Vector3(-6, FY + 4.6f, -77.95f);
        Targets[1] = new Target(); Targets[1]->Pos = Vector3(6, FY + 4.6f, -77.95f);
        Targets[2] = new Target(); Targets[2]->Pos = Vector3(8.95f, FY + 4.6f, -62);
        for (int i = 0; i < 3; i++)
        {
            Target* tg = Targets[i];
            Matrix face = i < 2 ? Matrix::CreateRotationX(M::HalfPi) : Matrix::CreateRotationZ(M::HalfPi);        // the disc lies flat: stand it up on its wall
            tg->Prop = AddProp(FacDisc(0.55f, 0.06f), face * Matrix::CreateTranslation(tg->Pos), false);
            if (i < 2) B.Add("steel", Geo::Torus(0.62f, 0.05f, 6, 28).Translate(tg->Pos.X, tg->Pos.Y, tg->Pos.Z + 0.02f));
            else B.Add("steel", Geo::Torus(0.62f, 0.05f, 6, 28).RotateY(M::HalfPi).Translate(tg->Pos.X - 0.02f, tg->Pos.Y, tg->Pos.Z));
        }
        for (int i = 0; i < 4; i++) B.Box("concrete", 1.2f, 1.1f, 0.5f, -6 + (float)i * 4, FY + 0.55f, -56);               // a firing line to rest behind
        Interlock[2] = DoorAt("the third interlock", -79, true);

        // ---- interlock 4: the gap and the linked gates ----
        Room(-9, 9, -110, -80, 7, dn, dn, none, none, false);
        B.Box("floor", 20, 0.6f, 11, 0, FY - 0.3f, -84.5f, 0, 3);            // near side, z -90 .. -79
        B.Box("floor", 20, 0.6f, 11, 0, FY - 0.3f, -105.5f, 0, 3);           // far side, z -111 .. -100
        B.Box("dark", 20, 0.4f, 10, 0, FY - 9.2f, -95);                      // the bottom of the gap
        // the walls of the gap stop under the floor slabs: if they ran up to floor level they would lie in the same
        // plane as the slab edges, and two faces in one plane flicker
        B.Box("panel", 18, 8.4f, 0.3f, 0, FY - 4.8f, -89.85f); B.Box("panel", 18, 8.4f, 0.3f, 0, FY - 4.8f, -100.15f);
        for (int s : { -1, 1 }) B.Box("panel", T, 9, 10, (float)s * 9.5f, FY - 4.5f, -95);
        B.Box("hazard", 18, 0.02f, 0.5f, 0, FY + 0.011f, -89.7f); B.Box("hazard", 18, 0.02f, 0.5f, 0, FY + 0.011f, -100.3f);
        Gates[0] = new Gate(); Gates[0]->X = -9; Gates[0]->Z = -85; Gates[0]->Nx = 1;
        Gates[1] = new Gate(); Gates[1]->X = 9; Gates[1]->Z = -105; Gates[1]->Nx = -1;
        for (Gate* g : Gates)
        {
            B.Box("steel", 0.3f, 3.4f, 0.3f, g->X + g->Nx * 0.15f, FY + 1.7f, g->Z - 1.25f); B.Box("steel", 0.3f, 3.4f, 0.3f, g->X + g->Nx * 0.15f, FY + 1.7f, g->Z + 1.25f);
            B.Box("steel", 0.3f, 0.3f, 2.8f, g->X + g->Nx * 0.15f, FY + 3.25f, g->Z);
            g->Prop = AddProp(Geo::Box(0.06f, 3.0f, 2.2f), Matrix::CreateTranslation(g->X + g->Nx * 0.06f, FY + 1.55f, g->Z), false);
        }
        Crates[1] = new Crate(); Crates[1]->Home = Vector3(6, FY, -84);
        Plates[1] = new Plate(); Plates[1]->X = -5; Plates[1]->Z = -106;
        B.Box("hazard", 2.6f, 0.02f, 2.6f, -5, FY + 0.011f, -106);
        Interlock[3] = DoorAt("the fourth interlock", -111, true);

        for (Plate* p : Plates) { p->Prop = AddProp(FacDisc(0.9f, 0.08f), Matrix::CreateTranslation(p->X, FY, p->Z), true); p->Prop->Spec = 0.4f; }
        for (Crate* c : Crates)
        {
            Geo g = Geo::Box(0.8f, 0.8f, 0.8f).Paint(0x8f959c);
            for (int s : { -1, 1 }) { g.Add(Geo::Box(0.84f, 0.08f, 0.84f).Translate(0, (float)s * 0.375f, 0).Paint(0x3a3f46)); }      // bands, 1.5 cm proud of the top and bottom so no two faces coincide
            g.Add(Geo::Box(0.3f, 0.3f, 0.82f).Paint(0xd8a61c)); g.Add(Geo::Box(0.82f, 0.3f, 0.3f).Paint(0xd8a61c));
            c->Prop = AddProp(g, Matrix::Identity(), true); c->Prop->Spec = 0.3f;
            c->Solid = Solid::Circle(c->Home.X, c->Home.Z, 0.55f);
            Solids.push_back(c->Solid);
        }
        for (Mirror* m : Mirrors)
        {
            Geo g = Geo::Box(1.5f, 1.5f, 0.06f).Paint(0xbfd6e6);
            g.Add(Geo::Box(1.6f, 0.08f, 0.1f).Translate(0, 0.78f, 0).Paint(0x3a3f46)).Add(Geo::Box(1.6f, 0.08f, 0.1f).Translate(0, -0.78f, 0).Paint(0x3a3f46));
            m->Prop = AddProp(g, Matrix::Identity(), true); m->Prop->Spec = 1; m->Prop->TwoSided = true;
        }

        // ---- the centrifuge hall ----
        Room(-22, 22, -170, -112, 14, none, dn, { Gap(TunnelZ, 3.0f, 3.4f) }, none);
        for (int side : { -1, 1 })
            for (int col = 0; col < 6; col++)
            {
                float x = (float)(side * (5 + col * 3));
                for (float z0 : { -120.0f, -148.0f })
                {
                    for (int row = 0; row < 5; row++)
                    {
                        float z = z0 - (float)(row * 4);
                        B.Cyl("steel", 0.3f, 0.3f, 6.4f, x, FY + 3.5f, z, 12, 3);
                        B.Cyl("concrete", 0.5f, 0.55f, 0.3f, x, FY + 0.15f, z, 12, 3);
                        B.Cyl("dark", 0.1f, 0.1f, 0.9f, x, FY + 7.1f, z, 6);
                        Solids.push_back(Solid::Circle(x, z, 0.5f));
                        Rotors.push_back(AddProp(Geo::Cylinder(0.33f, 0.33f, 0.12f, 12), Matrix::CreateTranslation(x, FY + 5.6f, z), false));
                    }
                    B.Add("steel", Geo::Cylinder(0.11f, 0.11f, 17.4f, 8).RotateX(M::HalfPi).Translate(x, FY + 7.6f, z0 - 8));        // header pipe along the row
                }
            }
        for (float z : { -128.0f, -156.0f }) B.Add("steel", Geo::Cylinder(0.16f, 0.16f, 41, 8).RotateZ(M::HalfPi).Translate(0, FY + 8.3f, z));
        // the cascade controls, in the cross aisle
        B.Box("steel", 2.6f, 1.0f, 0.9f, HubX, FY + 0.5f, HubZ - 1.3f); B.Box("dark", 2.4f, 0.5f, 0.06f, HubX, FY + 1.25f, HubZ - 1.0f, 0, 4, 0);
        B.Box("lamp", 0.5f, 0.2f, 0.04f, HubX - 0.7f, FY + 1.25f, HubZ - 0.96f);
        Solids.push_back(Solid::Box(HubX - 1.3f, HubX + 1.3f, HubZ - 1.75f, HubZ - 0.85f));
        HubRing = AddProp(Geo::Torus(HubR, 0.06f, 6, 60).RotateX(M::HalfPi), Matrix::CreateTranslation(HubX, FY + 0.1f, HubZ), false);
        Geo dev = Geo::Box(0.5f, 0.28f, 0.34f).Paint(0x4d5640);
        for (int i = 0; i < 4; i++) dev.Add(Geo::Cylinder(0.045f, 0.045f, 0.3f, 8).RotateZ(M::HalfPi).Translate(0, 0.19f, -0.12f + (float)i * 0.08f).Paint(0x9a4a36));
        dev.Add(Geo::Box(0.12f, 0.06f, 0.12f).Translate(0.18f, 0.17f, 0).Paint(0x17181b));
        Device = AddProp(dev, Matrix::CreateTranslation(HubX + 0.6f, FY + 1.14f, HubZ - 1.3f), true); Device->Visible = false;
        for (float bx : { -9.0f, 9.0f }) Banners.push_back(Banner(3, 8, 6, 16, Vector3(bx, FY + 9, -169.6f)));

        // ---- the service tunnel, up and out ----
        {
            float z = TunnelZ, len = M::Hypot(60, 12), a = M::Atan2(12, 60);
            HallExit = AddDoor("the tunnel door", true, 3.2f, 22.2f, 22.8f, z - 1.5f, z + 1.5f, { { 22.5f, z - 1.5f, 1.5f, -M::HalfPi, 0 }, { 22.5f, z + 1.5f, 1.5f, M::HalfPi, 0 } }, FY);
            HallExit->Auto = true;
            B.Box("floor", 8, 0.6f, 5, 27, FY - 0.3f, z, 0, 3);                                              // level start
            B.Box("floor", len, 0.6f, 5, 60, FY + 6 - 0.3f, z, 0, 3, a);                                      // the ramp
            B.Box("floor", 10, 0.6f, 5, 95, FY + 12 - 0.3f, z, 0, 3);                                          // level top, ending where the ledge begins
            B.Box("ceiling", 8, 0.6f, 5, 27, FY + 4.8f, z, 0, 3);
            B.Box("ceiling", len, 0.6f, 5, 60, FY + 6 + 4.8f, z, 0, 3, a);
            B.Box("ceiling", 8, 0.6f, 5, 94, FY + 12 + 4.8f, z, 0, 3);
            for (int s : { -1, 1 })
            {
                float k = (float)s;
                B.Box("concrete", 77.2f, 20, T, 61.6f, FY + 8, z + k * 3, 0, 4);
                Solids.push_back(Solid::Box(23, 100.2f, z + k * 3 - 0.5f, z + k * 3 + 0.5f));
            }
            for (int i = 0; i < 6; i++) { float x = 30 + (float)i * 11; B.Box("lamp", 0.5f, 0.08f, 1.2f, x, TunnelFloor(x) + 4.4f, z); Lamps.push_back(Vector3(x, TunnelFloor(x) + 4.2f, z)); }
            // the blast door half way up, and its lock above it
            float by = TunnelFloor(BlastDoorX);
            BlastDoor = AddDoor("the blast door", true, 4.2f, BlastDoorX - 0.3f, BlastDoorX + 0.3f, z - 2.5f, z + 2.5f,
                { { BlastDoorX, z - 2.5f, 2.5f, -M::HalfPi, 0 }, { BlastDoorX, z + 2.5f, 2.5f, M::HalfPi, 0 } }, by);
            BlastDoor->Auto = true;
            Release = new Target(); Release->Pos = Vector3(BlastDoorX - 0.2f, by + 4.5f, z);
            B.Box("steel", 0.4f, 0.7f, 5, BlastDoorX, by + 4.5f, z);
            Release->Prop = AddProp(FacDisc(0.32f, 0.06f), Matrix::CreateRotationZ(M::HalfPi) * Matrix::CreateTranslation(Release->Pos), false);
            // the portal in the mountainside: a concrete face let into the slope, with wing walls either side of the mouth
            for (int s : { -1, 1 })
            {
                B.Box("concrete", 16.2f, 22, 4.5f, 92.1f, FY + 21, z + (float)s * 5.75f, 0, 4);          // wing walls, out past the mouth
                Solids.push_back(Solid::Box(84, MouthX + 4.2f, s > 0 ? z + 3 : z - 8, s > 0 ? z + 8 : z - 3));
            }
            B.Box("concrete", 12, 14.9f, 7, 90, FY + 24.55f, z, 0, 4);
            B.Box("hazard", 0.3f, 0.02f, 7, 97, FY + 12.011f, z);
            // the mountainside either side of the portal cannot be climbed
            Solids.push_back(Solid::Box(MouthX - 6, MouthX, -700, z - 8)); Solids.push_back(Solid::Box(MouthX - 6, MouthX, z + 8, 400));
        }
        Mountain = Terrain::Patch(-300, -622, 8, 120, 120, [](float x, float z) { return Facility::Outside(x, z); },
            [](float x, float z) { return x > 84 && x < 100 && M::Abs(z - Facility::TunnelZ) < 8; });
    }

    void Facility::Reset()
    {
        Site::Reset();
        for (Crate* c : Crates) { c->Pos = c->Home; c->Carried = false; c->Solid->X = c->Home.X; c->Solid->Z = c->Home.Z; c->Solid->Off = false; }
        Mirrors[0]->Kind = 0; Mirrors[1]->Kind = 1;
        for (Target* tg : Targets) tg->LitT = 0;
        Release->LitT = 0;
        for (Plate* p : Plates) p->Down = false;
        Device->Visible = false;
        Beams.clear(); Glows.clear();
    }

    Arena* Facility::MakeArena()
    {
        Arena* a = new Arena();
        a->Ground = [](float x, float z) { return Facility::FloorAt(x, z); };
        a->X0 = -30; a->X1 = 190; a->Z0 = -215; a->Z1 = 20; a->Water = false; a->Bridge = false;
        a->Spawn = Vector3(0, FY, 8); a->SpawnYaw = 0; a->EdgeHint = "The mountain falls away here. Stay near the tunnel mouth";
        return a;
    }

    LightRig Facility::Indoor()
    {
        LightRig r;
        r.Sun = Vector3(0.46f, 0.48f, 0.52f); r.SunDir = Vector3::Normalize(Vector3(-0.3f, 0.85f, 0.4f)); r.Sky = Vector3(0.22f, 0.24f, 0.28f);
        r.Bounce = Vector3(0.26f, 0.26f, 0.27f); r.BounceFrom = Vector3::Normalize(Vector3(0.35f, -0.5f, -0.45f)); r.Ambient = Vector3(0.56f, 0.58f, 0.63f);
        r.Fog = Vector3(0.07f, 0.08f, 0.10f); r.FogStart = 35; r.FogEnd = 260;
        return r;
    }

    void Facility::Post(Garrison* g)
    {
        g->Add(g->MakeRoute(Route::Pts({ -2, -116, -2, -166 }), false, FY), 6);
        g->Add(g->MakeRoute(Route::Pts({ 2, -166, 2, -116 }), false, FY), 10);
        g->Add(g->MakeRoute(Route::Pts({ -20, HubZ + 2, -5, HubZ + 2 }), false, FY), 3);
        g->Add(g->MakeRoute(Route::Pts({ 20, HubZ - 2, 5, HubZ - 2 }), false, FY), 5);
        g->Add(g->MakeRoute(Route::Pts({ -3.2f, -168, 3.2f, -168 }), false, FY), 0, 0, true, 0, true);          // the duty officer, at the far wall
        g->Seal();
    }

    // ---- Sabotage ------------------------------------------------------------------------------------------------
    Sabotage::Sabotage(Facility* facility, Player* thePlayer, Garrison* theGarrison, Hud* theHud, IAudio* theAudio, Pad* thePad)
        : Mission(facility, thePlayer, theGarrison, theHud, theAudio, thePad), f(facility)
    {
        EndDelay = 6; Outdoors = 0;
    }

    void Sabotage::TitleCamera(float time, Vector3& pos, Vector3& look)
    {
        float a = time * 0.05f;
        pos = Vector3(M::Sin(a) * 15, FY + 10.5f, Facility::HubZ + M::Cos(a) * 22);
        look = Vector3(0, FY + 3.5f, Facility::HubZ);
    }

    Vector3 Sabotage::Ahead(float d) const { return Vector3(player->Pos.X - M::Sin(player->Yaw) * d, player->Pos.Y, player->Pos.Z - M::Cos(player->Yaw) * d); }

    // ---- the use button ----
    bool Sabotage::Use()
    {
        switch (action)
        {
            case ActPick:
                Carrying = actionIndex; f->Crates[Carrying]->Carried = true; f->Crates[Carrying]->Solid->Off = true;
                audio->Door(); return true;
            case ActDrop: Drop(); return true;
            case ActMirror:
                f->Mirrors[actionIndex]->Kind = 1 - f->Mirrors[actionIndex]->Kind;
                audio->Door(); return true;
            case ActDoor: return UseDoor();
            case ActDetonate:
                Done = true;
                audio->Loot();
                hud->Feed("<b>DETONATION</b> the cascade is gone", "head");
                if (Detonated) Detonated();
                return true;
            default: break;
        }
        return false;
    }

    void Sabotage::Drop()
    {
        Crate* c = f->Crates[Carrying];
        Vector3 to = Ahead(1.3f);
        Carrying = -1; c->Carried = false;
        if (Facility::FloorAt(to.X, to.Z) < FY - 1)
        {
            // over the edge: it is gone, and a new one is delivered where the first one stood
            c->Pos = c->Home;
            hud->Hint("The crate fell into the gap. Another has been delivered", 3500);
        }
        else
        {
            to.Y = FY;
            c->Solid->Off = true;                                   // not against itself
            for (int pass = 0; pass < 3; pass++) if (!Collision::Resolve(to, 0.5f, f->Solids)) break;
            c->Pos = Vector3(to.X, FY, to.Z);
        }
        c->Solid->X = c->Pos.X; c->Solid->Z = c->Pos.Z; c->Solid->Off = false;
        audio->Step();
    }

    // ---- bullets and blasts ----
    void Sabotage::BulletHit(Vector3 p)
    {
        for (Target* tg : f->Targets) if (Vector3::Distance(p, tg->Pos) < 0.8f && !Solved[2]) { tg->LitT = LIT; audio->Hit(true); }
        if (Planted && !BlastOpen && Vector3::Distance(p, f->Release->Pos) < 0.7f) OpenBlastDoor();
    }

    void Sabotage::Blast(Vector3 p)
    {
        Mission::Blast(p);
        for (Target* tg : f->Targets) if (Vector3::Distance(p, tg->Pos) < 3 && !Solved[2]) tg->LitT = LIT;
        if (Planted && !BlastOpen && Vector3::Distance(p, f->Release->Pos) < 7) OpenBlastDoor();
    }

    void Sabotage::OpenBlastDoor()
    {
        BlastOpen = true; f->BlastDoor->Want = 1; audio->Door();
        hud->Feed("<b>BLAST DOOR</b> the lock is shot through", "head");
        pad->Rumble(0.5f, 0, 0, 0, 300, 0, true);
    }

    void Sabotage::Solve(int i, const std::string& what)
    {
        if (Solved[i]) return;
        Solved[i] = true;
        audio->Loot();
        hud->Feed("<b>INTERLOCK " + std::to_string(i + 1) + "</b> " + what, "head");
        pad->Rumble(0.4f, 0.4f, 0, 0, 220, 0, true);
    }

    bool Sabotage::TraceBeam()
    {
        Vector3 p = Facility::EmitterPos; int dx = 1, dz = 0;
        Vector3 red(1.0f, 0.2f, 0.15f);
        for (int bounce = 0; bounce < 6; bounce++)
        {
            // how far to the wall of the room in this direction
            float reach = dx > 0 ? 9 - p.X : dx < 0 ? p.X + 9 : dz > 0 ? -24 - p.Z : p.Z + 46;
            const Mirror* hit = nullptr; bool blocked = false, home = false;
            for (const Mirror* m : f->Mirrors)
            {
                float along = dx != 0 ? (m->X - p.X) * (float)dx : (m->Z - p.Z) * (float)dz, off = dx != 0 ? M::Abs(m->Z - p.Z) : M::Abs(m->X - p.X);
                if (off < 0.3f && along > 0.2f && along < reach) { reach = along; hit = m; }
            }
            for (const Crate* c : f->Crates)
            {
                if (c->Carried || M::Abs(c->Pos.Y - FY) > 0.1f) continue;
                float along = dx != 0 ? (c->Pos.X - p.X) * (float)dx : (c->Pos.Z - p.Z) * (float)dz, off = dx != 0 ? M::Abs(c->Pos.Z - p.Z) : M::Abs(c->Pos.X - p.X);
                if (off < 0.45f && along > 0.2f && along < reach) { reach = along - 0.4f; hit = nullptr; blocked = true; }
            }
            if (dx < 0 && M::Abs(Facility::ReceiverPos.Z - p.Z) < 0.3f && !blocked && hit == nullptr) home = true;
            Vector3 q = p + Vector3((float)dx, 0, (float)dz) * reach;
            Beam beam; beam.A = p; beam.B = q; beam.Colour = red; beam.Width = 0.05f;
            f->Beams.push_back(beam);
            if (home) return true;
            if (hit == nullptr) return false;
            // kind 0 turns east to south and back; kind 1 turns east to north and back (z grows to the south)
            int ndx = hit->Kind == 0 ? dz : -dz, ndz = hit->Kind == 0 ? dx : -dx;
            dx = ndx; dz = ndz; p = q;
        }
        return false;
    }

    void Sabotage::Update(float dt)
    {
        t += dt;
        Vector3 p = player->Pos;
        UpdateDoors(dt);
        f->Beams.clear(); f->Glows.clear();

        // ---- interlock 1 and 4: plates ----
        for (int i = 0; i < 2; i++)
        {
            Plate* pl = f->Plates[i];
            bool down = SabFlat(p, pl->X, pl->Z) < 0.9f && M::Abs(p.Y - FY) < 1;
            for (const Crate* c : f->Crates) if (!c->Carried && SabFlat(c->Pos, pl->X, pl->Z) < 0.9f) down = true;
            if (down != pl->Down) { pl->Down = down; audio->Step(); }
            pl->Prop->World = Matrix::CreateTranslation(pl->X, FY - (down ? 0.05f : 0.0f), pl->Z);
            pl->Prop->Colour = down ? Vector3(0.2f, 0.85f, 0.35f) : Vector3(0.85f, 0.25f, 0.2f);
        }
        f->Interlock[0]->Want = f->Plates[0]->Down ? 1.0f : 0.0f;
        f->Interlock[3]->Want = f->Plates[1]->Down ? 1.0f : 0.0f;
        if (f->Plates[0]->Down && f->Interlock[0]->Amt > 0.9f) Solve(0, "the door holds while the plate is down");
        if (f->Plates[1]->Down && f->Interlock[3]->Amt > 0.9f) Solve(3, "the way to the centrifuge hall is open");

        // ---- interlock 2: the beam ----
        BeamHome = TraceBeam();
        f->Interlock[1]->Want = BeamHome ? 1.0f : 0.0f;
        if (BeamHome) Solve(1, "the beam is home");
        f->Receiver->Colour = BeamHome ? Vector3(0.2f, 0.95f, 0.4f) : Vector3(0.25f, 0.27f, 0.3f);
        for (Mirror* m : f->Mirrors)
            m->Prop->World = Matrix::CreateRotationY(m->Kind == 1 ? M::Pi / 4 : -M::Pi / 4) * Matrix::CreateTranslation(m->X, FY + 1.3f, m->Z);

        // ---- interlock 3: the targets ----
        int lit = 0;
        for (Target* tg : f->Targets)
        {
            if (!Solved[2]) tg->LitT = M::Max(0, tg->LitT - dt);
            if (tg->LitT > 0) lit++;
            // dims steadily over its last three seconds: no blinking
            tg->Prop->Colour = Solved[2] ? Vector3(0.2f, 0.95f, 0.4f)
                : tg->LitT > 0 ? Vector3::Lerp(Vector3(0.22f, 0.24f, 0.27f), Vector3(1.0f, 0.62f, 0.12f), 0.35f + 0.65f * M::Clamp(tg->LitT / 3)) : Vector3(0.22f, 0.24f, 0.27f);
        }
        if (lit == 3) Solve(2, "three lit at once");
        f->Interlock[2]->Want = Solved[2] ? 1.0f : 0.0f;

        // ---- interlock 4: the gates, and the gap ----
        gateT = M::Max(0, gateT - dt);
        for (int i = 0; i < 2 && gateT <= 0; i++)
        {
            const Gate* g = f->Gates[i]; const Gate* o = f->Gates[1 - i];
            if (M::Abs(p.Z - g->Z) < 1.1f && (p.X - g->X) * g->Nx < 1.0f && M::Abs(p.Y - FY) < 1)
            {
                player->Pos = Vector3(o->X + o->Nx * 1.7f, FY, o->Z);
                player->Yaw = o->Nx > 0 ? -M::HalfPi : M::HalfPi;          // facing out of the gate you arrive at
                gateT = 1.2f; p = player->Pos;
                audio->Hit(false);
                pad->Rumble(0, 0.5f, 0, 0, 90);
            }
        }
        for (Gate* g : f->Gates)
        {
            float k = 0.75f + 0.25f * M::Sin(t * 3 + g->X);
            g->Prop->Colour = (g->Nx > 0 ? Vector3(0.25f, 0.7f, 1.0f) : Vector3(1.0f, 0.6f, 0.2f)) * k;
        }
        if (p.Z < -79 && p.Z > -111 && M::Abs(p.X) < 9.5f)
        {
            if (p.Y < FY - 3)
            {
                // fell into the gap: back to the side you were on
                player->Pos = lastFar ? Vector3(0, FY, -104) : Vector3(0, FY, -84);
                p = player->Pos;
                hud->Hint("You fell into the gap. The gates are the way across", 3500);
                pad->Rumble(0.6f, 0, 0, 0, 200, 0, true);
            }
            else if (p.Y > FY - 0.5f) lastFar = p.Z < -95;
        }

        // ---- crates ----
        for (int i = 0; i < 2; i++)
        {
            Crate* c = f->Crates[i];
            if (c->Carried)
            {
                Vector3 hold = player->Cam.Pos() + player->Cam.Forward() * 1.15f - Vector3::Up() * 0.62f;
                c->Pos = hold;
                c->Prop->World = Matrix::CreateRotationY(player->Yaw) * Matrix::CreateTranslation(hold);
            }
            else c->Prop->World = Matrix::CreateTranslation(c->Pos.X, c->Pos.Y + 0.4f, c->Pos.Z);
        }

        // ---- the centrifuge hall ----
        int guards = 0;
        for (const Soldier* s : garrison->Soldiers) if (s->Alive) guards++;
        bool inHall = p.Z < -111.5f && p.X < 22.5f;
        if (guards != Guards)
        {
            Guards = guards;
            if (guards == 0 && !toldHall && !Planted) { toldHall = true; hud->Feed("<b>HALL CLEAR</b> plant the device at the cascade controls", "head"); pad->Rumble(0.5f, 0.5f, 0, 0, 260, 0, true); }
        }
        bool atHub = M::Hypot(p.X - Facility::HubX, p.Z - Facility::HubZ) < Facility::HubR && M::Abs(p.Y - FY) < 1;
        if (!Planted)
        {
            if (atHub && guards == 0)
            {
                Progress = M::Min(1, Progress + dt / PLANT);
                tickT -= dt;
                if (tickT <= 0) { tickT = 0.5f; pad->Rumble(0, 0.12f + Progress * 0.3f, 0, 0, 45); }
                if (Progress >= 1)
                {
                    Planted = true; f->Device->Visible = true; f->HallExit->Want = 1;
                    audio->Loot(); audio->Horn();
                    hud->Feed("<b>DEVICE ARMED</b> get out of the mountain", "warn");
                    hud->Hint("The tunnel door is open. Up the service tunnel and out", 6000);
                    pad->Rumble(0.9f, 0.9f, 0.5f, 0.5f, 700, 0, true);
                }
            }
            else Progress = M::Max(0, Progress - dt / 10);
        }
        f->HubRing->Visible = !Planted;
        f->HubRing->Colour = guards == 0 ? Vector3(1.0f, 0.78f, 0.25f) : Vector3(0.9f, 0.2f, 0.15f);
        // the rotors glow while the cascade runs, and die with it
        spin = Done ? M::Max(0, spin - dt * 0.6f) : 1.0f;
        Vector3 rotor = Vector3(0.25f, 0.8f, 1.0f) * (0.5f + 0.5f * spin) * spin + Vector3(0.05f, 0.05f, 0.06f);
        for (struct Prop* r : f->Rotors) r->Colour = rotor;

        // ---- the way out ----
        f->Release->Prop->Colour = BlastOpen ? Vector3(0.2f, 0.95f, 0.4f) : Planted ? Vector3(1.0f, 0.25f, 0.2f) * (0.6f + 0.4f * M::Sin(t * 6)) : Vector3(0.3f, 0.1f, 0.1f);
        if (Planted && !BlastOpen && !toldBlast && p.X > 30 && M::Abs(p.Z - Facility::TunnelZ) < 3.5f)
        {
            toldBlast = true;
            hud->Hint("Blast door. Shoot the red lock above it, or put a charge on it", 7000);
        }
        Outdoors = M::Smoothstep(82, 104, p.X);
        bool outside = p.X > Facility::DetonateX;
        f->ArrivalPad->Colour = Vector3(0.25f, 0.7f, 1.0f) * (0.55f + 0.25f * M::Sin(t * 2));

        // lamps
        for (const Vector3& l : f->Lamps) { Glow g; g.Pos = l; g.Size = 1.7f; g.Colour = Color(200, 220, 255, 70); f->Glows.push_back(g); }
        for (const Target* tg : f->Targets)
            if (tg->LitT > 0 || Solved[2]) { Glow g; g.Pos = tg->Pos; g.Size = 1.3f; g.Colour = Solved[2] ? Color(80, 255, 130, 150) : Color(255, 170, 60, 170); f->Glows.push_back(g); }
        { Glow g; g.Pos = Facility::EmitterPos; g.Size = 0.7f; g.Colour = Color(255, 70, 50, 200); f->Glows.push_back(g); }
        for (const Gate* gate : f->Gates)
        {
            Glow g; g.Pos = Vector3(gate->X + gate->Nx * 0.3f, FY + 1.6f, gate->Z); g.Size = 2.6f; g.Colour = gate->Nx > 0 ? Color(70, 170, 255, 90) : Color(255, 150, 60, 90);
            f->Glows.push_back(g);
        }

        // ---- what the use button would do now, and the prompt for it ----
        action = ActNone;
        if (!Done)
        {
            if (Carrying >= 0) { action = ActDrop; hud->Prompt(Key(), "Put the crate down"); }
            else
            {
                float best = 2.0f;
                for (int i = 0; i < 2; i++) { float d = SabFlat(p, f->Crates[i]->Pos.X, f->Crates[i]->Pos.Z); if (d < best && M::Abs(p.Y - FY) < 1) { best = d; action = ActPick; actionIndex = i; } }
                for (int i = 0; i < 2 && action == ActNone; i++) if (SabFlat(p, f->Mirrors[i]->X, f->Mirrors[i]->Z) < 2.2f) { action = ActMirror; actionIndex = i; }
                if (action == ActNone && Planted && outside) action = ActDetonate;
                if (action == ActNone && NearDoor != nullptr) action = ActDoor;
                if (action == ActPick) hud->Prompt(Key(), "Pick up the crate");
                else if (action == ActMirror) hud->Prompt(Key(), "Turn the mirror");
                else if (action == ActDetonate) hud->Prompt(Key(), "Detonate");
                else if (action == ActDoor) hud->Prompt(Key(), (NearDoor->Want > 0 ? "Close " : "Open ") + NearDoor->Name);
                else hud->Prompt("", "");
            }
        }
        else hud->Prompt("", "");

        // ---- progress bar and objective ----
        hud->Capture(Planted ? 0.0f : Progress, Planted ? std::string() : atHub && guards > 0 ? "Contested: " + std::to_string(guards) + " guard" + (guards == 1 ? "" : "s") + " in the hall"
            : Progress > 0.002f ? "Planting the device " + std::to_string((int)M::Round((double)(Progress * 100))) + "%" : std::string());
        int zone = p.Z > -23 ? 0 : p.Z > -47 ? 1 : p.Z > -79 ? 2 : p.Z > -111.5f ? 3 : 4;
        int stage; std::string text;
        if (Done) { stage = 9; text = "The centrifuges are destroyed"; }
        else if (Planted) { stage = outside ? 8 : 7; text = outside ? "Clear of the mountain: detonate" : "Get out of the mountain: up the service tunnel"; }
        else if (zone == 4 || inHall)
        {
            stage = guards > 0 ? 4 : atHub ? 6 : 5;
            text = guards > 0 ? "Clear the guards in the centrifuge hall: " + std::to_string(guards) + " left" : atHub ? std::string("Stay at the controls") : std::string("Plant the device at the cascade controls");
        }
        else
        {
            stage = zone;
            switch (zone)
            {
                case 0: text = "Interlock 1 of 4: hold the door open with weight"; break;
                case 1: text = "Interlock 2 of 4: bring the beam home to the receiver"; break;
                case 2: text = "Interlock 3 of 4: light all three targets at once"; break;
                default: text = "Interlock 4 of 4: get the crate across the gap"; break;
            }
        }
        Objective(text);
        Stage = stage;
    }
}

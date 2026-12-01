#include "PaxCastle.h"
#include "PaxTerrain.h"
#include <algorithm>

namespace pax
{
    const std::vector<std::string>& Castle::ColliderKeys()
    {
        static const std::vector<std::string> keys = { "stone", "plaster", "concrete", "slate", "gold", "timber", "tent", "tentDark", "iron" };
        return keys;
    }

    void Castle::Slit(float x, float y, float z, float ry, float w, float h) { B.Box("dark", w, h, 0.3f, x, y, z, ry); }

    void Castle::Win(float x, float y, float z, float ry, float w, float h)
    {
        B.Box("dark", w, h, 0.36f, x, y, z, ry);
        B.Box("dark", w * 0.707f, w * 0.707f, 0.36f, x, y + h / 2, z, ry, 4, M::Pi / 4);
        B.Box("stone", w + 0.5f, 0.22f, 0.5f, x, y - h / 2 - 0.1f, z, ry);
    }

    void Castle::Run(bool alongX, float a, float b, float c0, float c1, float y0, float y1, const std::vector<Gap>& gaps, const std::string& key)
    {
        float cur = a;
        if (!gaps.empty())
        {
            std::vector<Gap> sorted = gaps;
            std::sort(sorted.begin(), sorted.end(), [](const Gap& p, const Gap& q) { return p.At < q.At; });
            for (const Gap& g : sorted)
            {
                Seg(alongX, cur, g.At - g.W / 2, c0, c1, y0, y1, true, key);
                Seg(alongX, g.At - g.W / 2, g.At + g.W / 2, c0, c1, P + g.H, y1, false, key);      // lintel
                cur = g.At + g.W / 2;
            }
        }
        Seg(alongX, cur, b, c0, c1, y0, y1, true, key);
    }

    void Castle::Seg(bool alongX, float u0, float u1, float c0, float c1, float ya, float yb, bool solid, const std::string& key)
    {
        if (u1 - u0 < 0.01f) return;
        float cm = (c0 + c1) / 2, um = (u0 + u1) / 2, ym = (ya + yb) / 2;
        if (alongX) B.Box(key, u1 - u0, yb - ya, c1 - c0, um, ym, cm); else B.Box(key, c1 - c0, yb - ya, u1 - u0, cm, ym, um);
        if (solid) Solids.push_back(alongX ? Solid::Box(u0, u1, c0, c1) : Solid::Box(c0, c1, u0, u1));
    }

    void Castle::Shell(float x0, float x1, float z0, float z1, float y0, float y1, float th, const std::vector<Gap>& n, const std::vector<Gap>& s, const std::vector<Gap>& e, const std::vector<Gap>& w, const std::string& key)
    {
        Run(true, x0, x1, z1 - th, z1, y0, y1, s, key);
        Run(true, x0, x1, z0, z0 + th, y0, y1, n, key);
        Run(false, z0 + th, z1 - th, x0, x0 + th, y0, y1, w, key);
        Run(false, z0 + th, z1 - th, x1 - th, x1, y0, y1, e, key);
        B.Box("stone", x1 - x0 - th * 2, 0.1f, z1 - z0 - th * 2, (x0 + x1) / 2, P, (z0 + z1) / 2, 0, 2);      // flagstone floor
    }

    void Castle::Wall(float ax, float az, float bx, float bz, float nx, float nz)
    {
        float top = Config::WALK_Y;
        float len = M::Hypot(bx - ax, bz - az), cx = (ax + bx) / 2, cz = (az + bz) / 2;
        float ry = M::Atan2(-(bz - az), bx - ax), H = Config::WALL_H + 12;
        B.Box("stone", len, H, 3, cx, top - H / 2, cz, ry);
        B.Box("stone", len, 4, 4.2f, cx, P - 1.5f, cz, ry);                                   // battered plinth
        B.Box("stone", len, 0.45f, 0.5f, cx + nx * 1.7f, top - 0.25f, cz + nz * 1.7f, ry);     // corbel table
        B.Box("stone", len, 1.0f, 0.55f, cx + nx * 1.55f, top + 0.5f, cz + nz * 1.55f, ry);    // parapet
        B.Box("stone", len, 0.35f, 0.4f, cx - nx * 1.3f, top + 0.17f, cz - nz * 1.3f, ry);     // inner kerb
        Solids.push_back(Solid::Box(M::Min(ax, bx) - (nx != 0 ? 1.9f : 0.0f), M::Max(ax, bx) + (nx != 0 ? 1.9f : 0.0f), M::Min(az, bz) - (nz != 0 ? 1.9f : 0.0f), M::Max(az, bz) + (nz != 0 ? 1.9f : 0.0f)));
        int n = (int)std::floor(len / 2.5f);
        for (int i = 0; i < n; i++)
        {
            float t = ((float)i + 0.5f) / (float)n;
            B.Box("stone", 1.45f, 0.95f, 0.55f, ax + (bx - ax) * t + nx * 1.55f, top + 1.47f, az + (bz - az) * t + nz * 1.55f, ry);
        }
    }

    void Castle::Tower(float x, float z, float r, float hAbove, float roofH, bool flag)
    {
        float y0 = P - 14, H = hAbove + 14, yt = P + hAbove;
        B.Cyl("stone", r, r, H, x, y0 + H / 2, z, 32);
        B.Cyl("stone", r, r + 1.1f, 7, x, P - 4, z, 32);
        int nc = (int)M::Round((double)(r * 3.6f));
        for (int i = 0; i < nc; i++)
        {
            float a = (float)i / (float)nc * M::Tau;
            B.Box("stone", 0.5f, 1.0f, 0.9f, x + M::Sin(a) * (r + 0.3f), yt - 0.4f, z + M::Cos(a) * (r + 0.3f), a);
        }
        B.Cyl("stone", r + 0.75f, r + 0.75f, 3.0f, x, yt + 1.6f, z, 32);
        int nw = (int)M::Round((double)(r * 1.6f));
        for (int i = 0; i < nw; i++)
        {
            float a = (float)i / (float)nw * M::Tau + 0.2f;
            B.Box("dark", 0.6f, 1.1f, 0.3f, x + M::Sin(a) * (r + 0.72f), yt + 1.9f, z + M::Cos(a) * (r + 0.72f), a);
        }
        B.Cyl("slate", r + 1.45f, r + 1.45f, 0.18f, x, yt + 3.15f, z, 32, 3);
        B.Cyl("slate", 0.05f, r + 1.35f, roofH, x, yt + 3.2f + roofH / 2, z, 32, 3);
        B.Cyl("iron", 0.05f, 0.07f, 3.4f, x, yt + 3.2f + roofH + 1.6f, z, 6);
        B.Add("iron", Geo::Sphere(0.16f, 8, 6).Translate(x, yt + 3.2f + roofH - 0.05f, z));
        for (int lv = 0; lv < 3; lv++)
            for (int i = 0; i < 6; i++)
            {
                float a = (float)i / 6.0f * M::Tau + (float)lv * 0.5f;
                Slit(x + M::Sin(a) * (r - 0.1f), P + 3 + (float)lv * ((hAbove - 6) / 3), z + M::Cos(a) * (r - 0.1f), a);
            }
        if (flag) Banners.push_back(Banner(2.6f, 1.3f, 10, 4, Vector3(x, yt + 3.2f + roofH + 1.7f, z), -0.35f, true));
    }

    void Castle::Torch(float x, float y, float z, bool light)
    {
        B.Box("iron", 0.08f, 0.5f, 0.08f, x, y - 0.3f, z);
        B.Add("ember", Geo::Sphere(0.13f, 8, 6).Scale(1, 1.5f, 1).Translate(x, y, z));
        if (light) Torches.push_back(Vector3(x, y, z));
    }

    void Castle::Block(const std::string& key, float w, float h, float d, float x, float z, float y)
    {
        B.Box(key, w, h, d, x, P + y + h / 2, z, 0, 2);
        Solids.push_back(Solid::Box(x - w / 2, x + w / 2, z - d / 2, z + d / 2));
    }

    Castle* Castle::Build()
    {
        Castle* c = new Castle();
        c->Make();
        return c;
    }

    void Castle::Make()
    {
        const std::vector<Gap> none;
        Wall(-45, 35, -5, 35, 0, 1); Wall(5, 35, 45, 35, 0, 1);
        Wall(-45, -35, 45, -35, 0, -1);
        Wall(45, -35, 45, 35, 1, 0); Wall(-45, -35, -45, 35, -1, 0);

        const float corners[4][2] = { { 45, 35 }, { -45, 35 }, { 45, -35 }, { -45, -35 } };
        for (const auto& t : corners) Tower(t[0], t[1], 7, 20, 13);
        Tower(46.5f, 0, 5, 17, 9, false); Tower(-46.5f, 0, 5, 17, 9, false); Tower(0, -36.5f, 5, 17, 9, false);
        for (const auto& t : corners) Solids.push_back(Solid::Circle(t[0], t[1], 7.8f));
        const float smallTowers[5][2] = { { 46.5f, 0 }, { -46.5f, 0 }, { 0, -36.5f }, { -10.5f, 37.5f }, { 10.5f, 37.5f } };
        for (const auto& t : smallTowers) Solids.push_back(Solid::Circle(t[0], t[1], 5.8f));

        // ---- gatehouse ----
        float gTop = P + 17;
        GateTop = gTop;
        Tower(-10.5f, 37.5f, 5, 19, 10); Tower(10.5f, 37.5f, 5, 19, 10);
        const float GW = 2.3f, GH = 5.2f;                                        // gateway half-width and height
        for (int sx : { -1, 1 })
        {
            B.Box("stone", 6 - GW, 17 + 12, 7, (float)sx * (6 + GW) / 2, gTop - 14.5f, 36.5f);
            Solids.push_back(Solid::Box(sx > 0 ? GW : -6.0f, sx > 0 ? 6.0f : -GW, 33, 40.5f));
        }
        B.Box("stone", GW * 2, 17 - GH, 7, 0, (gTop + P + GH) / 2, 36.5f);
        B.Box("stone", 12, 1.0f, 0.55f, 0, gTop + 0.5f, 39.75f);
        for (int i = 0; i < 4; i++) B.Box("stone", 1.45f, 0.95f, 0.55f, -4.1f + (float)i * 2.75f, gTop + 1.47f, 39.75f);
        B.Box("stone", 11.9f, 0.5f, 0.6f, 0, gTop - 0.3f, 40.2f);
        B.Add("dark", Geo::Cylinder(2.3f, 2.3f, 0.5f, 20).RotateX(M::HalfPi).Translate(0, P + 5.2f, 39.85f));
        // portcullis, raised into the arch
        for (int i = -3; i <= 3; i++) B.Box("iron", 0.1f, 2.5f, 0.1f, (float)i * 0.66f, P + GH + 1.2f, 40.15f);
        for (int i = 0; i < 2; i++) B.Box("iron", 4.5f, 0.1f, 0.1f, 0, P + GH + 0.5f + (float)i * 1.1f, 40.15f);
        Slit(-3.5f, P + 11, 40, 0); Slit(3.5f, P + 11, 40, 0);
        Banners.push_back(Banner(3, 6.4f, 6, 14, Vector3(0, P + 12.2f, 40.35f)));

        // ---- the keep, with the vault on its ground floor ----
        const float KX = 0, KZ = -10, KW = 17, ROOM = 5; float kTop = P + 32, KH = KW / 2;
        KeepX = KX; KeepZ = KZ; KeepTop = kTop; KeepHalf = KH;
        B.Box("plaster", KW, 32 - ROOM - 0.6f, KW, KX, (kTop - 0.6f + P + ROOM) / 2, KZ);          // stops under the roof slab, so their tops do not share a plane
        Shell(KX - KH, KX + KH, KZ - KH, KZ + KH, P - 4, P + ROOM, 1.5f, none, { Gap(KX, 1.8f, 2.8f) }, none, none);
        Run(true, KX - KH + 1.5f, KX + KH - 1.5f, KZ - 0.3f, KZ + 0.3f, P, P + ROOM, { Gap(KX, 1.6f, 2.6f) }, "plaster");   // vault wall
        B.Box("stone", KW + 1.2f, 0.6f, KW + 1.2f, KX, kTop - 0.3f, KZ);
        const int sides[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
        for (const auto& d : sides)
        {
            int nx = d[0], nz = d[1];
            float ry = nx != 0 ? M::HalfPi : 0.0f, o = KW / 2 + 0.25f;
            B.Box("stone", KW + 1.1f, 1.0f, 0.55f, KX + (float)nx * o, kTop + 0.5f, KZ + (float)nz * o, ry);
            for (int i = 0; i < 6; i++)
            {
                float t = -6.4f + (float)i * 2.56f;
                B.Box("stone", 1.45f, 0.95f, 0.55f, KX + (float)nx * o + (nx != 0 ? 0.0f : t), kTop + 1.47f, KZ + (float)nz * o + (nz != 0 ? 0.0f : t), ry);
            }
            for (int lv = 0; lv < 3; lv++)
                for (float s : { -3.6f, 3.6f })
                    Win(KX + (float)nx * (KW / 2) + (nx != 0 ? 0.0f : s), P + 9 + (float)lv * 7.5f, KZ + (float)nz * (KW / 2) + (nz != 0 ? 0.0f : s), nx != 0 ? (float)nx * M::HalfPi : (nz > 0 ? 0.0f : M::Pi), 1.0f, 2.5f);
        }
        {
            Geo g = Geo::Cone(8.4f, 9, 4).RotateY(M::Pi / 4);
            for (size_t i = 0; i < g.P.size(); i++) g.T[i] = Vector2(g.T[i].X * 16, g.T[i].Y * 3.4f);
            B.Add("slate", g.Translate(KX, kTop + 4.5f, KZ));
        }
        B.Cyl("gold", 0.05f, 0.07f, 3, KX, kTop + 10.4f, KZ, 6);
        const int diagonals[4][2] = { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
        for (const auto& d : diagonals)
        {
            float bx = KX + (float)d[0] * KW / 2, bz = KZ + (float)d[1] * KW / 2;
            B.Cyl("stone", 1.9f, 0.3f, 3, bx, kTop - 5.5f, bz, 16);
            B.Cyl("stone", 1.9f, 1.9f, 7.5f, bx, kTop - 0.25f, bz, 16);
            B.Cyl("slate", 0.04f, 2.4f, 5, bx, kTop + 6, bz, 16, 3);
            for (int i = 0; i < 3; i++) { float a = M::Atan2((float)d[0], (float)d[1]) + (float)(i - 1) * 0.9f; Slit(bx + M::Sin(a) * 1.85f, kTop + 1.2f, bz + M::Cos(a) * 1.85f, a, 0.22f, 1.2f); }
        }
        for (float s : { -4.5f, 4.5f }) Banners.push_back(Banner(2.6f, 11, 6, 20, Vector3(KX + s, kTop - 9, KZ + KW / 2 + 0.45f)));
        Banners.push_back(Banner(4.2f, 2.1f, 12, 5, Vector3(KX, kTop + 11, KZ), -0.35f, true));

        // ---- armoury (great hall) and chapel ----
        Shell(-43, -30, -28, 18, P - 1, P + 11, 1, none, none, { Gap(-5, 1.8f, 2.8f) }, none);
        B.Prism("slate", 14.4f, 7.5f, 47.5f, -36.5f, P + 11, -5);
        for (int i = 0; i < 6; i++) Win(-29.95f, P + 5.5f, -24 + (float)i * 7.6f, M::HalfPi, 1.1f, 3);
        B.Box("stone", 1.6f, 7, 1.6f, -36.5f, P + 17, 8); B.Box("stone", 1.6f, 7, 1.6f, -36.5f, P + 17, -18);
        Shell(30, 42, -32, -12, P - 1, P + 9, 1, none, none, none, { Gap(-22, 1.6f, 2.7f) });
        Solids.push_back(Solid::Box(34.3f, 37.7f, -12.2f, -8.8f));
        B.Prism("slate", 13.2f, 7, 21.4f, 36, P + 9, -22);
        B.Box("stone", 3.4f, 20, 3.4f, 36, P + 9, -10.5f);
        // bell tower: louvred belfry, slate spire and a cross
        for (const auto& d : sides)
            B.Box("dark", d[0] != 0 ? 0.3f : 1.3f, 2.2f, d[1] != 0 ? 0.3f : 1.3f, 36 + (float)d[0] * 1.62f, P + 16.6f, -10.5f + (float)d[1] * 1.62f);
        B.Box("stone", 4.0f, 0.4f, 4.0f, 36, P + 19.2f, -10.5f);
        B.Add("slate", Geo::Cone(2.7f, 9, 4).RotateY(M::Pi / 4).Translate(36, P + 23.9f, -10.5f));
        B.Box("gold", 0.1f, 1.7f, 0.1f, 36, P + 29.1f, -10.5f); B.Box("gold", 0.8f, 0.1f, 0.1f, 36, P + 29.4f, -10.5f);
        for (int i = 0; i < 3; i++) Win(36 + (float)(i - 1) * 3.4f, P + 5, -11.95f, 0, 0.8f, 2.2f);
        Slit(36, P + 16, -8.75f, 0, 0.5f, 1.6f);

        // ---- furnishings ----
        // armoury: long table, benches, hearth
        B.Box("timber", 1.7f, 0.12f, 16, -36.5f, P + 0.92f, -5, 0, 2);
        for (float z : { -12.0f, -5.0f, 2.0f }) B.Box("timber", 1.3f, 0.86f, 0.2f, -36.5f, P + 0.43f, z, 0, 2);
        Solids.push_back(Solid::Box(-37.35f, -35.65f, -13, 3));
        for (int sx : { -1, 1 }) Block("timber", 0.45f, 0.5f, 14, -36.5f + (float)sx * 1.6f, -5);
        B.Box("dark", 0.5f, 2.4f, 3.4f, -41.9f, P + 1.2f, 8); B.Box("stone", 0.7f, 0.4f, 4.4f, -41.8f, P + 2.6f, 8);
        B.Add("ember", Geo::Sphere(0.5f, 8, 6).Scale(0.5f, 0.3f, 1.6f).Translate(-41.6f, P + 0.2f, 8));
        Torch(-31.3f, P + 3.2f, 6, false); Torch(-31.3f, P + 3.2f, -16, false);
        Torches.push_back(Vector3(-37, P + 4.5f, -5));
        // chapel: altar, cross, pews
        Block("stone", 2.6f, 1.1f, 1.0f, 36, -29.4f);
        B.Box("gold", 0.12f, 1.5f, 0.12f, 36, P + 3.0f, -30.85f); B.Box("gold", 0.8f, 0.12f, 0.12f, 36, P + 3.3f, -30.85f);
        for (float z : { -17.0f, -19.5f, -24.5f, -27.0f }) Block("timber", 5, 0.55f, 0.5f, 36.6f, z);
        Torches.push_back(Vector3(36, P + 4.2f, -22));
        // keep antechamber: drums and a weapon rack; vault: the strongbox on its plinth, and crates
        const float drums[3][2] = { { -5.6f, -4.2f }, { -4.4f, -4.4f }, { -5.5f, -5.5f } };
        for (const auto& t : drums) { B.Cyl("timber", 0.45f, 0.4f, 1.0f, t[0], P + 0.5f, t[1], 12, 1.5f); Solids.push_back(Solid::Circle(t[0], t[1], 0.48f)); }
        Block("timber", 2.6f, 1.9f, 0.35f, 5, -3.35f);
        for (int i = 0; i < 5; i++) B.Cyl("iron", 0.025f, 0.025f, 2.3f, 4 + (float)i * 0.5f, P + 1.2f, -3.6f, 5);
        Torch(-6.7f, P + 2.9f, -6.5f); Torch(6.7f, P + 2.9f, -14);
        Block("stone", 0.9f, 1.0f, 0.9f, 0, -15.6f);
        B.Box("stone", 1.2f, 0.12f, 1.2f, 0, P + 1.04f, -15.6f);
        B.Box("iron", 0.62f, 0.34f, 0.42f, 0, P + 1.27f, -15.6f); B.Box("gold", 0.66f, 0.04f, 0.46f, 0, P + 1.3f, -15.6f);      // strongbox, banded
        Keys = Geo();
        Keys.Add(Geo::Torus(0.07f, 0.012f, 6, 14).Translate(0, P + 1.46f, -15.6f));
        for (float a : { -0.5f, 0.0f, 0.5f })
            Keys.Add(Geo::Box(0.022f, 0.16f, 0.012f).Translate(0, -0.08f, 0).RotateZ(a).Translate(M::Sin(a) * 0.07f, P + 1.39f, -15.6f));
        const float crates[2][2] = { { 5, -16.2f }, { 5.4f, -12.6f } };
        for (const auto& t : crates) { Block("timber", 1.3f, 0.75f, 0.8f, t[0], t[1]); B.Box("iron", 1.34f, 0.08f, 0.84f, t[0], P + 0.5f, t[1]); }
        // courtyard well
        B.Cyl("stone", 1.25f, 1.35f, 0.9f, -16, P + 0.45f, 16, 20); B.Add("dark", Geo::Cylinder(0.95f, 0.95f, 0.06f, 20).Translate(-16, P + 0.9f, 16));
        for (int sx : { -1, 1 }) B.Box("timber", 0.16f, 2.2f, 0.16f, -16 + (float)sx * 1.2f, P + 1.6f, 16, 0, 1.5f);
        B.Box("timber", 2.8f, 0.16f, 0.2f, -16, P + 2.7f, 16, 0, 1.5f);          // a little deeper than the posts, so their faces do not coincide
        Solids.push_back(Solid::Circle(-16, 16, 1.4f));

        // ---- bridge over the river ----
        {
            float bz = (Config::BRIDGE_Z0 + Config::BRIDGE_Z1) / 2, len = Config::BRIDGE_Z1 - Config::BRIDGE_Z0, bx = Config::BRIDGE_X, by = Config::BRIDGE_Y;
            B.Box("concrete", 5.4f, 1.0f, len, bx, by - 0.5f, bz);
            for (int s : { -1, 1 }) B.Box("concrete", 0.45f, 1.0f, len, bx + (float)s * 2.6f, by + 0.5f, bz);
            for (int i = 0; i < 5; i++)
            {
                float z = Config::BRIDGE_Z0 + 8 + (float)i * (len - 16) / 4;
                B.Box("concrete", 6.4f, 9, 2.6f, bx, by - 5, z);
                B.Box("concrete", 2.2f, 9, 2.2f, bx - 3.4f, by - 5.6f, z, M::Pi / 4);
                B.Box("concrete", 2.2f, 9, 2.2f, bx + 3.4f, by - 5.6f, z, M::Pi / 4);
            }
        }

        // ---- ruined wall at the sniper's nest ----
        {
            float fx = -Config::SPAWN_X, fz = -Config::SPAWN_Z, fl = M::Hypot(fx, fz);
            float f0 = fx / fl, f1 = fz / fl, r0 = -f1, r1 = f0;
            float ry = M::Atan2(-r1, r0);
            const float hs[9] = { 1.5f, 1.0f, 0.75f, 0.45f, 0, 0, 0.5f, 0.8f, 1.25f };
            for (int k = 0; k < 9; k++)
            {
                float h = hs[k];
                if (h == 0) continue;
                float x = Config::SPAWN_X + f0 * 3.4f + r0 * (float)(k - 4) * 1.35f, z = Config::SPAWN_Z + f1 * 3.4f + r1 * (float)(k - 4) * 1.35f;
                float turn = ry + (B.Rng.Next() - 0.5f) * 0.08f;
                B.Box("concrete", 1.4f, h + 1.2f, 0.8f, x, Terrain::GroundAt(x, z) + h / 2 - 0.6f, z, turn);
                Solids.push_back(Solid::Circle(x, z, 0.6f));
            }
            for (int i = 0; i < 5; i++)
            {
                float a = 2 + B.Rng.Next() * 3, b = (B.Rng.Next() - 0.5f) * 12;
                float x = Config::SPAWN_X + f0 * a + r0 * b;
                float a2 = 2 + B.Rng.Next() * 3, b2 = (B.Rng.Next() - 0.5f) * 12;
                float z = Config::SPAWN_Z + f1 * a2 + r1 * b2;
                // (the two turns are drawn in this order, as in the C#: arguments there are evaluated left to right)
                float turnY = B.Rng.Next() * 3, turnZ = B.Rng.Next() * 0.4f;
                B.Box("concrete", 0.6f, 0.4f, 0.45f, x, Terrain::GroundAt(x, z) + 0.1f, z, turnY, 4, turnZ);
            }
        }

        // ---- the garrison's camp ----
        {
            float cy = Config::CAMP_H, CXc = Config::CAMP_X, CZc = Config::CAMP_Z, CR = Config::CAMP_R;
            for (int gx = -4; gx <= 4; gx++)
                for (int gz = -4; gz <= 4; gz++)
                {
                    if (gx == 0 || gz == 0) continue;                  // the two lanes through the camp
                    float x = CXc + (float)gx * 8.2f, z = CZc + (float)gz * 8.2f;
                    if (M::Hypot(x - CXc, z - CZc) > CR - 9) continue;
                    float turn = (B.Rng.Next() - 0.5f) * 0.12f;
                    B.Prism("tent", 3.4f, 2.4f, 4.2f, x, Terrain::GroundAt(x, z) - 0.05f, z, turn, 2);
                    Solids.push_back(Solid::Box(x - 1.6f, x + 1.6f, z - 2.1f, z + 2.1f));
                }
            // command tent
            B.Prism("tentDark", 5.5f, 3.6f, 7, CXc - 9, cy, CZc - 9, M::HalfPi, 2);
            Solids.push_back(Solid::Box(CXc - 12.5f, CXc - 5.5f, CZc - 11.6f, CZc - 6.4f));
            Solids.push_back(Solid::Ring(CXc, CZc, CR, 0.075f));        // stockade, gateway to the south
            int n = (int)std::floor(M::Tau * CR / 0.52f);
            for (int i = 0; i < n; i++)
            {
                float a = (float)i / (float)n * M::Tau;
                if (M::Abs(a) < 0.085f || M::Abs(a - M::Tau) < 0.085f) continue;
                float x = CXc + M::Sin(a) * CR, z = CZc + M::Cos(a) * CR, g = Terrain::GroundAt(x, z);
                float h = 2.5f + B.Rng.Next() * 0.5f, rr = 0.15f + B.Rng.Next() * 0.05f;
                B.Cyl("timber", rr, rr, h, x, g + h / 2 - 0.3f, z, 6, 1.5f);
                B.Cyl("timber", 0.01f, rr, 0.45f, x, g + h - 0.08f, z, 6, 1.5f);
            }
            // watchtower
            float tx = CXc + 26, tz = CZc + 34, tg = Terrain::GroundAt(tx, tz);
            for (const auto& d : diagonals)
            {
                Solids.push_back(Solid::Circle(tx + (float)d[0] * 1.6f, tz + (float)d[1] * 1.6f, 0.25f));
                B.Box("timber", 0.3f, 10.6f, 0.3f, tx + (float)d[0] * 1.6f, tg + 5.3f, tz + (float)d[1] * 1.6f, 0, 1.5f);
                B.Box("timber", 0.14f, 4.6f, 0.14f, tx + (float)d[0] * 1.6f, tg + 3.4f, tz, 0, 1.5f, (float)(d[0] * d[1]) * 0.75f);
            }
            B.Box("timber", 3.9f, 0.25f, 3.9f, tx, tg + 7, tz, 0, 1.5f);
            const int rails[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (const auto& d : rails)
                B.Box("timber", d[0] != 0 ? 0.12f : 3.7f, d[0] != 0 ? 0.12f : 0.09f, d[1] != 0 ? 0.12f : 3.7f, tx + (float)d[0] * 1.8f, tg + 8.05f, tz + (float)d[1] * 1.8f, 0, 1.5f);      // two rail heights, so the corners do not share a face
            B.Add("timber", Geo::Cone(3.2f, 1.6f, 4).RotateY(M::Pi / 4).Translate(tx, tg + 11.3f, tz));
            // flagpole
            B.Cyl("timber", 0.05f, 0.06f, 5.2f, CXc, cy + 2.6f, CZc + 3, 6, 1.5f);
            Solids.push_back(Solid::Circle(CXc, CZc + 3, 0.15f));
            Banners.push_back(Banner(2.4f, 1.2f, 8, 4, Vector3(CXc, cy + 4.5f, CZc + 3), -0.35f, true));
            // camp fires
            const float fires[2][2] = { { 6, 6 }, { -14, 12 } };
            for (const auto& t : fires)
            {
                float x = CXc + t[0], z = CZc + t[1];
                for (int i = 0; i < 9; i++) { float a = (float)i / 9.0f * M::Tau; B.Box("stone", 0.35f, 0.3f, 0.3f, x + M::Sin(a) * 0.7f, cy + 0.1f, z + M::Cos(a) * 0.7f, a); }
                B.Add("ember", Geo::Sphere(0.42f, 8, 6).Scale(1, 0.45f, 1).Translate(x, cy + 0.15f, z));
                Smoke.push_back(Vector3(x, cy + 0.5f, z));
                Solids.push_back(Solid::Circle(x, z, 0.85f));
            }
        }
        Smoke.push_back(Vector3(-36.5f, P + 21, 8)); Smoke.push_back(Vector3(-36.5f, P + 21, -18));

        // ---- doors ----
        const float HP = M::HalfPi;
        CastleDoor("the castle gate", false, GH, -GW, GW, 39.2f, 39.8f, { { -GW, 39.5f, GW, 0, HP }, { GW, 39.5f, GW, M::Pi, HP } });
        CastleDoor("the armoury door", false, 2.8f, -30.8f, -30.2f, -5.9f, -4.1f, { { -30.5f, -5.9f, 1.8f, -HP, -M::Pi } });
        CastleDoor("the chapel door", false, 2.7f, 30.2f, 30.8f, -22.8f, -21.2f, { { 30.5f, -22.8f, 1.6f, -HP, 0 } });
        CastleDoor("the keep door", false, 2.8f, KX - 0.9f, KX + 0.9f, KZ + KH - 1.05f, KZ + KH - 0.45f, { { KX - 0.9f, KZ + KH - 0.75f, 1.8f, 0, HP } });
        CastleDoor("the vault door", true, 2.6f, KX - 0.8f, KX + 0.8f, KZ - 0.3f, KZ + 0.3f, { { KX - 0.8f, KZ, 1.6f, 0, HP } });

        // ---- the flagpole in the courtyard ----
        B.Add("iron", Geo::Cylinder(0.09f, 0.12f, 12, 8).Translate(PoleX, P + 6, PoleZ));
        Solids.push_back(Solid::Circle(PoleX, PoleZ, 0.2f));
        Banners.push_back(Banner(4.6f, 2.3f, 12, 5, Vector3(PoleX, P + 10.6f, PoleZ), -0.35f, true));
    }

    Works* Works::Build()
    {
        Works* c = new Works();
        Builder& b = c->B; Mulberry rng(235);
        const float X = Config::WORKS_X, Z = Config::WORKS_Z, G = Config::WORKS_H, TILE = 16;
        // process halls in two rows, long axis east-west, with a monitor roof along each ridge
        for (int row = 0; row < 2; row++)
            for (int i = 0; i < 3; i++)
            {
                float w = 120 + rng.Next() * 30, h = 20 + rng.Next() * 8, d = 34;
                float x = X - 150 + (float)i * 150 + (rng.Next() - 0.5f) * 14, z = Z - 55 + (float)row * 105;
                b.Box("works", w, h + 6, d, x, G + h / 2 - 3, z, 0, TILE);
                b.Prism("slate", d + 2, 6, w + 2, x, G + h, z, M::HalfPi, 6);
                b.Box("works", w * 0.8f, 3.5f, 7, x, G + h + 5.2f, z, 0, TILE);
            }
        // the cascade building: taller, windowless
        b.Box("concrete", 70, 44, 46, X + 30, G + 19, Z - 140, 0, 8);
        b.Box("concrete", 22, 12, 22, X + 30, G + 47, Z - 140, 0, 8);
        // chimney stacks
        const float stacks[5][2] = { { -190, -130 }, { -120, -150 }, { 150, -135 }, { 205, 10 }, { -205, 60 } };
        for (const auto& t : stacks)
        {
            float h = 70 + rng.Next() * 30, x = X + t[0], z = Z + t[1];
            b.Cyl("brick", 2.4f, 4.4f, h, x, G + h / 2, z, 14, 6);
            b.Cyl("concrete", 2.9f, 2.9f, 1.4f, x, G + h - 3, z, 14, 6);
            c->Stacks.push_back(Vector3(x, G + h, z));
        }
        // cooling towers: a waisted concrete shell
        const float coolers[2][2] = { { 120, 130 }, { 185, 115 } };
        for (const auto& t : coolers)
        {
            float x = X + t[0], z = Z + t[1];
            b.Cyl("concrete", 19, 28, 34, x, G + 17, z, 28, 10);
            b.Cyl("concrete", 22, 19, 20, x, G + 44, z, 28, 10);
        }
        // tanks and a water tower
        for (int i = 0; i < 4; i++) b.Cyl("concrete", 11, 11, 13, X - 190 + (float)i * 30, G + 6.5f, Z + 135, 20, 8);
        b.Cyl("concrete", 1.6f, 2.2f, 30, X - 60, G + 15, Z + 150, 10, 6); b.Cyl("concrete", 7.5f, 5, 9, X - 60, G + 33, Z + 150, 18, 6);
        // perimeter wall with watch towers at the corners and a gatehouse on the valley side
        const float PW = 250, PD = 195;
        for (int sgn : { -1, 1 })
        {
            b.Box("concrete", PW * 2, 7, 1.6f, X, G + 2.5f, Z + (float)sgn * PD, 0, 8);
            b.Box("concrete", 1.6f, 9, PD * 2, X + (float)sgn * PW, G + 1.5f, Z, 0, 8);
            for (int s2 : { -1, 1 })
            {
                b.Box("concrete", 7, 25, 7, X + (float)sgn * PW, G + 5.5f, Z + (float)s2 * PD, 0, 8);
                b.Add("slate", Geo::Cone(6.2f, 4, 4).RotateY(M::Pi / 4).Translate(X + (float)sgn * PW, G + 20, Z + (float)s2 * PD));
            }
        }
        b.Box("concrete", 26, 13, 9, X - 40, G + 5.5f, Z + PD, 0, 8);
        b.Box("dark", 9, 7.5f, 9.4f, X - 40, G + 2.7f, Z + PD);
        return c;
    }
}

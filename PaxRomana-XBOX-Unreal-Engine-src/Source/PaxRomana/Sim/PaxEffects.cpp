#include "PaxEffects.h"

namespace pax
{
    namespace
    {
        const float FxMoteR = 22;
        float FxR() { return M::Rand(); }
    }

    Fx::Fx(bool isOutdoors) : outdoors(isOutdoors), P((size_t)MAX), Motes((size_t)MOTES)
    {
        for (int i = 0; i < MOTES; i++)
        {
            float x = (M::Rand() - 0.5f) * 2 * FxMoteR, y = (M::Rand() - 0.5f) * 2 * FxMoteR, z = (M::Rand() - 0.5f) * 2 * FxMoteR;
            Motes[(size_t)i] = Vector3(x, y, z);
        }
        for (int i = 0; i < 16 && outdoors; i++)
        {
            bool flock = i >= 9;
            Bird b;
            b.A = M::Rand() * 0.5f + (flock ? 2.0f : 0.0f); b.W = (flock ? -0.07f : 0.09f) * (0.9f + M::Rand() * 0.2f); b.R = (flock ? 120.0f : 75.0f) + M::Rand() * 14;
            b.Cx = flock ? 90.0f : 5.0f; b.Cz = flock ? 190.0f : -5.0f; b.H = (flock ? 62.0f : 80.0f) + M::Rand() * 7; b.Ph = M::Rand() * 6;
            Birds.push_back(b);
        }
    }

    void Fx::Spawn(float x, float y, float z, float vx, float vy, float vz, float life, float s0, float s1, float r, float g, float b, float a, float grav, float drag)
    {
        if (Count >= MAX) { for (int i = 1; i < MAX; i++) P[(size_t)(i - 1)] = P[(size_t)i]; Count = MAX - 1; }
        Particle q;
        q.X = x; q.Y = y; q.Z = z; q.Vx = vx; q.Vy = vy; q.Vz = vz; q.Life = life; q.S0 = s0; q.S1 = s1; q.R = r; q.G = g; q.B = b; q.A = a; q.Grav = grav; q.Drag = drag;
        P[(size_t)Count++] = q;
    }

    void Fx::Dust(Vector3 p, Vector3 n, const std::string& kind)
    {
        float c0, c1, c2;
        if (kind == "stone") { c0 = 0.62f; c1 = 0.56f; c2 = 0.46f; } else if (kind == "wood") { c0 = 0.4f; c1 = 0.3f; c2 = 0.2f; } else { c0 = 0.52f; c1 = 0.44f; c2 = 0.31f; }
        for (int i = 0; i < 16; i++)
        {
            float sp = 1 + FxR() * 3.5f, k = 0.8f + FxR() * 0.4f;
            Spawn(p.X, p.Y, p.Z, n.X * sp + (FxR() - 0.5f) * 2.4f, n.Y * sp + FxR() * 2, n.Z * sp + (FxR() - 0.5f) * 2.4f,
                1.2f + FxR() * 1.6f, 0.25f, 1.6f + FxR() * 1.8f, c0 * k, c1 * k, c2 * k, 0.55f, 1.2f, 2.2f);
        }
        for (int i = 0; i < 8; i++)      // chips
            Spawn(p.X, p.Y, p.Z, n.X * 4 + (FxR() - 0.5f) * 6, n.Y * 4 + FxR() * 5, n.Z * 4 + (FxR() - 0.5f) * 6,
                0.9f, 0.09f, 0.05f, c0 * 0.7f, c1 * 0.7f, c2 * 0.7f, 1, 9.8f, 0.3f);
    }

    void Fx::Blood(Vector3 p, Vector3 dir)
    {
        for (int i = 0; i < 14; i++)
        {
            float sp = 2 + FxR() * 5;
            Spawn(p.X, p.Y, p.Z, dir.X * sp + (FxR() - 0.5f) * 2.5f, dir.Y * sp + (FxR() - 0.3f) * 2.5f, dir.Z * sp + (FxR() - 0.5f) * 2.5f,
                0.5f + FxR() * 0.5f, 0.1f, 0.5f + FxR() * 0.5f, 0.32f, 0.015f, 0.01f, 0.75f, 5, 2.5f);
        }
    }

    void Fx::Splash(Vector3 p)
    {
        for (int i = 0; i < 22; i++)
            Spawn(p.X, 0.1f, p.Z, (FxR() - 0.5f) * 2.5f, 4 + FxR() * 6, (FxR() - 0.5f) * 2.5f,
                0.9f + FxR() * 0.6f, 0.3f, 1.2f, 0.85f, 0.9f, 0.92f, 0.6f, 9.8f, 0.6f);
    }

    void Fx::Explosion(Vector3 p)
    {
        for (int i = 0; i < 36; i++)
        {
            float a = FxR() * M::Tau, e = FxR() * 1.4f, sp = 4 + FxR() * 13, c = M::Cos(e);
            Spawn(p.X, p.Y + 0.4f, p.Z, M::Cos(a) * c * sp, M::Sin(e) * sp, M::Sin(a) * c * sp,
                0.45f + FxR() * 0.5f, 1.2f, 5 + FxR() * 4, 3.4f, 1.2f + FxR() * 0.8f, 0.22f, 0.9f, -1.5f, 3.2f);
        }
        for (int i = 0; i < 26; i++)
        {
            float a = FxR() * M::Tau, sp = 1 + FxR() * 4.5f, k = 0.1f + FxR() * 0.1f;
            Spawn(p.X, p.Y + 0.6f, p.Z, M::Cos(a) * sp, 2 + FxR() * 4, M::Sin(a) * sp,
                3 + FxR() * 3.5f, 2, 9 + FxR() * 6, k, k, k * 1.05f, 0.62f, -0.3f, 1.1f);
        }
        for (int i = 0; i < 26; i++)
        {
            float a = FxR() * M::Tau, sp = 5 + FxR() * 16;
            Spawn(p.X, p.Y + 0.3f, p.Z, M::Cos(a) * sp, 5 + FxR() * 16, M::Sin(a) * sp,
                1.5f, 0.24f, 0.1f, 0.12f, 0.1f, 0.09f, 1, 9.8f, 0.25f);
        }
        FlashPos = Vector3(p.X, p.Y + 2.2f, p.Z); FlashT = 0.4f;
        Shockwave* ring = &Rings[0];
        for (Shockwave& r : Rings) if (r.T > ring->T) ring = &r;
        ring->T = 0; ring->Pos = Vector3(p.X, p.Y + 0.25f, p.Z); ring->Visible = true;
    }

    void Fx::AddSmoke(Vector3 pos, float scale) { Emitter e; e.Pos = pos; e.Scale = scale; e.Acc = FxR(); emitters.push_back(e); }

    void Fx::Clear() { Count = 0; FlashT = 0; for (Shockwave& r : Rings) { r.Visible = false; r.T = 1; } }

    void Fx::Update(float dt, Vector3 cam, float fov)
    {
        for (Emitter& e : emitters)
        {
            e.Acc += dt * 5;
            while (e.Acc > 1)
            {
                e.Acc -= 1;
                float k = 0.55f + FxR() * 0.25f;
                Spawn(e.Pos.X + (FxR() - 0.5f) * 0.4f, e.Pos.Y, e.Pos.Z + (FxR() - 0.5f) * 0.4f,
                    0.9f + FxR() * 0.5f, 1.5f + FxR() * 0.8f, 0.25f, 9 + FxR() * 4, 0.7f * e.Scale, 7 * e.Scale, k, k * 0.97f, k * 0.93f, 0.34f, -0.05f, 0.12f);
            }
        }
        int n = 0;
        for (int i = 0; i < Count; i++)
        {
            Particle q = P[(size_t)i];
            q.T += dt;
            if (q.T >= q.Life) continue;
            float dr = M::Exp(-q.Drag * dt);
            q.Vx *= dr; q.Vz *= dr; q.Vy = q.Vy * dr - q.Grav * dt;
            q.X += q.Vx * dt; q.Y += q.Vy * dt; q.Z += q.Vz * dt;
            float u = q.T / q.Life;
            q.Alpha = q.A * M::Min(1, u * 8) * (1 - u) * (1 - u);
            q.Size = q.S0 + (q.S1 - q.S0) * M::Sqrt(u);
            P[(size_t)n++] = q;
        }
        Count = n;

        // explosion flash and shockwave
        FlashT = M::Max(0, FlashT - dt);
        for (Shockwave& r : Rings)
        {
            if (!r.Visible) continue;
            r.T += dt / 0.55f;
            if (r.T >= 1) { r.Visible = false; continue; }
            r.Scale = 1 + r.T * 17;
            r.Opacity = 0.55f * (1 - r.T) * (1 - r.T);
        }
        // seeds and pollen on the breeze: a box of motes that stays wrapped around the camera; hidden through the scope, where near ones would fill the glass
        MotesVisible = outdoors && fov > 30;
        for (int i = 0; i < MOTES; i++)
        {
            Vector3 s = Motes[(size_t)i];
            s.X += (0.5f + (float)(i % 7) * 0.05f) * dt; s.Y += M::Sin((float)i * 1.7f + s.X * 0.6f) * 0.12f * dt; s.Z += 0.15f * dt;
            float d = s.X - cam.X; if (d > FxMoteR) s.X -= FxMoteR * 2; else if (d < -FxMoteR) s.X += FxMoteR * 2;
            d = s.Y - cam.Y; if (d > FxMoteR) s.Y -= FxMoteR * 2; else if (d < -FxMoteR) s.Y += FxMoteR * 2;
            d = s.Z - cam.Z; if (d > FxMoteR) s.Z -= FxMoteR * 2; else if (d < -FxMoteR) s.Z += FxMoteR * 2;
            Motes[(size_t)i] = s;
        }
        for (Bird& b : Birds)
        {
            b.A += b.W * dt;
            b.Pos = Vector3(b.Cx + M::Cos(b.A) * b.R, b.H + M::Sin(b.A * 2.3f + b.Ph) * 4, b.Cz + M::Sin(b.A) * b.R * 0.7f);
            b.RotY = -b.A + (b.W > 0 ? M::Pi : 0.0f);
            b.Flap = M::Sin(b.Ph + b.A * 40) * 0.8f;
        }
    }
}

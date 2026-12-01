#include "PaxPlayer.h"
#include "PaxGarrison.h"

namespace pax
{
    namespace
    {
        const float PlayerEye[3] = { 1.7f, 1.08f, 0.42f };
        const float PlayerSway[3] = { 0.0021f, 0.0011f, 0.00042f };
        const float PlayerSpeed[3] = { 4.2f, 2.1f, 0.8f };
        const float PlayerRadius = 0.4f;            // body radius
        const float PlayerSwimY = -1.35f;           // feet height when afloat (water surface is y = 0)
        const float PlayerDeck = 2.7f;              // bridge half-width

        const std::vector<Solid*>& PlayerPiers()
        {
            static std::vector<Solid*> piers;
            if (piers.empty())
            {
                for (int i = 0; i < 5; i++)
                {
                    float z = Config::BRIDGE_Z0 + 8 + (float)i * (Config::BRIDGE_Z1 - Config::BRIDGE_Z0 - 16) / 4;
                    piers.push_back(Solid::Box(Config::BRIDGE_X - 4.8f, Config::BRIDGE_X + 4.8f, z - 1.3f, z + 1.3f));
                }
            }
            return piers;
        }
    }

    Player::Player(const Arena* theArena, const std::vector<Solid*>* theSolids, IAudio* theAudio, const std::vector<Soldier*>* theSoldiers, Pad* thePad, KeyMouse* theKm)
        : solids(theSolids), audio(theAudio), soldiers(theSoldiers), pad(thePad), km(theKm), arena(theArena)
    {
        Pos = Vector3(arena->Spawn.X, arena->Ground(arena->Spawn.X, arena->Spawn.Z), arena->Spawn.Z);
        Yaw = arena->SpawnYaw;
        T = M::Rand() * 100;
    }

    void Player::Collide()
    {
        for (int pass = 0; pass < 2; pass++) if (!Collision::Resolve(Pos, PlayerRadius, *solids)) break;
        for (const Soldier* s : *soldiers)
        {
            if (!s->Alive || M::Abs(s->Pos.Y - Pos.Y) > 1.6f) continue;
            float dx = Pos.X - s->Pos.X, dz = Pos.Z - s->Pos.Z, d = M::Hypot(dx, dz), r = PlayerRadius + 0.32f;
            if (d < r && d > 1e-4f) { Pos.X = s->Pos.X + dx / d * r; Pos.Z = s->Pos.Z + dz / d * r; }
        }
        // bridge: walk on from either bank, parapets keep you on the deck, swim under the arches
        float bx = Config::BRIDGE_X, by = Config::BRIDGE_Y;
        float g = arena->Ground(Pos.X, Pos.Z);
        if (arena->Bridge && Pos.Z > Config::BRIDGE_Z0 && Pos.Z < Config::BRIDGE_Z1 && M::Abs(Pos.X - bx) < PlayerDeck)
        {
            if (!OnBridge)
            {
                if (g > by - 0.6f) OnBridge = true;
                else if (g > 0.4f) Pos.X = bx + (Pos.X < bx ? -1.0f : 1.0f) * (PlayerDeck + 0.01f);     // no headroom under the deck here
            }
        }
        else OnBridge = false;
        if (OnBridge)
        {
            if (g < by + 0.9f) Pos.X = M::Clamp(Pos.X, bx - 2.1f, bx + 2.1f);    // between the parapets
        }
        else if (arena->Bridge && g < by - 0.5f) Collision::Resolve(Pos, PlayerRadius, PlayerPiers());
        // edge of the playable valley
        float X0 = arena->X0, X1 = arena->X1, Z0 = arena->Z0, Z1 = arena->Z1;
        if (Pos.X < X0 || Pos.X > X1 || Pos.Z < Z0 || Pos.Z > Z1)
        {
            Pos.X = M::Clamp(Pos.X, X0, X1); Pos.Z = M::Clamp(Pos.Z, Z0, Z1);
            if (OnEdge) OnEdge();
        }
    }

    void Player::Update(float dt)
    {
        T += dt;
        float lsx = 0, lsy = 0, rsx = 0, rsy = 0;
        if (pad->Connected && Enabled) { pad->Stick(0, lsx, lsy); pad->Stick(1, rsx, rsy); }
        if (Enabled)
        {
            float fovK = Cam.Fov / BASE_FOV;
            // mouse look
            if (km->MouseDX != 0 || km->MouseDY != 0)
            {
                float k = 0.0021f * fovK;
                Yaw -= km->MouseDX * k;
                Pitch = M::Clamp(Pitch - km->MouseDY * k, -1.35f, 1.35f);
            }
            // keyboard look: arrows, easing in from a slow start so taps make fine corrections through the scope
            int lx = (km->IsDown(K::Left) ? 1 : 0) - (km->IsDown(K::Right) ? 1 : 0), ly = (km->IsDown(K::Up) ? 1 : 0) - (km->IsDown(K::Down) ? 1 : 0);
            if (lx != 0 || ly != 0)
            {
                lookT += dt;
                float rate = (0.2f + 0.8f * M::Min(1, lookT / 0.6f)) * 1.7f * fovK * dt;
                Yaw += (float)lx * rate;
                Pitch = M::Clamp(Pitch + (float)ly * rate, -1.35f, 1.35f);
            }
            else lookT = 0;
            // controller look: squared response for fine aim, a turn boost when the stick is held hard over (hip only),
            // slower through the scope and slower again while the reticle is on a target (aim friction)
            float rm = M::Hypot(rsx, rsy);
            if (rm > 0)
            {
                turnT = rm > 0.92f && !Scoped ? turnT + dt : 0;
                float boost = 1 + M::Min(1, turnT / 0.45f) * 0.7f;
                float zoomK = Scoped ? M::Pow(fovK, 0.82f) * 0.8f : 1.0f;
                float rate = 2.5f * rm * boost * zoomK * AimSlow * dt;      // rm twice over: the curve is the stick squared
                Yaw -= rsx * rate;
                Pitch = M::Clamp(Pitch - rsy * rate * 0.72f, -1.35f, 1.35f);
            }
            else turnT = 0;

            float f = (float)((km->IsDown(K::W) ? 1 : 0) - (km->IsDown(K::S) ? 1 : 0)), s = (float)((km->IsDown(K::D) ? 1 : 0) - (km->IsDown(K::A) ? 1 : 0)), analog = 1;
            if (f == 0 && s == 0 && (lsx != 0 || lsy != 0)) { f = -lsy; s = lsx; analog = M::Min(1, M::Hypot(f, s)); }
            // Running: hold LB, or click the left stick and keep pushing forward (the usual shooter layout), or hold
            // Shift. Asking to run from a crouch or from prone stands you up first. Raising the scope ends the run,
            // and with the scope up LB holds your breath instead.
            if (pad->Pressed(Btn::L3)) padSprint = true;
            if (analog < 0.6f || f <= 0 || Aiming) padSprint = false;
            bool wantRun = (km->IsDown(K::Shift) || padSprint || pad->Down(Btn::LB)) && !Scoped && !Aiming && f > 0 && !Swimming;
            if (wantRun && Stance != 0) Stance = 0;
            bool sprint = wantRun && Stance == 0;
            float wet = M::Clamp((Depth - 0.3f) / 1.0f);                     // wading slows you, swimming more so
            float sp = PlayerSpeed[Stance] * (sprint && wet == 0 ? 1.6f : 1.0f) * (Scoped ? 0.35f : 1.0f) * (1 - 0.58f * wet) * analog;
            float l = M::Hypot(f, s);
            if (l > 0)
            {
                f /= l; s /= l;
                float sy = M::Sin(Yaw), cy = M::Cos(Yaw);
                Pos.X += (-sy * f + cy * s) * sp * dt;
                Pos.Z += (-cy * f - sy * s) * sp * dt;
                Bob += sp * dt * 1.9f;
                stepAcc += sp * dt;
                if (stepAcc > 2.2f) { stepAcc = 0; if (!Swimming) audio->Step(); }
            }
            MoveAmt += ((l > 0 ? sp / 4.2f : 0.0f) - MoveAmt) * M::Min(1, dt * 8);
            Sprinting = sprint && wet == 0 && l > 0;
            Collide();
            // breath
            Holding = Scoped && (km->IsDown(K::Shift) || pad->Down(Btn::LB)) && Exhausted <= 0 && Breath > 0;
            if (Holding)
            {
                Breath -= dt / 6.5f;
                beatT -= dt;
                if (beatT <= 0) { beatT = 0.85f; audio->Heartbeat(); if (OnHeartbeat) OnHeartbeat(); }
                if (Breath <= 0) { Breath = 0; Exhausted = 3.2f; }
            }
            else { Breath = M::Min(1, Breath + dt / 5); beatT = 0; }
            Exhausted = M::Max(0, Exhausted - dt);
        }
        else MoveAmt *= 0.9f;

        // footing: ground, bridge deck, or afloat in the river
        float g = arena->Ground(Pos.X, Pos.Z);
        Depth = OnBridge || !arena->Water ? 0.0f : M::Max(0, -g);
        Swimming = arena->Water && !OnBridge && g < PlayerSwimY;
        if (Swimming) Stance = 0;
        float footY = OnBridge ? M::Max(g, Config::BRIDGE_Y) : arena->Water ? M::Max(g, PlayerSwimY) : g;
        float dy = footY - Pos.Y;
        Pos.Y = M::Abs(dy) > 1.5f ? footY : Pos.Y + dy * M::Min(1, dt * 16);
        Eye += (PlayerEye[Stance] - Eye) * M::Min(1, dt * 7);
        float bobY = M::Sin(Bob * 2) * 0.035f * MoveAmt + (Swimming ? M::Sin(T * 1.7f) * 0.05f : 0.0f);
        float bobX = M::Cos(Bob) * 0.02f * MoveAmt;

        // scope sway: slow figure-eight plus tremor, calmer when crouched or prone or holding breath
        float amp = PlayerSway[Stance] * (Scoped ? 1.0f : 0.25f) * (1 + MoveAmt * 4);
        if (Holding) amp *= 0.12f; else if (Exhausted > 0) amp *= 2.6f;
        if (AlwaysSteady) amp *= 0.03f;
        float t = T;
        float tx = (M::Sin(t * 0.9f) + 0.5f * M::Sin(t * 2.3f + 1.7f) + 0.18f * M::Sin(t * 7.1f)) * amp;
        float ty = (M::Sin(t * 1.3f + 0.6f) * M::Cos(t * 0.45f) + 0.4f * M::Sin(t * 2.9f) + 0.18f * M::Sin(t * 6.3f + 2.0f)) * amp;
        swayX += (tx - swayX) * M::Min(1, dt * 10);
        swayY += (ty - swayY) * M::Min(1, dt * 10);

        Kick *= M::Exp(-dt * 5.5f); KickYaw *= M::Exp(-dt * 5.5f);
        Shake *= M::Exp(-dt * 4.5f);
        float shx = Shake * M::Sin(T * 61) * 0.02f, shy = Shake * M::Sin(T * 47 + 1.3f) * 0.02f;
        Cam.SetEuler(Vector3(Pos.X, Pos.Y + Eye + bobY, Pos.Z), Pitch + swayY + Kick + shy, Yaw + swayX + KickYaw + bobX * 0.2f + shx, shx * 0.5f);
    }
}

#include "PaxGameSim.h"
#include "PaxLevelOne.h"
#include "PaxTerrain.h"
#include "PaxTextures.h"
#include "PaxVegetation.h"
#include <cstdio>

namespace pax
{
    namespace
    {
        const float SimBlast = 8.5f;

        std::string SimOneDecimal(float v)
        {
            char buf[32];
            snprintf(buf, sizeof(buf), "%.1f", (double)v);
            return std::string(buf);
        }
    }

    // ---- World ---------------------------------------------------------------------------------------------------
    World* World::Build(const std::function<void(float, const std::string&)>& progress, bool textures, int grassCount)
    {
        World* w = new World();
        progress(0.03f, "Quarrying castle stone\xE2\x80\xA6");
        if (textures) w->Tex = Textures::Make([&progress](float p) { progress(0.03f + p * 0.27f, "Quarrying castle stone\xE2\x80\xA6"); });
        progress(0.3f, "Growing summer grass along the river\xE2\x80\xA6");
        w->Terrain = pax::Terrain::Build();
        progress(0.5f, "Raising Burg Adlerstein and the enrichment works\xE2\x80\xA6");
        w->Castle = Castle::Build(); w->Site = w->Castle;
        w->Works = Works::Build();
        w->Colliders = new class Colliders(w->Castle, Castle::ColliderKeys());
        progress(0.65f, "Leafing the birch and pine\xE2\x80\xA6");
        w->Veg = Vegetation::Build(grassCount);
        progress(0.85f, "Posting the garrison\xE2\x80\xA6");
        w->SoldierParts = new SoldierPartSet(Soldier::BuildParts());
        w->Rifle = new Geo(Weapon::BuildRifle()); w->Bolt = new Geo(Weapon::BuildBolt());
        w->Solids.insert(w->Solids.end(), w->Castle->Solids.begin(), w->Castle->Solids.end());
        w->Solids.insert(w->Solids.end(), w->Veg->Obstacles.begin(), w->Veg->Obstacles.end());
        const float EDGE = 14;
        struct Arena* a = new struct Arena();
        a->Ground = [](float x, float z) { return pax::Terrain::GroundAt(x, z); }; a->Water = true; a->Bridge = true;
        a->X0 = Config::INNER_X0 + EDGE; a->X1 = Config::INNER_X0 + Config::INNER_SIZE - EDGE; a->Z0 = Config::INNER_Z0 + EDGE; a->Z1 = Config::INNER_Z0 + Config::INNER_SIZE - EDGE;
        a->Spawn = Vector3(Config::SPAWN_X, 0, Config::SPAWN_Z); a->SpawnYaw = M::Atan2(Config::SPAWN_X, Config::SPAWN_Z); a->EdgeHint = "Edge of the valley. The castle lies behind you";
        w->Arena = a;
        w->Wind = Config::WIND; w->Outdoor = LightRig::Outdoor(); w->Indoor = w->Outdoor; w->Intro = IntroScript::LevelZero();
        progress(0.95f, "Polishing the lens\xE2\x80\xA6");
        return w;
    }

    World* World::BuildLevelOne(World* shared)
    {
        World* w = new World();
        w->Level = 1; w->Tex = shared->Tex; w->SoldierParts = shared->SoldierParts; w->Rifle = shared->Rifle; w->Bolt = shared->Bolt;
        w->Facility = Facility::Build(); w->Site = w->Facility;
        w->Terrain.push_back(w->Facility->Mountain);
        w->Colliders = new class Colliders(w->Facility, Facility::Keys());
        w->Solids.insert(w->Solids.end(), w->Facility->Solids.begin(), w->Facility->Solids.end());
        w->Arena = Facility::MakeArena();
        w->Wind = Vector3::Zero(); w->Indoor = Facility::Indoor(); w->Intro = IntroScript::LevelOne();
        // the tunnel comes out on the east face of the mountain: a morning sun, so that face is in the light
        w->Outdoor = LightRig::Outdoor();
        w->Outdoor.SunDir = Vector3::Normalize(Vector3(0.62f, 0.6f, 0.3f)); w->Outdoor.BounceFrom = Vector3::Normalize(Vector3(-0.6f, -0.4f, -0.3f));
        return w;
    }

    // ---- GameSim -------------------------------------------------------------------------------------------------
    GameSim::~GameSim() {}

    GameSim::GameSim(class World* world, IAudio* audio, class Pad* pad, KeyMouse* km, class Hud* hud)
    {
        World = world; Audio = audio; Pad = pad; Km = km; Hud = hud;
        KillCam.Fov = 48; KillCam.Near = 0.05f;
        world->Site->Reset();
        Colliders = world->Colliders;
        if (world->Level == 0) ownGarrison = std::make_unique<class Garrison>(world->Castle);
        else { ownGarrison = std::make_unique<class Garrison>(); world->Facility->Post(ownGarrison.get()); }
        Garrison = ownGarrison.get();
        ownFx = std::make_unique<class Fx>(world->Level == 0); Fx = ownFx.get();
        for (size_t i = 0; i < world->Site->Smoke.size(); i++) Fx->AddSmoke(world->Site->Smoke[i], i < 2 ? 1.0f : 1.5f);
        ownPlayer = std::make_unique<class Player>(world->Arena, &world->Solids, audio, &Garrison->Soldiers, pad, km); Player = ownPlayer.get();
        if (world->Level == 0) ownMission = std::make_unique<Capture>(world->Castle, Player, Garrison, hud, audio, pad);
        else
        {
            std::unique_ptr<Sabotage> sab = std::make_unique<Sabotage>(world->Facility, Player, Garrison, hud, audio, pad);
            // the device goes off: fire and smoke out of the tunnel mouth, and the mountain shakes
            sab->Detonated = [this]()
            {
                Vector3 mouth(Facility::MouthX - 1, Facility::FY + 14.5f, Facility::TunnelZ);
                Fx->Explosion(mouth); Audio->Explosion(0.3f, 60);
                Fx->AddSmoke(mouth, 3); Fx->AddSmoke(mouth + Vector3(2, 1.5f, 0), 2.4f);
                Pad->Rumble(1, 0.8f, 0.5f, 0.5f, 1600, 0, true); Pad->Rumble(0.6f, 0, 0, 0, 1300, 900, true);
                Player->Shake = 1.6f;
            };
            ownMission = std::move(sab);
        }
        Mission = ownMission.get();
        ownWeapon = std::make_unique<class Weapon>(this, Player); Weapon = ownWeapon.get();
        Hud->Level = world->Level; Hud->Intro = world->Intro;
        Hud->Total = Garrison->Total;

        Garrison->OnAlarm = [this]()
        {
            Alarms++; Audio->Horn();
            Hud->Feed("<b>ALARM</b> the siren sounds. The garrison is running.", "warn");
            Pad->Rumble(0.35f, 0, 0, 0, 500, 0, true); Pad->Rumble(0.35f, 0, 0, 0, 500, 700, true);
        };
        // ---- haptics: what the controller feels ----
        Weapon->OnFire = [this](bool explosive)
        {
            if (explosive) { Pad->Rumble(1, 0.5f, 0, 0.9f, 300, 0, true); return; }
            Pad->Rumble(0, 0, 0, 1, 70);                                    // the trigger breaks
            Pad->Rumble(0.95f, 0.75f, 0, 0, 210, 0, true);                  // recoil
            Pad->Rumble(0, 0.28f, 0, 0, 35, 520); Pad->Rumble(0, 0.34f, 0, 0, 35, 930);   // bolt back, bolt home
        };
        Weapon->OnDry = [this]() { Pad->Rumble(0, 0, 0, 0.3f, 35); };
        Player->OnHeartbeat = [this]() { Pad->Rumble(0.22f, 0, 0, 0, 70); Pad->Rumble(0.15f, 0, 0, 0, 70, 170); };
        Player->OnEdge = [this]() { if (edgeT <= 0) { edgeT = 6; Hud->Hint(World->Arena->EdgeHint, 3000); } };
        Mission->Update(0);         // puts every prop in its place before the first frame is drawn
        SetTitleCamera();
    }

    void GameSim::OnKill(const HitResult& r)
    {
        Hud->Hitmarker(r.Head);
        std::string who = r.Soldier->Officer ? "Officer" : "Soldier";
        Pad->Rumble(0, r.Head ? 0.7f : 0.4f, r.Head ? 0.5f : 0.0f, 0, r.Head ? 110.0f : 60.0f);
        Hud->Feed(who + " down <em>" + std::to_string((int)M::Round((double)r.Dist)) + " m</em>" + (r.Head ? " <b>HEADSHOT</b>" : ""), r.Head ? "head" : "");
    }

    void GameSim::Explode(Vector3 at, float dist, float delay)
    {
        Fx->Explosion(at); Audio->Explosion(delay, dist);
        float k = M::Clamp(1.1f - dist / 420, 0.22f, 1);
        Pad->Rumble(k, k * 0.7f, k * 0.4f, k * 0.4f, 380 + 520 * k, delay * 1000, true);
        Player->Shake = M::Max(Player->Shake, M::Clamp(1.6f - dist / 45, 0, 1.6f));
        int kills = 0;
        for (Soldier* s : Garrison->Soldiers)
        {
            if (!s->Alive) continue;
            Vector3 v = s->Pos; v.Y += 0.9f;
            if (Vector3::Distance(v, at) > SimBlast) continue;
            v -= at; v.Y = M::Abs(v.Y) + 1.5f; v.Normalize();
            Garrison->Kill(s, v, false);
            kills++; Weapon->Hits++; Weapon->Longest = M::Max(Weapon->Longest, dist);
        }
        Garrison->AlertAround(at, 70, 25, 40);
        Mission->Blast(at);
        if (kills > 0) { Hud->Hitmarker(false); Hud->Feed("Blast <em>" + std::to_string((int)M::Round((double)dist)) + " m</em> <b>" + std::to_string(kills) + " DOWN</b>", "head"); }
    }

    void GameSim::Reload()
    {
        bool busy = Weapon->ReloadT > 0;
        Weapon->Reload();
        if (!busy && Weapon->ReloadT > 0) for (float d : { 250.0f, 1050.0f, 1850.0f, 2450.0f }) Pad->Rumble(0, 0.3f, 0.15f, 0, 40, d);
    }

    // Laser rangefinder: distance along the line of sight to the ground, the masonry or a soldier.
    float GameSim::Measure()
    {
        const Camera& cam = Player->Cam; Vector3 dir = cam.Forward(), o = cam.Pos();
        float best = 0;
        for (float d = 4; d < 1800; d += 4)
        {
            Vector3 v = o + dir * d;
            float gy = World->Arena->Ground(v.X, v.Z);
            if (v.Y < (World->Arena->Water ? M::Max(0, gy) : gy)) { best = d - 2; break; }
        }
        float hd; Vector3 hn; bool wood;
        if (Colliders->Raycast(o, dir, best > 0 ? best : 1800.0f, hd, hn, wood)) best = hd;
        float reach = best > 0 ? best : 1800.0f;
        Vector3 end = o + dir * reach;
        for (const Soldier* s : Garrison->Soldiers)
        {
            SoldierHit h = s->HitTest(o, end);
            if (h.Hit) { float d = h.T * reach; if (best == 0 || d < best) best = d; }
        }
        return best;
    }

    void GameSim::StartKillCam(const std::shared_ptr<Bullet>& b, const std::shared_ptr<Predicted>& hit)
    {
        KcActive = true; kcBullet = b; kcPhase = 0; kcT = 0; kcHit = hit; b->Cam = true;
        Hud->Cine = true;
    }

    void GameSim::EndKillCam()
    {
        KcActive = false; kcCooldown = 1;
        if (kcBullet != nullptr) kcBullet->Cam = false;     // the round flies on at full speed; it is retired once it lands
        kcBullet = nullptr; timeScale = 1; Hud->Cine = false;
    }

    void GameSim::TryFire()
    {
        std::shared_ptr<Bullet> b = Weapon->Fire();
        if (b == nullptr) return;
        if (kcCooldown > 0) return;
        std::shared_ptr<Predicted> hit = Weapon->Predict(b.get());
        if (hit == nullptr) return;
        float dist = Vector3::Distance(hit->Point, Player->Cam.Pos()); bool last = Garrison->AliveCount() == 1;
        if (dist > 90 && (AlwaysKillCam || last || (hit->Head && M::Rand() < 0.65f) || M::Rand() < 0.22f)) StartKillCam(b, hit);
    }

    void GameSim::Trigger()
    {
        if (KcActive) { if (kcT > 0.4f) EndKillCam(); return; }
        if (Player->Swimming) { Hud->Hint("You cannot shoot while swimming", 1800); return; }
        TryFire();
    }

    void GameSim::TriggerExplosive()
    {
        if (KcActive) return;
        if (Player->Swimming) { Hud->Hint("You cannot shoot while swimming", 1800); return; }
        if (Weapon->Charges == 0 && Weapon->Cool <= 0) Hud->Hint("No explosive charges left", 1600);
        Weapon->FireExplosive();
    }

    void GameSim::UseDoor() { if (!KcActive && Mission->Use()) Pad->Rumble(0.35f, 0, 0, 0, 160, 0, true); }

    // Controller. LT scope, RT fire, RB explosive, LB run (hold breath when scoped), X reload, A use / skip,
    // B crouch, R3 prone, D-pad zoom and zero, L3 sprint, View controls, Menu pause.
    void GameSim::PadInput()
    {
        if (!Pad->Connected) return;
        bool a = Pad->Pressed(Btn::A), menu = Pad->Pressed(Btn::MENU);
        bool rt = Pad->Value(Btn::RT) > 0.5f, rtEdge = rt && !rtHeld;
        rtHeld = rt;
        if (Over) { if (a || menu) Continue(); return; }
        if (Intro) { if ((a || menu || rtEdge) && IntroT > 0.5f) EndIntro(); return; }
        if (!Player->Enabled)            // title or pause screen
        {
            if (CanSwitchLevels && (Pad->Pressed(Btn::LEFT) || Pad->Pressed(Btn::RIGHT))) { LevelRequest = 1 - World->Level; return; }
            if ((a || menu) && Hud->Ready) Begin(true);
            return;
        }
        if (menu) { SetPlaying(false); return; }
        if (Pad->Pressed(Btn::VIEW)) Hud->ToggleKeys();
        if (KcActive) { if (a || rtEdge) Trigger(); return; }
        float lt = Pad->Value(Btn::LT);
        if (lt > 0.4f && !ltHeld) { ltHeld = true; Weapon->WantAds = true; Pad->Rumble(0, 0, 0.25f, 0, 30); }
        else if (lt < 0.2f && ltHeld) { ltHeld = false; Weapon->WantAds = false; }
        if (rtEdge) Trigger();
        if (Pad->Pressed(Btn::RB)) TriggerExplosive();
        if (Pad->Pressed(Btn::X)) Reload();
        if (a) UseDoor();
        if (Pad->Pressed(Btn::B)) Player->ToggleStance(1);
        if (Pad->Pressed(Btn::R3)) Player->ToggleStance(2);
        if (Pad->Pressed(Btn::UP)) Weapon->CycleZoom(1);
        if (Pad->Pressed(Btn::DOWN)) Weapon->CycleZoom(-1);
        if (Pad->Pressed(Btn::RIGHT)) Weapon->CycleZero(1);
        if (Pad->Pressed(Btn::LEFT)) Weapon->CycleZero(-1);
        if (Pad->Pressed(Btn::Y)) Weapon->ZoomI = (Weapon->ZoomI + 1) % Weapon::ZOOM_COUNT;
    }

    void GameSim::KeyInput()
    {
        if (Km->AnyInput) Pad->Active = false;
        bool go = Km->Pressed(K::Enter) || Km->Pressed(K::Space) || Km->LeftHit;
        if (Over) { if (go) Continue(); return; }
        if (Intro) { if ((go || Km->Pressed(K::Escape)) && IntroT > 0.5f) EndIntro(); return; }
        if (!Player->Enabled)
        {
            if (CanSwitchLevels && (Km->Pressed(K::Left) || Km->Pressed(K::Right))) { LevelRequest = 1 - World->Level; return; }
            if (go && Hud->Ready) Begin(false);
            return;
        }
        if (Km->Pressed(K::Escape)) { SetPlaying(false); return; }
        if (Km->Pressed(K::C)) Player->ToggleStance(1);
        if (Km->Pressed(K::Z)) Player->ToggleStance(2);
        if (Km->Pressed(K::R)) Reload();
        if (Km->Pressed(K::BracketR) || Km->Pressed(K::E)) Weapon->CycleZero(1);
        if (Km->Pressed(K::BracketL) || Km->Pressed(K::Q)) Weapon->CycleZero(-1);
        if (Km->Pressed(K::F) && !KcActive) Weapon->WantAds = !Weapon->WantAds;
        if (Km->RightHit && !KcActive) Weapon->WantAds = true;
        if (Km->RightReleased) Weapon->WantAds = false;
        if (Km->Pressed(K::Space) || Km->Pressed(K::Enter) || Km->Pressed(K::X) || Km->LeftHit) Trigger();
        if (Km->Pressed(K::G) || Km->MiddleHit) TriggerExplosive();
        if (Km->Pressed(K::Plus)) Weapon->CycleZoom(1);
        if (Km->Pressed(K::Minus)) Weapon->CycleZoom(-1);
        if (Km->Wheel != 0 && Weapon->Ads > 0.5f) Weapon->CycleZoom(Km->Wheel > 0 ? 1 : -1);
        if (Km->Pressed(K::H)) Hud->ToggleKeys();
        if (Km->Pressed(K::O)) UseDoor();
    }

    // Aim friction: the right stick slows while the reticle is on or beside a defender, which makes a
    // 400 m shot with a thumbstick fair.
    void GameSim::AimFriction()
    {
        float slow = 1;
        if (Pad->Active)
        {
            Vector3 dir = Player->Cam.Forward(), o = Player->Cam.Pos();
            for (const Soldier* s : Garrison->Soldiers)
            {
                if (!s->Alive) continue;
                Vector3 v = s->Pos; v.Y += 1.1f; v -= o;
                float along = Vector3::Dot(v, dir);
                if (along < 3) continue;
                float off = M::Sqrt(M::Max(0, v.LengthSquared() - along * along));
                if (off < 0.5f) { slow = 0.4f; break; }
                if (off < 1.1f) slow = M::Min(slow, 0.62f);
            }
        }
        Player->AimSlow = slow;
    }

    // Sentries notice a rifleman who walks up to them: closer if you crouch or crawl, and only with a clear line past the masonry.
    void GameSim::Watch()
    {
        float R = (Player->Stance == 0 ? 45.0f : Player->Stance == 1 ? 28.0f : 13.0f) * (Player->Swimming ? 0.5f : 1.0f);
        bool seen = false;
        Vector3 eye = Player->Cam.Pos();
        for (const Soldier* s : Garrison->Soldiers)
        {
            if (!s->Alive) continue;
            Vector3 head = s->Pos; head.Y += 1.67f;
            float d = Vector3::Distance(head, eye);
            if (d > R) continue;
            if (!Colliders->Blocked(head, eye, 0.3f)) { seen = true; break; }
        }
        if (seen)
        {
            Garrison->AlertAround(Player->Pos, R + 25, 12, 14);
            if (!spotted) { Hud->Feed("<b>SPOTTED</b> a sentry has seen you", "warn"); Pad->Rumble(0.4f, 0.2f, 0, 0, 180, 0, true); }
        }
        spotted = seen;
    }

    // From the end screen: on to Level One after winning Level Zero, otherwise the same level again.
    void GameSim::Continue() { if (Win && World->Level == 0) LevelRequest = 1; else RestartRequested = true; }

    void GameSim::SetPlaying(bool on)
    {
        if (Over) return;
        Player->Enabled = on;
        Hud->ShowMenu(!on, Started);
        if (!on) { Weapon->WantAds = false; ltHeld = false; Pad->Stop(); }
    }

    void GameSim::Begin(bool viaPad)
    {
        padMode = viaPad;
        if (!Started && ShowIntro && !Intro) { StartIntro(); return; }
        SetPlaying(true);
        if (!Started) { Started = true; hintDelay = 1.2f; }
    }

    // ---- the intro: title and briefing cards over a few camera moves ----
    void GameSim::StartIntro()
    {
        Intro = true; IntroT = 0; ShowIntro = false; introVoiced = -1;
        Hud->ShowMenu(false, false); Hud->Cine = true; Hud->IntroOn = true; Hud->IntroT = 0;
    }

    void GameSim::EndIntro()
    {
        if (!Intro) return;
        Intro = false; Hud->Cine = false; Hud->IntroOn = false;
        Audio->StopVoice();
        Begin(padMode);
    }

    void GameSim::SetIntroCamera()
    {
        const std::vector<float>& cuts = World->Intro->Cuts; const std::vector<std::array<float, 12>>& shots = World->Intro->Shots;
        size_t i = 0;
        while (i < shots.size() - 1 && IntroT >= cuts[i + 1]) i++;
        const std::array<float, 12>& s = shots[i];
        float k = M::Smoothstep(0, 1, (IntroT - cuts[i]) / (cuts[i + 1] - cuts[i]));
        Vector3 pos = Vector3::Lerp(Vector3(s[0], s[1], s[2]), Vector3(s[6], s[7], s[8]), k);
        Vector3 look = Vector3::Lerp(Vector3(s[3], s[4], s[5]), Vector3(s[9], s[10], s[11]), k);
        pos.Y = M::Max(pos.Y, World->Arena->Ground(pos.X, pos.Z) + 1.2f);
        Player->Cam.LookAt(pos, look);
        Player->Cam.Fov = 52; Player->Cam.Near = 0.5f;
    }

    void GameSim::SetTitleCamera()
    {
        Vector3 pos, look;
        Mission->TitleCamera(titleT, pos, look);
        Player->Cam.LookAt(pos, look);
        Player->Cam.Fov = Player::BASE_FOV; Player->Cam.Near = 0.25f;
    }

    void GameSim::Frame(float dtReal)
    {
        PadInput(); Pad->Update(dtReal);
        KeyInput();
        Hud->IsPad = Pad->Active || Console; Hud->LevelSelect = CanSwitchLevels;
        bool paused = Paused();

        // kill-cam time dilation
        if (KcActive)
        {
            kcT += dtReal;
            Bullet* b = kcBullet.get(); Vector3 up = Vector3::Up();
            if (kcPhase == 0)
            {
                float d = Vector3::Distance(b->Pos, kcHit->Point);
                timeScale = d > 28 ? 0.1f : 0.018f;
                if (b->Done) { kcPhase = 1; kcT = 0; kcFrom = KillCam.Pos(); kcLook = b->Pos; }
                else
                {
                    Vector3 v1 = Vector3::Normalize(b->Vel), v2 = Vector3::Normalize(Vector3::Cross(v1, up));
                    float orbit = kcT * 0.35f + 0.5f;
                    Vector3 pos = b->Pos - v1 * 1.25f + v2 * (M::Sin(orbit) * 0.42f) + up * (0.1f + M::Cos(orbit) * 0.12f);
                    KillCam.LookAt(pos, b->Pos + v1 * 4);
                }
            }
            else
            {
                timeScale = 0.22f;
                Vector3 v1 = kcFrom - kcLook;
                if (v1.LengthSquared() < 1e-6f) v1 = Vector3::Backward();
                v1.Normalize();
                Vector3 v2 = Vector3::Cross(v1, up);
                if (v2.LengthSquared() < 1e-6f) v2 = Vector3::Right();
                v2.Normalize();
                Vector3 pos = kcFrom + v2 * (kcT * 0.5f) - v1 * (kcT * 0.35f);
                pos.Y += kcT * 0.12f;
                KillCam.LookAt(pos, Vector3(kcLook.X, kcLook.Y - 0.3f, kcLook.Z));
                if (kcT > 2.1f) EndKillCam();
            }
        }
        kcCooldown = M::Max(0, kcCooldown - dtReal);

        float dt = paused ? 0.0f : dtReal * timeScale;
        GameTime += dt;
        Clock += paused ? 0.0f : dtReal * M::Max(timeScale, 0.25f);

        if (!paused)
        {
            if (!KcActive && Started) { AimFriction(); Player->Aiming = Weapon->WantAds; Player->Update(dtReal); }
            if (Player->Swimming) Weapon->WantAds = false;
            if (!KcActive && Started) Mission->Update(dtReal);
            if (Mission->Done && endT < 0 && !Over) { endT = Mission->EndDelay; Win = true; }
            if (World->Veg != nullptr) World->Veg->Grass->Update(Player->Pos.X, Player->Pos.Z);
            edgeT -= dtReal; spotT -= dt;
            if (spotT <= 0 && Started && !Over && !KcActive) { spotT = 0.5f; Watch(); }
            Weapon->Update(dtReal, dt, !KcActive && Started);
            Garrison->Update(dt, GameTime);
            if (Started && !Over) Time += dt;
        }
        Camera& cam = ActiveCam();
        Fx->Update(dt, cam.Pos(), cam.Fov);

        // rangefinder
        bool scoped = Weapon->Scoped() && !KcActive;
        rangeT -= dtReal;
        if (scoped && rangeT <= 0) { rangeT = 0.12f; range = Measure(); }

        // HUD
        if (Started)
        {
            Hud->Kills = Garrison->Total - Garrison->AliveCount(); Hud->Total = Garrison->Total;
            Hud->Alert = Garrison->AlertLevel; Hud->Alarm = Garrison->Alarm;
            Hud->Mag = Weapon->Mag; Hud->Reserve = Weapon->Reserve; Hud->Charges = Weapon->Charges;
            Hud->Stance = Player->Stance;
            Hud->Status = Weapon->ReloadT > 0 ? "RELOADING" : Weapon->Mag == 0 ? (Weapon->Reserve > 0 ? (Hud->IsPad ? "PRESS X TO RELOAD" : "PRESS R TO RELOAD") : "NO AMMUNITION") : "";
            Hud->Crosshair = Weapon->Ads < 0.3f && !KcActive;
            Hud->ScopeOn = scoped;
            if (scoped)
            {
                float cross = Vector3::Dot(World->Wind, Player->Cam.Right());
                Hud->Wind = std::string(cross > 0.15f ? "> " : cross < -0.15f ? "< " : "\xC2\xB7 ") + SimOneDecimal(World->Wind.Length() * 5) + " m/s";
                Hud->Range = range; Hud->Zero = Weapon->Zero(); Hud->Zoom = Weapon->Zoom(); Hud->Breath = Player->Breath; Hud->Exhausted = Player->Exhausted > 0;
            }
            if (hintDelay > 0)
            {
                hintDelay -= dtReal;
                if (hintDelay <= 0)
                    Hud->Hint(World->Level == 1 ? (Hud->IsPad ? "A picks up, puts down and turns things \xC2\xB7 View shows all controls" : "O picks up, puts down and turns things \xC2\xB7 H shows all controls")
                        : Hud->IsPad ? "LT scope \xC2\xB7 RT fire \xC2\xB7 RB explosive \xC2\xB7 View shows all controls" : "Right mouse scope \xC2\xB7 Left mouse fire \xC2\xB7 G explosive \xC2\xB7 H shows all controls", 9000);
            }
            if (endT > 0 && !KcActive)
            {
                endT -= dtReal;
                if (endT <= 0)
                {
                    Over = true; Player->Enabled = false; Pad->Stop();
                    EndStats st;
                    st.Kills = Garrison->Total - Garrison->AliveCount(); st.Total = Garrison->Total; st.Shots = Weapon->Shots; st.Hits = Weapon->Hits; st.Heads = Weapon->Heads;
                    st.Longest = Weapon->Longest; st.Time = Time; st.Alarms = Alarms; st.Charges = 8 - Weapon->Charges;
                    Hud->End(Win, st);
                }
            }
        }
        else
        {
            if (Intro)
            {
                IntroT += dtReal; Hud->IntroT = IntroT;
                if (IntroT >= World->Intro->Length) EndIntro();
                else
                {
                    SetIntroCamera();
                    // the narration for a card starts a moment after the card appears
                    int card = World->Intro->IndexAt(IntroT - IntroScript::VoiceDelay);
                    if (card >= 0 && card != introVoiced) { introVoiced = card; if (World->Intro->Voiced) Audio->Voice(card); }
                }
            }
            else
            {
                // title screen: slow establishing drift over the valley
                titleT += dtReal;
                SetTitleCamera();
            }
        }

        GradeScope = KcActive ? 0.0f : M::Smoothstep(0.7f, 0.9f, Weapon->Ads);
        GradeFlash = Weapon->ScopeFlash * (Weapon->Scoped() ? 0.5f : 0.12f);
        Hud->Update(dtReal);
    }
}

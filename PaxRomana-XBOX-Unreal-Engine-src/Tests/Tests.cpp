// Headless checks of the game rules: no window, no audio, no controller. Drives the same GameSim the game runs,
// through the same controller and keyboard state the platform layer fills in.
// Ported from tests/Tests.cs of the C# edition: the same sections and the same checks, in the same order.
//
//     ./run.sh                 (builds the game core and this file, then runs it)
//     build/tests [voice folder]
//
// This is an ordinary console program, not part of the game core: it may print and read files.
#include "../Source/PaxRomana/Sim/PaxGameSim.h"
#include "../Source/PaxRomana/Sim/PaxLevelOne.h"
#include "../Source/PaxRomana/Sim/PaxTerrain.h"
#include "../Source/PaxRomana/Sim/PaxVegetation.h"
#include "../Source/PaxRomana/Sim/PaxAudio.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

using namespace pax;

namespace
{
    int failures = 0;
    const float DT = 1.0f / 60;

    // Where the voice clips are if no folder is given on the command line, relative to the Tests folder: the ones
    // this edition ships.
    const char* const DefaultVoiceDir = "../Content/Voice";

    void Check(bool ok, const std::string& what)
    {
        printf("%s%s\n", ok ? "  ok    " : "  FAIL  ", what.c_str());
        if (!ok) failures++;
    }

    // A number as the C# prints it with ToString("0.0"): .NET first takes a float to 7 significant digits and then
    // rounds halves away from zero, where printf rounds the exact binary value. The two differ only on a tie.
    std::string F(float v, int decimals)
    {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.6e", (double)v);
        double seven = std::strtod(buf, nullptr), scale = std::pow(10.0, (double)decimals);
        double r = std::floor(std::fabs(seven) * scale + 0.5) / scale;
        snprintf(buf, sizeof(buf), "%.*f", decimals, std::signbit(v) ? -r : r);
        return std::string(buf);
    }
    std::string I(long long v) { return std::to_string(v); }
    std::string PadRight(const std::string& s, size_t n) { return s.size() >= n ? s : s + std::string(n - s.size(), ' '); }
    std::string PadLeft(const std::string& s, size_t n) { return s.size() >= n ? s : std::string(n - s.size(), ' ') + s; }
    bool StartsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

    struct Stopwatch
    {
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        void Restart() { t0 = std::chrono::steady_clock::now(); }
        long long ElapsedMilliseconds() const { return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); }
    };

    // The C# makes a GameSim with a new Pad, KeyMouse and Hud each time and lets the old ones go. Here the caller
    // owns those three, so they are kept next to the GameSim they belong to.
    std::unique_ptr<GameSim> simOwner; std::unique_ptr<Pad> padOwner; std::unique_ptr<KeyMouse> kmOwner; std::unique_ptr<Hud> hudOwner;
    GameSim* sim = nullptr; float axes[4] = {}, btn[16] = {};

    void NewSim(World* world, IAudio* audio)
    {
        std::unique_ptr<Pad> pad = std::make_unique<Pad>(); std::unique_ptr<KeyMouse> km = std::make_unique<KeyMouse>(); std::unique_ptr<Hud> hud = std::make_unique<Hud>();
        // the new one is made while the old one still exists, as in the C#
        std::unique_ptr<GameSim> next = std::make_unique<GameSim>(world, audio, pad.get(), km.get(), hud.get());
        simOwner = std::move(next); padOwner = std::move(pad); kmOwner = std::move(km); hudOwner = std::move(hud);
        sim = simOwner.get();
    }

    void Tick(int n = 1)
    {
        for (int i = 0; i < n; i++) { sim->Pad->SetState(true, axes, btn); sim->Frame(DT); std::fill(std::begin(sim->Km->Hit), std::end(sim->Km->Hit), false); }
    }
    void Release() { std::fill(std::begin(axes), std::end(axes), 0.0f); std::fill(std::begin(btn), std::end(btn), 0.0f); }
    void Press(int b) { btn[b] = 1; Tick(); btn[b] = 0; Tick(); }

    void AimAt(Vector3 target)
    {
        Vector3 eye = sim->Player->Pos + Vector3(0, 1.7f, 0), d = target - eye;
        sim->Player->Yaw = M::Atan2(-d.X, -d.Z);
        sim->Player->Pitch = M::Atan2(d.Y, M::Hypot(d.X, d.Z));
    }

    void Go(float x, float z, const std::string& label, float maxT = 30)
    {
        float t = 0;
        while (t < maxT && M::Hypot(x - sim->Player->Pos.X, z - sim->Player->Pos.Z) > 0.4f)
        {
            sim->Player->Yaw = M::Atan2(-(x - sim->Player->Pos.X), -(z - sim->Player->Pos.Z));
            sim->Km->Down[(int)K::W] = true; Tick(); t += DT;
        }
        sim->Km->Down[(int)K::W] = false;
        float d = M::Hypot(x - sim->Player->Pos.X, z - sim->Player->Pos.Z);
        Check(d < 0.6f, label + " -> (" + F(sim->Player->Pos.X, 1) + ", " + F(sim->Player->Pos.Z, 1) + ")");
    }

    float Get(Vector3 p, int axis) { return axis == 0 ? p.X : axis == 1 ? p.Y : p.Z; }

    // Looks for flicker in a level's masonry: two box faces that lie in the same plane, face the same way and
    // overlap, where that patch is not buried inside a third box. The graphics card cannot decide which of the
    // two is in front, and the answer changes from frame to frame.
    std::vector<std::string> Flicker(const Builder& b, const std::function<float(float, float)>& ground)
    {
        std::vector<std::string> found;
        const std::vector<Builder::BoxRec>& boxes = b.Boxes;
        for (size_t i = 0; i < boxes.size(); i++)
            for (size_t j = i + 1; j < boxes.size(); j++)
            {
                Vector3 an = boxes[i].Min, ax = boxes[i].Max, bn = boxes[j].Min, bx = boxes[j].Max;
                if (an.X > bx.X + 0.01f || bn.X > ax.X + 0.01f || an.Y > bx.Y + 0.01f || bn.Y > ax.Y + 0.01f || an.Z > bx.Z + 0.01f || bn.Z > ax.Z + 0.01f) continue;
                for (int axis = 0; axis < 3; axis++)
                    for (int side = 0; side < 2; side++)
                    {
                        float pa = Get(side == 0 ? an : ax, axis), pb = Get(side == 0 ? bn : bx, axis);
                        if (std::fabs(pa - pb) > 0.004f) continue;
                        int u = (axis + 1) % 3, v = (axis + 2) % 3;
                        float u0 = M::Max(Get(an, u), Get(bn, u)), u1 = M::Min(Get(ax, u), Get(bx, u)), v0 = M::Max(Get(an, v), Get(bn, v)), v1 = M::Min(Get(ax, v), Get(bx, v));
                        if (u1 - u0 < 0.03f || v1 - v0 < 0.03f) continue;
                        // a point just outside the shared patch: if a third box contains it, nobody can see the patch
                        float c[3] = {}; c[axis] = pa + (side == 0 ? -0.02f : 0.02f); c[u] = (u0 + u1) / 2; c[v] = (v0 + v1) / 2;
                        Vector3 probe(c[0], c[1], c[2]); bool buried = false;
                        for (size_t k = 0; k < boxes.size() && !buried; k++)
                            if (k != i && k != j && probe.X > boxes[k].Min.X && probe.X < boxes[k].Max.X && probe.Y > boxes[k].Min.Y && probe.Y < boxes[k].Max.Y && probe.Z > boxes[k].Min.Z && probe.Z < boxes[k].Max.Z) buried = true;
                        // inside a round tower (taking the narrower of its two radii), or under the ground
                        for (const Builder::BoxRec& cy : b.Cylinders)
                        {
                            float r = (cy.Max.X - cy.Min.X) / 2 - 0.05f, cx = (cy.Min.X + cy.Max.X) / 2, cz = (cy.Min.Z + cy.Max.Z) / 2;
                            if (probe.Y > cy.Min.Y && probe.Y < cy.Max.Y && M::Hypot(probe.X - cx, probe.Z - cz) < r) buried = true;
                        }
                        if (probe.Y < ground(probe.X, probe.Z) - 0.05f) buried = true;
                        if (buried) continue;
                        const std::string& key = boxes[i].Key;
                        if (key == boxes[j].Key && (key == "dark" || key == "lamp" || key == "ceiling" || key == "hazard" || key == "steel" || key == "iron" || key == "gold")) continue;      // one flat colour: nothing to see
                        found.push_back(key + " / " + boxes[j].Key + " share a " + std::string(1, "xyz"[axis]) + (side == 0 ? "-" : "+") + " face at (" + F(c[0], 1) + ", " + F(c[1], 1) + ", " + F(c[2], 1) + "), " + F(u1 - u0, 2) + " x " + F(v1 - v0, 2) + " m");
                    }
            }
        return found;
    }

    std::string Prompt() { return "[" + sim->Hud->PromptKey + "] " + sim->Hud->PromptText; }

    void Shoot(Vector3 target)
    {
        AimAt(target); btn[Btn::LT] = 1; Tick(30); AimAt(target); Tick(4);
        btn[Btn::RT] = 1; Tick(); btn[Btn::RT] = 0; Tick(80);
    }

    // A whole run of Level One with the controller: the four interlocks, the hall, the device, the way out.
    void LevelOne(World* zero, NullAudio* audio)
    {
        const float FY = Facility::FY;
        Stopwatch sw;
        World* one = World::BuildLevelOne(zero);
        Facility* fac = one->Facility;
        printf("        built in %lld ms: %d collision triangles, %d solids, %d doors, %d moving parts\n", sw.ElapsedMilliseconds(), one->Colliders->Triangles(), (int)one->Solids.size(), (int)fac->Doors.size(), (int)fac->Props.size());

        // choosing the level from the menu
        NewSim(zero, audio); sim->Hud->SetReady(); Release();
        Tick(); Press(Btn::RIGHT);
        Check(sim->LevelRequest == -1, "with level choice off, D-pad right on the menu does nothing");
        sim->CanSwitchLevels = true; Tick(); Press(Btn::RIGHT);
        Check(sim->LevelRequest == 1 && sim->Hud->LevelSelect, "with it on (DEBUG_MODE), D-pad right on the menu asks for Level One");

        NewSim(one, audio); sim->Hud->SetReady(); Release();
        Sabotage* sab = sim->SabotageMission();         // the C# casts sim.Mission; there is no run-time type information here
        Tick(); Press(Btn::A);
        const IntroCard* card = one->Intro->At(1.5f);
        // (the C# would stop with a null reference here if there were no card; this reports a failed check instead)
        Check(sim->Intro && card != nullptr && card->Title == "LEVEL ONE" && card->Sub == "BLITZSCHEISS MOUNTAIN", "A starts the Level One intro: \"" + (card == nullptr ? std::string() : card->Title + " \xC2\xB7 " + card->Sub) + "\"");
        int voices = audio->Voices; Tick(60); Press(Btn::A);
        Check(sim->Started && !sim->Intro && audio->Voices == voices, "it has no voice-over, and A skips it");
        Check(sim->World->Level == 1 && std::fabs(sim->Player->Pos.Y - FY) < 0.05f && sim->Mission->Outdoors == 0 && sim->Garrison->Total == 5, "you arrive in the service lock, underground, with " + I(sim->Garrison->Total) + " guards somewhere ahead");

        // the lock door, by hand
        Go(0, 2.3f, "up to the lock door"); Tick(2);
        Check(sim->Hud->PromptText == "Open the lock door", "prompt: " + Prompt());
        Press(Btn::A); Tick(60); Go(0, -4, "through it");
        Check(sab->Stage == 0, "objective: \"" + sim->Hud->ObjLine + "\"");

        // interlock 1: the crate on the plate
        sim->Player->Yaw = 0; sim->Km->Down[(int)K::W] = true; Tick(60 * 6); sim->Km->Down[(int)K::W] = false;
        Check(sim->Player->Pos.Z > -22.6f && fac->Interlock[0]->Amt < 0.01f, "the first interlock door is shut and cannot be opened by hand (stopped at z = " + F(sim->Player->Pos.Z, 1) + ")");
        Go(-5.1f, -16.9f, "to the crate"); Tick(2);
        Check(sim->Hud->PromptText == "Pick up the crate", "prompt: " + Prompt());
        Press(Btn::A); Check(sab->Carrying == 0, "A picks it up");
        Go(5, -6.6f, "carry it to the plate"); sim->Player->Yaw = 0; Tick(2);
        Check(sim->Hud->PromptText == "Put the crate down", "prompt: " + Prompt());
        Press(Btn::A); Tick(70);
        Check(sab->Carrying == -1 && fac->Plates[0]->Down && fac->Interlock[0]->Amt > 0.99f && sab->Solved[0], "put down on the plate, it holds the door open");
        Go(0, -19, "back to the door"); Go(0, -26, "through the first interlock");

        // interlock 2: the beam
        Check(!sab->BeamHome && fac->Interlock[1]->Amt < 0.01f && fac->Beams.size() >= 1, "the beam goes astray and the second door is shut");
        Go(2.3f, -31, "to the first mirror"); Tick(2);
        Check(sim->Hud->PromptText == "Turn the mirror", "prompt: " + Prompt());
        Press(Btn::A); Tick(2);
        Check(!sab->BeamHome && fac->Beams.size() == 3, "one mirror turned: the beam reaches the second mirror and goes astray there, " + I((long long)fac->Beams.size()) + " legs");
        Go(2.3f, -41, "to the second mirror"); Press(Btn::A); Tick(70);
        Check(sab->BeamHome && fac->Beams.size() == 3 && fac->Interlock[1]->Amt > 0.99f && sab->Solved[1], "both turned: the beam is home in the receiver and the door opens");
        Go(0, -44, "to the door"); Go(0, -50, "through the second interlock");

        // interlock 3: three targets lit at once, with the rifle
        sim->Player->AlwaysSteady = true;
        Shoot(fac->Targets[0]->Pos);
        Check(fac->Targets[0]->LitT > 0 && !sab->Solved[2] && fac->Interlock[2]->Amt < 0.01f, "one target lit is not enough");
        Shoot(fac->Targets[1]->Pos); Shoot(fac->Targets[2]->Pos);
        Check(sab->Solved[2] && sim->Weapon->Mag == 2, "three rounds, three targets lit together: solved");
        Release(); Tick(70); sim->Player->AlwaysSteady = false;
        Go(0, -76, "to the door"); Go(0, -82, "through the third interlock");

        // interlock 4: the gap and the gates
        sim->Player->Yaw = 0; sim->Km->Down[(int)K::W] = true; int fell = 0;
        while (sim->Hud->HintText.find("fell") == std::string::npos && fell++ < 60 * 8) Tick();
        sim->Km->Down[(int)K::W] = false; Tick(2);
        Check(StartsWith(sim->Hud->HintText, "You fell") && sim->Player->Pos.Z > -90 && std::fabs(sim->Player->Pos.Y - FY) < 0.1f, "walking into the gap puts you back on the near side: \"" + sim->Hud->HintText + "\"");
        Go(4.9f, -83.2f, "to the second crate"); Press(Btn::A);
        Check(sab->Carrying == 1, "picked up");
        int steps = 0;
        while (sim->Player->Pos.Z > -100 && steps++ < 60 * 12)
        {
            sim->Player->Yaw = M::Atan2(-(-9.5f - sim->Player->Pos.X), -(-85 - sim->Player->Pos.Z));
            sim->Km->Down[(int)K::W] = true; Tick();
        }
        sim->Km->Down[(int)K::W] = false;
        Check(sim->Player->Pos.X > 6 && sim->Player->Pos.Z < -100 && sab->Carrying == 1, "walking into the blue gate puts you out of the orange one across the gap, crate in hand -> (" + F(sim->Player->Pos.X, 1) + ", " + F(sim->Player->Pos.Z, 1) + ")");
        Go(-3.6f, -106, "along the far side to the plate"); sim->Player->Yaw = M::HalfPi; Tick(2);
        Press(Btn::A); Tick(70);
        Check(fac->Plates[1]->Down && fac->Interlock[3]->Amt > 0.99f && sab->Solved[3], "crate on the far plate: the fourth interlock opens");
        Go(0, -108, "to the door"); Go(0, -114.5f, "into the centrifuge hall");

        // the hall
        Check(sab->Stage == 4 && sab->Guards == 5, "objective: \"" + sim->Hud->ObjLine + "\"");
        Go(0, -140.8f, "to the cascade controls"); Tick(90);
        Check(sab->Progress == 0 && StartsWith(sim->Hud->CaptureText, "Contested"), "the device cannot be planted while guards live: \"" + sim->Hud->CaptureText + "\"");
        for (Soldier* s : sim->Garrison->Soldiers) s->Kill(Vector3::UnitX(), false);
        Tick(60 * 3);
        Check(sab->Progress > 0.45f && sab->Progress < 0.55f && !sab->Planted, "hall clear: half planted after 3 s (" + sim->Hud->CaptureText + ")");
        Tick(60 * 4);
        Check(sab->Planted && fac->Device->Visible && fac->HallExit->Want == 1 && sab->Stage == 7, "device armed after 6 s; the tunnel door opens: \"" + sim->Hud->ObjLine + "\"");

        // the way out
        Go(20.6f, -142, "along the cross aisle to the tunnel door"); Go(27, -142, "into the service tunnel"); Go(50, -142, "up the ramp");
        Check(sim->Player->Pos.Y > FY + 3.5f && sim->Player->Pos.Y < FY + 4.5f, "the ramp climbs: " + F(sim->Player->Pos.Y - FY, 1) + " m above the hall floor");
        sim->Player->Yaw = -M::HalfPi; sim->Km->Down[(int)K::W] = true; Tick(60 * 4); sim->Km->Down[(int)K::W] = false;
        Check(sim->Player->Pos.X < 60 && !sab->BlastOpen, "the blast door blocks the tunnel (stopped at x = " + F(sim->Player->Pos.X, 1) + "); hint: \"" + sim->Hud->HintText + "\"");
        sim->Player->AlwaysSteady = true; Shoot(fac->Release->Pos); Release(); sim->Player->AlwaysSteady = false;
        Check(sab->BlastOpen, "a round through its lock opens it");
        Tick(60); Go(70, -142, "through the blast door"); Go(99, -142, "out of the tunnel mouth");
        Check(sim->Mission->Outdoors > 0.5f && sab->Stage == 7 && sim->Hud->PromptText == "", "outside, but not yet clear of the mountain");
        Go(115, -142, "out along the ledge"); Tick(2);
        Check(sab->Stage == 8 && sim->Hud->PromptText == "Detonate", "clear of the mountain. Prompt: " + Prompt());
        int bangs = audio->Explosions;
        Press(Btn::A);
        Check(sab->Done && audio->Explosions == bangs + 1 && sim->Pad->Out[0] > 0.9f, "A detonates: the blast is heard and felt (grips " + F(sim->Pad->Out[0], 2) + ")");
        Tick(60 * 7);
        Check(sim->Over && sim->Win && sim->Hud->EndVisible && sim->Hud->Level == 1, "Level One ends in victory: " + I(sim->Hud->Stats.Kills) + "/" + I(sim->Hud->Stats.Total) + " guards down, " + I(sim->Hud->Stats.Shots) + " shots");
        Press(Btn::A);
        Check(sim->RestartRequested && sim->LevelRequest == -1, "A on its end screen plays Level One again");
        Release();
    }

    bool ReadFile(const std::string& path, std::vector<uint8_t>& bytes)
    {
        FILE* f = fopen(path.c_str(), "rb");
        if (f == nullptr) return false;
        uint8_t chunk[65536]; size_t n;
        while ((n = fread(chunk, 1, sizeof(chunk), f)) > 0) bytes.insert(bytes.end(), chunk, chunk + n);
        fclose(f);
        return true;
    }

    bool IsDirectory(const std::string& path)
    {
        std::error_code ec;
        return std::filesystem::is_directory(std::filesystem::path(path), ec);
    }
}

int main(int argc, char** argv)
{
    Stopwatch sw;
    World* world = World::Build([](float, const std::string&) {}, false);
    printf("World built in %lld ms: %d collision triangles, %d solids, %d terrain tiles, %d + %d vegetation chunks, %d doors\n", sw.ElapsedMilliseconds(), world->Colliders->Triangles(), (int)world->Solids.size(),
        (int)world->Terrain.size(), (int)world->Veg->Near.size(), (int)world->Veg->Far.size(), (int)world->Castle->Doors.size());
    Check(world->Colliders->Triangles() > 20000, "collision mesh has the castle and the camp in it");
    Check(std::fabs(Terrain::GroundAt(0, 0) - Config::PLATEAU) < 0.5f, "the castle rock is at " + F(Terrain::GroundAt(0, 0), 1) + " m");

    NullAudio audioObject; NullAudio* audio = &audioObject;
    NewSim(world, audio);
    sim->Hud->SetReady();
    for (int i = 0; i < 60; i++) Tick();
    Check(!sim->Started && sim->Hud->MenuVisible, "starts on the title screen");

    printf("1. Intro and controller\n");
    Press(Btn::A);
    Check(sim->Intro && !sim->Started && !sim->Hud->MenuVisible && sim->Hud->IntroOn && sim->Hud->Cine, "A on the title screen starts the Level Zero intro");
    Tick(120);
    const IntroCard* card = sim->World->Intro->At(sim->Hud->IntroT);
    Check(card != nullptr && card->Title == "LEVEL ZERO", "two seconds in, the title card reads \"" + (card == nullptr ? std::string() : card->Title + ": " + card->Sub) + "\"");
    Check(!sim->Player->Enabled && sim->Time == 0, "the mission clock does not run during the intro");
    Check(audio->Voices == 1 && audio->LastVoice == 0, "the narration for the title card has started");
    Press(Btn::A);
    Check(!sim->Intro && !sim->Hud->IntroOn && !sim->Hud->Cine, "A skips the intro");
    Check(audio->VoiceStops >= 1, "skipping stops the narration");
    Check(sim->Started && sim->Player->Enabled && !sim->Hud->MenuVisible && sim->Hud->IsPad, "the mission starts, with controller prompts");
    Vector3 p0 = sim->Player->Pos; float yaw0 = sim->Player->Yaw;
    axes[1] = -1; Tick(60); Release();
    float moved = Vector3::Distance(sim->Player->Pos, p0);
    Check(moved > 2.5f && moved < 4.6f, "one second of left stick forward walks " + F(moved, 2) + " m");
    Vector3 p1 = sim->Player->Pos;
    axes[1] = -1; btn[Btn::LB] = 1; Tick(60); Release();
    float ran = Vector3::Distance(sim->Player->Pos, p1);
    Check(ran > moved * 1.35f && sim->Player->Stance == 0, "holding LB runs: " + F(ran, 2) + " m in a second");
    Press(Btn::B); p1 = sim->Player->Pos;
    axes[1] = -1; btn[Btn::L3] = 1; Tick(); btn[Btn::L3] = 0; Tick(59); Release();
    ran = Vector3::Distance(sim->Player->Pos, p1);
    Check(ran > moved * 1.35f && sim->Player->Stance == 0, "clicking the left stick from a crouch stands up and runs: " + F(ran, 2) + " m in a second");
    axes[1] = -1; btn[Btn::LB] = 1; Tick(20); btn[Btn::LT] = 1; Tick(40);
    Check(sim->Weapon->Scoped() && !sim->Player->Sprinting && sim->Player->Holding, "pulling LT while running raises the scope, and LB then holds breath");
    Release(); Tick(30); yaw0 = sim->Player->Yaw;
    axes[2] = 1; Tick(60); Release();
    float turned = M::Deg(yaw0 - sim->Player->Yaw);
    Check(turned > 100 && turned < 260, "one second of right stick turns " + F(turned, 0) + " degrees to the right");
    Press(Btn::B); Check(sim->Player->Stance == 1, "B crouches"); Press(Btn::B);
    Press(Btn::MENU); Check(sim->Paused() && sim->Hud->MenuVisible, "Menu pauses"); Press(Btn::A); Check(!sim->Paused(), "A resumes");

    printf("2. Rifle shot and its haptics\n");
    sim->Player->Pos = Vector3(Config::SPAWN_X, Terrain::GroundAt(Config::SPAWN_X, Config::SPAWN_Z), Config::SPAWN_Z);
    Soldier* guard = sim->Garrison->Soldiers[9];           // a gate guard: stands still until the alarm
    Vector3 chest = guard->Pos + Vector3(0, 1.25f, 0);
    AimAt(chest);
    sim->Player->AlwaysSteady = true;        // take scope sway out of it: this checks the ballistics, not the marksman
    btn[Btn::LT] = 1; btn[Btn::LB] = 1; Tick(40);
    Check(sim->Weapon->Scoped() && sim->Player->Holding, "LT raises the scope, LB holds breath");
    AimAt(chest); Tick(20);
    float range = Vector3::Distance(sim->Player->Cam.Pos(), chest);
    sim->Garrison->AlertLevel = 0;
    sim->AlwaysKillCam = true;              // otherwise the kill-cam starts on some shots and not others
    btn[Btn::RT] = 1; Tick();
    Check(sim->Weapon->Mag == 4 && audio->Shots == 1, "RT fires one round");
    Check(sim->Pad->Out[3] > 0.9f && sim->Pad->Out[0] > 0.8f, "the shot kicks the right trigger (" + F(sim->Pad->Out[3], 2) + ") and the grips (" + F(sim->Pad->Out[0], 2) + ")");
    Tick(); Check(sim->Weapon->Mag == 4, "holding RT does not fire again");
    btn[Btn::RT] = 0;
    bool boltTick = false, quiet = false;
    for (int i = 0; i < 90; i++) { Tick(); if (i > 20 && sim->Pad->Out[0] < 0.01f && sim->Pad->Out[1] < 0.01f) quiet = true; if (quiet && sim->Pad->Out[1] > 0.2f && sim->Pad->Out[0] < 0.01f) boltTick = true; }
    Check(boltTick, "the bolt cycling ticks the light motor after the recoil fades");
    Check(sim->KcActive && sim->Hud->Cine && guard->Alive, "the kill-cam follows the round in slow motion");
    Press(Btn::A);
    Check(!sim->KcActive, "A skips the kill-cam");
    Tick(60);
    sim->AlwaysKillCam = false;
    Check(!guard->Alive, "the round kills the gate guard at " + F(range, 0) + " m (zero " + I(sim->Weapon->Zero()) + " m)");
    Check(sim->Weapon->Hits == 1 && sim->Hud->Kills == 1, "the kill is counted");
    Release(); Tick(120);

    printf("3. Explosive charge\n");
    Vector3 gate(1, Config::PLATEAU + 2.5f, 39.8f);
    Door* gateDoor = world->Castle->Doors[0];
    float hd = 0; Vector3 hn; bool wood = false;
    bool blockedBefore = world->Colliders->Raycast(Vector3(1, Config::PLATEAU + 1.5f, 50), Vector3(0, 0, -1), 60, hd, hn, wood);
    Check(blockedBefore && std::fabs(50 - hd - 39.57f) < 0.3f, "a closed gate stops a bullet at z = " + F(50 - hd, 1));
    AimAt(gate); btn[Btn::LT] = 1; btn[Btn::LB] = 1; Tick(40); AimAt(gate); Tick(10);
    int alive0 = sim->Garrison->AliveCount();
    btn[Btn::RB] = 1; Tick(); btn[Btn::RB] = 0;
    Check(sim->Weapon->Charges == 7, "RB fires a charge (7 left)");
    float peak = 0; int frames = 0;
    while (audio->Explosions == 0 && frames++ < 240) Tick();
    Check(audio->Explosions == 1, "the charge detonates after " + F((float)frames * DT, 2) + " s of flight");
    for (int i = 0; i < 150; i++) { Tick(); peak = M::Max(peak, sim->Pad->Out[0]); }
    Check(gateDoor->Broken && gateDoor->Solid->Off, "the blast breaches the castle gate");
    Check(alive0 - sim->Garrison->AliveCount() >= 1, "the blast kills " + I(alive0 - sim->Garrison->AliveCount()) + " defender(s) at the gate");
    Check(peak > 0.15f, "the explosion rumbles when its sound arrives (peak " + F(peak, 2) + ")");
    bool blockedAfter = world->Colliders->Raycast(Vector3(1, Config::PLATEAU + 1.5f, 50), Vector3(0, 0, -1), 14, hd, hn, wood);
    Check(!blockedAfter, "after the breach a bullet passes through the gateway");
    Release(); Tick(30);

    printf("4. The keys\n");
    sim->Player->Pos = Vector3(0, Config::PLATEAU, 50); Tick(2);
    Check(sim->CaptureMission()->Stage == 0, "outside the walls the objective is to breach: \"" + sim->Hud->ObjLine + "\"");
    Go(0, 30, "walk in through the breached gate"); Go(4, 12, "across the courtyard, past the flagpole"); Go(0, 0.3f, "up to the keep");
    Check(sim->Hud->PromptText == "Open the keep door", "prompt at the keep: [" + sim->Hud->PromptKey + "] " + sim->Hud->PromptText);
    Press(Btn::A); Tick(60);
    Go(0, -7.4f, "into the keep, up to the vault wall");
    Check(sim->Hud->PromptText == "Open the vault door", "prompt at the vault: [" + sim->Hud->PromptKey + "] " + sim->Hud->PromptText);
    Press(Btn::A); Tick(60);
    Go(0, -13.6f, "into the vault, up to the strongbox");
    Tick(120);
    Check(sim->CaptureMission()->Progress == 0 && StartsWith(sim->Hud->CaptureText, "Contested"), "the strongbox cannot be cracked while defenders live: \"" + sim->Hud->CaptureText + "\"");
    int inside = 0; Soldier* lastOne = nullptr;
    for (Soldier* s : sim->Garrison->Soldiers) if (s->Alive && Capture::InWalls(s->Pos.X, s->Pos.Z)) { inside++; lastOne = s; }
    printf("        %d defenders inside the walls of %d in the garrison\n", inside, sim->Garrison->Total);
    for (Soldier* s : sim->Garrison->Soldiers) if (s->Alive && s != lastOne && Capture::InWalls(s->Pos.X, s->Pos.Z)) s->Kill(Vector3::UnitX(), false);
    Tick(2);
    Check(StartsWith(sim->Hud->HintText, "Last defender"), "hint for the last one: \"" + sim->Hud->HintText + "\"");
    // (the C# would stop with a null reference here if nobody were inside the walls; this goes on to fail the next check)
    if (lastOne != nullptr) lastOne->Kill(Vector3::UnitX(), true);
    Tick(2);
    Check(sim->CaptureMission()->Defenders == 0 && sim->CaptureMission()->Stage == 3, "walls clear: \"" + sim->Hud->ObjLine + "\"");
    Tick(60 * 4);
    Check(sim->CaptureMission()->Progress > 0.45f && sim->CaptureMission()->Progress < 0.55f, "half way after 4 s (" + F(sim->CaptureMission()->Progress, 2) + ")");
    Tick(60 * 5);
    Check(sim->CaptureMission()->Done && sim->Hud->ObjLine == "You have the keys to the enrichment zone", "the strongbox opens after 8 s: \"" + sim->Hud->ObjLine + "\"");
    Tick(60 * 4);
    Check(sim->Over && sim->Win && sim->Hud->EndVisible, "Level Zero ends in victory: " + I(sim->Hud->Stats.Kills) + "/" + I(sim->Hud->Stats.Total) + " down, " + I(sim->Hud->Stats.Charges) + " charge used");

    printf("5. New mission and doors\n");
    Press(Btn::A);
    Check(sim->LevelRequest == 1 && !sim->RestartRequested, "A on the end screen of a won Level Zero goes on to Level One");
    NewSim(world, audio);
    sim->Hud->SetReady();
    Check(!gateDoor->Broken && !gateDoor->Solid->Off && !sim->CaptureMission()->Done, "a new mission restores the gate and the strongbox");
    Tick(); Press(Btn::A);
    int introFrames = 0, voicesBefore = audio->Voices; bool sawOrders = false;
    while (sim->Intro && introFrames++ < 60 * 120) { Tick(); const IntroCard* c2 = sim->World->Intro->At(sim->Hud->IntroT); if (c2 != nullptr && c2->Kicker == "YOUR ORDERS, AGENT") sawOrders = true; }
    Check(!sim->Intro && sim->Started && sawOrders, "left alone, the intro plays its briefing and ends by itself after " + F((float)introFrames * DT, 1) + " s");
    int cards = (int)sim->World->Intro->Cards.size();
    Check(audio->Voices - voicesBefore == cards && audio->LastVoice == cards - 1, "each of the " + I(cards) + " cards starts its narration, in order");
    sim->SetPlaying(false); Press(Btn::A);
    Check(!sim->Intro && sim->Player->Enabled, "resuming from pause does not replay the intro");
    // a kill-cam left to play out, from the nest, before any sentry has been disturbed
    Soldier* other = sim->Garrison->Soldiers[10];
    Vector3 chest2 = other->Pos + Vector3(0, 1.25f, 0);
    sim->Player->AlwaysSteady = true; sim->AlwaysKillCam = true;
    AimAt(chest2); btn[Btn::LT] = 1; Tick(40); AimAt(chest2); Tick(10);
    btn[Btn::RT] = 1; Tick(); btn[Btn::RT] = 0;
    Check(sim->KcActive, "second kill-cam starts");
    int kcFrames = 0;
    while (sim->KcActive && kcFrames++ < 60 * 20) Tick();
    Check(!sim->KcActive && !other->Alive && !sim->Hud->Cine, "it ends by itself after " + F((float)kcFrames * DT, 1) + " s with the guard down");
    Release(); sim->AlwaysKillCam = false; Tick(90);
    Check(sim->Weapon->Bullets.size() == 0, "no stray rounds are left in flight");
    sim->Player->AlwaysSteady = false;
    sim->Player->Pos = Vector3(0, Config::PLATEAU, 41.5f); Tick(2);
    Check(sim->Hud->PromptText == "Open the castle gate" && sim->Hud->PromptKey == "A", "prompt at the gate: [" + sim->Hud->PromptKey + "] " + sim->Hud->PromptText);
    sim->Player->Yaw = 0; sim->Km->Down[(int)K::W] = true; Tick(120); sim->Km->Down[(int)K::W] = false;
    Check(sim->Player->Pos.Z > 39.5f, "the closed gate blocks the way (stopped at z = " + F(sim->Player->Pos.Z, 1) + ")");
    Press(Btn::A); Tick(60);
    Check(gateDoor->Amt > 0.99f && gateDoor->Solid->Off, "A opens it");
    Go(0, 30, "walk in through the open gate");
    // keyboard twin
    sim->Km->Hit[(int)K::G] = true; sim->Km->AnyInput = true; Tick(); sim->Km->AnyInput = false;
    Check(sim->Weapon->Charges == 7 && !sim->Hud->IsPad, "G fires a charge from the keyboard and the prompts switch back");

    printf("6. Level One: the facility under BlitzScheiss Mountain\n");
    LevelOne(world, audio);

    printf("7. Flicker: faces sharing a plane\n");
    {
        World* one = World::BuildLevelOne(world);
        std::vector<std::string> f1 = Flicker(one->Facility->B, Facility::FloorAt), f0 = Flicker(world->Castle->B, Terrain::GroundAt), fw = Flicker(world->Works->B, Terrain::HeightAt);
        for (const std::string& line : f1) printf("        level one: %s\n", line.c_str());
        for (const std::string& line : f0) printf("        castle: %s\n", line.c_str());
        for (const std::string& line : fw) printf("        works: %s\n", line.c_str());
        Check(f1.size() == 0, "Level One: no two visible box faces share a plane (" + I((long long)one->Facility->B.Boxes.size()) + " boxes checked)");
        Check(f0.size() == 0 && fw.size() == 0, "Level Zero: none in the castle or the works (" + I((long long)(world->Castle->B.Boxes.size() + world->Works->B.Boxes.size())) + " boxes checked)");
    }

    printf("8. Sound synthesis\n");
    sw.Restart();
    // (a list here, in the order the C# dictionary gives its clips: the order they are made in)
    std::vector<SynthSound> pcm = Synth::RenderAll();
    printf("        %d clips synthesised in %lld ms\n", (int)pcm.size(), sw.ElapsedMilliseconds());
    std::string silentClips, clippedClips; float seconds = 0;
    for (const SynthSound& kv : pcm)
    {
        int top = 0; for (int16_t v : kv.Pcm) top = std::max<int>(top, std::abs((int)v));
        seconds += (float)kv.Pcm.size() / (float)Synth::SR;
        if (top < 600) silentClips += kv.Name + " ";
        if (top > 32100) clippedClips += kv.Name + " ";
        printf("        %s%s s  peak %s%%\n", PadRight(kv.Name, 10).c_str(), PadLeft(F((float)kv.Pcm.size() / (float)Synth::SR, 2), 6).c_str(), F((float)top / 327.67f, 0).c_str());
    }
    Check(pcm.size() == 19 && silentClips.size() == 0, "every clip has sound in it" + (silentClips.size() > 0 ? " (silent: " + silentClips + ")" : std::string()));
    Check(clippedClips.size() == 0, "no clip is driven into clipping" + (clippedClips.size() > 0 ? " (" + clippedClips + ")" : std::string()));
    Check(seconds < 60, "about " + F(seconds, 0) + " s of audio in memory");

    printf("9. Intro voice-over\n");
    // The C# walks up from the program's folder until it finds its voice folder. Here the folder is the first argument,
    // or else the default, looked for from the current folder and then from the Tests folder (the parent of the
    // folder this program is in).
    std::string voiceDir; bool haveVoiceDir = false;
    if (argc > 1) { voiceDir = argv[1]; haveVoiceDir = IsDirectory(voiceDir); }
    else
    {
        std::string exe = argv[0], exeDir = exe.find_last_of('/') == std::string::npos ? std::string(".") : exe.substr(0, exe.find_last_of('/'));
        const std::string candidates[2] = { DefaultVoiceDir, exeDir + "/../" + DefaultVoiceDir };
        for (int i = 0; i < 2 && !haveVoiceDir; i++) if (IsDirectory(candidates[i])) { voiceDir = candidates[i]; haveVoiceDir = true; }
    }
    const IntroScript* levelZero = IntroScript::LevelZero();
    Check(haveVoiceDir && IntroVoice::Count == (int)levelZero->Cards.size(), "Content/Voice is there, with one clip listed per intro card");
    if (haveVoiceDir)
        for (int i = 0; i < IntroVoice::Count; i++)
        {
            std::string path = voiceDir + "/" + IntroVoice::Files[i];
            std::vector<uint8_t> bytes; Wav w;
            bool have = ReadFile(path, bytes) && Wav::Parse(bytes, w);       // the C# Parse returns null where this one returns false
            int top = 0;
            if (have) for (size_t k = 0; k + 1 < w.Pcm.size(); k += 2) top = std::max<int>(top, std::abs((int)(int16_t)(uint16_t)(w.Pcm[k] | (w.Pcm[k + 1] << 8))));
            const IntroCard& ic = levelZero->Cards[(size_t)i];
            Check(have && w.Channels == 1 && top > 8000 && std::fabs(w.Seconds() - IntroVoice::Seconds[i]) < 0.05f && ic.End - ic.Start > w.Seconds(),
                IntroVoice::Files[i] + (!have ? std::string(" is missing or not 16-bit PCM") : ": " + F(w.Seconds(), 2) + " s at " + I(w.Rate) + " Hz, fits its card (" + F(ic.End - ic.Start, 1) + " s)"));
        }
    // (the C# also passes null; a vector cannot be null, so the nearest thing here is one with nothing in it)
    Wav rejected;
    Check(!Wav::Parse(std::vector<uint8_t>(60), rejected) && !Wav::Parse(std::vector<uint8_t>(), rejected), "a file that is not a WAVE file is rejected, not played");

    printf("%s\n", failures == 0 ? "ALL CHECKS PASSED" : (I(failures) + " CHECK(S) FAILED").c_str());
    return failures == 0 ? 0 : 1;
}

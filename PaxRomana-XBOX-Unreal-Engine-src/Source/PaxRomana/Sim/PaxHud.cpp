#include "PaxHud.h"
#include "PaxGarrison.h"
#include "PaxPlayer.h"
#include "PaxLevelOne.h"
#include "PaxTerrain.h"

namespace pax
{
    namespace
    {
        const float IntroLead = 0.8f, IntroGap = 0.6f, IntroTail = 0.9f;

        IntroCard IntroTitle(const char* kicker, const char* title, const char* sub) { IntroCard c; c.Kicker = kicker; c.Title = title; c.Sub = sub; return c; }
        IntroCard IntroLines(const char* kicker, const char* a, const char* b) { IntroCard c; c.Kicker = kicker; c.Lines.push_back(a); c.Lines.push_back(b); return c; }
    }

    // ---- Hud -----------------------------------------------------------------------------------------------------
    void Hud::Capture(float progress, const std::string& text)
    {
        CaptureShow = progress > 0.002f || text.length() > 0;
        CaptureProgress = progress;
        CaptureText = text.length() > 0 ? text : (progress >= 1 ? std::string("You have the keys") : "Cracking the strongbox " + std::to_string((int)M::Round((double)(progress * 100))) + "%");
    }

    void Hud::Feed(const std::string& text, const std::string& cls)
    {
        FeedEntry e; e.Text = text; e.Cls = cls;
        FeedList.insert(FeedList.begin(), e);
        while (FeedList.size() > 5) FeedList.pop_back();
    }

    void Hud::Update(float dt)
    {
        for (int i = (int)FeedList.size() - 1; i >= 0; i--) { FeedList[(size_t)i].Age += dt; if (FeedList[(size_t)i].Age > 5.2f) FeedList.erase(FeedList.begin() + i); }
        HintT = M::Max(0, HintT - dt);
        MarkerT = M::Max(0, MarkerT - dt);
        CineK += ((Cine ? 1.0f : 0.0f) - CineK) * M::Min(1, dt * 8);
    }

    // ---- IntroScript ---------------------------------------------------------------------------------------------
    IntroScript::IntroScript(const std::vector<IntroCard>& cards, const std::vector<float>& seconds, const std::vector<std::array<float, 12>>& shots, bool voiced)
        : Cards(cards), Shots(shots), Voiced(voiced)
    {
        Cuts.assign(Cards.size() + 1, 0.0f);
        float t = IntroLead;
        for (size_t i = 0; i < Cards.size(); i++)
        {
            float speech = i < seconds.size() ? seconds[i] : 4.0f;
            Cards[i].Start = t; Cards[i].End = t + VoiceDelay + speech + IntroTail;
            Cuts[i] = i == 0 ? 0.0f : t - IntroGap / 2;
            t = Cards[i].End + IntroGap;
        }
        Length = t; Cuts[Cards.size()] = t;
    }

    int IntroScript::IndexAt(float t) const
    {
        for (size_t i = 0; i < Cards.size(); i++) if (t >= Cards[i].Start && t < Cards[i].End) return (int)i;
        return -1;
    }

    const IntroScript* IntroScript::LevelZero()
    {
        static const IntroScript* script = nullptr;
        if (script == nullptr)
        {
            const float WX = Config::WORKS_X, WZ = Config::WORKS_Z, SX = Config::SPAWN_X, SZ = Config::SPAWN_Z;
            std::vector<float> seconds(IntroVoice::Seconds, IntroVoice::Seconds + IntroVoice::Count);
            script = new IntroScript(
                {
                    IntroTitle("RESEARCH AND ANALYSIS WING \xC2\xB7 FIELD DOSSIER", "LEVEL ZERO", "THE KEYS"),
                    IntroLines("BAVARIA \xC2\xB7 SUMMER 1944", "Beyond this valley the Reich is enriching <b>uranium-235</b>.", "The works are walled, wired and watched. No one walks in."),
                    IntroLines("BURG ADLERSTEIN", "The <b>keys to the enrichment zone</b> lie in a strongbox", "in the vault of the castle keep, behind a garrison of twenty-nine."),
                    IntroLines("YOUR ORDERS, AGENT", "Clear the castle and <b>take the keys</b>.", "<em>Level One: enter the zone, and break it from the inside.</em>"),
                },
                seconds,
                {
                    //  from x, y, z        looks at          to x, y, z          looks at
                    { 150, 96, 470,         0, 44, 0,         110, 78, 300,       0, 46, 0 },              // from behind the ridge, the castle across the valley
                    { -60, 120, 110,        WX, 30, WZ,       120, 105, -160,     WX, 34, WZ },            // over the castle towards the works
                    { 72, 74, 84,           0, 50, -8,        -68, 70, 78,        0, 48, -8 },             // round the keep
                    { SX - 6, 100, SZ + 40, 0, 40, 0,         SX, 79, SZ + 2,     0, 40, 0 },              // down to the nest, between its trees
                }, true);
        }
        return script;
    }

    const IntroScript* IntroScript::LevelOne()
    {
        static const IntroScript* script = nullptr;
        if (script == nullptr)
        {
            const float FY = Facility::FY;
            script = new IntroScript(
                {
                    IntroTitle("RESEARCH AND ANALYSIS WING \xC2\xB7 FIELD DOSSIER", "LEVEL ONE", "BLITZSCHEISS MOUNTAIN"),
                    IntroLines("UNDER THE MOUNTAIN", "The keys open the service lock. <b>Four interlocks</b> stand", "between you and the centrifuge hall."),
                    IntroLines("YOUR ORDERS, AGENT", "Plant the device at the cascade controls and get out.", "<b>Detonate from outside the mountain.</b>"),
                },
                { 3.6f, 5.6f, 5.6f },
                {
                    { 0, FY + 11, -116,       0, FY + 3, -168,     0, FY + 8.5f, -136,     0, FY + 3, -168 },         // down the centrifuge hall
                    { 7, FY + 4.6f, -25.5f,   0, FY + 1.3f, -38,   -6.5f, FY + 4.6f, -26,  0, FY + 1.3f, -38 },       // the beam room
                    { 4.5f, FY + 3.4f, 11,    0, FY + 1.5f, -1,    0, FY + 1.75f, 8.6f,    0, FY + 1.55f, -1 },       // the service lock, down to where you stand
                }, false);
        }
        return script;
    }

    // ---- Capture -------------------------------------------------------------------------------------------------
    Capture::Capture(Castle* theCastle, Player* thePlayer, Garrison* theGarrison, Hud* theHud, IAudio* theAudio, Pad* thePad)
        : Mission(theCastle, thePlayer, theGarrison, theHud, theAudio, thePad), castle(theCastle)
    {
    }

    void Capture::TitleCamera(float t, Vector3& pos, Vector3& look)
    {
        float a = t * 0.03f;
        pos = Vector3(Config::SPAWN_X + M::Sin(a) * 40, Terrain::GroundAt(Config::SPAWN_X, Config::SPAWN_Z) + 9, Config::SPAWN_Z + 14);
        look = Vector3(0, 44, 0);
    }

    std::string Capture::Whereabouts(const Soldier* s) const
    {
        float y = s->Pos.Y - Config::PLATEAU;
        if (M::Abs(s->Pos.X - castle->KeepX) < castle->KeepHalf && M::Abs(s->Pos.Z - castle->KeepZ) < castle->KeepHalf) return y > 10 ? "on the keep roof" : "inside the keep";
        if (y > 14) return "on the gate tower";
        if (y > 8) return "on the wall-walk";
        return "in the courtyard";
    }

    bool Capture::Inside() const { Vector3 p = player->Pos; return M::Abs(p.X) < 43.5f && p.Z > -33.5f && p.Z < (M::Abs(p.X) < 2.4f ? 39.4f : 33.4f); }

    void Capture::Update(float dt)
    {
        Vector3 p = player->Pos;
        UpdateDoors(dt);
        Door* nd = NearDoor;

        // defenders still alive inside the walls
        int left = 0; std::vector<std::string> spots;
        for (const Soldier* s : garrison->Soldiers)
            if (s->Alive && InWalls(s->Pos.X, s->Pos.Z))
            {
                left++;
                if (left <= 3)
                {
                    std::string w = Whereabouts(s);
                    bool known = false;
                    for (const std::string& spot : spots) if (spot == w) known = true;
                    if (!known) spots.push_back(w);
                }
            }
        if (left != Defenders)
        {
            Defenders = left;
            if (left > 0 && left <= 2 && !Done)
            {
                std::string where;
                for (size_t i = 0; i < spots.size(); i++) { if (i > 0) where += " and "; where += spots[i]; }
                hud->Hint(std::string(left == 1 ? "Last defender" : "Two defenders left") + ": " + where, 6000);
            }
            if (left == 0 && !told) { told = true; hud->Feed("<b>WALLS CLEAR</b> take the keys from the vault in the keep", "head"); pad->Rumble(0.5f, 0.5f, 0, 0, 260, 0, true); }
        }

        // the strongbox
        bool atBox = M::Hypot(p.X - Castle::CapX, p.Z - Castle::CapZ) < Castle::CapR && M::Abs(p.Y - Config::PLATEAU) < 3;
        if (!Done)
        {
            if (atBox && left == 0)
            {
                Progress = M::Min(1, Progress + dt / HOLD);
                tickT -= dt;
                if (tickT <= 0) { tickT = 0.5f; pad->Rumble(0, 0.12f + Progress * 0.3f, 0, 0, 45); }
                if (Progress >= 1)
                {
                    Done = true;
                    audio->Loot(); pad->Rumble(0.9f, 0.9f, 0.5f, 0.5f, 900, 0, true);
                }
            }
            else Progress = M::Max(0, Progress - dt / 14);
        }
        hud->Capture(Progress, atBox && left > 0 && !Done ? "Contested: " + std::to_string(left) + " defender" + (left == 1 ? "" : "s") + " inside the walls" : std::string());

        if (nd != nullptr) hud->Prompt(Key(), (nd->Want > 0 ? "Close " : "Open ") + nd->Name); else hud->Prompt("", "");

        int stage = Done ? 4 : left > 0 ? (Inside() ? 1 : 0) : atBox ? 3 : 2;
        std::string t;
        switch (stage)
        {
            case 0: t = "Breach the castle: open the gate, or blow it in"; break;
            case 1: t = "Clear the defenders inside the walls: " + std::to_string(left) + " left"; break;
            case 2: t = "Take the keys from the vault in the keep"; break;
            case 3: t = "Stay at the strongbox"; break;
            default: t = "You have the keys to the enrichment zone"; break;
        }
        Objective(t);
        Stage = stage;
    }
}

// Heads-up display state, the intro scripts, and the Level Zero mission. The rules write to the Hud; the platform
// layer draws it. Text may carry <b>...</b> and <em>...</em> runs. Ported from Game/Hud.cs of the C# edition.
#pragma once
#include "PaxCastle.h"
#include <array>

namespace pax
{
    class Soldier;

    struct FeedEntry { std::string Text, Cls; float Age = 0; };

    struct EndStats
    {
        int Kills = 0, Total = 0, Shots = 0, Hits = 0, Heads = 0, Alarms = 0, Charges = 0; float Longest = 0, Time = 0;
    };

    // A level's intro: it names the level and gives the briefing over a few camera moves. Level Zero's is narrated
    // by the recorded voice-over, and each of its cards stays up for as long as its narration runs (the clip
    // lengths are in IntroVoice). Level One's cards run for fixed times. A line may carry <b> and <em> runs.
    struct IntroCard
    {
        float Start = 0, End = 0; std::string Kicker, Title, Sub; std::vector<std::string> Lines;
    };

    class IntroScript
    {
    public:
        static constexpr float VoiceDelay = 0.3f;       // the narration starts this long after its card appears
        std::vector<IntroCard> Cards;
        float Length = 0;                               // seconds
        std::vector<float> Cuts;                        // the camera shot behind card i runs from Cuts[i] to Cuts[i + 1]
        // One shot per card: where the camera starts and what it looks at, then where it ends and what it looks at.
        std::vector<std::array<float, 12>> Shots;
        bool Voiced = false;

        IntroScript(const std::vector<IntroCard>& cards, const std::vector<float>& seconds, const std::vector<std::array<float, 12>>& shots, bool voiced);
        int IndexAt(float t) const;
        const IntroCard* At(float t) const { int i = IndexAt(t); return i < 0 ? nullptr : &Cards[(size_t)i]; }

        static const IntroScript* LevelZero();
        static const IntroScript* LevelOne();
    };

    class Hud
    {
    public:
        std::string ObjLine = "Breach the castle";
        int Kills = 0, Total = 0; float Alert = 0; bool Alarm = false;
        bool CaptureShow = false; float CaptureProgress = 0; std::string CaptureText;
        std::vector<FeedEntry> FeedList;
        std::string PromptKey, PromptText;
        std::string HintText; float HintT = 0;
        float MarkerT = 0; bool MarkerHead = false;
        bool ScopeOn = false; float Range = 0, Breath = 1; int Zero = 400, Zoom = 8; std::string Wind; bool Exhausted = false;
        bool ShowKeys = false, Crosshair = true, Cine = false, IsPad = false;
        int Mag = 5, Reserve = 40, Charges = 8, Stance = 0; std::string Status;
        bool MenuVisible = true, Resume = false, Ready = false, Failed = false; float LoadP = 0; std::string LoadText = "Preparing\xE2\x80\xA6";
        bool EndVisible = false, Win = false; EndStats Stats;
        float CineK = 0;            // eased 0..1, for the letterbox bars
        bool IntroOn = false; float IntroT = 0; const IntroScript* Intro = nullptr;     // the intro: which card to show comes from Intro->Cards
        int Level = 0; bool LevelSelect = false;      // which level this is, and whether the menu offers the other one

        void Loading(float p, const std::string& text) { LoadP = p; LoadText = text; }
        void SetReady() { Ready = true; LoadP = 1; }
        void ToggleKeys() { ShowKeys = !ShowKeys; }
        void ShowMenu(bool v, bool resume) { MenuVisible = v; if (resume) Resume = true; }
        void Prompt(const std::string& key, const std::string& text) { PromptKey = key; PromptText = text; }
        void Capture(float progress, const std::string& text);
        void Hitmarker(bool head) { MarkerT = 0.35f; MarkerHead = head; }
        void Feed(const std::string& text, const std::string& cls = "");
        void Hint(const std::string& text, float ms = 5000) { HintText = text; HintT = ms / 1000.0f; }
        void End(bool win, const EndStats& s) { EndVisible = true; Win = win; Stats = s; }
        void Update(float dt);
    };

    // Taking the keys: doors (opened by hand or blown in), the count of defenders still inside the walls, and the
    // strongbox in the vault of the keep, which can only be cracked once those defenders are gone.
    class Capture : public Mission
    {
        static constexpr float HOLD = 8;        // seconds at the strongbox to crack it
        Castle* castle;
        float tickT = 0; bool told = false;
        std::string Whereabouts(const Soldier* s) const;

    public:
        int Defenders = -1;

        Capture(Castle* theCastle, Player* thePlayer, Garrison* theGarrison, Hud* theHud, IAudio* theAudio, Pad* thePad);
        void TitleCamera(float t, Vector3& pos, Vector3& look) override;
        static bool InWalls(float x, float z) { return M::Abs(x) < 48.5f && M::Abs(z) < 41.5f; }
        // inside the curtain walls or the gate passage
        bool Inside() const;
        void Update(float dt) override;
        Capture* AsCapture() override { return this; }
    };
}

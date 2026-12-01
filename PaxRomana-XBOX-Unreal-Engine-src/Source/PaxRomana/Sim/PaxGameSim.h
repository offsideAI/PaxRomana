// World holds everything that is built once for a level (terrain, site, trees). GameSim is one mission: the rules,
// input handling and haptics, with no drawing or device access, so it can run headless in tests.
// Ported from Game/GameSim.cs of the C# edition.
#pragma once
#include "PaxWeapon.h"
#include "PaxEffects.h"
#include "PaxColliders.h"
#include "PaxHud.h"

namespace pax
{
    class Textures; class Vegetation; class Facility;

    class World
    {
    public:
        int Level = 0;
        Textures* Tex = nullptr; std::vector<IndexedMesh> Terrain; class Site* Site = nullptr; class Castle* Castle = nullptr; class Facility* Facility = nullptr;
        class Works* Works = nullptr; Vegetation* Veg = nullptr;
        class Colliders* Colliders = nullptr; const SoldierPartSet* SoldierParts = nullptr; const Geo* Rifle = nullptr; const Geo* Bolt = nullptr;
        std::vector<Solid*> Solids;
        struct Arena* Arena = nullptr; Vector3 Wind; LightRig Outdoor, Indoor; const IntroScript* Intro = nullptr;

        // Level Zero: the valley, the castle and the enrichment works on the horizon.
        static World* Build(const std::function<void(float, const std::string&)>& progress, bool textures = true, int grassCount = 40000);
        // Level One: the facility under BlitzScheiss Mountain. It shares the textures and the soldier and rifle
        // models with Level Zero.
        static World* BuildLevelOne(World* shared);
    };

    class GameSim
    {
        std::unique_ptr<class Garrison> ownGarrison; std::unique_ptr<class Fx> ownFx; std::unique_ptr<class Player> ownPlayer;
        std::unique_ptr<class Mission> ownMission; std::unique_ptr<class Weapon> ownWeapon;

        int introVoiced = -1;               // the last intro card whose narration was started
        float endT = -1, timeScale = 1, range = 0, rangeT = 0, edgeT = 0, spotT = 0, hintDelay = -1, titleT = 0;
        bool ltHeld = false, rtHeld = false, spotted = false;
        // kill-cam
        std::shared_ptr<Bullet> kcBullet; int kcPhase = 0; float kcT = 0, kcCooldown = 0; std::shared_ptr<Predicted> kcHit; Vector3 kcLook, kcFrom;
        bool padMode = false;

        void Reload();
        float Measure();
        void StartKillCam(const std::shared_ptr<Bullet>& b, const std::shared_ptr<Predicted>& hit);
        void EndKillCam();
        void TryFire();
        void UseDoor();
        void PadInput();
        void KeyInput();
        void AimFriction();
        void Watch();
        void Continue();
        void StartIntro();
        void SetIntroCamera();
        void SetTitleCamera();

    public:
        class World* World; class Garrison* Garrison; class Fx* Fx; IAudio* Audio; class Player* Player;
        class Mission* Mission; class Weapon* Weapon; class Colliders* Colliders; class Hud* Hud; class Pad* Pad; KeyMouse* Km;
        bool Console = false;               // running on the console: controller prompts from the start
        bool Started = false, Over = false, Win = false, RestartRequested = false;
        int LevelRequest = -1;              // set when the player asks for another level (from the menu, or after winning Level Zero)
        bool CanSwitchLevels = false;       // the menu offers the other level
        bool AlwaysKillCam = false;         // every predicted hit gets the kill-cam (used by the visual check)
        bool ShowIntro = true;              // play the level's intro before the first mission of a session
        bool Intro = false;                 // the intro is playing
        float IntroT = 0;
        float Time = 0, GameTime = 0, Clock = 0; int Alarms = 0;
        bool KcActive = false; Camera KillCam;
        // what the renderer needs besides the objects above
        float GradeScope = 0, GradeFlash = 0;

        GameSim(class World* world, IAudio* audio, class Pad* pad, KeyMouse* km, class Hud* hud);
        ~GameSim();

        class Capture* CaptureMission() { return Mission->AsCapture(); }        // the Level Zero mission, or null
        class Sabotage* SabotageMission() { return Mission->AsSabotage(); }     // the Level One mission, or null
        Camera& ActiveCam() { return KcActive ? KillCam : Player->Cam; }
        const Bullet* KcBullet() const { return kcBullet.get(); }
        bool Paused() const { return Started && !Player->Enabled && !Over; }
        // true while a mouse player is in the game: the platform hides and captures the cursor
        bool WantMouseCapture() const { return Player->Enabled && !padMode; }

        void OnKill(const HitResult& r);
        // An explosive charge goes off at p: fireball, blast radius, breached doors, and a rumble that arrives with the sound.
        void Explode(Vector3 at, float dist, float delay);
        // input: controller first, with keyboard and mouse twins
        void Trigger();
        void TriggerExplosive();
        // Playing or paused.
        void SetPlaying(bool on);
        void Begin(bool viaPad);
        void EndIntro();
        // One frame of the game. The platform has already filled Pad and Km for this frame.
        void Frame(float dtReal);
    };
}

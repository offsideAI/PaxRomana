// What every level has in common. A level is a place (a Site: its geometry, footprints, doors and moving props),
// the ground under it (an Arena), its light (a LightRig) and its rules (a Mission). Level Zero is the castle
// (PaxCastle, Capture in PaxHud); Level One is the facility under the mountain (PaxLevelOne).
// Ported from Game/Level.cs of the C# edition.
#pragma once
#include "PaxBuilder.h"
#include "PaxInput.h"

namespace pax
{
    class Player; class Garrison; class Hud; class Capture; class Sabotage;

    // Something that moves or changes while the level runs: a crate, a pressure plate, a mirror, a lamp. The renderer
    // uploads Shape once and draws it each frame with the current World, Colour and Visible.
    struct Prop
    {
        Geo Shape; Matrix World; Vector3 Colour = Vector3::One();
        bool Lit = true, Visible = true, TwoSided = false;
        float Spec = 0;
    };

    // A straight beam of light, drawn additively.
    struct Beam { Vector3 A, B; Vector3 Colour; float Width = 0; };

    // A glow drawn as a soft sprite: a lamp, a status light.
    struct Glow { Vector3 Pos; float Size = 0; Color Colour; };

    class Site
    {
    public:
        Builder B;
        std::vector<Solid*> Solids;
        std::vector<Door*> Doors;
        std::vector<Banner> Banners;
        std::vector<Vector3> Smoke, Torches;
        std::vector<Prop*> Props;
        std::vector<Beam> Beams;            // rebuilt by the mission every frame
        std::vector<Glow> Glows;            // rebuilt by the mission every frame

        virtual ~Site() {}
        // Puts the doors back to how a mission starts.
        virtual void Reset();

    protected:
        // Each leaf swings on a hinge; the door's solid blocks the doorway until the door is open.
        // leaves: pivot x, pivot z, width, closed angle, open angle. floor is the height the door stands on.
        Door* AddDoor(const std::string& name, bool iron, float h, float x0, float x1, float z0, float z1, const std::vector<std::vector<float>>& leaves, float floor);
    };

    // The ground the player walks on and bullets land in.
    struct Arena
    {
        std::function<float(float, float)> Ground;      // height of the ground under (x, z)
        float X0 = 0, X1 = 0, Z0 = 0, Z1 = 0;           // the playable rectangle
        bool Water = false;                             // ground below y = 0 is under water (the river)
        bool Bridge = false;                            // the river bridge of Level Zero
        Vector3 Spawn; float SpawnYaw = 0;
        std::string EdgeHint;
    };

    struct LightRig
    {
        Vector3 Sun, SunDir, Sky, Bounce, BounceFrom, Ambient, Fog; float FogStart = 0, FogEnd = 0;
        static LightRig Outdoor();
        static LightRig Lerp(const LightRig& a, const LightRig& b, float k);
    };

    // The rules of one level: what the objective is, what the use button does, what a bullet or a blast changes.
    // The doors are common to every level, so they are handled here.
    class Mission
    {
    protected:
        Site* site; Player* player; Garrison* garrison; Hud* hud; IAudio* audio; Pad* pad;

    public:
        float Progress = 0; bool Done = false; int Stage = -1;
        Door* NearDoor = nullptr;
        float EndDelay = 3;         // seconds between Done and the end screen
        float Outdoors = 1;         // 0 deep inside, 1 under the sky: blends the light and the haze

        Mission(Site* theSite, Player* thePlayer, Garrison* theGarrison, Hud* theHud, IAudio* theAudio, Pad* thePad)
            : site(theSite), player(thePlayer), garrison(theGarrison), hud(theHud), audio(theAudio), pad(thePad) {}
        virtual ~Mission() {}

        virtual void Update(float dt) = 0;
        // The use button (A, or O on the keyboard). Returns true if it did something.
        virtual bool Use() { return UseDoor(); }
        // An explosion at p.
        virtual void Blast(Vector3 p) { BlastDoors(p); }
        // A round landed on masonry, timber or the ground at p.
        virtual void BulletHit(Vector3 p) {}
        // Where the camera sits behind the title menu.
        virtual void TitleCamera(float t, Vector3& pos, Vector3& look) = 0;
        // Which mission this is (there is no run-time type information in an Unreal build).
        virtual Capture* AsCapture() { return nullptr; }
        virtual Sabotage* AsSabotage() { return nullptr; }

        // open or close the nearest door
        bool UseDoor();

    protected:
        void Objective(const std::string& text);
        const char* Key() const;
        // Swings the doors towards open or closed and finds the one the player could operate by hand.
        void UpdateDoors(float dt);
        // An explosion at p: doors within reach are blown off their hinges for good. Doors a machine holds shut are
        // too heavy for that.
        int BlastDoors(Vector3 p);

    private:
        std::string objective;
    };
}

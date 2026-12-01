// Level One: the enrichment facility under BlitzScheiss Mountain. The agent arrives in the service lock, has to get
// through four interlocks (weight on a plate, a beam steered by mirrors, three targets lit at once, a crate carried
// across a gap through a pair of linked gates), clears the centrifuge hall, plants a device at the cascade controls,
// escapes up the service tunnel and sets the device off from outside the mountain.
//
// Facility is the place: rooms, doors and the things that move. Sabotage is the rules.
// Ported from Game/LevelOne.cs of the C# edition.
#pragma once
#include "PaxCastle.h"

namespace pax
{
    struct Crate { Vector3 Pos, Home; bool Carried = false; struct Solid* Solid = nullptr; struct Prop* Prop = nullptr; };
    struct Plate { float X = 0, Z = 0; bool Down = false; struct Prop* Prop = nullptr; };
    struct Mirror { float X = 0, Z = 0; int Kind = 0; struct Prop* Prop = nullptr; };       // Kind 0 turns east to south, 1 turns east to north
    struct Target { Vector3 Pos; float LitT = 0; struct Prop* Prop = nullptr; };
    struct Gate { float X = 0, Z = 0, Nx = 0; struct Prop* Prop = nullptr; };               // Nx: which way it faces along x (+1 or -1)

    class Facility : public Site
    {
        static constexpr float T = 1;                // wall thickness

        void Run(bool alongX, float a, float b, float c0, float c1, float y0, float y1, const std::vector<Gap>& gaps, const std::string& key);
        void Seg(bool alongX, float u0, float u1, float c0, float c1, float ya, float yb, bool solid, const std::string& key);
        // A room given by its inside: x0..x1, z0..z1, height h. The walls stand outside that, one metre thick, with
        // door openings where asked. Lamps hang in a grid under the ceiling.
        void Room(float x0, float x1, float z0, float z1, float h, const std::vector<Gap>& n, const std::vector<Gap>& s, const std::vector<Gap>& e, const std::vector<Gap>& w, bool floor = true);
        // A double door in a wall that runs along x, in the doorway centred on x = 0, swinging away to the north.
        Door* DoorAt(const std::string& name, float z, bool isAuto);
        struct Prop* AddProp(const Geo& shape, const Matrix& world, bool lit);
        void Make();

    public:
        static constexpr float FY = 100;             // floor height
        static constexpr float HubX = 0, HubZ = -142, HubR = 2.4f;                      // the cascade controls
        static constexpr float TunnelZ = -142, MouthX = 96, DetonateX = 112;            // the service tunnel and the way out
        static constexpr float BlastDoorX = 60;
        static const std::vector<std::string>& Keys();

        Crate* Crates[2] = {};
        Plate* Plates[2] = {};
        Mirror* Mirrors[2] = {};
        Target* Targets[3] = {};
        Gate* Gates[2] = {};
        Target* Release = nullptr;                    // the blast door's lock: shoot it
        Door* LockDoor = nullptr; Door* BlastDoor = nullptr; Door* HallExit = nullptr; Door* Interlock[4] = {};
        std::vector<Vector3> Lamps;
        struct Prop* Emitter = nullptr; struct Prop* Receiver = nullptr; struct Prop* Device = nullptr; struct Prop* HubRing = nullptr; struct Prop* ArrivalPad = nullptr;
        std::vector<struct Prop*> Rotors;
        static const Vector3 EmitterPos, ReceiverPos;
        IndexedMesh Mountain;

        // ---- the ground ----
        static float TunnelFloor(float x) { return FY + 12 * M::Clamp((x - 30) / 60); }
        // The mountainside: a ledge at the tunnel mouth, falling away to the east, and the mountain rising behind it.
        static float Outside(float x, float z);
        static float FloorAt(float x, float z);

        static Facility* Build();
        // Puts everything back to how the level starts.
        void Reset() override;
        static Arena* MakeArena();
        // Cold strip lighting inside; the summer sky outside.
        static LightRig Indoor();
        // The guards in the centrifuge hall.
        void Post(Garrison* g);
    };

    class Sabotage : public Mission
    {
        static constexpr float FY = Facility::FY;
        static constexpr float PLANT = 6;           // seconds at the controls to plant the device
        static constexpr float LIT = 8;             // seconds a target stays lit
        Facility* f;
        int action = 0; int actionIndex = 0; float gateT = 0, tickT = 0, spin = 1, t = 0; bool toldBlast = false, toldHall = false, lastFar = false;

        Vector3 Ahead(float d) const;
        void Drop();
        void OpenBlastDoor();
        void Solve(int i, const std::string& what);
        // The beam leaves the emitter going east and turns at each mirror it meets. Returns true if it ends in the receiver.
        bool TraceBeam();

    public:
        bool Solved[4] = {};
        bool Planted = false, BlastOpen = false;
        int Guards = -1, Carrying = -1;
        bool BeamHome = false;                      // the beam reaches the receiver
        std::function<void()> Detonated;            // the game adds the fireworks

        Sabotage(Facility* facility, Player* thePlayer, Garrison* theGarrison, Hud* theHud, IAudio* theAudio, Pad* thePad);
        void TitleCamera(float time, Vector3& pos, Vector3& look) override;
        bool Use() override;
        void BulletHit(Vector3 p) override;
        void Blast(Vector3 p) override;
        void Update(float dt) override;
        Sabotage* AsSabotage() override { return this; }
    };
}

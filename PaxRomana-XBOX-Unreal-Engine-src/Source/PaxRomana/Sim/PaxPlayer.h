// First-person controller: free roam on foot (walk / crouch / prone, wade and swim, cross the bridge), scope sway
// and breath control. Looks with the right stick, the mouse or the arrow keys.
// Ported from Game/Player.cs of the C# edition.
#pragma once
#include "PaxLevel.h"

namespace pax
{
    class Soldier;

    class Camera
    {
    public:
        Matrix World;                           // orientation and position
        float Fov = 68, Near = 0.25f;
        Vector3 Pos() const { return World.Translation(); }
        Vector3 Forward() const { return World.Forward(); }
        Vector3 Right() const { return World.Right(); }
        Vector3 Up() const { return World.Up(); }
        Matrix View() const { return Matrix::Invert(World); }

        void SetEuler(Vector3 pos, float pitch, float yaw, float roll)
        {
            World = Matrix::CreateRotationZ(roll) * Matrix::CreateRotationX(pitch) * Matrix::CreateRotationY(yaw) * Matrix::CreateTranslation(pos);
        }
        void LookAt(Vector3 pos, Vector3 target)
        {
            Vector3 f = target - pos;
            if (f.LengthSquared() < 1e-8f) f = Vector3::Forward();
            f.Normalize();
            Vector3 up = M::Abs(f.Y) > 0.999f ? Vector3::Forward() : Vector3::Up();
            World = Matrix::CreateWorld(pos, f, up);
        }
    };

    class Player
    {
        const std::vector<Solid*>* solids; IAudio* audio; const std::vector<Soldier*>* soldiers; Pad* pad; KeyMouse* km;
        const Arena* arena;
        bool padSprint = false; float turnT = 0, stepAcc = 0, beatT = 0, swayX = 0, swayY = 0, lookT = 0;

        // Keep the player out of walls, trees, boulders, tents and living soldiers, on the bridge deck, and inside the valley.
        void Collide();

    public:
        static constexpr float BASE_FOV = 68;

        Camera Cam;
        Vector3 Pos;
        bool OnBridge = false, Swimming = false, Enabled = false, Scoped = false, Holding = false, Sprinting = false; float Depth = 0;
        bool AlwaysSteady = false;          // no scope sway (used by the tests and the visual check)
        bool Aiming = false;                // the scope is being raised or is up: aiming always wins over running
        float Yaw = 0, Pitch = -0.1f, Eye = 1.7f, Kick = 0, KickYaw = 0, Breath = 1, Exhausted = 0, Zoom = 8, Bob = 0, MoveAmt = 0, AimSlow = 1, Shake = 0, T = 0;
        int Stance = 0;
        std::function<void()> OnEdge, OnHeartbeat;

        Player(const Arena* theArena, const std::vector<Solid*>* theSolids, IAudio* theAudio, const std::vector<Soldier*>* theSoldiers, Pad* thePad, KeyMouse* theKm);

        Vector3 Forward() const { return Cam.Forward(); }
        void ToggleStance(int which) { if (!Swimming) Stance = Stance == which ? 0 : which; }
        void Update(float dt);
    };
}

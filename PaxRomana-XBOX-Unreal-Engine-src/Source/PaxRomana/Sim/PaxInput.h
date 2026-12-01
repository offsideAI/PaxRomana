// Controller input and haptics, plus the keyboard and mouse state. The platform layer fills these each frame;
// nothing here touches a device, so tests can drive them. Ported from Game/Input.cs of the C# edition.
#pragma once
#include "PaxCore.h"

namespace pax
{
    // Button indices follow the standard gamepad layout.
    namespace Btn
    {
        const int A = 0, B = 1, X = 2, Y = 3, LB = 4, RB = 5, LT = 6, RT = 7, VIEW = 8, MENU = 9, L3 = 10, R3 = 11, UP = 12, DOWN = 13, LEFT = 14, RIGHT = 15;
    }

    class Pad
    {
        struct Pulse { float Low, High, Lt, Rt, Dur, T; bool Decay; };
        float btn[16] = {}, prev[16] = {};
        std::vector<Pulse> fx;

    public:
        float Axes[4] = {};         // left x, left y, right x, right y (y is positive downwards)
        bool Connected = false;     // a controller is present
        bool Active = false;        // the controller was the last device used (drives the button prompts)
        bool Enabled = true;
        float Out[4] = {};          // low motor, high motor, left trigger, right trigger (0..1)

        // Call once per frame with the controller's current state (axes[4], buttons[16] as 0..1), or connected = false.
        void SetState(bool connected, const float* axes, const float* buttons);

        float Value(int i) const { return btn[i]; }
        bool Down(int i) const { return btn[i] > 0.5f; }
        bool Pressed(int i) const { return btn[i] > 0.5f && prev[i] <= 0.5f; }
        bool Released(int i) const { return btn[i] <= 0.5f && prev[i] > 0.5f; }

        // Stick with a radial dead zone, rescaled so movement starts from zero at its edge. which: 0 = left, 1 = right.
        void Stick(int which, float& x, float& y) const;

        // Queue a haptic pulse. low / high are the heavy and light body motors, lt / rt the trigger motors (0..1).
        // ms is the length, delay (ms) postpones it, decay fades it out instead of cutting it off.
        void Rumble(float low = 0, float high = 0, float lt = 0, float rt = 0, float ms = 100, float delay = 0, bool decay = false);
        void Stop() { fx.clear(); }
        int Pending() const { return (int)fx.size(); }

        // Mixes the active pulses into Out; the platform layer sends Out to the controller.
        void Update(float dt);
    };

    enum class K
    {
        W, A, S, D, Left, Right, Up, Down, Shift, C, Z, R, E, Q, F, G, H, O, X, Space, Enter, Plus, Minus, Escape, BracketL, BracketR,
        Count
    };

    class KeyMouse
    {
    public:
        bool Down[(int)K::Count] = {}, Hit[(int)K::Count] = {};
        float MouseDX = 0, MouseDY = 0;                 // pixels moved this frame while the mouse is captured
        bool LeftHit = false, MiddleHit = false, RightDown = false, RightHit = false, RightReleased = false;
        int Wheel = 0;                                  // +1 / -1 notches this frame
        bool AnyInput = false;                          // a key or mouse button was used this frame

        bool IsDown(K k) const { return Down[(int)k]; }
        bool Pressed(K k) const { return Hit[(int)k]; }
        void Clear();
    };

    class IAudio
    {
    public:
        virtual ~IAudio() {}
        virtual void Shot() = 0;
        virtual void Bolt(float delay) = 0;
        virtual void Reload() = 0;
        virtual void Dry() = 0;
        virtual void Impact(const std::string& kind, float delay, float dist) = 0;
        virtual void Hit(bool head) = 0;
        virtual void Horn() = 0;
        virtual void Heartbeat() = 0;
        virtual void Launch() = 0;
        virtual void Explosion(float delay, float dist) = 0;
        virtual void Door() = 0;
        virtual void Loot() = 0;
        virtual void Step() = 0;
        virtual void Voice(int clip) = 0;       // start a voice-over clip (index into IntroVoice::Files), replacing any that is playing
        virtual void StopVoice() = 0;
    };

    class NullAudio : public IAudio
    {
    public:
        int Shots = 0, Explosions = 0, Voices = 0, VoiceStops = 0, LastVoice = -1;
        void Shot() override { Shots++; }
        void Bolt(float) override {}
        void Reload() override {}
        void Dry() override {}
        void Impact(const std::string&, float, float) override {}
        void Hit(bool) override {}
        void Horn() override {}
        void Heartbeat() override {}
        void Launch() override {}
        void Explosion(float, float) override { Explosions++; }
        void Door() override {}
        void Loot() override {}
        void Step() override {}
        void Voice(int clip) override { Voices++; LastVoice = clip; }
        void StopVoice() override { VoiceStops++; }
    };

    // The intro narration: file names under the voice folder and the length of each clip in seconds.
    namespace IntroVoice
    {
        const int Count = 4;
        extern const char* const Folder;
        extern const char* const Files[Count];
        extern const float Seconds[Count];
    }
}

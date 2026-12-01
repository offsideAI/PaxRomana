#include "PaxInput.h"

namespace pax
{
    namespace IntroVoice
    {
        const char* const Folder = "Voice";
        const char* const Files[Count] = { "intro1.wav", "intro2.wav", "intro3.wav", "intro4.wav" };
        const float Seconds[Count] = { 4.69f, 11.74f, 8.84f, 7.14f };
    }

    static const float PadDeadZone = 0.16f;

    void Pad::SetState(bool connected, const float* axes, const float* buttons)
    {
        for (int i = 0; i < 16; i++) prev[i] = btn[i];
        Connected = connected;
        for (int i = 0; i < 4; i++) Axes[i] = connected ? axes[i] : 0;
        for (int i = 0; i < 16; i++) btn[i] = connected ? buttons[i] : 0;
        if (connected && !Active)
        {
            if (M::Hypot(Axes[0], Axes[1]) > 0.5f || M::Hypot(Axes[2], Axes[3]) > 0.5f) Active = true;
            for (int i = 0; i < 16; i++) if (btn[i] > 0.5f) Active = true;
        }
    }

    void Pad::Stick(int which, float& x, float& y) const
    {
        float ax = Axes[which * 2], ay = Axes[which * 2 + 1], m = M::Hypot(ax, ay);
        if (m < PadDeadZone) { x = 0; y = 0; return; }
        float k = M::Min(1, (m - PadDeadZone) / (1 - PadDeadZone)) / m;
        x = ax * k; y = ay * k;
    }

    void Pad::Rumble(float low, float high, float lt, float rt, float ms, float delay, bool decay)
    {
        if (!Enabled) return;
        if (fx.size() > 24) fx.erase(fx.begin());
        Pulse p; p.Low = low; p.High = high; p.Lt = lt; p.Rt = rt; p.Dur = ms / 1000.0f; p.T = -delay / 1000.0f; p.Decay = decay;
        fx.push_back(p);
    }

    void Pad::Update(float dt)
    {
        float l = 0, h = 0, lt = 0, rt = 0; size_t n = 0;
        for (size_t i = 0; i < fx.size(); i++)
        {
            Pulse e = fx[i];
            e.T += dt;
            if (e.T >= e.Dur) continue;
            fx[n++] = e;
            if (e.T < 0) continue;
            float k = e.Decay ? 1 - e.T / e.Dur : 1;
            l += e.Low * k; h += e.High * k; lt += e.Lt * k; rt += e.Rt * k;
        }
        fx.resize(n);
        Out[0] = M::Min(1, l); Out[1] = M::Min(1, h); Out[2] = M::Min(1, lt); Out[3] = M::Min(1, rt);
    }

    void KeyMouse::Clear()
    {
        for (int i = 0; i < (int)K::Count; i++) { Down[i] = false; Hit[i] = false; }
        MouseDX = MouseDY = 0; LeftHit = MiddleHit = RightDown = RightHit = RightReleased = false; Wheel = 0; AnyInput = false;
    }
}

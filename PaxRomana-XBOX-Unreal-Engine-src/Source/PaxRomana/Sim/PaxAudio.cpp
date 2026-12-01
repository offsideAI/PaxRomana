// Sound. Ported from Game/Audio.cs of the C# edition.
#include "PaxAudio.h"
#include <cmath>

namespace pax
{
    namespace
    {
        const double AudPi = 3.14159265358979323846;
        std::vector<float> AudWhite, AudBrown;      // two seconds of white and of brown noise, shared by every clip
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Synth
    // ---------------------------------------------------------------------------------------------------------------

    Synth::Random::Random(int seed)
    {
        // (the subtractions are done unsigned where the C# relies on int arithmetic wrapping round)
        const int maxValue = 2147483647;
        for (int i = 0; i < 56; i++) seedArray[i] = 0;
        int subtraction = seed == -maxValue - 1 ? maxValue : (seed < 0 ? -seed : seed);
        int mj = 161803398 - subtraction;
        seedArray[55] = mj;
        int mk = 1, ii = 0;
        for (int i = 1; i < 55; i++)
        {
            if ((ii += 21) >= 55) ii -= 55;
            seedArray[ii] = mk;
            mk = (int)((uint32_t)mj - (uint32_t)mk);
            if (mk < 0) mk += maxValue;
            mj = seedArray[ii];
        }
        for (int k = 1; k < 5; k++)
            for (int i = 1; i < 56; i++)
            {
                int n = i + 30; if (n >= 55) n -= 55;
                seedArray[i] = (int)((uint32_t)seedArray[i] - (uint32_t)seedArray[1 + n]);
                if (seedArray[i] < 0) seedArray[i] += maxValue;
            }
        inext = 0; inextp = 21;
    }

    double Synth::Random::NextDouble()
    {
        const int maxValue = 2147483647;
        int locINext = inext; if (++locINext >= 56) locINext = 1;
        int locINextp = inextp; if (++locINextp >= 56) locINextp = 1;
        int retVal = (int)((uint32_t)seedArray[locINext] - (uint32_t)seedArray[locINextp]);
        if (retVal == maxValue) retVal--;
        if (retVal < 0) retVal += maxValue;
        seedArray[locINext] = retVal;
        inext = locINext; inextp = locINextp;
        return retVal * (1.0 / maxValue);
    }

    int Synth::Random::Next(int n) { return (int)(NextDouble() * n); }

    Synth::Synth(float seconds, int seed) : dry((size_t)(int)(seconds * (float)SR)), wet(dry.size()), rng(seed) {}

    void Synth::Sources()
    {
        if (!AudWhite.empty()) return;
        Random r(12345);
        int len = SR * 2; std::vector<float> w((size_t)len), b((size_t)len); float last = 0;
        for (int i = 0; i < len; i++) { w[(size_t)i] = (float)(r.NextDouble() * 2 - 1); last = (last + 0.02f * w[(size_t)i]) / 1.02f; b[(size_t)i] = last * 3.5f; }
        AudBrown = b; AudWhite = w;
    }

    // gain envelope of a burst: quick exponential attack, exponential decay to silence at dur
    float Synth::Env(float tau, float dur, float gain, float attack)
    {
        if (tau < 0 || tau >= dur) return 0;
        if (tau < attack) return 0.0001f * M::Pow(gain / 0.0001f, tau / attack);
        return gain * M::Pow(0.0001f / gain, (tau - attack) / (dur - attack));
    }

    void Synth::Noise(const std::vector<float>& src, float t, float dur, int type, float f0, float f1, float gain, float q, float attack, float send, bool flat)
    {
        int srcLen = (int)src.size(), dryLen = (int)dry.size();
        int start = (int)(t * (float)SR), n = (int)(dur * (float)SR), off = rng.Next(srcLen);
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0, b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        f1 = M::Max(20, f1); q = M::Max(0.5f, q);
        for (int i = 0; i < n && start + i < dryLen; i++)
        {
            if ((i & 15) == 0)
            {
                float f = f0 * M::Pow(f1 / f0, (float)i / (float)n);
                double w0 = 2 * AudPi * (double)M::Min(f, (float)SR * 0.45f) / SR, cs = std::cos(w0), al = std::sin(w0) / (double)(2 * q), a0 = 1 + al;
                if (type == LP) { b0 = (float)((1 - cs) / 2 / a0); b1 = (float)((1 - cs) / a0); b2 = b0; }
                else if (type == HP) { b0 = (float)((1 + cs) / 2 / a0); b1 = (float)(-(1 + cs) / a0); b2 = b0; }
                else { b0 = (float)(al / a0); b1 = 0; b2 = -b0; }
                a1 = (float)(-2 * cs / a0); a2 = (float)((1 - al) / a0);
            }
            float x = src[(size_t)((off + i) % srcLen)];
            float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            float s = y * (flat ? gain : Env((float)i / (float)SR, dur, gain, attack));
            dry[(size_t)(start + i)] += s; wet[(size_t)(start + i)] += s * send;
        }
    }

    void Synth::Tone(float t, float dur, int wave, float f0, float f1, float gain, float send, float attack)
    {
        int dryLen = (int)dry.size();
        int start = (int)(t * (float)SR), n = (int)(dur * (float)SR); double ph = 0;
        f1 = M::Max(20, f1);
        for (int i = 0; i < n && start + i < dryLen; i++)
        {
            float f = f0 * M::Pow(f1 / f0, (float)i / (float)n);
            ph += (double)(f / (float)SR); ph -= std::floor(ph);
            float v = wave == SINE ? (float)std::sin(ph * 2 * AudPi) : wave == SQUARE ? (ph < 0.5 ? 1.0f : -1.0f) : wave == TRI ? (float)(4 * std::fabs(ph - 0.5) - 1) : (float)(2 * ph - 1);
            float s = v * Env((float)i / (float)SR, dur, gain, attack);
            dry[(size_t)(start + i)] += s; wet[(size_t)(start + i)] += s * send;
        }
    }

    // one sustained horn note: sawtooth harmonics through a low-pass, linear swell and release
    void Synth::Horn(float t, float freq, float len)
    {
        const float harmonics[3] = { 1.0f, 2.005f, 3.01f };
        int dryLen = (int)dry.size();
        for (float k : harmonics)
        {
            int start = (int)(t * (float)SR), n = (int)(len * (float)SR); double ph = 0; float lp = 0, peak = 0.09f / k;
            float a = 1 - (float)std::exp(-2 * AudPi * 820 / SR);
            for (int i = 0; i < n && start + i < dryLen; i++)
            {
                ph += (double)(freq * k / (float)SR); ph -= std::floor(ph);
                lp += ((float)(2 * ph - 1) - lp) * a;
                float tau = (float)i / (float)SR, g = tau < 0.25f ? peak * tau / 0.25f : tau > len - 0.2f ? peak * (len - tau) / 0.2f : peak;
                dry[(size_t)(start + i)] += lp * g * 2; wet[(size_t)(start + i)] += lp * g * 2;
            }
        }
    }

    // master lifts the quiet mechanical sounds so they carry on a television; tanh keeps loud ones from clipping.
    // Schroeder reverb on the send bus (four damped combs, two all-passes), mixed back in: the valley's echo.
    std::vector<int16_t> Synth::Finish(float master, float reverb)
    {
        size_t len = dry.size();
        std::vector<float> outp(len);
        bool any = false;
        for (size_t i = 0; i < len; i++) if (wet[i] != 0) { any = true; break; }
        if (any)
        {
            std::vector<float> acc(len);
            const float combs[4] = { 29.7f, 37.1f, 41.1f, 43.7f };
            for (float ms : combs)
            {
                int d = (int)(ms * (float)SR / 1000.0f); float g = (float)std::pow(10.0, -3.0 * (double)(ms / 1000.0f) / 2.4), lp = 0;
                std::vector<float> buf((size_t)d); int p = 0;
                for (size_t i = 0; i < len; i++)
                {
                    float y = buf[(size_t)p];
                    lp += (y - lp) * 0.45f;
                    buf[(size_t)p] = wet[i] + lp * g; p = (p + 1) % d;
                    acc[i] += y * 0.25f;
                }
            }
            const float allPasses[2] = { 5.0f, 1.7f };
            for (float ms : allPasses)
            {
                int d = (int)(ms * (float)SR / 1000.0f); std::vector<float> buf((size_t)d); int p = 0;
                for (size_t i = 0; i < len; i++)
                {
                    float bo = buf[(size_t)p], x = acc[i], y = -0.7f * x + bo;
                    buf[(size_t)p] = x + 0.7f * y; p = (p + 1) % d;
                    acc[i] = y;
                }
            }
            for (size_t i = 0; i < len; i++) outp[i] = acc[i] * reverb;
        }
        std::vector<int16_t> pcm(len);
        for (size_t i = 0; i < len; i++) pcm[i] = (int16_t)(std::tanh((double)((dry[i] + outp[i]) * master)) * 32000);
        // a short fade at the very end, so a clipped tail never clicks
        int fade = M::MinI((int)len, SR / 50);
        for (int i = 0; i < fade; i++) { size_t at = len - 1 - (size_t)i; pcm[at] = (int16_t)((float)pcm[at] * (float)i / (float)fade); }
        return pcm;
    }

    std::vector<SynthSound> Synth::RenderAll()
    {
        Sources();
        const std::vector<float>& white = AudWhite; const std::vector<float>& brown = AudBrown;
        std::vector<SynthSound> c;

        {
            Synth s(6.0f, 1);
            s.Noise(white, 0, 0.16f, HP, 1800.0f, 900.0f, 1.0f, 0.8f, 0.002f, 0.5f);
            s.Noise(white, 0, 0.55f, LP, 2600.0f, 120.0f, 1.3f, 0.8f, 0.002f, 0.8f);
            s.Tone(0, 0.3f, SINE, 140.0f, 38.0f, 1.2f, 0.3f);
            s.Noise(brown, 1.15f, 0.9f, LP, 900.0f, 150.0f, 0.5f, 0.8f, 0.08f, 0.6f);       // slap-back from the castle walls
            s.Noise(brown, 2.3f, 1.4f, LP, 500.0f, 100.0f, 0.28f, 0.8f, 0.2f, 0.6f);        // then the far hills
            c.push_back({ "shot", s.Finish() });
        }
        {
            Synth s(0.6f, 2);
            const float clicks[4][3] = { { 0.0f, 3200.0f, 0.3f }, { 0.13f, 1900.0f, 0.4f }, { 0.36f, 2300.0f, 0.4f }, { 0.5f, 3600.0f, 0.32f } };
            for (const float* k : clicks)
            { s.Noise(white, k[0], 0.05f, BP, k[1], k[1] * 0.7f, k[2], 3.0f); s.Tone(k[0], 0.04f, SQUARE, k[1] * 0.5f, k[1] * 0.3f, 0.05f); }
            c.push_back({ "bolt", s.Finish(1.8f) });
        }
        {
            Synth s(2.4f, 3);
            const float clicks[5][2] = { { 0.2f, 1500.0f }, { 0.9f, 900.0f }, { 1.5f, 2100.0f }, { 2.0f, 2800.0f }, { 2.15f, 2000.0f } };
            for (const float* k : clicks) s.Noise(white, k[0], 0.07f, BP, k[1], k[1] * 0.6f, 0.4f, 2.5f);
            c.push_back({ "reload", s.Finish(1.8f) });
        }

        { Synth s(0.06f, 4); s.Noise(white, 0, 0.03f, BP, 2500.0f, 2000.0f, 0.25f, 4.0f); c.push_back({ "dry", s.Finish(2.2f) }); }

        { Synth s(2.0f, 5); s.Tone(0, 0.16f, SINE, 120.0f, 50.0f, 0.7f, 0.4f); s.Noise(brown, 0, 0.12f, LP, 700.0f, 200.0f, 0.6f, 0.8f, 0.002f, 0.4f); c.push_back({ "flesh", s.Finish() }); }
        { Synth s(2.4f, 6); s.Noise(white, 0, 0.09f, BP, 3400.0f, 1500.0f, 0.5f, 2.0f, 0.002f, 0.8f); s.Tone(0.02f, 0.5f, SINE, 3000.0f, 900.0f, 0.1f, 0.9f); c.push_back({ "stone", s.Finish(1.4f) }); }
        { Synth s(2.0f, 7); s.Noise(brown, 0, 0.2f, LP, 600.0f, 120.0f, 0.6f, 0.8f, 0.002f, 0.5f); c.push_back({ "dirt", s.Finish(1.4f) }); }

        { Synth s(0.1f, 8); s.Tone(0, 0.07f, TRI, 1300.0f, 1000.0f, 0.18f); c.push_back({ "hit", s.Finish(1.6f) }); }
        { Synth s(0.2f, 9); s.Tone(0, 0.07f, TRI, 1900.0f, 1500.0f, 0.18f); s.Tone(0.06f, 0.1f, TRI, 2500.0f, 2300.0f, 0.14f); c.push_back({ "hithead", s.Finish(1.6f) }); }

        {
            Synth s(9.0f, 10);
            s.Horn(1.2f, 147.0f, 1.8f); s.Horn(3.2f, 147.0f, 0.7f); s.Horn(4.0f, 196.0f, 2.4f);
            c.push_back({ "horn", s.Finish() });
        }

        { Synth s(0.35f, 11); s.Tone(0, 0.12f, SINE, 62.0f, 40.0f, 0.5f); s.Tone(0.17f, 0.12f, SINE, 54.0f, 36.0f, 0.35f); c.push_back({ "heartbeat", s.Finish() }); }

        { Synth s(2.2f, 12); s.Tone(0, 0.26f, SINE, 190.0f, 48.0f, 0.9f, 0.3f); s.Noise(white, 0, 0.24f, BP, 1000.0f, 220.0f, 0.5f, 0.8f, 0.002f, 0.4f); c.push_back({ "launch", s.Finish() }); }

        {
            Synth s(4.6f, 13);
            s.Tone(0, 0.9f, SINE, 92.0f, 24.0f, 1.4f, 0.6f);
            s.Noise(brown, 0, 1.7f, LP, 900.0f, 60.0f, 1.3f, 0.8f, 0.004f, 0.8f);
            s.Noise(white, 0, 0.35f, BP, 2200.0f, 300.0f, 0.5f, 0.8f, 0.002f, 0.5f);
            c.push_back({ "explosion", s.Finish() });
        }

        { Synth s(0.75f, 14); s.Noise(brown, 0, 0.55f, BP, 260.0f, 520.0f, 0.3f, 6.0f, 0.05f); s.Noise(brown, 0.5f, 0.16f, LP, 300.0f, 80.0f, 0.5f); c.push_back({ "door", s.Finish(2.2f) }); }
        {
            Synth s(0.6f, 15);
            const float chime[3] = { 1320.0f, 1760.0f, 2640.0f };
            for (int i = 0; i < 3; i++) { float f = chime[i]; s.Tone((float)i * 0.07f, 0.35f, SINE, f, f, 0.12f); }
            c.push_back({ "loot", s.Finish(1.8f) });
        }
        for (int i = 0; i < 3; i++) { Synth s(0.14f, 16 + i); s.Noise(brown, 0, 0.11f, BP, (float)(500 + i * 130), 250.0f, 0.22f, 0.7f); c.push_back({ "step" + std::to_string(i), s.Finish(3.0f) }); }

        // wind in the frozen grass: eight seconds, cross-faded so it loops without a seam
        {
            const float len = 8, over = 1;
            Synth s(len + over, 20);
            s.Noise(brown, 0, len + over, BP, 420.0f, 420.0f, 1.0f, 0.5f, 0.002f, 0, true);
            int n = (int)(len * (float)SR), o = (int)(over * (float)SR); std::vector<int16_t> loop((size_t)n);
            for (int i = 0; i < n; i++)
            {
                float gust = 0.22f + 0.1f * (float)std::sin(2 * AudPi * i / n) + 0.05f * (float)std::sin(2 * AudPi * i / n * 3 + 1.3);
                float v = s.dry[(size_t)i];
                if (i < o) { float k = (float)i / (float)o; v = v * k + s.dry[(size_t)(n + i)] * (1 - k); }
                loop[(size_t)i] = (int16_t)M::Max(-32000.0f, M::Min(32000.0f, v * gust * 32000.0f));
            }
            c.push_back({ "wind", loop });
        }
        return c;
    }

    int Synth::Find(const std::vector<SynthSound>& sounds, const std::string& name)
    {
        for (size_t i = 0; i < sounds.size(); i++) if (sounds[i].Name == name) return (int)i;
        return -1;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Wav
    // ---------------------------------------------------------------------------------------------------------------

    namespace
    {
        int AudInt16(const std::vector<uint8_t>& b, int p) { return (int)(int16_t)(uint16_t)(b[(size_t)p] | (b[(size_t)p + 1] << 8)); }
        int AudInt32(const std::vector<uint8_t>& b, int p)
        {
            return (int)(int32_t)((uint32_t)b[(size_t)p] | ((uint32_t)b[(size_t)p + 1] << 8) | ((uint32_t)b[(size_t)p + 2] << 16) | ((uint32_t)b[(size_t)p + 3] << 24));
        }
    }

    bool Wav::Parse(const std::vector<uint8_t>& bytes, Wav& out)
    {
        const std::vector<uint8_t>& b = bytes;
        if (b.size() < 44 || b.size() > 0x7FFFFFFFu || b[0] != 'R' || b[1] != 'I' || b[2] != 'F' || b[3] != 'F' || b[8] != 'W' || b[9] != 'A' || b[10] != 'V' || b[11] != 'E') return false;
        int length = (int)b.size();
        int rate = 0, channels = 0; bool fmt = false;
        int p = 12;
        while (p + 8 <= length)
        {
            bool isFmt = b[(size_t)p] == 'f' && b[(size_t)p + 1] == 'm' && b[(size_t)p + 2] == 't' && b[(size_t)p + 3] == ' ';
            bool isData = b[(size_t)p] == 'd' && b[(size_t)p + 1] == 'a' && b[(size_t)p + 2] == 't' && b[(size_t)p + 3] == 'a';
            int size = AudInt32(b, p + 4); p += 8;
            // (A chunk size so large that p + size does not fit an int makes the C# reader fail with an exception
            // whatever the chunk is: here that is simply "not a file we can play".)
            if (size >= 0 && (int64_t)p + (int64_t)size > 0x7FFFFFFF) return false;
            if (size < 0 || p + size > length) size = length - p;
            if (isFmt && size >= 16)
            {
                if (AudInt16(b, p) != 1 || AudInt16(b, p + 14) != 16) return false;         // PCM, 16 bits
                channels = AudInt16(b, p + 2); rate = AudInt32(b, p + 4); fmt = true;
            }
            else if (isData)
            {
                if (!fmt || channels < 1 || channels > 2 || rate < 8000) return false;
                int count = size - size % (2 * channels);
                out.Rate = rate; out.Channels = channels;
                out.Pcm.assign(b.begin() + p, b.begin() + p + count);
                return true;
            }
            p += size + (size & 1);
        }
        return false;
    }

    // ---------------------------------------------------------------------------------------------------------------
    // SynthAudio
    // ---------------------------------------------------------------------------------------------------------------

    SynthAudio::SynthAudio(IAudioDevice* dev, const std::vector<std::string>& soundNames) : device(dev)
    {
        for (size_t i = 0; i < soundNames.size(); i++) clips[soundNames[i]] = (int)i;
        std::map<std::string, int>::const_iterator wind = clips.find("wind");
        if (device != nullptr && wind != clips.end()) device->PlayLoop(wind->second, 0.5f);
    }

    SynthAudio::SynthAudio(IAudioDevice* dev, const std::vector<SynthSound>& sounds) : device(dev)
    {
        for (size_t i = 0; i < sounds.size(); i++) clips[sounds[i].Name] = (int)i;
        std::map<std::string, int>::const_iterator wind = clips.find("wind");
        if (device != nullptr && wind != clips.end()) device->PlayLoop(wind->second, 0.5f);
    }

    void SynthAudio::Play(const std::string& name, float vol, float delay)
    {
        if (delay > 0.01f) { Pending p; p.Name = name; p.Delay = delay; p.Vol = vol; queue.push_back(p); return; }
        std::map<std::string, int>::const_iterator fx = clips.find(name);
        if (fx != clips.end() && device != nullptr) device->Play(fx->second, M::Clamp(vol * Master));
    }

    void SynthAudio::Update(float dt)
    {
        for (int i = (int)queue.size() - 1; i >= 0; i--)
        {
            Pending p = queue[(size_t)i]; p.Delay -= dt;
            if (p.Delay <= 0) { queue.erase(queue.begin() + i); Play(p.Name, p.Vol); } else queue[(size_t)i] = p;
        }
    }

    void SynthAudio::Shot() { Play("shot"); }
    void SynthAudio::Bolt(float delay) { Play("bolt", 1, delay); }
    void SynthAudio::Reload() { Play("reload"); }
    void SynthAudio::Dry() { Play("dry"); }
    void SynthAudio::Impact(const std::string& kind, float delay, float dist) { Play(kind == "flesh" || kind == "stone" ? kind : std::string("dirt"), M::Max(0.12f, 1 - dist / 700), delay); }
    void SynthAudio::Hit(bool head) { Play(head ? "hithead" : "hit"); }
    void SynthAudio::Horn() { Play("horn"); }
    void SynthAudio::Heartbeat() { Play("heartbeat"); }
    void SynthAudio::Launch() { Play("launch"); }
    void SynthAudio::Explosion(float delay, float dist) { Play("explosion", M::Clamp(1.3f - dist / 700, 0.35f, 1), delay); }
    void SynthAudio::Door() { Play("door"); }
    void SynthAudio::Loot() { Play("loot"); }
    void SynthAudio::Step() { Play("step" + std::to_string(M::RandInt(3)), 0.8f); }

    void SynthAudio::SetVoice(const std::vector<bool>& present) { voice = present; }

    void SynthAudio::Voice(int clip)
    {
        StopVoice();
        if (clip < 0 || clip >= (int)voice.size() || !voice[(size_t)clip]) return;
        if (device != nullptr) { device->PlayVoice(clip, M::Clamp(Master)); speaking = true; }
    }

    void SynthAudio::StopVoice()
    {
        if (!speaking) return;
        if (device != nullptr) device->StopVoice();
        speaking = false;
    }
}

// Sound. Ported from Game/Audio.cs of the C# edition.
// The effects are fully synthesised: rifle report with valley echo, bolt, impacts, siren, explosions, wind.
// Each is computed into PCM at load, then played by the platform layer through IAudioDevice. The one thing that
// comes from files is the recorded voice-over for the intro (Voice/*.wav, made by tools/makevoice.py).
#pragma once
#include "PaxInput.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace pax
{
    // One rendered effect: 16-bit mono PCM at Synth::SR.
    struct SynthSound { std::string Name; std::vector<int16_t> Pcm; };

    // Offline synthesiser: filtered noise bursts and swept tones mixed into a buffer, with a reverb send.
    class Synth
    {
    public:
        static constexpr int SR = 32000;

        // Renders every clip the game uses, in a fixed order (the order the C# edition creates them in).
        // Pure computation: safe on a background thread.
        static std::vector<SynthSound> RenderAll();

        // Index of the clip called name in a list from RenderAll(), or -1.
        static int Find(const std::vector<SynthSound>& sounds, const std::string& name);

    private:
        // System.Random as .NET seeds it (Knuth's subtractive generator), so that a seed gives the same numbers
        // here as in the C# edition: the noise, and with it every clip, comes out the same.
        class Random
        {
            int seedArray[56]; int inext, inextp;
        public:
            explicit Random(int seed);
            double NextDouble();        // 0 <= x < 1
            int Next(int n);            // 0 <= k < n
        };

        static constexpr int LP = 0, HP = 1, BP = 2;
        static constexpr int SINE = 0, SQUARE = 1, TRI = 2, SAW = 3;
        std::vector<float> dry, wet;
        Random rng;

        Synth(float seconds, int seed);
        static void Sources();
        static float Env(float tau, float dur, float gain, float attack);
        void Noise(const std::vector<float>& src, float t, float dur, int type, float f0, float f1, float gain, float q = 0.8f, float attack = 0.002f, float send = 0, bool flat = false);
        void Tone(float t, float dur, int wave, float f0, float f1, float gain, float send = 0, float attack = 0.003f);
        void Horn(float t, float freq, float len);
        std::vector<int16_t> Finish(float master = 0.8f, float reverb = 0.9f);
    };

    // A minimal reader for the voice-over files: uncompressed 16-bit PCM in a RIFF/WAVE container.
    struct Wav
    {
        int Rate = 0, Channels = 0; std::vector<uint8_t> Pcm;
        float Seconds() const { return (float)Pcm.size() / 2.0f / (float)Channels / (float)Rate; }

        // Returns false if the bytes are not a 16-bit PCM WAVE file (out is then left untouched).
        static bool Parse(const std::vector<uint8_t>& bytes, Wav& out);
    };

    // What the platform layer has to provide to make sound. Volumes are 0..1 and final (the master volume is
    // already applied); nothing is ever pitched or panned.
    class IAudioDevice
    {
    public:
        virtual ~IAudioDevice() {}
        // Play a clip once, on top of whatever else is playing. sound is an index into the list from
        // Synth::RenderAll(). If there are too many voices already, drop this one.
        virtual void Play(int sound, float volume) = 0;
        // Start a clip looping for good (the wind). Called once, when the SynthAudio is created.
        virtual void PlayLoop(int sound, float volume) = 0;
        // Start a voice-over clip (index into IntroVoice::Files). Only one plays at a time: StopVoice() is always
        // called first if one was started.
        virtual void PlayVoice(int clip, float volume) = 0;
        virtual void StopVoice() = 0;
    };

    // The game side of sound: which clip, how loud, after what delay. The playing itself is the device's job.
    class SynthAudio : public IAudio
    {
        struct Pending { std::string Name; float Delay, Vol; };
        IAudioDevice* device;
        std::map<std::string, int> clips;
        std::vector<Pending> queue;
        std::vector<bool> voice;
        bool speaking = false;

        void Play(const std::string& name, float vol = 1, float delay = 0);

    public:
        float Master = 1;

        // soundNames are the names of the clips the device holds, in its order (that of Synth::RenderAll()).
        // dev may be null: then nothing is heard and only the bookkeeping is done. Starts the wind.
        SynthAudio(IAudioDevice* dev, const std::vector<std::string>& soundNames);
        SynthAudio(IAudioDevice* dev, const std::vector<SynthSound>& sounds);

        void Update(float dt);
        int Queued() const { return (int)queue.size(); }    // delayed sounds still waiting

        void Shot() override;
        void Bolt(float delay) override;
        void Reload() override;
        void Dry() override;
        void Impact(const std::string& kind, float delay, float dist) override;
        void Hit(bool head) override;
        void Horn() override;
        void Heartbeat() override;
        void Launch() override;
        void Explosion(float delay, float dist) override;
        void Door() override;
        void Loot() override;
        void Step() override;

        // Which of the recorded voice-over clips the device has, in the order of IntroVoice::Files. A file that is
        // missing or unreadable is skipped: that card simply plays without narration.
        void SetVoice(const std::vector<bool>& present);
        void Voice(int clip) override;
        void StopVoice() override;
    };
}

// Plays the game's sound through Unreal. The effects are synthesised by the game core (Synth::RenderAll) as 16-bit
// mono PCM; the intro narration is read from the WAVE files in Content/Voice. Both are handed to the engine as
// procedural sound waves, so no sound asset is needed.
#pragma once
#include "CoreMinimal.h"
#include "Sim/PaxAudio.h"

class UObject;
class UAudioComponent;
class USoundWaveProcedural;

class FPaxAudioDevice : public pax::IAudioDevice
{
public:
	// Context is any object in the game world; Keep is a garbage-collected array that holds what is made here.
	void Init(UObject* InContext, TArray<TObjectPtr<UObject>>* InKeep, std::vector<pax::SynthSound>&& InSounds);
	// Which of the intro clips were found (in IntroVoice::Files order).
	std::vector<bool> VoicePresent() const;
	std::vector<std::string> SoundNames() const;
	// Once a frame: retires the sounds that have finished.
	void Tick(float Dt);
	void StopAll();

	void Play(int sound, float volume) override;
	void PlayLoop(int sound, float volume) override;
	void PlayVoice(int clip, float volume) override;
	void StopVoice() override;

private:
	struct FPlaying { UAudioComponent* Component = nullptr; float Left = 0; };
	USoundWaveProcedural* MakeWave(const uint8* Data, int32 Bytes, int32 Rate, float Seconds);
	UAudioComponent* Start(USoundWaveProcedural* Wave, float Volume);

	UObject* Context = nullptr;
	TArray<TObjectPtr<UObject>>* Keep = nullptr;
	std::vector<pax::SynthSound> Sounds;
	std::vector<pax::Wav> Voice;            // an empty Pcm means the clip was not found
	TArray<FPlaying> Playing;
	UAudioComponent* Loop = nullptr;
	UAudioComponent* Speaking = nullptr;
};

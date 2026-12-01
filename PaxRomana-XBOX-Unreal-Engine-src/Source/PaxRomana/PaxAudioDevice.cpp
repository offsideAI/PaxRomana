#include "PaxAudioDevice.h"
#include "Sim/PaxInput.h"
#include "Sound/SoundWaveProcedural.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void FPaxAudioDevice::Init(UObject* InContext, TArray<TObjectPtr<UObject>>* InKeep, std::vector<pax::SynthSound>&& InSounds)
{
	Context = InContext; Keep = InKeep; Sounds = std::move(InSounds);
	// The intro voice-over. A missing file is not an error: that card then plays without narration.
	Voice.assign((size_t)pax::IntroVoice::Count, pax::Wav());
	for (int32 I = 0; I < pax::IntroVoice::Count; I++)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), UTF8_TO_TCHAR(pax::IntroVoice::Folder), UTF8_TO_TCHAR(pax::IntroVoice::Files[I]));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) continue;
		std::vector<uint8_t> Raw(Bytes.GetData(), Bytes.GetData() + Bytes.Num());
		pax::Wav Clip;
		if (pax::Wav::Parse(Raw, Clip) && Clip.Channels == 1) Voice[(size_t)I] = Clip;
	}
}

std::vector<bool> FPaxAudioDevice::VoicePresent() const
{
	std::vector<bool> Found;
	for (const pax::Wav& Clip : Voice) Found.push_back(!Clip.Pcm.empty());
	return Found;
}

std::vector<std::string> FPaxAudioDevice::SoundNames() const
{
	std::vector<std::string> Names;
	for (const pax::SynthSound& S : Sounds) Names.push_back(S.Name);
	return Names;
}

USoundWaveProcedural* FPaxAudioDevice::MakeWave(const uint8* Data, int32 Bytes, int32 Rate, float Seconds)
{
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
	Wave->SetSampleRate((uint32)Rate);
	Wave->NumChannels = 1;
	Wave->Duration = Seconds;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(Data, Bytes);
	return Wave;
}

UAudioComponent* FPaxAudioDevice::Start(USoundWaveProcedural* Wave, float Volume)
{
	if (Context == nullptr || Wave == nullptr) return nullptr;
	// not auto-destroyed: Tick retires it when its time is up, so a wave that never reports its end cannot pile up
	UAudioComponent* C = UGameplayStatics::SpawnSound2D(Context, Wave, Volume, 1.0f, 0.0f, nullptr, false, false);
	if (C != nullptr) { C->bIsUISound = true; Keep->Add(C); }
	return C;
}

void FPaxAudioDevice::Play(int sound, float volume)
{
	if (sound < 0 || sound >= (int)Sounds.size() || volume <= 0) return;
	if (Playing.Num() >= 28) return;                    // out of voices: drop it, as the C# edition did
	const std::vector<int16_t>& Pcm = Sounds[(size_t)sound].Pcm;
	const float Seconds = (float)Pcm.size() / (float)pax::Synth::SR;
	UAudioComponent* C = Start(MakeWave(reinterpret_cast<const uint8*>(Pcm.data()), (int32)(Pcm.size() * 2), pax::Synth::SR, Seconds), volume);
	if (C != nullptr) { FPlaying P; P.Component = C; P.Left = Seconds + 0.25f; Playing.Add(P); }
}

// The wind: the same buffer queued again whenever the engine runs out of it.
void FPaxAudioDevice::PlayLoop(int sound, float volume)
{
	if (sound < 0 || sound >= (int)Sounds.size() || Loop != nullptr) return;
	const std::vector<int16_t>* Pcm = &Sounds[(size_t)sound].Pcm;
	USoundWaveProcedural* Wave = MakeWave(reinterpret_cast<const uint8*>(Pcm->data()), (int32)(Pcm->size() * 2), pax::Synth::SR, INDEFINITELY_LOOPING_DURATION);
	Wave->bLooping = true;
	Wave->OnSoundWaveProceduralUnderflow.BindLambda([Pcm](USoundWaveProcedural* W, int32)
	{
		W->QueueAudio(reinterpret_cast<const uint8*>(Pcm->data()), (int32)(Pcm->size() * 2));
	});
	Keep->Add(Wave);
	Loop = Start(Wave, volume);
}

void FPaxAudioDevice::PlayVoice(int clip, float volume)
{
	StopVoice();
	if (clip < 0 || clip >= (int)Voice.size() || Voice[(size_t)clip].Pcm.empty()) return;
	const pax::Wav& Clip = Voice[(size_t)clip];
	Speaking = Start(MakeWave(Clip.Pcm.data(), (int32)Clip.Pcm.size(), Clip.Rate, Clip.Seconds() + 0.2f), volume);
}

void FPaxAudioDevice::StopVoice()
{
	if (Speaking != nullptr) { Speaking->Stop(); Keep->Remove(Speaking); Speaking->DestroyComponent(); Speaking = nullptr; }
}

void FPaxAudioDevice::Tick(float Dt)
{
	for (int32 I = Playing.Num() - 1; I >= 0; I--)
	{
		Playing[I].Left -= Dt;
		if (Playing[I].Left > 0) continue;
		UAudioComponent* C = Playing[I].Component;
		if (C != nullptr) { C->Stop(); Keep->Remove(C); C->DestroyComponent(); }
		Playing.RemoveAtSwap(I);
	}
}

void FPaxAudioDevice::StopAll()
{
	for (FPlaying& P : Playing) if (P.Component != nullptr) { P.Component->Stop(); P.Component->DestroyComponent(); }
	Playing.Reset();
	StopVoice();
	if (Loop != nullptr) { Loop->Stop(); Loop->DestroyComponent(); Loop = nullptr; }
}

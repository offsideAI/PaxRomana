// The Unreal side of the game: a game mode that sets up one pawn, one controller and one HUD.
//
// APaxPawn is the game loop. It builds both levels on a background thread, then every frame reads the controller,
// keyboard and mouse into the game core, advances it (GameSim::Frame), and has the scene, the sound and the camera
// follow. It is the counterpart of Game/PaxGame.cs in the C# edition.
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "GenericPlatform/IInputInterface.h"
#include "Async/Future.h"
#include <atomic>
#include <memory>
#include <string>
#include "PaxScene.h"
#include "PaxAudioDevice.h"
#include "Sim/PaxHudDraw.h"
#include "PaxGame.generated.h"

class UCanvas;
class UPostProcessComponent;
class UTexture2D;

UCLASS()
class APaxGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	APaxGameMode();
};

UCLASS()
class APaxPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	// What the game wants the controller's motors to do this frame.
	FForceFeedbackValues Rumble;
protected:
	virtual void UpdateForceFeedback(IInputInterface* InputInterface, const int32 ControllerId) override;
};

UCLASS()
class APaxHud : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
};

UCLASS()
class APaxPawn : public APawn
{
	GENERATED_BODY()
public:
	APaxPawn();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	// Called by the HUD actor: the loading screen, the menus and the in-game HUD.
	void PaintHud(UCanvas* Canvas);

private:
	void NewMission(int32 Level);
	void ReadPad(APlayerController* PC);
	void ReadKeysAndMouse(APlayerController* PC);
	void SendRumble(bool bStop);

	// Textures, material instances and sounds made at run time, kept alive here.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> Keep;
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Grade;

	FPaxScene Scene;
	FPaxAudioDevice AudioDevice;
	std::unique_ptr<pax::HudDraw> HudDraw;
	UTexture2D* HudTextures[(int)pax::HudTex::Count] = {};

	// loading
	TFuture<void> Loader;
	std::atomic<bool> bLoaded = false;
	std::atomic<float> LoadP = 0.0f;
	FCriticalSection LoadLock;
	std::string LoadText;
	std::vector<pax::SynthSound> LoadedSounds;

	// the game
	pax::World* Worlds[2] = {};
	pax::World* Current = nullptr;
	pax::Pad Pad; pax::KeyMouse Km;
	pax::Hud BootHud;
	pax::NullAudio Silent;
	std::unique_ptr<pax::SynthAudio> Synth;
	std::unique_ptr<pax::Hud> Hud;
	std::unique_ptr<pax::GameSim> Sim;
	bool bIntroShown[2] = {};
	bool bLevelZeroWon = false, bPadSeen = false, bHadFocus = true;
	bool PrevKeys[(int)pax::K::Count] = {};
	bool bPrevLeft = false, bPrevMiddle = false, bPrevRight = false;
	int32 StartLevel = 0;
};

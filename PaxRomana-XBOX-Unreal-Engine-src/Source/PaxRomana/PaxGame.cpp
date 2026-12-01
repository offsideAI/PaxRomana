#include "PaxGame.h"
#include "PaxConvert.h"
#include "Sim/PaxLevelOne.h"
#include "Async/Async.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "CanvasItem.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Camera/CameraTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TextureResource.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPax, Log, All);

// ---- game mode, controller, HUD actor ---------------------------------------------------------------------------
APaxGameMode::APaxGameMode()
{
	DefaultPawnClass = APaxPawn::StaticClass();
	PlayerControllerClass = APaxPlayerController::StaticClass();
	HUDClass = APaxHud::StaticClass();
}

// The engine asks every frame what the motors should do; the answer is what the game core mixed (Pad::Out).
void APaxPlayerController::UpdateForceFeedback(IInputInterface* InputInterface, const int32 ControllerId)
{
	if (InputInterface != nullptr) InputInterface->SetForceFeedbackChannelValues(ControllerId, Rumble);
}

void APaxHud::DrawHUD()
{
	Super::DrawHUD();
	APaxPawn* Pawn = Cast<APaxPawn>(GetOwningPawn());
	if (Pawn != nullptr && Canvas != nullptr) Pawn->PaintHud(Canvas);
}

// ---- the HUD: IHudCanvas over Unreal's canvas ---------------------------------------------------------------------
namespace
{
	class FPaxCanvas : public pax::IHudCanvas
	{
	public:
		UCanvas* Canvas = nullptr;
		UTexture2D** Textures = nullptr;

		void Draw(pax::HudTex tex, float x, float y, float srcX, float srcY, float srcW, float srcH, pax::Color colour, float angle, float originX, float originY, float scaleX, float scaleY) override
		{
			UTexture2D* T = Textures[(int)tex];
			if (T == nullptr || T->GetResource() == nullptr || srcW <= 0 || srcH <= 0) return;
			const float TW = (float)T->GetSizeX(), TH = (float)T->GetSizeY();
			FCanvasTileItem Item(FVector2D(x - originX * scaleX, y - originY * scaleY), T->GetResource(), FVector2D(srcW * scaleX, srcH * scaleY),
				FVector2D(srcX / TW, srcY / TH), FVector2D((srcX + srcW) / TW, (srcY + srcH) / TH), FLinearColor(FColor(colour.R, colour.G, colour.B, colour.A)));
			Item.BlendMode = SE_BLEND_Translucent;
			if (angle != 0)
			{
				Item.Rotation = FRotator(0.0f, FMath::RadiansToDegrees(angle), 0.0f);
				Item.PivotPoint = FVector2D(originX / srcW, originY / srcH);
			}
			Canvas->DrawItem(Item);
		}
	};

	float PaxDown(APlayerController* PC, const FKey& Key) { return PC->IsInputKeyDown(Key) ? 1.0f : 0.0f; }
}

void APaxPawn::PaintHud(UCanvas* Canvas)
{
	if (!HudDraw) return;
	// the textures the HUD draws with, made as soon as the game core has their images
	for (int32 I = 0; I < (int32)pax::HudTex::Count; I++)
		if (HudTextures[I] == nullptr) { const pax::Tex* Image = HudDraw->Image((pax::HudTex)I); if (Image != nullptr) HudTextures[I] = Scene.MakeTexture(*Image); }
	FPaxCanvas Out; Out.Canvas = Canvas; Out.Textures = HudTextures;
	const float W = (float)Canvas->SizeX, H = (float)Canvas->SizeY;
	if (!Sim)
	{
		Out.Draw(pax::HudTex::White, 0, 0, 0, 0, 1, 1, pax::Color(9, 11, 18), 0, 0, 0, W, H);
		HudDraw->Draw(Out, W, H, &BootHud, nullptr, 0);
		return;
	}
	HudDraw->Draw(Out, W, H, Hud.get(), Sim.get(), FPaxScene::BlastGlare(Sim.get()));
}

// ---- the pawn: the game loop --------------------------------------------------------------------------------------
APaxPawn::APaxPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bFindCameraComponentWhenViewTarget = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	// The generated colours are authored for a fixed exposure: the sun gives a white surface a brightness of 1,
	// and 1 is what the screen shows as white.
	Grade = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Grade"));
	Grade->SetupAttachment(RootComponent);
	Grade->bUnbound = true;
	FPostProcessSettings& S = Grade->Settings;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.0f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.0f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.4f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.0f;       // the HUD draws its own
}

void APaxPawn::BeginPlay()
{
	Super::BeginPlay();
	int32 Level = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("PaxLevel="), Level)) StartLevel = FMath::Clamp(Level, 0, 1);

	Scene.Init(this, &Keep);
	if (!Scene.MaterialsFound())
		UE_LOG(LogPax, Error, TEXT("The game's materials are missing from Content/Pax. Run Tools/setup.sh once to create them; until then everything is drawn with the engine's default material."));
	HudDraw = std::make_unique<pax::HudDraw>();
	LoadText = "Preparing\xE2\x80\xA6";

	// both levels and the sound effects are generated on another thread while the loading screen is drawn
	Loader = Async(EAsyncExecution::Thread, [this]()
	{
		pax::World* Zero = pax::World::Build([this](float P, const std::string& Text) { LoadP = P; FScopeLock Lock(&LoadLock); LoadText = Text; });
		pax::World* One = pax::World::BuildLevelOne(Zero);
		LoadedSounds = pax::Synth::RenderAll();
		Worlds[0] = Zero; Worlds[1] = One;
		bLoaded = true;
	});

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
		if (ULocalPlayer* LP = PC->GetLocalPlayer()) LP->AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	}
}

void APaxPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Loader.IsValid()) Loader.Wait();
	SendRumble(true);
	AudioDevice.StopAll();
	Sim.reset(); Hud.reset(); Synth.reset();
	Super::EndPlay(Reason);
}

// Starts a mission on the given level, putting that level in the scene if it is not the one there now.
void APaxPawn::NewMission(int32 Level)
{
	if (Current != Worlds[Level]) { Current = Worlds[Level]; Scene.SetWorld(Current); }
	std::unique_ptr<pax::Hud> NewHud = std::make_unique<pax::Hud>();
	NewHud->SetReady();
	pax::IAudio* Audio = Synth ? static_cast<pax::IAudio*>(Synth.get()) : static_cast<pax::IAudio*>(&Silent);
	std::unique_ptr<pax::GameSim> NewSim = std::make_unique<pax::GameSim>(Current, Audio, &Pad, &Km, NewHud.get());
	// the intro plays once per level and session, not on every new mission
	NewSim->ShowIntro = !bIntroShown[Level];
	bIntroShown[Level] = true;
	Sim = std::move(NewSim); Hud = std::move(NewHud);
	Pad.Stop();
}

// ---- input --------------------------------------------------------------------------------------------------------
void APaxPawn::ReadPad(APlayerController* PC)
{
	float Axes[4], Buttons[16];
	Axes[0] = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX); Axes[1] = -PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
	Axes[2] = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX); Axes[3] = -PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY);
	Buttons[pax::Btn::A] = PaxDown(PC, EKeys::Gamepad_FaceButton_Bottom); Buttons[pax::Btn::B] = PaxDown(PC, EKeys::Gamepad_FaceButton_Right);
	Buttons[pax::Btn::X] = PaxDown(PC, EKeys::Gamepad_FaceButton_Left); Buttons[pax::Btn::Y] = PaxDown(PC, EKeys::Gamepad_FaceButton_Top);
	Buttons[pax::Btn::LB] = PaxDown(PC, EKeys::Gamepad_LeftShoulder); Buttons[pax::Btn::RB] = PaxDown(PC, EKeys::Gamepad_RightShoulder);
	Buttons[pax::Btn::LT] = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis); Buttons[pax::Btn::RT] = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis);
	Buttons[pax::Btn::VIEW] = PaxDown(PC, EKeys::Gamepad_Special_Left); Buttons[pax::Btn::MENU] = PaxDown(PC, EKeys::Gamepad_Special_Right);
	Buttons[pax::Btn::L3] = PaxDown(PC, EKeys::Gamepad_LeftThumbstick); Buttons[pax::Btn::R3] = PaxDown(PC, EKeys::Gamepad_RightThumbstick);
	Buttons[pax::Btn::UP] = PaxDown(PC, EKeys::Gamepad_DPad_Up); Buttons[pax::Btn::DOWN] = PaxDown(PC, EKeys::Gamepad_DPad_Down);
	Buttons[pax::Btn::LEFT] = PaxDown(PC, EKeys::Gamepad_DPad_Left); Buttons[pax::Btn::RIGHT] = PaxDown(PC, EKeys::Gamepad_DPad_Right);
	// The engine does not say whether a controller is plugged in, so one counts as present from its first input.
	if (!bPadSeen)
	{
		for (float V : Axes) if (FMath::Abs(V) > 0.3f) bPadSeen = true;
		for (float V : Buttons) if (V > 0.3f) bPadSeen = true;
	}
	Pad.SetState(bPadSeen, Axes, Buttons);
}

void APaxPawn::ReadKeysAndMouse(APlayerController* PC)
{
	// in the order of pax::K
	static const FKey Map[(int)pax::K::Count][2] =
	{
		{ EKeys::W, EKeys::Invalid }, { EKeys::A, EKeys::Invalid }, { EKeys::S, EKeys::Invalid }, { EKeys::D, EKeys::Invalid },
		{ EKeys::Left, EKeys::Invalid }, { EKeys::Right, EKeys::Invalid }, { EKeys::Up, EKeys::Invalid }, { EKeys::Down, EKeys::Invalid },
		{ EKeys::LeftShift, EKeys::RightShift }, { EKeys::C, EKeys::Invalid }, { EKeys::Z, EKeys::Invalid }, { EKeys::R, EKeys::Invalid },
		{ EKeys::E, EKeys::Invalid }, { EKeys::Q, EKeys::Invalid }, { EKeys::F, EKeys::Invalid }, { EKeys::G, EKeys::Invalid },
		{ EKeys::H, EKeys::Invalid }, { EKeys::O, EKeys::Invalid }, { EKeys::X, EKeys::Invalid }, { EKeys::SpaceBar, EKeys::Invalid },
		{ EKeys::Enter, EKeys::Invalid }, { EKeys::Equals, EKeys::Add }, { EKeys::Hyphen, EKeys::Subtract }, { EKeys::Escape, EKeys::Invalid },
		{ EKeys::LeftBracket, EKeys::Invalid }, { EKeys::RightBracket, EKeys::Invalid },
	};
	Km.AnyInput = false;
	for (int32 I = 0; I < (int32)pax::K::Count; I++)
	{
		const bool bDown = PC->IsInputKeyDown(Map[I][0]) || (Map[I][1].IsValid() && PC->IsInputKeyDown(Map[I][1]));
		Km.Down[I] = bDown; Km.Hit[I] = bDown && !PrevKeys[I];
		if (Km.Hit[I]) Km.AnyInput = true;
		PrevKeys[I] = bDown;
	}
	const bool bLeft = PC->IsInputKeyDown(EKeys::LeftMouseButton), bMiddle = PC->IsInputKeyDown(EKeys::MiddleMouseButton), bRight = PC->IsInputKeyDown(EKeys::RightMouseButton);
	Km.LeftHit = bLeft && !bPrevLeft; Km.MiddleHit = bMiddle && !bPrevMiddle;
	Km.RightDown = bRight; Km.RightHit = bRight && !bPrevRight; Km.RightReleased = !bRight && bPrevRight;
	bPrevLeft = bLeft; bPrevMiddle = bMiddle; bPrevRight = bRight;
	Km.Wheel = PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? -1 : 0;
	if (Km.LeftHit || Km.MiddleHit || Km.RightHit || Km.Wheel != 0) Km.AnyInput = true;
	// while a mouse player is in the game the mouse turns the view (the engine holds the cursor for the game)
	Km.MouseDX = Km.MouseDY = 0;
	if (Sim && Sim->WantMouseCapture())
	{
		double DX = 0, DY = 0;
		PC->GetInputMouseDelta(DX, DY);
		Km.MouseDX = (float)DX; Km.MouseDY = (float)-DY;          // the engine counts up as positive, the game core down
	}
}

void APaxPawn::SendRumble(bool bStop)
{
	APaxPlayerController* PC = Cast<APaxPlayerController>(GetController());
	if (PC == nullptr) return;
	if (bStop) { Pad.Stop(); for (float& V : Pad.Out) V = 0; }
	// Out: heavy motor, light motor, left trigger, right trigger. The engine has no channel for the trigger
	// motors, so those two are not felt in this edition.
	PC->Rumble.LeftLarge = PC->Rumble.RightLarge = Pad.Out[0];
	PC->Rumble.LeftSmall = PC->Rumble.RightSmall = Pad.Out[1];
}

void APaxPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (PC == nullptr) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	ReadPad(PC); ReadKeysAndMouse(PC);

	if (!Sim)
	{
		{ FScopeLock Lock(&LoadLock); BootHud.Loading(LoadP, LoadText); }
		BootHud.IsPad = bPadSeen;
		if (bLoaded)
		{
			Loader.Wait();
			HudDraw->SetTextures(Worlds[0]->Tex);
			AudioDevice.Init(this, &Keep, std::move(LoadedSounds));
			Synth = std::make_unique<pax::SynthAudio>(&AudioDevice, AudioDevice.SoundNames());
			Synth->SetVoice(AudioDevice.VoicePresent());
			NewMission(StartLevel);
		}
		else if (Km.Pressed(pax::K::Escape)) UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}

	// leaving the game window: stop the narration and the motors, and pause
	const bool bFocus = !FSlateApplication::IsInitialized() || FSlateApplication::Get().IsActive();
	if (!bFocus && bHadFocus)
	{
		if (Sim->Intro) Sim->EndIntro();
		if (Sim->Player->Enabled) Sim->SetPlaying(false);
		SendRumble(true);
	}
	bHadFocus = bFocus;

	const bool bOnMenu = !Sim->Player->Enabled && !Sim->Intro;
	// The other level can be chosen from the menu while DEBUG_MODE is on; otherwise Level One has to be earned.
	Sim->CanSwitchLevels = pax::Config::DEBUG_MODE || bLevelZeroWon;
	Sim->Frame(Dt);
	if (Sim->Over && Sim->Win && Current->Level == 0) bLevelZeroWon = true;
	if (Synth) Synth->Update(Dt);
	AudioDevice.Tick(Dt);
	SendRumble(false);
	if (Sim->LevelRequest >= 0) NewMission(Sim->LevelRequest);
	else if (Sim->RestartRequested) NewMission(Current->Level);
	else if (bOnMenu && Km.Pressed(pax::K::Escape)) { UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false); return; }

	Scene.Sync(Sim.get());
}

// The camera is the game core's: the player's eye, or the kill-cam.
void APaxPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	OutResult.ProjectionMode = ECameraProjectionMode::Perspective;
	OutResult.bConstrainAspectRatio = false;
	if (!Sim) { OutResult.Location = FVector(0, 0, 100000); OutResult.Rotation = FRotator(-90, 0, 0); OutResult.FOV = 90; return; }
	const pax::Camera& Cam = Sim->ActiveCam();
	OutResult.Location = PaxConv::Pos(Cam.Pos());
	OutResult.Rotation = FMatrix(PaxConv::Dir(Cam.Forward()), PaxConv::Dir(Cam.Right()), PaxConv::Dir(Cam.Up()), FVector::ZeroVector).Rotator();
	// the core's field of view is vertical; the engine's is horizontal
	float Aspect = 16.0f / 9.0f;
	if (GEngine != nullptr && GEngine->GameViewport != nullptr && GEngine->GameViewport->Viewport != nullptr)
	{
		const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
		if (Size.X > 0 && Size.Y > 0) Aspect = (float)Size.X / (float)Size.Y;
	}
	OutResult.FOV = FMath::RadiansToDegrees(2.0f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Cam.Fov) * 0.5f) * Aspect));
}

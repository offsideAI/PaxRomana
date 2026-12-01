// Turns what the game core describes into Unreal components, and keeps them in step with it every frame.
// The core generates every mesh and texture itself; nothing here is loaded from an asset except the handful of
// parent materials that Tools/make_materials.py creates (a material cannot be written by hand as text).
// This is the counterpart of Game/Renderer.cs in the C# edition.
#pragma once
#include "CoreMinimal.h"
#include "Sim/PaxGameSim.h"
#include "Sim/PaxTextures.h"

class AActor;
class UObject;
class UTexture2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;
class UVolumetricCloudComponent;
class UPointLightComponent;
class USceneComponent;

// Camera-facing quads rebuilt every frame: one mesh section of fixed size, with the unused quads collapsed.
struct FPaxQuadBatch
{
	UProceduralMeshComponent* Mesh = nullptr;
	TArray<FVector> V;
	TArray<FVector2D> UV;
	TArray<FColor> C;
	int32 Cap = 0, Used = 0;

	void Begin() { Used = 0; }
	void Add(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FColor& Col, bool bRibbon = false);
	void End();
};

class FPaxScene
{
public:
	// Owner is the actor the components are attached to; Keep is a garbage-collected array on that actor, which
	// holds the textures and material instances made here.
	void Init(AActor* InOwner, TArray<TObjectPtr<UObject>>* InKeep);
	bool MaterialsFound() const { return bMaterialsFound; }

	UTexture2D* MakeTexture(const pax::Tex& Image, bool bSRGB = true);
	// The level to show. Frees what the previous level put in the scene.
	void SetWorld(pax::World* InWorld);
	// Once a frame, after GameSim::Frame.
	void Sync(pax::GameSim* Sim);
	// How strongly an explosion lights up the screen: fades with distance and time.
	static float BlastGlare(pax::GameSim* Sim);

private:
	struct FMat { UTexture2D* Tex = nullptr; pax::Vector3 Colour = pax::Vector3::One(); float Spec = 0; bool bLit = true, bTwoSided = false; };
	struct FDoorLeaf { pax::Door* Door = nullptr; int32 Leaf = 0; UProceduralMeshComponent* Mesh = nullptr; };
	struct FBanner { const pax::Banner* B = nullptr; UProceduralMeshComponent* Mesh = nullptr; TArray<pax::Vector3> Base; TArray<pax::Vector2> Uv; TArray<FVector> V; };
	struct FProp { pax::Prop* P = nullptr; UProceduralMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; pax::Vector3 Shown = pax::Vector3(-1, -1, -1); };
	struct FSoldier { UProceduralMeshComponent* Part[pax::Soldier::PARTS] = {}; int32 Variant = -1; };
	struct FGrassCell { UProceduralMeshComponent* Mesh = nullptr; };
	struct FRing { UProceduralMeshComponent* Mesh = nullptr; UMaterialInstanceDynamic* Mid = nullptr; };

	UMaterialInterface* Parent(const TCHAR* Name);
	UMaterialInstanceDynamic* Instance(UMaterialInterface* P, UTexture2D* Tex, const FLinearColor& Tint, float Roughness = 0.9f);
	UMaterialInstanceDynamic* Surface(const FMat& M);
	UProceduralMeshComponent* NewMesh(bool bLevel, bool bShadows = true);
	void Section(UProceduralMeshComponent* C, int32 Index, const pax::Geo& G, UMaterialInterface* M, bool bRecoverAlbedo = false);
	void Section(UProceduralMeshComponent* C, int32 Index, const pax::IndexedMesh& G, UMaterialInterface* M);
	void MakeBatch(FPaxQuadBatch& B, int32 Cap, UMaterialInterface* M);
	void ApplyLight(const pax::LightRig& Rig, float Outdoors);
	void SyncSprites(pax::GameSim* Sim);

	AActor* Owner = nullptr;
	TArray<TObjectPtr<UObject>>* Keep = nullptr;
	bool bMaterialsFound = false;
	pax::World* World = nullptr;

	// parent materials and shared textures
	UMaterialInterface *MLit = nullptr, *MLit2 = nullptr, *MMasked = nullptr, *MUnlit = nullptr, *MUnlit2 = nullptr, *MSprite = nullptr, *MGlow = nullptr, *MWater = nullptr;
	UTexture2D *TWhite = nullptr, *TSoft = nullptr, *TGlow = nullptr;
	UTexture2D *TStone = nullptr, *TSlate = nullptr, *TGround = nullptr, *TRock = nullptr, *TBark = nullptr, *TTimber = nullptr, *TLeather = nullptr, *TWater = nullptr,
		*TLeaves = nullptr, *TBanner = nullptr, *TWindows = nullptr;

	// light and air
	UDirectionalLightComponent *Sun = nullptr, *SkyFill = nullptr, *BounceFill = nullptr;
	USkyLightComponent* SkyLight = nullptr;
	USkyAtmosphereComponent* Atmosphere = nullptr;
	UExponentialHeightFogComponent* Fog = nullptr;
	UVolumetricCloudComponent* Clouds = nullptr;

	// what belongs to the current level
	TArray<USceneComponent*> LevelParts;
	TArray<FDoorLeaf> DoorLeaves;
	TArray<FBanner> Banners;
	TArray<FProp> Props;
	TArray<FSoldier> Soldiers;
	TArray<FGrassCell> Grass;
	UProceduralMeshComponent *Water = nullptr, *Keys = nullptr, *Marker = nullptr, *Rifle = nullptr, *Bolt = nullptr, *Round = nullptr, *Birds = nullptr;
	UMaterialInstanceDynamic *MarkerMid = nullptr, *MSoldier = nullptr, *MGrass = nullptr;
	FRing Rings[3];
	TArray<FVector> BirdV;
	FPaxQuadBatch Soft, Tracers, Glows;
	FVector CamPos, CamRight, CamUp;
};

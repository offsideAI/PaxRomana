#include "PaxScene.h"
#include "PaxConvert.h"
#include "Sim/PaxLevelOne.h"
#include "Sim/PaxVegetation.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Actor.h"

namespace
{
	const FName PaxTex(TEXT("Tex")), PaxTint(TEXT("Tint")), PaxRoughness(TEXT("Roughness"));

	// The C# edition gave every surface a specular strength; here that becomes how rough the surface is.
	float PaxRough(float Spec) { return FMath::Lerp(0.95f, 0.3f, FMath::Clamp(Spec, 0.0f, 1.0f)); }

	FRotator PaxAim(const pax::Vector3& Along) { return FRotationMatrix::MakeFromX(PaxConv::Dir(Along)).Rotator(); }
}

// ---- quads ------------------------------------------------------------------------------------------------------
void FPaxQuadBatch::Add(const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3, const FColor& Col, bool bRibbon)
{
	if (Used >= Cap) return;
	const int32 I = Used * 4;
	V[I] = P0; V[I + 1] = P1; V[I + 2] = P2; V[I + 3] = P3;
	C[I] = C[I + 1] = C[I + 2] = C[I + 3] = Col;
	// a ribbon samples the sprite across its width only, so its edges are soft and its length is even
	UV[I] = FVector2D(0, bRibbon ? 0.5 : 1); UV[I + 1] = FVector2D(1, bRibbon ? 0.5 : 1); UV[I + 2] = FVector2D(1, bRibbon ? 0.5 : 0); UV[I + 3] = FVector2D(0, bRibbon ? 0.5 : 0);
	Used++;
}

void FPaxQuadBatch::End()
{
	// collapse the quads that were not used this frame onto the last used point
	const FVector Rest = Used > 0 ? V[Used * 4 - 1] : FVector::ZeroVector;
	for (int32 I = Used * 4; I < Cap * 4; I++) V[I] = Rest;
	if (Mesh != nullptr) Mesh->UpdateMeshSection(0, V, TArray<FVector>(), UV, C, TArray<FProcMeshTangent>());
}

// ---- set-up -----------------------------------------------------------------------------------------------------
void FPaxScene::Init(AActor* InOwner, TArray<TObjectPtr<UObject>>* InKeep)
{
	Owner = InOwner; Keep = InKeep;
	MLit = Parent(TEXT("M_PaxLit")); MLit2 = Parent(TEXT("M_PaxLitTwoSided")); MMasked = Parent(TEXT("M_PaxMasked"));
	MUnlit = Parent(TEXT("M_PaxUnlit")); MUnlit2 = Parent(TEXT("M_PaxUnlitTwoSided")); MSprite = Parent(TEXT("M_PaxSprite")); MGlow = Parent(TEXT("M_PaxGlow"));
	MWater = Parent(TEXT("M_PaxWater"));
	bMaterialsFound = MLit != nullptr && MLit2 != nullptr && MMasked != nullptr && MUnlit != nullptr && MUnlit2 != nullptr && MSprite != nullptr && MGlow != nullptr && MWater != nullptr;
	UMaterialInterface* Fallback = UMaterial::GetDefaultMaterial(MD_Surface);
	if (MLit == nullptr) MLit = Fallback;
	if (MLit2 == nullptr) MLit2 = MLit;
	if (MMasked == nullptr) MMasked = MLit2;
	if (MUnlit == nullptr) MUnlit = Fallback;
	if (MUnlit2 == nullptr) MUnlit2 = MUnlit;
	if (MSprite == nullptr) MSprite = Fallback;
	if (MGlow == nullptr) MGlow = MSprite;
	if (MWater == nullptr) MWater = MLit;

	pax::Tex White(1, 1); White.Px[0] = pax::Color::White(); White.Mips = false;
	TWhite = MakeTexture(White);

	USceneComponent* Root = Owner->GetRootComponent();
	// The sun, and the two fill lights the C# edition lit everything with (the sky from above, and the light
	// thrown back up by the ground). Only the sun casts shadows.
	Sun = NewObject<UDirectionalLightComponent>(Owner); Sun->SetupAttachment(Root); Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetAtmosphereSunLight(true); Sun->SetIntensity(UE_PI); Sun->SetCastShadows(true);
	Sun->DynamicShadowDistanceMovableLight = 90000.0f; Sun->DynamicShadowCascades = 4; Sun->CascadeDistributionExponent = 3.0f;
	Sun->RegisterComponent();
	SkyFill = NewObject<UDirectionalLightComponent>(Owner); SkyFill->SetupAttachment(Root); SkyFill->SetMobility(EComponentMobility::Movable);
	SkyFill->SetAtmosphereSunLight(false); SkyFill->SetIntensity(UE_PI); SkyFill->SetCastShadows(false); SkyFill->SetWorldRotation(FRotator(-90, 0, 0));
	SkyFill->RegisterComponent();
	BounceFill = NewObject<UDirectionalLightComponent>(Owner); BounceFill->SetupAttachment(Root); BounceFill->SetMobility(EComponentMobility::Movable);
	BounceFill->SetAtmosphereSunLight(false); BounceFill->SetIntensity(UE_PI); BounceFill->SetCastShadows(false);
	BounceFill->RegisterComponent();

	Atmosphere = NewObject<USkyAtmosphereComponent>(Owner); Atmosphere->SetupAttachment(Root); Atmosphere->RegisterComponent();
	SkyLight = NewObject<USkyLightComponent>(Owner); SkyLight->SetupAttachment(Root); SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SetRealTimeCaptureEnabled(true); SkyLight->SetIntensity(1.0f);
	SkyLight->RegisterComponent();
	Fog = NewObject<UExponentialHeightFogComponent>(Owner); Fog->SetupAttachment(Root); Fog->SetMobility(EComponentMobility::Movable);
	Fog->SetFogHeightFalloff(0.05f);
	Fog->RegisterComponent();
	// Clouds use the engine's own simple cloud material; without it there are simply none.
	if (UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		Clouds = NewObject<UVolumetricCloudComponent>(Owner); Clouds->SetupAttachment(Root);
		Clouds->SetMaterial(CloudMat);
		Clouds->RegisterComponent();
	}

	MakeBatch(Soft, 2200, MSprite);
	MakeBatch(Tracers, 32, MSprite);
	MakeBatch(Glows, 2200, MGlow);
}

UMaterialInterface* FPaxScene::Parent(const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Pax/%s.%s"), Name, Name);
	UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (M != nullptr && Keep != nullptr) Keep->Add(M);
	return M;
}

UMaterialInstanceDynamic* FPaxScene::Instance(UMaterialInterface* P, UTexture2D* Tex, const FLinearColor& Tint, float Roughness)
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(P, Owner);
	M->SetTextureParameterValue(PaxTex, Tex != nullptr ? Tex : TWhite);
	M->SetVectorParameterValue(PaxTint, Tint);
	M->SetScalarParameterValue(PaxRoughness, Roughness);
	Keep->Add(M);
	return M;
}

UMaterialInstanceDynamic* FPaxScene::Surface(const FMat& M)
{
	UMaterialInterface* P = M.bLit ? (M.bTwoSided ? MLit2 : MLit) : (M.bTwoSided ? MUnlit2 : MUnlit);
	return Instance(P, M.Tex, PaxConv::Lin(M.Colour), PaxRough(M.Spec));
}

// A texture from a generated image, with its own chain of smaller copies (an alpha-weighted box filter, so that
// transparent texels do not darken the edges of foliage).
UTexture2D* FPaxScene::MakeTexture(const pax::Tex& Image, bool bSRGB)
{
	int32 W = Image.W, H = Image.H;
	UTexture2D* T = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
	if (T == nullptr) return nullptr;
	FTexturePlatformData* Data = T->GetPlatformData();
	std::vector<pax::Color> Px = Image.Px;
	int32 Level = 0;
	for (;;)
	{
		FTexture2DMipMap* Mip = nullptr;
		if (Level == 0) Mip = &Data->Mips[0];
		else { Mip = new FTexture2DMipMap(W, H, 1); Data->Mips.Add(Mip); }
		uint8* Out = nullptr;
		if (Level == 0) Out = static_cast<uint8*>(Mip->BulkData.Lock(LOCK_READ_WRITE));
		else { Mip->BulkData.Lock(LOCK_READ_WRITE); Out = static_cast<uint8*>(Mip->BulkData.Realloc((int64)W * H * 4)); }
		for (int32 I = 0; I < W * H; I++) { const pax::Color& C = Px[(size_t)I]; Out[I * 4] = C.B; Out[I * 4 + 1] = C.G; Out[I * 4 + 2] = C.R; Out[I * 4 + 3] = C.A; }
		Mip->BulkData.Unlock();
		if (!Image.Mips || (W <= 1 && H <= 1)) break;
		const int32 NW = FMath::Max(1, W / 2), NH = FMath::Max(1, H / 2);
		std::vector<pax::Color> Next((size_t)(NW * NH));
		for (int32 Y = 0; Y < NH; Y++)
			for (int32 X = 0; X < NW; X++)
			{
				float R = 0, G = 0, B = 0, A = 0;
				for (int32 K = 0; K < 4; K++)
				{
					const pax::Color& C = Px[(size_t)(FMath::Min(H - 1, Y * 2 + (K >> 1)) * W + FMath::Min(W - 1, X * 2 + (K & 1)))];
					const float CA = (float)C.A + 0.001f; R += (float)C.R * CA; G += (float)C.G * CA; B += (float)C.B * CA; A += CA;
				}
				Next[(size_t)(Y * NW + X)] = pax::Color((int)(R / A), (int)(G / A), (int)(B / A), (int)FMath::Min(255.0f, A / 4));
			}
		Px.swap(Next); W = NW; H = NH; Level++;
	}
	T->SRGB = bSRGB;
	T->Filter = Image.Mips ? TF_Trilinear : TF_Bilinear;
	T->AddressX = T->AddressY = Image.Repeat ? TA_Wrap : TA_Clamp;
	T->NeverStream = true;
	T->UpdateResource();
	Keep->Add(T);
	return T;
}

UProceduralMeshComponent* FPaxScene::NewMesh(bool bLevel, bool bShadows)
{
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(Owner);
	C->SetupAttachment(Owner->GetRootComponent());
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCastShadow(bShadows);
	C->bUseAsyncCooking = false;
	C->RegisterComponent();
	if (bLevel) LevelParts.Add(C);
	return C;
}

// A triangle soup of the core as one mesh section. Texture coordinates have v = 0 at the bottom in the core and at
// the top in Unreal. bRecoverAlbedo undoes the lighting that the core baked into foliage colours, since Unreal
// lights the foliage itself.
void FPaxScene::Section(UProceduralMeshComponent* C, int32 Index, const pax::Geo& G, UMaterialInterface* M, bool bRecoverAlbedo)
{
	const int32 N = G.Count();
	if (N < 3) return;
	TArray<FVector> V; TArray<FVector> Nm; TArray<FVector2D> UV; TArray<FColor> Col; TArray<int32> Idx;
	V.SetNumUninitialized(N); Nm.SetNumUninitialized(N); UV.SetNumUninitialized(N); Col.SetNumUninitialized(N); Idx.SetNumUninitialized(N);
	for (int32 I = 0; I < N; I++)
	{
		const size_t K = (size_t)I;
		V[I] = PaxConv::Pos(G.P[K]); Nm[I] = PaxConv::Dir(G.N[K]); UV[I] = FVector2D(G.T[K].X, 1.0f - G.T[K].Y);
		pax::Color PC = G.HasC ? G.C[K] : pax::Color::White();
		if (bRecoverAlbedo && G.HasC)
		{
			const pax::Vector3 Lit = pax::Lighting::Bake(G.N[K]);
			PC = pax::Color((int)FMath::Clamp((float)PC.R / FMath::Max(Lit.X, 0.05f), 0.0f, 255.0f), (int)FMath::Clamp((float)PC.G / FMath::Max(Lit.Y, 0.05f), 0.0f, 255.0f),
				(int)FMath::Clamp((float)PC.B / FMath::Max(Lit.Z, 0.05f), 0.0f, 255.0f), PC.A);
		}
		Col[I] = PaxConv::Bytes(PC);
		Idx[I] = I;
	}
	C->CreateMeshSection(Index, V, Idx, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
	C->SetMaterial(Index, M);
}

void FPaxScene::Section(UProceduralMeshComponent* C, int32 Index, const pax::IndexedMesh& G, UMaterialInterface* M)
{
	const int32 N = (int32)G.P.size();
	if (N < 3) return;
	TArray<FVector> V; TArray<FVector> Nm; TArray<FVector2D> UV; TArray<FColor> Col; TArray<int32> Idx;
	V.SetNumUninitialized(N); Nm.SetNumUninitialized(N); UV.SetNumUninitialized(N); Col.SetNumUninitialized(N); Idx.SetNumUninitialized((int32)G.Idx.size());
	for (int32 I = 0; I < N; I++)
	{
		const size_t K = (size_t)I;
		V[I] = PaxConv::Pos(G.P[K]); Nm[I] = PaxConv::Dir(G.N[K]); UV[I] = FVector2D(G.T[K].X, G.T[K].Y); Col[I] = PaxConv::Bytes(G.C[K]);
	}
	for (int32 I = 0; I < Idx.Num(); I++) Idx[I] = (int32)G.Idx[(size_t)I];
	C->CreateMeshSection(Index, V, Idx, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
	C->SetMaterial(Index, M);
}

void FPaxScene::MakeBatch(FPaxQuadBatch& B, int32 Cap, UMaterialInterface* M)
{
	B.Cap = Cap; B.Used = 0;
	B.V.Init(FVector::ZeroVector, Cap * 4); B.UV.Init(FVector2D::ZeroVector, Cap * 4); B.C.Init(FColor(0, 0, 0, 0), Cap * 4);
	TArray<int32> Idx; Idx.SetNumUninitialized(Cap * 6);
	for (int32 I = 0; I < Cap; I++)
	{
		Idx[I * 6] = I * 4; Idx[I * 6 + 1] = I * 4 + 1; Idx[I * 6 + 2] = I * 4 + 2;
		Idx[I * 6 + 3] = I * 4; Idx[I * 6 + 4] = I * 4 + 2; Idx[I * 6 + 5] = I * 4 + 3;
	}
	TArray<FVector> Nm; Nm.Init(FVector::UpVector, Cap * 4);
	B.Mesh = NewMesh(false, false);
	B.Mesh->CreateMeshSection(0, B.V, Idx, Nm, B.UV, B.C, TArray<FProcMeshTangent>(), false);
	B.Mesh->SetMaterial(0, M);
	B.Mesh->SetTranslucentSortPriority(10);
}

// ---- a level ----------------------------------------------------------------------------------------------------
void FPaxScene::SetWorld(pax::World* InWorld)
{
	for (USceneComponent* C : LevelParts) if (C != nullptr) C->DestroyComponent();
	LevelParts.Reset(); DoorLeaves.Reset(); Banners.Reset(); Props.Reset(); Soldiers.Reset(); Grass.Reset();
	Water = Keys = Marker = Rifle = Bolt = Round = Birds = nullptr; MarkerMid = nullptr;
	for (FRing& R : Rings) R = FRing();

	World = InWorld;
	const pax::Textures* T = World->Tex;
	if (TStone == nullptr && T != nullptr)       // the textures are shared by every level: made once
	{
		TStone = MakeTexture(*T->Stone); TSlate = MakeTexture(*T->Slate); TGround = MakeTexture(*T->Ground); TRock = MakeTexture(*T->Rock); TBark = MakeTexture(*T->Bark);
		TTimber = MakeTexture(*T->Timber); TLeather = MakeTexture(*T->Leather); TWater = MakeTexture(*T->Water); TLeaves = MakeTexture(*T->Leaves);
		TBanner = MakeTexture(*T->Banner); TWindows = MakeTexture(*T->Windows); TSoft = MakeTexture(*T->Soft); TGlow = MakeTexture(*T->Glow);
		// the sprites are used by the batches made in Init
		for (FPaxQuadBatch* B : { &Soft, &Tracers, &Glows })
		{
			UTexture2D* Sprite = B == &Soft ? TSoft : B == &Tracers ? TWhite : TGlow;
			B->Mesh->SetMaterial(0, Instance(B == &Glows ? MGlow : MSprite, Sprite, FLinearColor::White));
		}
	}

	{
		FMat Cloth; Cloth.Colour = pax::Vector3(1.25f); Cloth.Spec = 0.12f;
		MSoldier = Surface(Cloth);
		MGrass = Instance(MLit2, TWhite, FLinearColor::White, 1.0f);
	}

	// ---- the ground ----
	{
		FMat Ground; Ground.Tex = TGround; Ground.Colour = pax::Vector3(1.02f); Ground.Spec = 0.02f;
		UMaterialInstanceDynamic* M = Surface(Ground);
		for (const pax::IndexedMesh& Tile : World->Terrain) { UProceduralMeshComponent* C = NewMesh(true); Section(C, 0, Tile, M); }
	}

	// ---- everything that stands still: one mesh per site, one section per material ----
	const pax::Vector3 Oak = pax::M::Hex(0x9a7650) * 1.25f, Iron = pax::M::Hex(0x34353a);
	TMap<FString, FMat> Mats;
	auto Def = [&Mats](const TCHAR* Key, UTexture2D* Tex, const pax::Vector3& Colour, float Spec, bool bLit = true, bool bTwoSided = false)
	{
		FMat M; M.Tex = Tex; M.Colour = Colour; M.Spec = Spec; M.bLit = bLit; M.bTwoSided = bTwoSided; Mats.Add(Key, M);
	};
	Def(TEXT("stone"), TStone, pax::M::Hex(0xb9b2a0) * 1.12f, 0.03f);            // weathered limestone
	Def(TEXT("plaster"), TStone, pax::M::Hex(0xe9dfc6) * 1.05f, 0.03f);          // lime-washed keep and halls
	Def(TEXT("concrete"), TStone, pax::M::Hex(0x9a9a94) * 1.1f, 0.03f);
	Def(TEXT("brick"), TStone, pax::M::Hex(0x9a4a36) * 1.2f, 0.03f);             // chimney stacks
	Def(TEXT("slate"), TSlate, pax::Vector3(0.46f, 0.41f, 0.36f), 0.2f);         // dark grey slate roofs
	Def(TEXT("dark"), nullptr, pax::M::Hex(0x0b0a09), 0);
	Def(TEXT("iron"), nullptr, Iron, 0.6f);
	Def(TEXT("gold"), nullptr, pax::M::Hex(0xd9b04a), 0.9f);
	Def(TEXT("timber"), TTimber, Oak, 0.08f);
	Def(TEXT("tent"), TLeather, pax::M::Hex(0x6f7458) * 1.3f, 0, true, true);     // field-grey canvas
	Def(TEXT("tentDark"), TLeather, pax::M::Hex(0x4d5640) * 1.3f, 0, true, true);
	Def(TEXT("ember"), nullptr, pax::Vector3(1.0f, 0.42f, 0.1f), 0, false);
	Def(TEXT("works"), TWindows, pax::Vector3(1.05f), 0.03f);                    // factory walls of the enrichment works
	// Level One: the facility under the mountain
	Def(TEXT("panel"), TStone, pax::M::Hex(0xdcdedc) * 1.45f, 0.05f);            // pale wall panels
	Def(TEXT("floor"), TStone, pax::M::Hex(0x6c7076) * 1.1f, 0.12f);
	Def(TEXT("ceiling"), nullptr, pax::M::Hex(0x3a3d42), 0);
	Def(TEXT("steel"), nullptr, pax::M::Hex(0x9aa1a8), 0.7f);
	Def(TEXT("rock"), TRock, pax::M::Hex(0xcfc8b8) * 1.3f, 0);
	Def(TEXT("hazard"), nullptr, pax::M::Hex(0xd8a61c), 0.1f);
	Def(TEXT("lamp"), nullptr, pax::Vector3(1.0f, 0.98f, 0.92f), 0, false);

	TArray<const pax::Builder*> Builders; Builders.Add(&World->Site->B);
	if (World->Works != nullptr) Builders.Add(&World->Works->B);
	for (const pax::Builder* B : Builders)
	{
		UProceduralMeshComponent* C = NewMesh(true);
		int32 Index = 0;
		for (const auto& Part : B->Parts)
		{
			if (Part.second.Count() < 3) continue;
			const FMat* Found = Mats.Find(FString(UTF8_TO_TCHAR(Part.first.c_str())));
			Section(C, Index++, Part.second, Surface(Found != nullptr ? *Found : FMat()));
		}
	}

	// ---- doors: a leaf and its iron straps, swung on the hinge every frame ----
	FMat TimberMat; TimberMat.Tex = TTimber; TimberMat.Colour = Oak; TimberMat.Spec = 0.08f;
	FMat IronMat; IronMat.Colour = Iron; IronMat.Spec = 0.6f;
	UMaterialInstanceDynamic* MTimber = Surface(TimberMat); UMaterialInstanceDynamic* MIron = Surface(IronMat);
	for (pax::Door* D : World->Site->Doors)
		for (int32 L = 0; L < (int32)D->Leaves.size(); L++)
		{
			const pax::DoorLeaf& Leaf = D->Leaves[(size_t)L];
			pax::Geo Board = pax::Geo::Box(Leaf.W, Leaf.H, 0.14f); Board.Translate(Leaf.W / 2, Leaf.H / 2, 0);
			for (size_t I = 0; I < Board.P.size(); I++)
			{
				const pax::Vector3 P = Board.P[I];
				Board.T[I] = FMath::Abs(Board.N[I].Z) > 0.5f ? pax::Vector2(P.X / 1.5f, P.Y / 1.5f) : pax::Vector2(P.Z, P.Y / 1.5f);
			}
			pax::Geo Straps;
			for (float Y : { 0.18f, 0.5f, 0.82f }) Straps.Add(pax::Geo::Box(Leaf.W * 0.9f, 0.09f, 0.19f).Translate(Leaf.W * 0.47f, Leaf.H * Y, 0));
			FDoorLeaf Entry; Entry.Door = D; Entry.Leaf = L; Entry.Mesh = NewMesh(true);
			Section(Entry.Mesh, 0, Board, D->Iron ? MIron : MTimber);
			Section(Entry.Mesh, 1, Straps, MIron);
			DoorLeaves.Add(Entry);
		}

	// ---- the level's moving parts ----
	for (pax::Prop* P : World->Site->Props)
	{
		FProp Entry; Entry.P = P; Entry.Mesh = NewMesh(true, P->Lit);
		FMat M; M.bLit = P->Lit; M.bTwoSided = P->TwoSided; M.Spec = P->Spec; M.Colour = pax::Vector3::One();
		Entry.Mid = Surface(M);
		Section(Entry.Mesh, 0, P->Shape, Entry.Mid);
		Props.Add(Entry);
	}

	// ---- banners and flags: a grid of cloth, moved every frame ----
	{
		FMat Cloth; Cloth.Tex = TBanner; Cloth.Colour = pax::Vector3(1.25f); Cloth.bTwoSided = true;
		UMaterialInstanceDynamic* MCloth = Surface(Cloth);
		for (const pax::Banner& B : World->Site->Banners)
		{
			FBanner Entry; Entry.B = &B; Entry.Mesh = NewMesh(true);
			const int32 Row = B.Sx + 1, N = Row * (B.Sy + 1);
			const float ShortSide = FMath::Min(B.W, B.H);
			TArray<FVector> Nm; TArray<FVector2D> Tc; TArray<FColor> Col; TArray<int32> Idx;
			Entry.Base.SetNum(N); Entry.Uv.SetNum(N); Entry.V.Init(FVector::ZeroVector, N); Nm.Init(FVector::ForwardVector, N); Tc.SetNum(N); Col.Init(FColor::White, N);
			for (int32 Iy = 0; Iy <= B.Sy; Iy++)
				for (int32 Ix = 0; Ix <= B.Sx; Ix++)
				{
					const int32 I = Iy * Row + Ix;
					Entry.Base[I] = pax::Vector3((float)Ix * B.W / (float)B.Sx - B.W / 2 + (B.Flag ? B.W / 2 : 0.0f), B.H / 2 - (float)Iy * B.H / (float)B.Sy, 0);
					Entry.Uv[I] = pax::Vector2((float)Ix / (float)B.Sx, 1 - (float)Iy / (float)B.Sy);
					// the flag texture is square with the disc at its centre: keep the disc round on any shape of cloth
					// and let the red edge of the texture run out to the hems (the texture clamps)
					Tc[I] = FVector2D(0.5f + ((float)Ix / (float)B.Sx - 0.5f) * B.W / ShortSide, 0.5f + ((float)Iy / (float)B.Sy - 0.5f) * B.H / ShortSide);
				}
			for (int32 Iy = 0; Iy < B.Sy; Iy++)
				for (int32 Ix = 0; Ix < B.Sx; Ix++)
				{
					const int32 A = Ix + Row * Iy, Bb = Ix + Row * (Iy + 1), Cc = Ix + 1 + Row * (Iy + 1), Dd = Ix + 1 + Row * Iy;
					Idx.Add(A); Idx.Add(Bb); Idx.Add(Dd); Idx.Add(Bb); Idx.Add(Cc); Idx.Add(Dd);
				}
			const pax::Matrix W = pax::Matrix::CreateRotationY(B.RotY) * pax::Matrix::CreateTranslation(B.Pos);
			const FVector Normal = PaxConv::Dir(pax::Vector3::TransformNormal(pax::Vector3::Backward(), W));
			for (int32 I = 0; I < N; I++) { Entry.V[I] = PaxConv::Pos(pax::Vector3::Transform(Entry.Base[I], W)); Nm[I] = Normal; }
			Entry.Mesh->CreateMeshSection(0, Entry.V, Idx, Nm, Tc, Col, TArray<FProcMeshTangent>(), false);
			Entry.Mesh->SetMaterial(0, MCloth);
			Banners.Add(MoveTemp(Entry));
		}
	}

	// ---- Level Zero only: the key ring, the marker ring at the strongbox, the river, trees and grass ----
	if (World->Castle != nullptr)
	{
		FMat Gold; Gold.Colour = pax::M::Hex(0xe2b84e) * 1.2f; Gold.Spec = 0.9f; Gold.bTwoSided = true;
		Keys = NewMesh(true); Section(Keys, 0, World->Castle->Keys, Surface(Gold));
		pax::Geo Ring = pax::Geo::Torus(pax::Castle::CapR, 0.07f, 6, 72);
		Ring.RotateX(pax::M::HalfPi).Translate(pax::Castle::CapX, pax::Config::PLATEAU + 0.12f, pax::Castle::CapZ);
		FMat Glow; Glow.bLit = false; Glow.Colour = pax::Vector3(1.0f, 0.78f, 0.25f);
		MarkerMid = Surface(Glow);
		Marker = NewMesh(true, false); Section(Marker, 0, Ring, MarkerMid);
	}
	if (World->Arena->Water)
	{
		pax::Geo Sheet = pax::Geo::Plane(9000, 9000); Sheet.RotateX(-pax::M::HalfPi);
		for (size_t I = 0; I < Sheet.T.size(); I++) Sheet.T[I] = Sheet.T[I] * 500;
		Water = NewMesh(true, false);
		Section(Water, 0, Sheet, Instance(MWater, TWater, PaxConv::Lin(pax::Vector3(0.16f, 0.30f, 0.33f), 0.88f), 0.08f));
	}
	if (World->Veg != nullptr)
	{
		FMat BarkMat; BarkMat.Tex = TBark; BarkMat.Colour = pax::Vector3(1.35f);
		FMat RockMat; RockMat.Tex = TRock; RockMat.Colour = pax::M::Hex(0xcfc8b8) * 1.6f;
		UMaterialInstanceDynamic* MBark = Surface(BarkMat); UMaterialInstanceDynamic* MRock = Surface(RockMat);
		UMaterialInstanceDynamic* MLeaf = Instance(MMasked, TLeaves, FLinearColor::White, 0.85f);
		for (const std::map<int64_t, pax::VegChunk>* Map : { &World->Veg->Near, &World->Veg->Far })
			for (const auto& Chunk : *Map)
			{
				UProceduralMeshComponent* C = NewMesh(true);
				int32 Index = 0;
				if (Chunk.second.Trunk.Count() >= 3) Section(C, Index++, Chunk.second.Trunk, MBark);
				if (Chunk.second.Rock.Count() >= 3) Section(C, Index++, Chunk.second.Rock, MRock);
				if (Chunk.second.Leaf.Count() >= 3) Section(C, Index++, Chunk.second.Leaf, MLeaf, true);
			}
		pax::Grass* Gr = World->Veg->Grass;
		Grass.SetNum((int32)Gr->Cells.size());
		for (size_t I = 0; I < Gr->Cells.size(); I++) { Grass[(int32)I].Mesh = NewMesh(true, false); Gr->Cells[I].Dirty = Gr->Cells[I].N > 0; }
	}

	// ---- things every level has ----
	{
		FMat ViewModel; ViewModel.Colour = pax::Vector3(1.5f); ViewModel.Spec = 0.5f; ViewModel.bTwoSided = true;
		UMaterialInstanceDynamic* MView = Surface(ViewModel);
		Rifle = NewMesh(true, false); Section(Rifle, 0, *World->Rifle, MView);
		Bolt = NewMesh(true, false); Section(Bolt, 0, *World->Bolt, MView);
		FMat Brass; Brass.Colour = pax::M::Hex(0xc8793a) * 1.3f; Brass.Spec = 1;
		pax::Geo Shell = pax::Geo::Cylinder(0.004f, 0.012f, 0.09f, 10); Shell.RotateX(-pax::M::HalfPi);
		Round = NewMesh(true, false); Section(Round, 0, Shell, Surface(Brass));
		for (FRing& R : Rings)
		{
			R.Mid = Instance(MSprite, TWhite, PaxConv::Lin(pax::Vector3(1.0f, 0.89f, 0.69f), 0.0f));
			R.Mesh = NewMesh(true, false); Section(R.Mesh, 0, pax::Geo::Ring(0.82f, 1, 48), R.Mid);
			R.Mesh->SetVisibility(false);
		}
		// birds: two triangles each, flapped every frame
		BirdV.Init(FVector::ZeroVector, 16 * 6);
		TArray<int32> Idx; TArray<FVector> Nm; TArray<FVector2D> UV; TArray<FColor> Col;
		Nm.Init(FVector::UpVector, BirdV.Num()); UV.Init(FVector2D::ZeroVector, BirdV.Num()); Col.Init(FColor::White, BirdV.Num());
		for (int32 I = 0; I < BirdV.Num(); I++) Idx.Add(I);
		FMat Feather; Feather.bLit = false; Feather.bTwoSided = true; Feather.Colour = pax::M::Hex(0x15130f);
		Birds = NewMesh(true, false);
		Birds->CreateMeshSection(0, BirdV, Idx, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
		Birds->SetMaterial(0, Surface(Feather));
	}

	// ---- lamps and torches: small lights without shadows ----
	auto Lamp = [this](const pax::Vector3& At, const FLinearColor& Colour, float Candelas, float RadiusM)
	{
		UPointLightComponent* L = NewObject<UPointLightComponent>(Owner);
		L->SetupAttachment(Owner->GetRootComponent()); L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(Candelas); L->SetLightColor(Colour); L->SetAttenuationRadius(RadiusM * PaxConv::Cm);
		L->SetCastShadows(false);
		L->SetWorldLocation(PaxConv::Pos(At));
		L->RegisterComponent();
		LevelParts.Add(L);
	};
	if (World->Facility != nullptr) for (const pax::Vector3& At : World->Facility->Lamps) Lamp(At, FLinearColor(0.80f, 0.90f, 1.0f), 14.0f, 16.0f);
	for (const pax::Vector3& At : World->Site->Torches) Lamp(At, FLinearColor(1.0f, 0.55f, 0.22f), 18.0f, 12.0f);
}

// ---- every frame ------------------------------------------------------------------------------------------------
void FPaxScene::ApplyLight(const pax::LightRig& Rig, float Outdoors)
{
	Sun->SetLightColor(PaxConv::Lin(Rig.Sun)); Sun->SetWorldRotation(PaxAim(-Rig.SunDir));
	// under the mountain the "sun" of the light rig stands for the strip lights: it must not be shadowed by the roof
	Sun->SetCastShadows(Outdoors > 0.5f);
	SkyFill->SetLightColor(PaxConv::Lin(Rig.Sky));
	BounceFill->SetLightColor(PaxConv::Lin(Rig.Bounce)); BounceFill->SetWorldRotation(PaxAim(-Rig.BounceFrom));
	SkyLight->SetIntensity(FMath::Max(Rig.Ambient.X, FMath::Max(Rig.Ambient.Y, Rig.Ambient.Z)) / 0.3f);
	// The C# edition faded linearly to the haze colour between FogStart and FogEnd; here the same reach is given
	// to exponential fog (about 95% haze at FogEnd).
	Fog->SetFogDensity(30.0f / FMath::Max(Rig.FogEnd, 1.0f));
	Fog->SetStartDistance(Rig.FogStart * PaxConv::Cm);
	Fog->SetFogInscatteringColor(PaxConv::Lin(Rig.Fog));
	const bool bSky = Outdoors > 0.02f;
	Atmosphere->SetVisibility(bSky);
	if (Clouds != nullptr) Clouds->SetVisibility(bSky);
}

void FPaxScene::Sync(pax::GameSim* Sim)
{
	if (World == nullptr || Sim == nullptr) return;
	const pax::Camera& Cam = Sim->ActiveCam();
	CamPos = PaxConv::Pos(Cam.Pos()); CamRight = PaxConv::Dir(Cam.Right()); CamUp = PaxConv::Dir(Cam.Up());
	const float Clock = Sim->Clock;
	ApplyLight(pax::LightRig::Lerp(World->Indoor, World->Outdoor, Sim->Mission->Outdoors), Sim->Mission->Outdoors);

	// doors
	for (FDoorLeaf& L : DoorLeaves)
	{
		const pax::DoorLeaf& Leaf = L.Door->Leaves[(size_t)L.Leaf];
		L.Mesh->SetVisibility(!L.Door->Broken);
		L.Mesh->SetWorldTransform(PaxConv::Xform(pax::Matrix::CreateRotationY(Leaf.Angle) * pax::Matrix::CreateTranslation(Leaf.Pivot)));
	}
	// the level's moving parts
	for (FProp& P : Props)
	{
		P.Mesh->SetVisibility(P.P->Visible);
		if (!P.P->Visible) continue;
		P.Mesh->SetWorldTransform(PaxConv::Xform(P.P->World));
		if (P.P->Colour != P.Shown) { P.Shown = P.P->Colour; P.Mid->SetVectorParameterValue(PaxTint, PaxConv::Lin(P.P->Lit ? P.P->Colour * 1.2f : P.P->Colour)); }
	}
	// banners and flags
	for (FBanner& Bn : Banners)
	{
		const pax::Banner& B = *Bn.B;
		const pax::Matrix W = pax::Matrix::CreateRotationY(B.RotY) * pax::Matrix::CreateTranslation(B.Pos);
		for (int32 I = 0; I < Bn.V.Num(); I++)
		{
			pax::Vector3 P = Bn.Base[I]; const pax::Vector2 Uv = Bn.Uv[I];
			if (B.Flag) { const float Pin = Uv.X; P.Z += pax::M::Sin(Uv.X * 7 - Clock * 5 + Uv.Y * 2) * 0.28f * Pin; P.Y += pax::M::Sin(Uv.X * 4 - Clock * 3.1f) * 0.12f * Pin; }
			else { const float Pin = 1 - Uv.Y; P.Z += pax::M::Sin(Uv.Y * 8 - Clock * 2.3f + P.X * 1.5f) * 0.16f * Pin; }
			Bn.V[I] = PaxConv::Pos(pax::Vector3::Transform(P, W));
		}
		Bn.Mesh->UpdateMeshSection(0, Bn.V, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
	}

	// soldiers: nine parts each, posed by the core
	const std::vector<pax::Soldier*>& Men = Sim->Garrison->Soldiers;
	if (Soldiers.Num() != (int32)Men.size())
	{
		for (FSoldier& S : Soldiers) for (UProceduralMeshComponent* C : S.Part) if (C != nullptr) { LevelParts.Remove(C); C->DestroyComponent(); }
		Soldiers.Reset(); Soldiers.SetNum((int32)Men.size());
	}
	pax::Matrix Pose[pax::Soldier::PARTS];
	const float Reach = 260 * (pax::Player::BASE_FOV / Cam.Fov) * PaxConv::Cm;
	for (int32 I = 0; I < Soldiers.Num(); I++)
	{
		const pax::Soldier* Man = Men[(size_t)I];
		FSoldier& S = Soldiers[I];
		const int32 Variant = Man->Officer ? 1 : 0;
		if (S.Variant != Variant)
		{
			for (int32 K = 0; K < pax::Soldier::PARTS; K++)
			{
				if (S.Part[K] != nullptr) { LevelParts.Remove(S.Part[K]); S.Part[K]->DestroyComponent(); }
				S.Part[K] = NewMesh(true);
				Section(S.Part[K], 0, (*World->SoldierParts)[(size_t)K][(size_t)Variant], MSoldier);
			}
			S.Variant = Variant;
		}
		Man->Matrices(Pose);
		// a few pixels tall at this range: body, kit and legs are enough
		const bool bFar = FVector::Dist(PaxConv::Pos(Man->Pos), CamPos) > Reach;
		for (int32 K = 0; K < pax::Soldier::PARTS; K++)
		{
			const bool bSmall = K == pax::Soldier::ARM_L || K == pax::Soldier::ARM_R || K == pax::Soldier::RIFLE || K == pax::Soldier::HEAD;
			S.Part[K]->SetVisibility(!(bFar && bSmall));
			S.Part[K]->SetWorldTransform(PaxConv::Xform(Pose[K]));
		}
	}

	// grass: the core refills a cell when the player moves on; a refilled cell is rebuilt here
	if (World->Veg != nullptr)
	{
		pax::Grass* Gr = World->Veg->Grass;
		const std::vector<uint16_t> TuftIdx = pax::Grass::Indices(1);
		for (int32 I = 0; I < Grass.Num(); I++)
		{
			pax::GrassCell& Cell = Gr->Cells[(size_t)I];
			UProceduralMeshComponent* C = Grass[I].Mesh;
			if (Cell.Dirty)
			{
				Cell.Dirty = false;
				C->ClearAllMeshSections();
				// (the C# edition drew fewer tufts in far cells from one frame to the next; here a cell keeps all of its tufts)
				const int32 Tufts = Cell.N;
				if (Tufts > 0)
				{
					const int32 NV = Tufts * pax::Grass::TuftVerts;
					TArray<FVector> V; TArray<FVector> Nm; TArray<FVector2D> UV; TArray<FColor> Col; TArray<int32> Idx;
					V.SetNumUninitialized(NV); Nm.Init(FVector::UpVector, NV); UV.Init(FVector2D::ZeroVector, NV); Col.SetNumUninitialized(NV);
					for (int32 K = 0; K < NV; K++) { V[K] = PaxConv::Pos(Cell.V[(size_t)K].Position); Col[K] = PaxConv::Bytes(Cell.V[(size_t)K].Colour); }
					Idx.Reserve(Tufts * pax::Grass::TuftIndices);
					for (int32 Tuft = 0; Tuft < Tufts; Tuft++) for (uint16_t K : TuftIdx) Idx.Add(Tuft * pax::Grass::TuftVerts + (int32)K);
					C->CreateMeshSection(0, V, Idx, Nm, UV, Col, TArray<FProcMeshTangent>(), false);
					C->SetMaterial(0, MGrass);
				}
			}
			C->SetVisibility(Cell.Visible && Cell.N > 0);
		}
	}

	// Level Zero: the marker ring changes colour when the keys are taken, and the keys go
	if (Marker != nullptr) MarkerMid->SetVectorParameterValue(PaxTint, PaxConv::Lin(Sim->Mission->Done ? pax::Vector3(0.3f, 0.9f, 1.0f) : pax::Vector3(1.0f, 0.78f, 0.25f)));
	if (Keys != nullptr) Keys->SetVisibility(!Sim->Mission->Done);
	// the river drifts slowly
	if (Water != nullptr) Water->SetWorldLocation(PaxConv::Pos(pax::Vector3(60 + std::fmod(Clock * 0.216f, 18.0f), 0, 190 + std::fmod(Clock * 0.072f, 18.0f))));

	// birds
	if (Birds != nullptr)
	{
		const pax::Vector3 A(0, 0, -0.18f), B(0.75f, 0, 0.05f), C(0, 0, 0.2f);
		int32 N = 0;
		for (const pax::Bird& Bird : Sim->Fx->Birds)
		{
			if (N + 6 > BirdV.Num()) break;
			const pax::Matrix Body = pax::Matrix::CreateRotationY(Bird.RotY) * pax::Matrix::CreateTranslation(Bird.Pos);
			for (int32 Side = 0; Side < 2; Side++)
			{
				const pax::Matrix Wing = (Side == 0 ? pax::Matrix::CreateRotationZ(Bird.Flap) : pax::Matrix::CreateScale(-1, 1, 1) * pax::Matrix::CreateRotationZ(-Bird.Flap)) * Body;
				BirdV[N++] = PaxConv::Pos(pax::Vector3::Transform(A, Wing));
				BirdV[N++] = PaxConv::Pos(pax::Vector3::Transform(B, Wing));
				BirdV[N++] = PaxConv::Pos(pax::Vector3::Transform(C, Wing));
			}
		}
		for (int32 I = N; I < BirdV.Num(); I++) BirdV[I] = N > 0 ? BirdV[N - 1] : FVector::ZeroVector;
		Birds->UpdateMeshSection(0, BirdV, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
	}

	// shockwaves on the ground
	for (int32 I = 0; I < 3; I++)
	{
		const pax::Shockwave& R = Sim->Fx->Rings[I];
		Rings[I].Mesh->SetVisibility(R.Visible);
		if (!R.Visible) continue;
		Rings[I].Mesh->SetWorldTransform(PaxConv::Xform(pax::Matrix::CreateScale(R.Scale) * pax::Matrix::CreateTranslation(R.Pos)));
		Rings[I].Mid->SetVectorParameterValue(PaxTint, PaxConv::Lin(pax::Vector3(1.0f, 0.89f, 0.69f), R.Opacity));
	}

	// the round the kill-cam follows
	const pax::Bullet* Kb = Sim->KcBullet();
	Round->SetVisibility(Kb != nullptr && !Kb->Done);
	if (Kb != nullptr && !Kb->Done)
		Round->SetWorldTransform(PaxConv::Xform(pax::Matrix::CreateScale(2.2f) * pax::Matrix::CreateWorld(Kb->Pos, pax::Vector3::Normalize(Kb->Vel), pax::Vector3::Up())));

	// the rifle and the sniper's arms
	const pax::Weapon* Wp = Sim->Weapon;
	const bool bModel = !Sim->KcActive && Wp->ModelVisible;
	Rifle->SetVisibility(bModel); Bolt->SetVisibility(bModel);
	const pax::Matrix Model = Wp->ModelLocal * Sim->Player->Cam.World;
	if (bModel) { Rifle->SetWorldTransform(PaxConv::Xform(Model)); Bolt->SetWorldTransform(PaxConv::Xform(Wp->BoltLocal * Model)); }

	SyncSprites(Sim);
}

// Smoke, dust, tracers, glows and beams: quads that face the camera.
void FPaxScene::SyncSprites(pax::GameSim* Sim)
{
	const pax::Fx* F = Sim->Fx;
	const pax::Camera& Cam = Sim->ActiveCam();
	auto Sprite = [this](FPaxQuadBatch& B, const pax::Vector3& At, float Half, const pax::Color& Col)
	{
		const FVector C = PaxConv::Pos(At), R = CamRight * (Half * PaxConv::Cm), U = CamUp * (Half * PaxConv::Cm);
		B.Add(C - R - U, C + R - U, C + R + U, C - R + U, PaxConv::Bytes(Col));
	};
	Soft.Begin(); Tracers.Begin(); Glows.Begin();

	// blob shadows under soldiers nearby
	const float Near = 160 * (pax::Player::BASE_FOV / Cam.Fov);
	for (const pax::Soldier* S : Sim->Garrison->Soldiers)
	{
		if (!S->Alive || pax::Vector3::Distance(S->Pos, Cam.Pos()) > Near) continue;
		const pax::Vector3 P = S->Pos + pax::Vector3(0, 0.05f, 0);
		Soft.Add(PaxConv::Pos(P + pax::Vector3(-0.6f, 0, -0.6f)), PaxConv::Pos(P + pax::Vector3(0.6f, 0, -0.6f)), PaxConv::Pos(P + pax::Vector3(0.6f, 0, 0.6f)),
			PaxConv::Pos(P + pax::Vector3(-0.6f, 0, 0.6f)), FColor(0, 0, 10, 110));
	}
	// tracers
	for (const std::shared_ptr<pax::Bullet>& B : Sim->Weapon->Bullets)
	{
		if (B->Done) continue;
		const float Travelled = pax::Vector3::Distance(B->Pos, B->Origin), Len = pax::M::Min(B->Cam ? 0.9f : 26.0f, Travelled * 0.5f);   // kept short in the kill-cam, which rides just behind the round
		if (Len < 0.05f) continue;
		const pax::Vector3 Dir = pax::Vector3::Normalize(B->Vel), ToCam = Cam.Pos() - B->Pos;
		pax::Vector3 Side = pax::Vector3::Cross(Dir, ToCam);
		if (Side.LengthSquared() < 1e-8f) continue;
		Side = pax::Vector3::Normalize(Side) * (B->Explosive ? 0.12f : B->Cam ? 0.012f : 0.045f);
		const pax::Vector3 Tail = B->Pos - Dir * Len;
		const FColor Col = B->Explosive ? FColor(255, 138, 58, 130) : FColor(255, 241, 216, B->Cam ? 70 : 56);
		Tracers.Add(PaxConv::Pos(Tail - Side), PaxConv::Pos(Tail + Side), PaxConv::Pos(B->Pos + Side), PaxConv::Pos(B->Pos - Side), Col);
	}
	// smoke, dust, debris, water; the hot ones (the fireball) glow instead
	for (int32 I = 0; I < F->Count; I++)
	{
		const pax::Particle& P = F->P[(size_t)I];
		if (P.R > 1.5f) Sprite(Glows, pax::Vector3(P.X, P.Y, P.Z), P.Size * 0.6f, pax::M::Col(1.0f, 0.4f + (P.G - 1.2f) * 0.3f, 0.1f, pax::M::Min(1, P.Alpha * 1.25f)));
		else Sprite(Soft, pax::Vector3(P.X, P.Y, P.Z), P.Size * 0.5f, pax::M::Col(P.R, P.G, P.B, P.Alpha));
	}
	if (F->MotesVisible) for (int32 I = 0; I < pax::Fx::MOTES; I++) Sprite(Soft, F->Motes[(size_t)I], 0.022f, pax::Color(255, 252, 232, 150));

	if (F->FlashT > 0)
	{
		const float K = F->FlashT / 0.4f;
		Sprite(Glows, F->FlashPos, 38 * K + 8, pax::M::Col(1.0f, 0.72f, 0.42f, K * K));
		Sprite(Glows, F->FlashPos, 10 * K + 2, pax::M::Col(1.0f, 0.95f, 0.8f, K));
	}
	for (const std::shared_ptr<pax::Bullet>& B : Sim->Weapon->Bullets)
	{
		if (B->Done || !B->Explosive) continue;
		const float S = 1 + pax::Vector3::Distance(B->Pos, B->Origin) * 0.02f;
		Sprite(Glows, B->Pos, 0.3f * S, pax::M::Col(1.0f, 0.55f, 0.15f, 1)); Sprite(Glows, B->Pos, 0.1f * S, pax::M::Col(1.0f, 0.95f, 0.8f, 1));
	}
	for (const pax::Vector3& P : World->Site->Torches) Sprite(Glows, P, 1.3f, pax::Color(255, 150, 70, 120));
	if (World->Castle != nullptr) for (const pax::Vector3& P : World->Site->Smoke) if (P.Y < pax::Config::PLATEAU) Sprite(Glows, P, 1.6f, pax::Color(255, 140, 60, 130));
	for (const pax::Glow& G : World->Site->Glows) Sprite(Glows, G.Pos, G.Size, G.Colour);
	// beams: a ribbon that faces the camera, drawn twice for a hot core
	for (const pax::Beam& B : World->Site->Beams)
	{
		const pax::Vector3 Dir = B.B - B.A;
		pax::Vector3 Side = pax::Vector3::Cross(Dir, Cam.Pos() - (B.A + B.B) * 0.5f);
		if (Side.LengthSquared() < 1e-8f) continue;
		Side.Normalize();
		const pax::Vector3 W = Side * B.Width * 2.2f, Core = Side * B.Width * 0.5f;
		Glows.Add(PaxConv::Pos(B.A - W), PaxConv::Pos(B.A + W), PaxConv::Pos(B.B + W), PaxConv::Pos(B.B - W), PaxConv::Bytes(pax::M::Col(B.Colour.X, B.Colour.Y, B.Colour.Z, 0.55f)), true);
		Glows.Add(PaxConv::Pos(B.A - Core), PaxConv::Pos(B.A + Core), PaxConv::Pos(B.B + Core), PaxConv::Pos(B.B - Core), PaxConv::Bytes(pax::M::Col(1, 0.9f, 0.85f, 0.9f)), true);
	}
	// muzzle flash
	const pax::Weapon* Wp = Sim->Weapon;
	if (!Sim->KcActive && Wp->ModelVisible && Wp->FlashVisible)
	{
		const pax::Vector3 P = pax::Vector3::Transform(pax::Vector3(0, 0.014f, -0.9f), Wp->ModelLocal * Sim->Player->Cam.World);
		Sprite(Glows, P, 0.22f, pax::Color(255, 217, 160, 230)); Sprite(Glows, P, 0.09f, pax::Color::White());
	}
	Soft.End(); Tracers.End(); Glows.End();
}

float FPaxScene::BlastGlare(pax::GameSim* Sim)
{
	if (Sim->Fx->FlashT <= 0) return 0;
	const float K = Sim->Fx->FlashT / 0.4f, D = pax::Vector3::Distance(Sim->Fx->FlashPos, Sim->ActiveCam().Pos());
	return K * K * pax::M::Clamp(1 - D / 140) * 0.5f;
}

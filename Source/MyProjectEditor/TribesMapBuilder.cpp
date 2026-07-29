#include "TribesMapBuilder.h"

#include "TribesFlag.h"
#include "TribesGameMode.h"

#include "Landscape.h"
#include "LandscapeProxy.h"
#include "LandscapeInfo.h"
#include "LandscapeComponent.h"

#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionDotProduct.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionClamp.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "MaterialEditingLibrary.h"
#include "Factories/MaterialFactoryNew.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "UObject/Package.h"

#include "FileHelpers.h"
#include "Editor.h"

// -------------------------------------------------------------------- Terrain definition

namespace TribesTerrain
{
	// 4x4 components of 126 quads == 504 quads == 505 vertices per side.
	static constexpr int32 SubsectionSizeQuads = 63;
	static constexpr int32 NumSubsections = 2;
	static constexpr int32 ComponentSizeQuads = SubsectionSizeQuads * NumSubsections;	// 126
	static constexpr int32 ComponentCount = 4;
	static constexpr int32 SizeQuads = ComponentSizeQuads * ComponentCount;				// 504
	static constexpr int32 SizeVerts = SizeQuads + 1;									// 505

	static const FVector LandscapeScale(200.f, 200.f, 100.f);

	/** Half the arena, so the map is centred on the world origin. */
	static constexpr float ExtentUU = SizeQuads * 200.f;								// 100800
	static const FVector LandscapeOrigin(-ExtentUU * 0.5f, -ExtentUU * 0.5f, 0.f);

	/** Height range in uint16 units; world Z = Height * (1/128) * ZScale. */
	static constexpr float HeightAmplitude = 6500.f;
	static constexpr float HeightToWorldZ = (1.f / 128.f) * 100.f;						// 0.78125

	/** Normalised terrain positions of the two bases. */
	static const FVector2D BlueBaseUV(0.11f, 0.5f);
	static const FVector2D RedBaseUV(0.89f, 0.5f);
	static constexpr float BasePlateauHeight = 0.10f;

	static float Hash01(int32 X, int32 Y, int32 Seed)
	{
		uint32 H = static_cast<uint32>(X) * 374761393u
			+ static_cast<uint32>(Y) * 668265263u
			+ static_cast<uint32>(Seed) * 1274126177u;

		H = (H ^ (H >> 13)) * 1274126177u;
		H ^= (H >> 16);

		return static_cast<float>(H & 0x00FFFFFFu) / static_cast<float>(0x00FFFFFF);
	}

	static float ValueNoise(float X, float Y, int32 Seed)
	{
		const int32 X0 = FMath::FloorToInt(X);
		const int32 Y0 = FMath::FloorToInt(Y);

		const float Fx = X - X0;
		const float Fy = Y - Y0;

		// Smoothstep interpolation keeps slopes continuous, which matters a lot for skiing.
		const float U = Fx * Fx * (3.f - 2.f * Fx);
		const float V = Fy * Fy * (3.f - 2.f * Fy);

		const float N00 = Hash01(X0, Y0, Seed);
		const float N10 = Hash01(X0 + 1, Y0, Seed);
		const float N01 = Hash01(X0, Y0 + 1, Seed);
		const float N11 = Hash01(X0 + 1, Y0 + 1, Seed);

		return FMath::Lerp(FMath::Lerp(N00, N10, U), FMath::Lerp(N01, N11, U), V);
	}

	/** Value noise on a wrapped lattice, so generated textures tile without a visible seam. */
	static float TileableNoise(float X, float Y, int32 Period, int32 Seed)
	{
		Period = FMath::Max(1, Period);

		const int32 X0 = FMath::FloorToInt(X);
		const int32 Y0 = FMath::FloorToInt(Y);

		const float Fx = X - X0;
		const float Fy = Y - Y0;
		const float U = Fx * Fx * (3.f - 2.f * Fx);
		const float V = Fy * Fy * (3.f - 2.f * Fy);

		auto Wrap = [Period](int32 Value) { return ((Value % Period) + Period) % Period; };

		const float N00 = Hash01(Wrap(X0), Wrap(Y0), Seed);
		const float N10 = Hash01(Wrap(X0 + 1), Wrap(Y0), Seed);
		const float N01 = Hash01(Wrap(X0), Wrap(Y0 + 1), Seed);
		const float N11 = Hash01(Wrap(X0 + 1), Wrap(Y0 + 1), Seed);

		return FMath::Lerp(FMath::Lerp(N00, N10, U), FMath::Lerp(N01, N11, U), V);
	}

	static float Fbm(float X, float Y, int32 Octaves, int32 Seed)
	{
		float Sum = 0.f;
		float Amplitude = 0.5f;
		float Frequency = 1.f;
		float Normalisation = 0.f;

		for (int32 Octave = 0; Octave < Octaves; ++Octave)
		{
			Sum += ValueNoise(X * Frequency, Y * Frequency, Seed + Octave * 71) * Amplitude;
			Normalisation += Amplitude;

			Amplitude *= 0.5f;
			Frequency *= 2.f;
		}

		return Normalisation > 0.f ? Sum / Normalisation : 0.f;
	}

	/**
	 * Normalised terrain height, roughly -1..1 across the playfield with a raised rim.
	 * Deliberately dominated by low frequencies: Tribes skiing needs long, smooth, committed
	 * slopes, and high-frequency noise turns into chatter that kills momentum.
	 */
	static float HeightNormalized(float U, float V)
	{
		float H = 0.f;

		// Broad rolling hills. Frequency 3 gives ~34km-wavelength grades at map scale, which is
		// the sweet spot for building and holding ski speed.
		// Amplitude sets the arena's total vertical drop, which is what caps top ski speed:
		// v_max ~= sqrt(2 * g * drop).
		H += (Fbm(U * 3.0f, V * 3.0f, 4, 1337) - 0.5f) * 2.0f * 1.05f;

		// Mid-frequency layer. This is what actually reads as "undulating" from eye level: hills
		// at roughly 15,000uu wavelength, short enough to see several at once but long enough to
		// still hold a ski line across.
		H += (Fbm(U * 6.5f, V * 6.5f, 3, 7717) - 0.5f) * 2.0f * 0.34f;

		// Long ridges running across the map, giving both teams repeatable downhill runs.
		H += 0.34f * FMath::Sin(U * PI * 4.f) * FMath::Cos(V * PI * 2.5f);

		// A central hill that both routes have to cross or go around.
		const float DistToCentre = FVector2D(U - 0.5f, V - 0.5f).Size();
		H += 0.34f * FMath::Exp(-FMath::Square(DistToCentre / 0.17f));

		// Light surface detail.
		H += (Fbm(U * 12.f, V * 12.f, 3, 991) - 0.5f) * 2.0f * 0.05f;

		// Raised rim so the arena reads as a bowl and players are contained.
		const float EdgeFactor = FMath::Max(FMath::Abs(U - 0.5f), FMath::Abs(V - 0.5f)) * 2.f;
		H += FMath::SmoothStep(0.74f, 1.f, EdgeFactor) * 1.0f;

		// Flatten a plateau under each base so structures sit on level ground.
		const FVector2D UV(U, V);
		for (const FVector2D& BaseUV : { BlueBaseUV, RedBaseUV })
		{
			const float Distance = (UV - BaseUV).Size();
			const float Mask = 1.f - FMath::SmoothStep(0.052f, 0.115f, Distance);
			H = FMath::Lerp(H, BasePlateauHeight, Mask);
		}

		return H;
	}
}

float UTribesMapBuilder::SampleTerrainHeight(float U, float V)
{
	using namespace TribesTerrain;

	return HeightNormalized(U, V) * HeightAmplitude * HeightToWorldZ;
}

FVector UTribesMapBuilder::TerrainToWorld(float U, float V, float ZOffset)
{
	using namespace TribesTerrain;

	return FVector(
		LandscapeOrigin.X + U * ExtentUU,
		LandscapeOrigin.Y + V * ExtentUU,
		SampleTerrainHeight(U, V) + ZOffset);
}

// -------------------------------------------------------------------- Landscape

ALandscape* UTribesMapBuilder::CreateLandscape(UWorld* World)
{
	using namespace TribesTerrain;

	TArray<uint16> HeightData;
	HeightData.SetNumUninitialized(SizeVerts * SizeVerts);

	for (int32 Y = 0; Y < SizeVerts; ++Y)
	{
		for (int32 X = 0; X < SizeVerts; ++X)
		{
			const float U = static_cast<float>(X) / static_cast<float>(SizeQuads);
			const float V = static_cast<float>(Y) / static_cast<float>(SizeQuads);

			const int32 Value = 32768 + FMath::RoundToInt(HeightNormalized(U, V) * HeightAmplitude);
			HeightData[Y * SizeVerts + X] = static_cast<uint16>(FMath::Clamp(Value, 0, 65535));
		}
	}

	const FTransform LandscapeTransform(FRotator::ZeroRotator, LandscapeOrigin, LandscapeScale);

	ALandscape* Landscape = World->SpawnActor<ALandscape>(ALandscape::StaticClass(), LandscapeTransform);
	if (!Landscape)
	{
		return nullptr;
	}

	Landscape->SetActorLabel(TEXT("TribesLandscape"));

	// The spawn transform does not survive landscape construction, so pin it down explicitly.
	// Without this the landscape ends up at a default scale and the arena is ~129 km across.
	Landscape->SetActorLocation(LandscapeOrigin);
	Landscape->SetActorScale3D(LandscapeScale);

	const FGuid LandscapeGuid = FGuid::NewGuid();
	Landscape->SetLandscapeGuid(LandscapeGuid);

	// The material must be set BEFORE Import. Import builds each landscape component's material
	// instance from LandscapeMaterial, so assigning it afterwards leaves the components on the
	// default white material even though the property reads back correctly.
	if (UMaterial* TerrainMaterial = CreateTerrainMaterial())
	{
		Landscape->LandscapeMaterial = TerrainMaterial;
	}

	TMap<FGuid, TArray<uint16>> HeightDataPerLayer;
	HeightDataPerLayer.Add(FGuid(), MoveTemp(HeightData));

	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayer;
	MaterialLayerDataPerLayer.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	Landscape->Import(
		LandscapeGuid,
		0, 0,
		SizeQuads, SizeQuads,
		NumSubsections,
		SubsectionSizeQuads,
		HeightDataPerLayer,
		nullptr,
		MaterialLayerDataPerLayer,
		ELandscapeImportAlphamapType::Additive,
		TArrayView<const FLandscapeLayer>());

	// Import can rebuild the root transform; re-assert and verify.
	Landscape->SetActorLocation(LandscapeOrigin);
	Landscape->SetActorScale3D(LandscapeScale);

	if (ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo())
	{
		LandscapeInfo->UpdateLayerInfoMap(Landscape);
	}

	const FVector FinalScale = Landscape->GetActorScale3D();
	if (!FinalScale.Equals(LandscapeScale, 0.01f))
	{
		UE_LOG(LogTemp, Error, TEXT("CreateLandscape: scale is %s, expected %s"),
			*FinalScale.ToString(), *LandscapeScale.ToString());
	}

	Landscape->RegisterAllComponents();

	// Setting LandscapeMaterial alone does not reliably reach the components when the landscape is
	// built programmatically, so pin the material on each component explicitly.
	if (UMaterialInterface* TerrainMaterial = Landscape->LandscapeMaterial)
	{
		for (ULandscapeComponent* Component : Landscape->LandscapeComponents)
		{
			if (Component)
			{
				Component->OverrideMaterial = TerrainMaterial;
			}
		}
	}

	// Route the assignment through the engine's own property-change handler. This is the same path
	// the details panel uses, and unlike calling UpdateAllComponentMaterialInstances directly it
	// reliably rebuilds every component's material instance.
	if (FProperty* MaterialProperty = FindFProperty<FProperty>(
		ALandscapeProxy::StaticClass(), GET_MEMBER_NAME_CHECKED(ALandscapeProxy, LandscapeMaterial)))
	{
		FPropertyChangedEvent PropertyEvent(MaterialProperty, EPropertyChangeType::ValueSet);
		Landscape->PostEditChangeProperty(PropertyEvent);
	}

	Landscape->UpdateAllComponentMaterialInstances();
	Landscape->PostEditChange();

	return Landscape;
}

// -------------------------------------------------------------------- Terrain textures

/**
 * Generates a seamlessly tiling surface texture from multi-octave value noise.
 *
 * The project has no Starter Content, so there are no stock ground photos to sample. These are
 * real UTexture2D assets written to /Game/Tribes/Textures, so they can be swapped for photo
 * scans later without touching the material graph.
 */
UTexture2D* UTribesMapBuilder::CreateTerrainTexture(const FString& AssetName, const FLinearColor& BaseTone,
	const FLinearColor& AccentTone, float Contrast, int32 Seed)
{
	using namespace TribesTerrain;

	const FString PackagePath = FString(TEXT("/Game/Tribes/Textures/")) + AssetName;

	if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *(PackagePath + TEXT(".") + AssetName)))
	{
		return Existing;
	}

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return nullptr;
	}

	constexpr int32 Size = 512;
	constexpr int32 BasePeriod = 32;	// noise lattice period; makes the result tile seamlessly

	TArray<uint8> Pixels;
	Pixels.SetNumUninitialized(Size * Size * 4);

	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const float U = static_cast<float>(X) / Size * BasePeriod;
			const float V = static_cast<float>(Y) / Size * BasePeriod;

			// Several octaves: the low ones give clumping, the high ones give grain.
			float Noise = 0.f;
			float Amplitude = 0.5f;
			float Frequency = 1.f;
			float Normalisation = 0.f;

			for (int32 Octave = 0; Octave < 5; ++Octave)
			{
				const int32 Period = FMath::Max(1, FMath::RoundToInt(BasePeriod * Frequency));
				Noise += TileableNoise(U * Frequency, V * Frequency, Period, Seed + Octave * 131) * Amplitude;

				Normalisation += Amplitude;
				Amplitude *= 0.55f;
				Frequency *= 2.f;
			}

			Noise = Normalisation > 0.f ? Noise / Normalisation : 0.5f;
			Noise = FMath::Clamp((Noise - 0.5f) * Contrast + 0.5f, 0.f, 1.f);

			const FColor Srgb = FMath::Lerp(BaseTone, AccentTone, Noise).ToFColor(true);

			const int32 Index = (Y * Size + X) * 4;
			Pixels[Index + 0] = Srgb.B;
			Pixels[Index + 1] = Srgb.G;
			Pixels[Index + 2] = Srgb.R;
			Pixels[Index + 3] = 255;
		}
	}

	UTexture2D* Texture = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone);
	if (!Texture)
	{
		return nullptr;
	}

	Texture->Source.Init(Size, Size, /*NumSlices=*/1, /*NumMips=*/1, TSF_BGRA8, Pixels.GetData());
	Texture->SRGB = true;
	Texture->CompressionSettings = TextureCompressionSettings::TC_Default;
	Texture->MipGenSettings = TextureMipGenSettings::TMGS_SimpleAverage;
	Texture->AddressX = TA_Wrap;
	Texture->AddressY = TA_Wrap;

	Texture->UpdateResource();
	Texture->PostEditChange();

	FAssetRegistryModule::AssetCreated(Texture);
	Package->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Package);
	UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);

	return Texture;
}

// -------------------------------------------------------------------- Terrain material

/**
 * Textured ground material: grass on gentle ground, dirt on anything steep enough to ski down,
 * and sand pooling in the low basins.
 *
 * Every input is wired by assigning FExpressionInput::Expression directly rather than through
 * UMaterialEditingLibrary's string-named ConnectMaterialExpressions. The string form silently
 * no-ops when a pin name does not match, which previously collapsed the slope mask to zero and
 * painted the whole terrain a flat dirt brown.
 */
UMaterial* UTribesMapBuilder::CreateTerrainMaterial()
{
	const FString PackagePath = TEXT("/Game/Tribes/Materials/M_TribesTerrain");
	const FString AssetName = TEXT("M_TribesTerrain");

	// Reuse an existing material so hand tweaks survive a map regeneration.
	if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *(PackagePath + TEXT(".") + AssetName)))
	{
		return Existing;
	}

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
	UMaterial* Material = Cast<UMaterial>(Factory->FactoryCreateNew(
		UMaterial::StaticClass(), Package, *AssetName, RF_Standalone | RF_Public, nullptr, GWarn));

	if (!Material)
	{
		return nullptr;
	}

	FAssetRegistryModule::AssetCreated(Material);

	UTexture2D* GrassTexture = CreateTerrainTexture(TEXT("T_Tribes_Grass"),
		FLinearColor(0.050f, 0.150f, 0.030f), FLinearColor(0.170f, 0.330f, 0.075f), 1.7f, 3301);

	UTexture2D* DirtTexture = CreateTerrainTexture(TEXT("T_Tribes_Dirt"),
		FLinearColor(0.130f, 0.085f, 0.045f), FLinearColor(0.320f, 0.225f, 0.130f), 1.5f, 7717);

	UTexture2D* SandTexture = CreateTerrainTexture(TEXT("T_Tribes_Sand"),
		FLinearColor(0.400f, 0.335f, 0.200f), FLinearColor(0.690f, 0.615f, 0.410f), 1.3f, 9109);

	auto Make = [Material](TSubclassOf<UMaterialExpression> ExpressionClass, int32 X, int32 Y)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(Material, ExpressionClass, X, Y);
	};

	// ---- World-aligned UVs, so texel density stays uniform no matter how the landscape lays out
	// its own UVs, and so the tiling does not stretch on steep faces.
	UMaterialExpression* WorldPos = Make(UMaterialExpressionWorldPosition::StaticClass(), -1600, 200);

	UMaterialExpressionComponentMask* WorldXY =
		Cast<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass(), -1400, 200));
	WorldXY->R = true; WorldXY->G = true; WorldXY->B = false; WorldXY->A = false;
	WorldXY->Input.Connect(0, WorldPos);

	UMaterialExpressionDivide* TileUV =
		Cast<UMaterialExpressionDivide>(Make(UMaterialExpressionDivide::StaticClass(), -1200, 200));
	TileUV->A.Connect(0, WorldXY);
	TileUV->ConstB = 380.f;		// ~3.8 m per tile

	auto MakeSample = [&Make, TileUV](UTexture2D* Texture, int32 NodeY)
	{
		UMaterialExpressionTextureSample* Sample =
			Cast<UMaterialExpressionTextureSample>(Make(UMaterialExpressionTextureSample::StaticClass(), -900, NodeY));

		Sample->Texture = Texture;
		Sample->Coordinates.Connect(0, TileUV);

		return Sample;
	};

	UMaterialExpressionTextureSample* GrassSample = MakeSample(GrassTexture, -560);
	UMaterialExpressionTextureSample* DirtSample = MakeSample(DirtTexture, -280);
	UMaterialExpressionTextureSample* SandSample = MakeSample(SandTexture, 480);

	UMaterialExpressionConstant3Vector* WorldUp =
		Cast<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass(), -1600, -40));
	WorldUp->Constant = FLinearColor(0.f, 0.f, 1.f);

	// ---- Slope mask: normal dot up is 1 on flat ground, falling toward 0 on steep faces.
	UMaterialExpression* Normal = Make(UMaterialExpressionVertexNormalWS::StaticClass(), -1600, -160);

	UMaterialExpressionDotProduct* Slope =
		Cast<UMaterialExpressionDotProduct>(Make(UMaterialExpressionDotProduct::StaticClass(), -1400, -160));
	Slope->A.Connect(0, Normal);
	Slope->B.Connect(0, WorldUp);

	UMaterialExpressionSubtract* SlopeBias =
		Cast<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass(), -1200, -160));
	SlopeBias->A.Connect(0, Slope);
	SlopeBias->ConstB = 0.78f;

	UMaterialExpressionMultiply* SlopeGain =
		Cast<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass(), -1000, -160));
	SlopeGain->A.Connect(0, SlopeBias);
	SlopeGain->ConstB = 5.f;

	UMaterialExpressionClamp* GrassMask =
		Cast<UMaterialExpressionClamp>(Make(UMaterialExpressionClamp::StaticClass(), -800, -160));
	GrassMask->Input.Connect(0, SlopeGain);
	GrassMask->MinDefault = 0.f;
	GrassMask->MaxDefault = 1.f;

	// ---- Height mask: sand collects below about -200uu, fully sand by roughly -825uu.
	UMaterialExpressionComponentMask* WorldZ =
		Cast<UMaterialExpressionComponentMask>(Make(UMaterialExpressionComponentMask::StaticClass(), -1400, 660));
	WorldZ->R = false; WorldZ->G = false; WorldZ->B = true; WorldZ->A = false;
	WorldZ->Input.Connect(0, WorldPos);

	UMaterialExpressionSubtract* HeightBias =
		Cast<UMaterialExpressionSubtract>(Make(UMaterialExpressionSubtract::StaticClass(), -1200, 660));
	HeightBias->ConstA = -200.f;
	HeightBias->B.Connect(0, WorldZ);

	UMaterialExpressionMultiply* HeightGain =
		Cast<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass(), -1000, 660));
	HeightGain->A.Connect(0, HeightBias);
	HeightGain->ConstB = 0.0016f;

	UMaterialExpressionClamp* LowGround =
		Cast<UMaterialExpressionClamp>(Make(UMaterialExpressionClamp::StaticClass(), -800, 660));
	LowGround->Input.Connect(0, HeightGain);
	LowGround->MinDefault = 0.f;
	LowGround->MaxDefault = 1.f;

	// Sand only settles where the ground is both low and reasonably flat.
	UMaterialExpressionMultiply* SandMask =
		Cast<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass(), -600, 660));
	SandMask->A.Connect(0, LowGround);
	SandMask->B.Connect(0, GrassMask);

	// ---- Blend the three surfaces
	UMaterialExpressionLinearInterpolate* GroundBlend =
		Cast<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass(), -400, -300));
	GroundBlend->A.Connect(0, DirtSample);
	GroundBlend->B.Connect(0, GrassSample);
	GroundBlend->Alpha.Connect(0, GrassMask);

	UMaterialExpressionLinearInterpolate* FinalColor =
		Cast<UMaterialExpressionLinearInterpolate>(Make(UMaterialExpressionLinearInterpolate::StaticClass(), -200, 0));
	FinalColor->A.Connect(0, GroundBlend);
	FinalColor->B.Connect(0, SandSample);
	FinalColor->Alpha.Connect(0, SandMask);

	UMaterialExpressionConstant* Roughness =
		Cast<UMaterialExpressionConstant>(Make(UMaterialExpressionConstant::StaticClass(), -200, 200));
	Roughness->R = 0.92f;

	if (UMaterialEditorOnlyData* EditorData = Material->GetEditorOnlyData())
	{
		EditorData->BaseColor.Connect(0, FinalColor);
		EditorData->Roughness.Connect(0, Roughness);
	}

	Material->PostEditChange();
	UMaterialEditingLibrary::RecompileMaterial(Material);
	Package->MarkPackageDirty();

	// SaveMap only writes the level package, so the material has to be saved on its own.
	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Package);
	UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);

	return Material;
}

// -------------------------------------------------------------------- Boundary barrier

/** Grid lines on a transparent field, used for the out-of-bounds barrier. */
UTexture2D* UTribesMapBuilder::CreateGridTexture()
{
	const FString AssetName = TEXT("T_Tribes_BarrierGrid");
	const FString PackagePath = FString(TEXT("/Game/Tribes/Textures/")) + AssetName;

	if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *(PackagePath + TEXT(".") + AssetName)))
	{
		return Existing;
	}

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return nullptr;
	}

	constexpr int32 Size = 512;
	constexpr int32 CellSize = 128;		// four cells across the texture
	constexpr int32 LineWidth = 5;

	const FLinearColor LineColor(0.25f, 0.85f, 1.0f);

	TArray<uint8> Pixels;
	Pixels.SetNumUninitialized(Size * Size * 4);

	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const int32 CellX = X % CellSize;
			const int32 CellY = Y % CellSize;

			const bool bOnLine = CellX < LineWidth || CellY < LineWidth;

			// Bright lines, with a very faint fill so the barrier reads as a surface at a glance
			// without obscuring what is behind it.
			const FLinearColor Colour = bOnLine ? LineColor : LineColor * 0.35f;
			const uint8 Alpha = bOnLine ? 255 : 18;

			const FColor Srgb = Colour.ToFColor(true);

			const int32 Index = (Y * Size + X) * 4;
			Pixels[Index + 0] = Srgb.B;
			Pixels[Index + 1] = Srgb.G;
			Pixels[Index + 2] = Srgb.R;
			Pixels[Index + 3] = Alpha;
		}
	}

	UTexture2D* Texture = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone);
	if (!Texture)
	{
		return nullptr;
	}

	Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Pixels.GetData());
	Texture->SRGB = true;
	Texture->CompressionSettings = TextureCompressionSettings::TC_Default;
	Texture->MipGenSettings = TextureMipGenSettings::TMGS_SimpleAverage;
	Texture->AddressX = TA_Wrap;
	Texture->AddressY = TA_Wrap;

	Texture->UpdateResource();
	Texture->PostEditChange();

	FAssetRegistryModule::AssetCreated(Texture);
	Package->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Package);
	UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);

	return Texture;
}

/** Unlit translucent grid, so the boundary is obvious but does not wall off the horizon. */
UMaterial* UTribesMapBuilder::CreateBarrierMaterial()
{
	const FString AssetName = TEXT("M_TribesBarrier");
	const FString PackagePath = FString(TEXT("/Game/Tribes/Materials/")) + AssetName;

	if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *(PackagePath + TEXT(".") + AssetName)))
	{
		return Existing;
	}

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package)
	{
		return nullptr;
	}

	UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
	UMaterial* Material = Cast<UMaterial>(Factory->FactoryCreateNew(
		UMaterial::StaticClass(), Package, *AssetName, RF_Standalone | RF_Public, nullptr, GWarn));

	if (!Material)
	{
		return nullptr;
	}

	FAssetRegistryModule::AssetCreated(Material);

	Material->BlendMode = BLEND_Translucent;
	Material->SetShadingModel(MSM_Unlit);
	Material->TwoSided = true;

	UTexture2D* GridTexture = CreateGridTexture();

	auto Make = [Material](TSubclassOf<UMaterialExpression> ExpressionClass, int32 X, int32 Y)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(Material, ExpressionClass, X, Y);
	};

	UMaterialExpression* WorldPos = Make(UMaterialExpressionWorldPosition::StaticClass(), -1200, 0);

	// Each wall runs along either X or Y with the other axis constant, so (X + Y) is a usable
	// horizontal coordinate for both orientations and Z is the vertical one. That keeps a single
	// material working on all four walls with no per-wall setup.
	UMaterialExpressionConstant3Vector* HorizontalAxis =
		Cast<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass(), -1200, -180));
	HorizontalAxis->Constant = FLinearColor(1.f, 1.f, 0.f);

	UMaterialExpressionConstant3Vector* VerticalAxis =
		Cast<UMaterialExpressionConstant3Vector>(Make(UMaterialExpressionConstant3Vector::StaticClass(), -1200, 180));
	VerticalAxis->Constant = FLinearColor(0.f, 0.f, 1.f);

	UMaterialExpressionDotProduct* HorizontalCoord =
		Cast<UMaterialExpressionDotProduct>(Make(UMaterialExpressionDotProduct::StaticClass(), -1000, -120));
	HorizontalCoord->A.Connect(0, WorldPos);
	HorizontalCoord->B.Connect(0, HorizontalAxis);

	UMaterialExpressionDotProduct* VerticalCoord =
		Cast<UMaterialExpressionDotProduct>(Make(UMaterialExpressionDotProduct::StaticClass(), -1000, 120));
	VerticalCoord->A.Connect(0, WorldPos);
	VerticalCoord->B.Connect(0, VerticalAxis);

	UMaterialExpressionAppendVector* CoordPair =
		Cast<UMaterialExpressionAppendVector>(Make(UMaterialExpressionAppendVector::StaticClass(), -800, 0));
	CoordPair->A.Connect(0, HorizontalCoord);
	CoordPair->B.Connect(0, VerticalCoord);

	UMaterialExpressionDivide* TileUV =
		Cast<UMaterialExpressionDivide>(Make(UMaterialExpressionDivide::StaticClass(), -600, 0));
	TileUV->A.Connect(0, CoordPair);
	TileUV->ConstB = 1600.f;		// one grid cell per ~4m

	UMaterialExpressionTextureSample* GridSample =
		Cast<UMaterialExpressionTextureSample>(Make(UMaterialExpressionTextureSample::StaticClass(), -400, 0));
	GridSample->Texture = GridTexture;
	GridSample->Coordinates.Connect(0, TileUV);

	UMaterialExpressionMultiply* EmissiveBoost =
		Cast<UMaterialExpressionMultiply>(Make(UMaterialExpressionMultiply::StaticClass(), -160, -100));
	EmissiveBoost->A.Connect(0, GridSample);
	EmissiveBoost->ConstB = 2.5f;

	if (UMaterialEditorOnlyData* EditorData = Material->GetEditorOnlyData())
	{
		EditorData->EmissiveColor.Connect(0, EmissiveBoost);
		EditorData->Opacity.Connect(4, GridSample);		// output 4 is the texture's alpha
	}

	Material->PostEditChange();
	UMaterialEditingLibrary::RecompileMaterial(Material);
	Package->MarkPackageDirty();

	TArray<UPackage*> PackagesToSave;
	PackagesToSave.Add(Package);
	UEditorLoadingAndSavingUtils::SavePackages(PackagesToSave, /*bOnlyDirty=*/false);

	return Material;
}

/**
 * Four blocking walls on the arena edge. Tall enough that the jetpack cannot clear them and
 * sunk well below the lowest terrain so there is no gap to ski under.
 */
void UTribesMapBuilder::BuildBarrier(UWorld* World)
{
	using namespace TribesTerrain;

	UMaterial* BarrierMaterial = CreateBarrierMaterial();

	const float Half = ExtentUU * 0.5f;
	const float Bottom = -8000.f;
	const float Top = 26000.f;

	const float CentreZ = (Bottom + Top) * 0.5f;
	const float HeightScale = (Top - Bottom) / 100.f;
	const float LengthScale = (ExtentUU + 400.f) / 100.f;	// overlap slightly at the corners
	const float ThicknessScale = 1.f;

	struct FBarrierWall
	{
		FVector Location;
		FVector Scale;
		const TCHAR* Name;
	};

	const FBarrierWall Walls[] =
	{
		{ FVector(0.f,  Half, CentreZ), FVector(LengthScale, ThicknessScale, HeightScale), TEXT("Barrier_North") },
		{ FVector(0.f, -Half, CentreZ), FVector(LengthScale, ThicknessScale, HeightScale), TEXT("Barrier_South") },
		{ FVector( Half, 0.f, CentreZ), FVector(ThicknessScale, LengthScale, HeightScale), TEXT("Barrier_East")  },
		{ FVector(-Half, 0.f, CentreZ), FVector(ThicknessScale, LengthScale, HeightScale), TEXT("Barrier_West")  },
	};

	for (const FBarrierWall& Wall : Walls)
	{
		AActor* Actor = SpawnBlock(World, Wall.Location, Wall.Scale, FRotator::ZeroRotator,
			FLinearColor::White, Wall.Name);

		AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor);
		UStaticMeshComponent* MeshComponent = MeshActor ? MeshActor->GetStaticMeshComponent() : nullptr;

		if (!MeshComponent)
		{
			continue;
		}

		if (BarrierMaterial)
		{
			MeshComponent->SetMaterial(0, BarrierMaterial);
		}

		MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		MeshComponent->SetCollisionProfileName(TEXT("BlockAll"));
		MeshComponent->SetCastShadow(false);
	}
}

// -------------------------------------------------------------------- Structures

AActor* UTribesMapBuilder::SpawnBlock(UWorld* World, const FVector& Location, const FVector& Scale,
	const FRotator& Rotation, const FLinearColor& Color, const FString& Name)
{
	static UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!CubeMesh)
	{
		return nullptr;
	}

	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Location, Rotation);
	if (!Actor)
	{
		return nullptr;
	}

	Actor->SetMobility(EComponentMobility::Static);
	Actor->SetActorLabel(Name);
	Actor->SetActorScale3D(Scale);

	if (UStaticMeshComponent* MeshComponent = Actor->GetStaticMeshComponent())
	{
		MeshComponent->SetStaticMesh(CubeMesh);

		if (UMaterialInterface* GridMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray.MI_PrototypeGrid_Gray")))
		{
			MeshComponent->SetMaterial(0, GridMaterial);
		}
	}

	return Actor;
}

void UTribesMapBuilder::BuildBase(UWorld* World, const FVector& Center, ETribesTeam Team)
{
	const FString Prefix = (Team == ETribesTeam::Blue) ? TEXT("Blue") : TEXT("Red");
	const FLinearColor TeamColor = TribesTeam::GetColor(Team);

	// Facing direction: bases look toward the middle of the map.
	const float Facing = (Team == ETribesTeam::Blue) ? 1.f : -1.f;

	// Main platform: a wide flat deck players can ski off in any direction.
	SpawnBlock(World, Center + FVector(0.f, 0.f, 100.f), FVector(46.f, 46.f, 2.f),
		FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_Deck"));

	// Rear wall and two side walls, leaving the field-facing side open.
	SpawnBlock(World, Center + FVector(-Facing * 2200.f, 0.f, 500.f), FVector(2.f, 46.f, 8.f),
		FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_WallRear"));
	SpawnBlock(World, Center + FVector(0.f, -2200.f, 450.f), FVector(46.f, 2.f, 7.f),
		FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_WallLeft"));
	SpawnBlock(World, Center + FVector(0.f, 2200.f, 450.f), FVector(46.f, 2.f, 7.f),
		FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_WallRight"));

	// Generator tower, doubling as a sniper perch and a jetpack landmark.
	SpawnBlock(World, Center + FVector(-Facing * 1500.f, -1500.f, 900.f), FVector(6.f, 6.f, 18.f),
		FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_Tower"));

	// Two launch ramps pointing at the field: the intended way to leave base at speed.
	SpawnBlock(World, Center + FVector(Facing * 2900.f, -900.f, 180.f), FVector(16.f, 8.f, 1.f),
		FRotator(Facing * -14.f, 0.f, 0.f), TeamColor, Prefix + TEXT("_RampA"));
	SpawnBlock(World, Center + FVector(Facing * 2900.f, 900.f, 180.f), FVector(16.f, 8.f, 1.f),
		FRotator(Facing * -14.f, 0.f, 0.f), TeamColor, Prefix + TEXT("_RampB"));

	// Flag stand and the flag itself.
	const FVector StandLocation = Center + FVector(-Facing * 900.f, 0.f, 220.f);
	SpawnBlock(World, StandLocation, FVector(5.f, 5.f, 0.6f), FRotator::ZeroRotator, TeamColor, Prefix + TEXT("_FlagStand"));

	FActorSpawnParameters FlagParams;
	FlagParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Stand is 60uu tall (scale 0.6 on a 100uu cube); the flag cone's pivot is at its centre,
	// so lift it by half its own height to sit the base on the stand.
	if (ATribesFlag* Flag = World->SpawnActor<ATribesFlag>(ATribesFlag::StaticClass(),
		StandLocation + FVector(0.f, 0.f, 110.f), FRotator::ZeroRotator, FlagParams))
	{
		Flag->Team = Team;
		Flag->SetActorLabel(Prefix + TEXT("_Flag"));
	}

	// Four spawn points per team, spread across the deck.
	const FName StartTag = (Team == ETribesTeam::Blue) ? FName(TEXT("Blue")) : FName(TEXT("Red"));
	const FVector StartOffsets[] = {
		FVector(-Facing * 1600.f, -1200.f, 300.f),
		FVector(-Facing * 1600.f,  1200.f, 300.f),
		FVector(-Facing *  400.f, -1800.f, 300.f),
		FVector(-Facing *  400.f,  1800.f, 300.f),
	};

	int32 Index = 0;
	for (const FVector& Offset : StartOffsets)
	{
		FActorSpawnParameters StartParams;
		StartParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (APlayerStart* Start = World->SpawnActor<APlayerStart>(APlayerStart::StaticClass(),
			Center + Offset, FRotator(0.f, Facing > 0.f ? 0.f : 180.f, 0.f), StartParams))
		{
			Start->PlayerStartTag = StartTag;
			Start->SetActorLabel(FString::Printf(TEXT("%s_Start_%d"), *Prefix, Index));
		}
		++Index;
	}
}

void UTribesMapBuilder::BuildFieldStructures(UWorld* World)
{
	// A handful of midfield structures: cover, route markers, and things to ski around.
	struct FFieldPiece
	{
		float U;
		float V;
		FVector Scale;
		float ZOffset;
	};

	const FFieldPiece Pieces[] = {
		{ 0.50f, 0.50f, FVector(10.f, 10.f, 24.f),  0.f },	// central tower on the hill
		{ 0.32f, 0.30f, FVector(14.f,  4.f,  6.f),  0.f },
		{ 0.32f, 0.70f, FVector(14.f,  4.f,  6.f),  0.f },
		{ 0.68f, 0.30f, FVector( 4.f, 14.f,  6.f),  0.f },
		{ 0.68f, 0.70f, FVector( 4.f, 14.f,  6.f),  0.f },
		{ 0.50f, 0.22f, FVector( 8.f,  8.f, 10.f),  0.f },
		{ 0.50f, 0.78f, FVector( 8.f,  8.f, 10.f),  0.f },
		{ 0.42f, 0.50f, FVector( 6.f, 12.f,  3.f),  0.f },
		{ 0.58f, 0.50f, FVector( 6.f, 12.f,  3.f),  0.f },
	};

	int32 Index = 0;
	for (const FFieldPiece& Piece : Pieces)
	{
		const FVector Location = TerrainToWorld(Piece.U, Piece.V, Piece.ZOffset + Piece.Scale.Z * 50.f);

		SpawnBlock(World, Location, Piece.Scale, FRotator::ZeroRotator,
			FLinearColor(0.6f, 0.6f, 0.62f, 1.f), FString::Printf(TEXT("Field_Structure_%d"), Index));

		++Index;
	}
}

void UTribesMapBuilder::BuildLighting(UWorld* World)
{
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FVector(0.f, 0.f, 20000.f), FRotator(-38.f, 145.f, 0.f)))
	{
		Sun->SetActorLabel(TEXT("Sun"));
		Sun->SetMobility(EComponentMobility::Movable);

		if (UDirectionalLightComponent* LightComponent = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			LightComponent->SetIntensity(4.f);
			LightComponent->bAtmosphereSunLight = true;
			LightComponent->SetDynamicShadowCascades(4);
		}
	}

	if (ASkyLight* SkyLight = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(0.f, 0.f, 12000.f), FRotator::ZeroRotator))
	{
		SkyLight->SetActorLabel(TEXT("SkyLight"));

		if (USkyLightComponent* SkyComponent = SkyLight->GetLightComponent())
		{
			SkyComponent->SetMobility(EComponentMobility::Movable);
			SkyComponent->SetIntensity(1.2f);
			SkyComponent->bRealTimeCapture = true;
		}
	}

	if (ASkyAtmosphere* SkyAtmosphere = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator))
	{
		SkyAtmosphere->SetActorLabel(TEXT("SkyAtmosphere"));
	}

	if (AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(),
		FVector(0.f, 0.f, -2000.f), FRotator::ZeroRotator))
	{
		Fog->SetActorLabel(TEXT("HeightFog"));

		// Default density washes out terrain across a 1km arena; keep sight lines readable.
		if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
		{
			FogComponent->SetFogDensity(0.003f);
			FogComponent->SetFogHeightFalloff(0.15f);
			FogComponent->SetStartDistance(4000.f);
		}
	}

	// Auto exposure makes a shooter's brightness swing as the player looks around, and it was
	// blowing the terrain out to white. Lock it to a fixed value.
	if (APostProcessVolume* PostProcess = World->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator))
	{
		PostProcess->SetActorLabel(TEXT("GlobalPostProcess"));
		PostProcess->bUnbound = true;

		FPostProcessSettings& Settings = PostProcess->Settings;

		Settings.bOverride_AutoExposureMethod = true;
		Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;

		Settings.bOverride_AutoExposureBias = true;
		Settings.AutoExposureBias = 0.f;

		Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Settings.AutoExposureApplyPhysicalCameraExposure = false;
	}
}

// -------------------------------------------------------------------- Entry point

bool UTribesMapBuilder::BuildTribesMap()
{
	UWorld* World = UEditorLoadingAndSavingUtils::NewBlankMap(/*bSaveExistingMap=*/false);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("BuildTribesMap: failed to create a blank map."));
		return false;
	}

	if (!CreateLandscape(World))
	{
		UE_LOG(LogTemp, Error, TEXT("BuildTribesMap: landscape creation failed."));
		return false;
	}

	using namespace TribesTerrain;

	const FVector BlueCenter = TerrainToWorld(BlueBaseUV.X, BlueBaseUV.Y, 0.f);
	const FVector RedCenter = TerrainToWorld(RedBaseUV.X, RedBaseUV.Y, 0.f);

	BuildBase(World, BlueCenter, ETribesTeam::Blue);
	BuildBase(World, RedCenter, ETribesTeam::Red);
	BuildFieldStructures(World);
	BuildBarrier(World);
	BuildLighting(World);

	// Make the level use the Tribes rules by default.
	if (AWorldSettings* Settings = World->GetWorldSettings())
	{
		Settings->DefaultGameMode = ATribesGameMode::StaticClass();
	}

	const FString PackagePath = TEXT("/Game/Maps/L_TribesArena");
	if (!UEditorLoadingAndSavingUtils::SaveMap(World, PackagePath))
	{
		UE_LOG(LogTemp, Error, TEXT("BuildTribesMap: failed to save %s"), *PackagePath);
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("BuildTribesMap: saved %s"), *PackagePath);
	return true;
}

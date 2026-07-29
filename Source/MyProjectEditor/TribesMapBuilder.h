#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TribesTypes.h"
#include "TribesMapBuilder.generated.h"

class ALandscape;
class UMaterial;
class UWorld;

/**
 * Generates the Tribes arena as a saved, hand-editable level.
 *
 * The terrain comes from a fixed-seed height function, so the result is deterministic rather than
 * random: running this twice produces the identical map. Once saved, the landscape is an ordinary
 * Landscape actor that can be sculpted in the editor, and every structure is a normal placed actor.
 * Re-running the builder overwrites the level, so hand edits should be made after generation.
 */
UCLASS()
class UTribesMapBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Builds and saves the arena to /Game/Maps/L_TribesArena. Returns true on success. */
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Tribes|Map")
	static bool BuildTribesMap();

	/** Terrain height in world units at normalised terrain coordinates (0..1). */
	UFUNCTION(BlueprintPure, Category = "Tribes|Map")
	static float SampleTerrainHeight(float U, float V);

private:
	static ALandscape* CreateLandscape(UWorld* World);
	static UMaterial* CreateTerrainMaterial();

	/** Writes a seamlessly tiling noise texture to /Game/Tribes/Textures. */
	static class UTexture2D* CreateTerrainTexture(const FString& AssetName, const FLinearColor& BaseTone,
		const FLinearColor& AccentTone, float Contrast, int32 Seed);

	/** Grid texture and unlit translucent material for the out-of-bounds barrier. */
	static class UTexture2D* CreateGridTexture();
	static UMaterial* CreateBarrierMaterial();
	static void BuildBarrier(UWorld* World);

	static void BuildBase(UWorld* World, const FVector& Center, ETribesTeam Team);
	static void BuildFieldStructures(UWorld* World);
	static void BuildLighting(UWorld* World);

	/** Spawns a cube static mesh actor scaled to the given box extents. */
	static AActor* SpawnBlock(UWorld* World, const FVector& Location, const FVector& Scale,
		const FRotator& Rotation, const FLinearColor& Color, const FString& Name);

	static FVector TerrainToWorld(float U, float V, float ZOffset);
};

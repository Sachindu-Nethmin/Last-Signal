#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OOREditorTools.generated.h"

class ALandscapeProxy;

/** Editor-only helpers called from the Python build scripts in Tools. */
UCLASS()
class OUT_OF_RANGE_API UOOREditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Raise (never lower) the landscape into a rounded-rectangle plateau.
	 * Center/HalfSize are world XY; inside the rectangle the ground goes to TargetZ,
	 * then eases back to the original ground across Falloff. NoiseAmp adds gentle
	 * unevenness so the new land does not look machine-flat. Returns vertices changed.
	 */
	UFUNCTION(BlueprintCallable, Category = "OOR|Editor")
	static int32 RaiseLandscapePlateau(ALandscapeProxy* Landscape, FVector2D Center, FVector2D HalfSize, float CornerRadius,
	                                   float Falloff, float TargetZ, float NoiseAmp = 25.f, float FlatHalfWidth = 0.f);

	/**
	 * Paint the same rounded-rectangle area with the ground mix found on SampleFrom around
	 * SampleCenter (average weight of every paint layer), easing back to the existing paint
	 * across Falloff. Layers are matched by name, so one island sample can paint both landscapes.
	 */
	UFUNCTION(BlueprintCallable, Category = "OOR|Editor")
	static int32 PaintLandscapeLikeSample(ALandscapeProxy* Landscape, ALandscapeProxy* SampleFrom, FVector2D SampleCenter, float SampleRadius,
	                                      FVector2D Center, FVector2D HalfSize, float CornerRadius, float Falloff);

	/**
	 * Build the navigation mesh for the world's NavMeshBoundsVolumes right now (lifting the
	 * editor's async-load / initial build locks that stop commandlets from building it).
	 * Returns the number of navmesh tiles built, or a negative number on failure.
	 */
	UFUNCTION(BlueprintCallable, Category = "OOR|Editor", meta = (WorldContext = "WorldContext"))
	static int32 BuildNavigation(UObject* WorldContext);
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "OORHUD.generated.h"

class AOORDirector;
class UFont;

/**
 * In-game HUD drawn on the canvas: objective, waypoint, vitals, ammo,
 * crosshair + hit markers, damage direction, subtitles and notifications.
 */
UCLASS()
class OUT_OF_RANGE_API AOORHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;

private:
	void DrawTextAt(const FString& Text, float X, float Y, float Size, const FLinearColor& Color, bool bBold, bool bCenter = false, bool bRight = false, bool bShadow = true);
	FVector2D Measure(const FString& Text, float Size, bool bBold);
	void DrawObjective(AOORDirector* D, float S);
	void DrawMarker(AOORDirector* D, float S);
	void DrawVitals(AOORDirector* D, float S);
	void DrawAmmo(AOORDirector* D, float S);
	void DrawCrosshair(AOORDirector* D, float S);
	void DrawDamage(AOORDirector* D, float S);
	void DrawSubtitle(AOORDirector* D, float S);
	void DrawRobotMarks(AOORDirector* D, float S);
	void DrawDroneStatus(AOORDirector* D, float S);
	void DrawToasts(AOORDirector* D, float S);

	float SmoothedFPS = 60.f;
};

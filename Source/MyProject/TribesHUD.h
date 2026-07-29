#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TribesTypes.h"
#include "TribesHUD.generated.h"

class ATribesCharacter;
class ATribesGameState;

/**
 * Canvas HUD laid out after the Tribes: Ascend reference: a team score strip with the match clock
 * across the top, segmented health and energy readouts bottom-left, ammo bottom-right, and tall
 * segmented status bars hugging both screen edges.
 *
 * Drawn immediate-mode so it can be iterated on quickly; swap for UMG once the layout settles.
 */
UCLASS()
class MYPROJECT_API ATribesHUD : public AHUD
{
	GENERATED_BODY()

public:
	ATribesHUD();

	virtual void DrawHUD() override;

	// Palette, exposed so the look can be retuned without a recompile.
	UPROPERTY(EditDefaultsOnly, Category = "Tribes|HUD")
	FLinearColor HealthColor = FLinearColor(0.35f, 0.95f, 0.35f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|HUD")
	FLinearColor EnergyColor = FLinearColor(0.30f, 0.85f, 1.f, 1.f);

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|HUD")
	FLinearColor PanelColor = FLinearColor(0.02f, 0.05f, 0.06f, 0.55f);

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|HUD")
	FLinearColor EmptySegmentColor = FLinearColor(0.06f, 0.12f, 0.12f, 0.65f);

protected:
	/** Segmented bar, drawn left-to-right or bottom-to-top. */
	void DrawSegmentedBar(float X, float Y, float Width, float Height, float Percent,
		const FLinearColor& FillColor, int32 SegmentCount, bool bVertical);

	void DrawPanel(float X, float Y, float Width, float Height);
	void DrawCrosshair(float CenterX, float CenterY);
	void DrawTopScoreStrip(const ATribesGameState* State, float ScreenW);
	void DrawStatusCluster(const ATribesCharacter* Character, float ScreenW, float ScreenH);
	void DrawEdgeBars(const ATribesCharacter* Character, float ScreenW, float ScreenH);
	void DrawObjectiveState(const ATribesCharacter* Character, const ATribesGameState* State, float ScreenW, float ScreenH);
	void DrawMatchOverBanner(const ATribesGameState* State, float ScreenW, float ScreenH);

	/** Draws text centred horizontally on X. */
	void DrawCenteredText(const FString& Text, const FLinearColor& Color, float CenterX, float Y, UFont* Font, float Scale);
};

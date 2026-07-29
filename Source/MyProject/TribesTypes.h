#pragma once

#include "CoreMinimal.h"
#include "TribesTypes.generated.h"

UENUM(BlueprintType)
enum class ETribesTeam : uint8
{
	None	UMETA(DisplayName = "None"),
	Blue	UMETA(DisplayName = "Blue"),
	Red		UMETA(DisplayName = "Red"),
};

UENUM(BlueprintType)
enum class EFlagState : uint8
{
	AtBase	UMETA(DisplayName = "At Base"),
	Carried	UMETA(DisplayName = "Carried"),
	Dropped	UMETA(DisplayName = "Dropped"),
};

namespace TribesTeam
{
	/** Returns the team that opposes InTeam. */
	FORCEINLINE ETribesTeam GetOpposing(ETribesTeam InTeam)
	{
		switch (InTeam)
		{
		case ETribesTeam::Blue:	return ETribesTeam::Red;
		case ETribesTeam::Red:	return ETribesTeam::Blue;
		default:				return ETribesTeam::None;
		}
	}

	/** Canonical UI colour for each team, matching the HUD palette. */
	FORCEINLINE FLinearColor GetColor(ETribesTeam InTeam)
	{
		switch (InTeam)
		{
		case ETribesTeam::Blue:	return FLinearColor(0.15f, 0.55f, 1.0f, 1.0f);
		case ETribesTeam::Red:	return FLinearColor(1.0f, 0.22f, 0.18f, 1.0f);
		default:				return FLinearColor(0.7f, 0.7f, 0.7f, 1.0f);
		}
	}
}

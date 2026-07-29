#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "TribesTypes.h"
#include "TribesGameState.generated.h"

class ATribesFlag;

UCLASS()
class MYPROJECT_API ATribesGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ATribesGameState();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Score")
	int32 BlueScore = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Score")
	int32 RedScore = 0;

	/** Captures needed to win. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Score")
	int32 ScoreLimit = 5;

	/** Seconds left in the match. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Match")
	float MatchTimeRemaining = 1500.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Match")
	bool bMatchOver = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Match")
	ETribesTeam WinningTeam = ETribesTeam::None;

	/** Live flag references so the HUD can show carried/dropped/home status. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Flags")
	TObjectPtr<ATribesFlag> BlueFlag;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes|Flags")
	TObjectPtr<ATribesFlag> RedFlag;

	UFUNCTION(BlueprintPure, Category = "Tribes|Score")
	int32 GetScoreForTeam(ETribesTeam InTeam) const;

	void AddScoreForTeam(ETribesTeam InTeam, int32 Amount);

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

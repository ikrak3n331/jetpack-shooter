#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "TribesTypes.h"
#include "TribesPlayerState.generated.h"

UCLASS()
class MYPROJECT_API ATribesPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ATribesPlayerState();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes")
	ETribesTeam Team = ETribesTeam::None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes")
	int32 Kills = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes")
	int32 Deaths = 0;

	/** Flag captures made by this player. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes")
	int32 Captures = 0;

	UFUNCTION(BlueprintPure, Category = "Tribes")
	ETribesTeam GetTeam() const { return Team; }

	void SetTeam(ETribesTeam InTeam) { Team = InTeam; }

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TribesTypes.h"
#include "TribesGameMode.generated.h"

class ATribesCharacter;
class ATribesFlag;
class ATribesGameState;

/**
 * Deathmatch with a capture-the-flag objective layered on top.
 * Kills score personal stats; captures score team points. First team to ScoreLimit wins.
 */
UCLASS()
class MYPROJECT_API ATribesGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATribesGameMode();

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Rules", meta = (ClampMin = "1"))
	int32 ScoreLimit = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Rules", meta = (ClampMin = "0"))
	float MatchDuration = 1500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Rules", meta = (ClampMin = "0"))
	float RespawnDelay = 3.f;

	/** Called by the character when it dies. */
	void OnCharacterKilled(ATribesCharacter* Victim, AController* Killer);

	/** Called by a flag when an enemy flag is brought home. */
	void ScoreCapture(ATribesCharacter* Capturer, ATribesFlag* CapturedFlag);

	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Assigns the smaller team, defaulting to Blue. */
	ETribesTeam PickTeamForNewPlayer() const;

	void RespawnController(AController* Controller);
	void EndMatch(ETribesTeam Winner);

private:
	/** Caches the two flags into the game state so clients can read flag status. */
	void RegisterFlags();

	UPROPERTY()
	TObjectPtr<ATribesGameState> TribesGameState;
};

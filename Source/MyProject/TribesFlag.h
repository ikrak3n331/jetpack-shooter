#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TribesTypes.h"
#include "TribesFlag.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class ATribesCharacter;

/**
 * Capture-the-flag objective. One per team, sitting on that team's stand.
 *
 * Touch rules:
 *  - Enemy touches it        -> picks it up
 *  - Own team touches it while it is dropped in the field -> instant return
 *  - Own team touches it at base while carrying the enemy flag -> capture, one point
 */
UCLASS()
class MYPROJECT_API ATribesFlag : public AActor
{
	GENERATED_BODY()

public:
	ATribesFlag();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<USphereComponent> PickupSphere;

	/** Which team owns (and must defend) this flag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tribes", meta = (ExposeOnSpawn = "true"))
	ETribesTeam Team = ETribesTeam::Blue;

	/** A flag left in the field returns home automatically after this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tribes")
	float AutoReturnTime = 30.f;

	UPROPERTY(ReplicatedUsing = OnRep_State, BlueprintReadOnly, Category = "Tribes")
	EFlagState State = EFlagState::AtBase;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<ATribesCharacter> Carrier;

	UFUNCTION(BlueprintPure, Category = "Tribes")
	ETribesTeam GetTeam() const { return Team; }

	UFUNCTION(BlueprintPure, Category = "Tribes")
	EFlagState GetState() const { return State; }

	/** Server-side. Detaches the flag and leaves it where the carrier fell. */
	void Drop();

	/** Server-side. Sends the flag back to its stand. */
	void ReturnHome();

	/** The stand location this flag returns to. Set by the game mode at match start. */
	void SetHomeTransform(const FTransform& InHome) { HomeTransform = InHome; }

protected:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnRep_State();

	void PickUp(ATribesCharacter* Character);
	void ApplyTeamColor();

private:
	FTransform HomeTransform;
	FTimerHandle AutoReturnTimer;
};

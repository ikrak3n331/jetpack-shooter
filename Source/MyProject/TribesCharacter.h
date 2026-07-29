#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TribesTypes.h"
#include "TribesCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UTribesMovementComponent;
class ATribesFlag;
struct FInputActionValue;

UCLASS()
class MYPROJECT_API ATribesCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATribesCharacter(const FObjectInitializer& ObjectInitializer);

	// ---------------------------------------------------------------- Components

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	// ---------------------------------------------------------------- Modular armour
	//
	// The armour set is six separate static meshes, each normalised to roughly 98uu tall and
	// centred on its own pivot, so every piece needs explicit scale and placement. They are
	// rigidly attached to the mannequin's bones, which means they follow animation but do not
	// deform at the elbow or knee. Transforms are editable per piece for tuning.

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> Helmet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> UpperBody;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> Waist;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> ArmLeft;

	/** The right arm is the left arm mesh mirrored on Y; there is no separate right-arm asset. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> ArmRight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> LegLeft;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes|Armour")
	TObjectPtr<UStaticMeshComponent> LegRight;

	/** Convenience accessor for the Tribes-specific movement component. */
	UFUNCTION(BlueprintPure, Category = "Tribes")
	UTribesMovementComponent* GetTribesMovement() const { return TribesMovement; }

	// ---------------------------------------------------------------- Health

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Health", meta = (ClampMin = "1"))
	float MaxHealth = 1200.f;

	UPROPERTY(ReplicatedUsing = OnRep_Health, BlueprintReadOnly, Category = "Tribes|Health")
	float Health = 1200.f;

	UFUNCTION(BlueprintPure, Category = "Tribes|Health")
	float GetHealthPercent() const;

	UFUNCTION(BlueprintPure, Category = "Tribes|Health")
	bool IsAlive() const { return !bIsDead; }

	// ---------------------------------------------------------------- Weapon

	/** Projectile fired by the primary weapon. Defaults to the spinfusor disc. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Weapon")
	TSubclassOf<class ATribesProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Weapon", meta = (ClampMin = "0.05"))
	float FireInterval = 0.9f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Weapon", meta = (ClampMin = "1"))
	int32 MaxAmmo = 20;

	UPROPERTY(ReplicatedUsing = OnRep_Ammo, BlueprintReadOnly, Category = "Tribes|Weapon")
	int32 Ammo = 20;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Weapon")
	float ReloadTime = 2.2f;

	// ---------------------------------------------------------------- Team & flag

	UFUNCTION(BlueprintPure, Category = "Tribes")
	ETribesTeam GetTeam() const;

	UFUNCTION(BlueprintPure, Category = "Tribes")
	ATribesFlag* GetCarriedFlag() const { return CarriedFlag; }

	/** Server-side. Attaches the flag to this character. */
	void SetCarriedFlag(ATribesFlag* InFlag);

	/** Server-side. Drops any carried flag at the character's feet. */
	void DropFlag();

	UFUNCTION(BlueprintPure, Category = "Tribes")
	bool IsCarryingFlag() const { return CarriedFlag != nullptr; }

	// ---------------------------------------------------------------- Input assets (optional)

	/** Leave these empty to use the built-in default bindings created at runtime. */
	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> SkiAction;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> JetpackAction;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, Category = "Tribes|Input")
	TObjectPtr<UInputAction> ReloadAction;

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
	virtual void BeginPlay() override;
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Input handlers
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_SkiStart();
	void Input_SkiStop();
	void Input_JetpackStart();
	void Input_JetpackStop();
	void Input_Fire();
	void Input_Reload();

	UFUNCTION(Server, Reliable)
	void Server_Fire(FVector_NetQuantize MuzzleLocation, FVector_NetQuantizeNormal FireDirection);

	UFUNCTION(Server, Reliable)
	void Server_Reload();

	UFUNCTION()
	void OnRep_Health();

	UFUNCTION()
	void OnRep_Ammo();

	void Die(AController* Killer);
	void FinishReload();

private:
	/** Creates and places the modular armour pieces on the mannequin skeleton. */
	void BuildArmour();

	/** Builds the runtime default input mapping when no assets are assigned. */
	void EnsureInputAssets();

	UPROPERTY()
	TObjectPtr<UTribesMovementComponent> TribesMovement;

	UPROPERTY(Replicated)
	TObjectPtr<ATribesFlag> CarriedFlag;

	UPROPERTY(Replicated)
	bool bIsDead = false;

	float LastFireTime = -100.f;
	bool bReloading = false;
	FTimerHandle ReloadTimer;
};

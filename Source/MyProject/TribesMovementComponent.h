#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TribesMovementComponent.generated.h"

/**
 * Tribes-style locomotion.
 *
 * Skiing: while held, ground friction and braking are removed and gravity is projected onto the
 * floor plane and applied as acceleration. Downhill builds speed, uphill bleeds it, and momentum is
 * conserved across terrain. Ground velocity is not flattened while skiing, so crests launch you.
 *
 * Jetpack: while held, applies upward thrust against gravity and drains the shared energy pool.
 * Energy regenerates whenever the jetpack is off, slightly faster while skiing.
 *
 * Every number below is EditDefaultsOnly so the feel can be tuned on BP_TribesCharacter without
 * recompiling.
 */
UCLASS()
class MYPROJECT_API UTribesMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

	friend class FSavedMove_Tribes;

public:
	UTribesMovementComponent();

	// ---------------------------------------------------------------- Ski tuning

	/** Hard ceiling on ski speed (uu/s). ~9000 uu/s is about 320 kph. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0"))
	float SkiMaxSpeed = 9000.f;

	/** Fraction of normal ground acceleration usable while skiing. Low values mean terrain, not WASD, decides your speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0", ClampMax = "1"))
	float SkiControlFraction = 0.12f;

	/** Multiplier on the gravity component that accelerates you along the slope. >1 makes hills feel steeper. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0"))
	float SkiSlopeGravityScale = 1.0f;

	/** Passive speed loss per second while skiing, as a fraction of current speed. 0 = frictionless ice. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0", ClampMax = "1"))
	float SkiDragFraction = 0.02f;

	/**
	 * Carving strength. Strafing while skiing rotates your momentum toward that side rather than
	 * adding speed, so you can steer a line downhill without being able to strafe yourself faster.
	 * Roughly radians per second of turn at full lateral input; 0 disables carving.
	 * 0.3 is about 17 deg/s, enough to pick a line without turning skiing into steering.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0"))
	float SkiCarveRate = 0.3f;

	/** Below this speed carving is skipped and the normal ski acceleration handles steering. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Ski", meta = (ClampMin = "0"))
	float SkiCarveMinSpeed = 120.f;

	// ---------------------------------------------------------------- Jetpack tuning

	/** Upward acceleration from the jetpack (uu/s^2). Must exceed effective gravity to climb. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackAcceleration = 3400.f;

	/** Jetpack stops adding thrust once rising this fast (uu/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackMaxRiseSpeed = 1750.f;

	/** Energy consumed per second of thrust. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackEnergyDrainPerSecond = 32.f;

	/**
	 * Horizontal acceleration applied in the input direction while the jetpack is firing (uu/s^2).
	 * This is what lets you steer a jet, on top of the much weaker always-on air control. Keeping
	 * it tied to the jetpack means air mobility costs energy rather than being free.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackDirectionalThrust = 1100.f;

	/** Ceiling on horizontal speed gained from jetpack steering alone (uu/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackMaxSteerSpeed = 2200.f;

	/**
	 * Instant upward velocity on ignition (uu/s), so tapping jet pops you off the ground rather
	 * than easing up as thrust overcomes gravity. Guaranteed as a floor, so it still feels
	 * responsive when triggered mid-fall.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackBurstImpulse = 600.f;

	/** Energy taken by each ignition burst. Stops the burst being spammable for free. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Jetpack", meta = (ClampMin = "0"))
	float JetpackBurstEnergyCost = 8.f;

	// ---------------------------------------------------------------- Energy pool

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Energy", meta = (ClampMin = "1"))
	float MaxEnergy = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Energy", meta = (ClampMin = "0"))
	float EnergyRegenPerSecond = 22.f;

	/** Skiing recharges slightly faster, which is what makes ski-jet chaining sustainable. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Energy", meta = (ClampMin = "0"))
	float EnergyRegenPerSecondSkiing = 30.f;

	/** Current energy. Replicated for simulated proxies; predicted locally for the owner. */
	UPROPERTY(BlueprintReadOnly, Category = "Tribes|Energy")
	float Energy = 100.f;

	// ---------------------------------------------------------------- Input state

	/** Set from the character each frame; travels to the server via compressed move flags. */
	uint8 bWantsToSki : 1;
	uint8 bWantsToJetpack : 1;

	// ---------------------------------------------------------------- Queries

	UFUNCTION(BlueprintPure, Category = "Tribes")
	bool IsSkiing() const;

	UFUNCTION(BlueprintPure, Category = "Tribes")
	bool IsJetpacking() const;

	UFUNCTION(BlueprintPure, Category = "Tribes")
	float GetEnergyPercent() const;

	/** Horizontal speed in km/h, for the HUD speedometer. */
	UFUNCTION(BlueprintPure, Category = "Tribes")
	float GetSpeedKPH() const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual void PhysWalking(float deltaTime, int32 Iterations) override;
	virtual void PhysFalling(float deltaTime, int32 Iterations) override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;

	// Networked movement prediction
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

private:
	/** Advances the energy pool. Runs on the server and on the locally controlled client. */
	void UpdateEnergy(float DeltaTime);

	/** Tracks the jetpack's rising edge so ignition can fire a one-off burst. */
	uint8 bWasJetpacking : 1;
};

/** Saved move carrying the ski/jetpack intent so the server replays the same movement the client did. */
class FSavedMove_Tribes : public FSavedMove_Character
{
public:
	typedef FSavedMove_Character Super;

	uint8 bSavedWantsToSki : 1;
	uint8 bSavedWantsToJetpack : 1;

	FSavedMove_Tribes();

	virtual void Clear() override;
	virtual uint8 GetCompressedFlags() const override;
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override;
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, class FNetworkPredictionData_Client_Character& ClientData) override;
	virtual void PrepMoveFor(ACharacter* C) override;
};

class FNetworkPredictionData_Client_Tribes : public FNetworkPredictionData_Client_Character
{
public:
	typedef FNetworkPredictionData_Client_Character Super;

	FNetworkPredictionData_Client_Tribes(const UCharacterMovementComponent& ClientMovement);

	virtual FSavedMovePtr AllocateNewMove() override;
};

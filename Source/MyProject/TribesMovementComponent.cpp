#include "TribesMovementComponent.h"
#include "GameFramework/Character.h"

UTribesMovementComponent::UTribesMovementComponent()
{
	bWantsToSki = false;
	bWantsToJetpack = false;
	bWasJetpacking = false;

	// Baseline on-foot feel. Skiing overrides most of this while active.
	MaxWalkSpeed = 700.f;
	MaxAcceleration = 2400.f;
	BrakingDecelerationWalking = 2200.f;
	GroundFriction = 8.f;

	// Tribes has heavy gravity and very little air steering; momentum is meant to be committed to.
	GravityScale = 1.8f;
	AirControl = 0.28f;
	AirControlBoostMultiplier = 1.f;
	AirControlBoostVelocityThreshold = 0.f;
	JumpZVelocity = 620.f;

	// Skiing crosses steep terrain that would otherwise be rejected as unwalkable.
	SetWalkableFloorAngle(60.f);
	MaxStepHeight = 45.f;
	PerchRadiusThreshold = 20.f;

	Energy = MaxEnergy;
}

bool UTribesMovementComponent::IsSkiing() const
{
	return bWantsToSki && IsMovingOnGround();
}

bool UTribesMovementComponent::IsJetpacking() const
{
	return bWantsToJetpack && Energy > 0.f;
}

float UTribesMovementComponent::GetEnergyPercent() const
{
	return MaxEnergy > 0.f ? FMath::Clamp(Energy / MaxEnergy, 0.f, 1.f) : 0.f;
}

float UTribesMovementComponent::GetSpeedKPH() const
{
	// 1 uu == 1 cm, so cm/s -> km/h is * 0.036
	return Velocity.Size2D() * 0.036f;
}

float UTribesMovementComponent::GetMaxSpeed() const
{
	if (IsSkiing())
	{
		return SkiMaxSpeed;
	}
	return Super::GetMaxSpeed();
}

float UTribesMovementComponent::GetMaxAcceleration() const
{
	if (IsSkiing())
	{
		// Deliberately weak: on skis the terrain decides your speed, not the movement keys.
		return Super::GetMaxAcceleration() * SkiControlFraction;
	}
	return Super::GetMaxAcceleration();
}

void UTribesMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	const bool bSkiing = IsSkiing();
	if (bSkiing)
	{
		// Frictionless: no ground drag, no braking when input is released.
		Friction = 0.f;
		BrakingDeceleration = 0.f;
	}

	Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);

	if (!bSkiing || DeltaTime <= 0.f)
	{
		return;
	}

	// Gravity projected onto the floor plane is what actually accelerates a skier downhill.
	const FVector FloorNormal = CurrentFloor.bBlockingHit ? CurrentFloor.HitResult.ImpactNormal : FVector::UpVector;
	const FVector GravityAccel(0.f, 0.f, GetGravityZ());
	const FVector SlopeAccel = FVector::VectorPlaneProject(GravityAccel, FloorNormal) * SkiSlopeGravityScale;

	Velocity += SlopeAccel * DeltaTime;

	if (SkiDragFraction > 0.f)
	{
		Velocity *= FMath::Clamp(1.f - SkiDragFraction * DeltaTime, 0.f, 1.f);
	}

	// Carving. Strafe input rotates the horizontal velocity toward that side while preserving its
	// magnitude, so you can steer a line downhill but cannot strafe yourself faster. Doing this as
	// a rotation rather than a sideways push is what keeps skiing about terrain, not about WASD.
	if (SkiCarveRate > 0.f && !Acceleration.IsNearlyZero())
	{
		const FVector HorizontalVelocity(Velocity.X, Velocity.Y, 0.f);
		const float HorizontalSpeed = HorizontalVelocity.Size();

		if (HorizontalSpeed > SkiCarveMinSpeed)
		{
			const FVector TravelDirection = HorizontalVelocity / HorizontalSpeed;
			const FVector RightOfTravel = FVector::CrossProduct(FVector::UpVector, TravelDirection);

			const float LateralInput = FVector::DotProduct(Acceleration.GetSafeNormal2D(), RightOfTravel);
			const float TurnAmount = SkiCarveRate * LateralInput * DeltaTime;

			const FVector SteeredDirection = (TravelDirection + RightOfTravel * TurnAmount).GetSafeNormal();
			if (!SteeredDirection.IsNearlyZero())
			{
				Velocity.X = SteeredDirection.X * HorizontalSpeed;
				Velocity.Y = SteeredDirection.Y * HorizontalSpeed;
			}
		}
	}

	Velocity = Velocity.GetClampedToMaxSize(SkiMaxSpeed);
}

void UTribesMovementComponent::PhysWalking(float deltaTime, int32 Iterations)
{
	// Character movement normally flattens ground velocity every frame, which kills ramp launches.
	// While skiing we keep the vertical component so crests throw you into the air.
	const bool bRestoreMaintainHorizontal = bMaintainHorizontalGroundVelocity;
	if (IsSkiing())
	{
		bMaintainHorizontalGroundVelocity = false;
	}

	Super::PhysWalking(deltaTime, Iterations);

	bMaintainHorizontalGroundVelocity = bRestoreMaintainHorizontal;
}

void UTribesMovementComponent::PhysFalling(float deltaTime, int32 Iterations)
{
	if (IsJetpacking() && deltaTime > 0.f)
	{
		if (Velocity.Z < JetpackMaxRiseSpeed)
		{
			Velocity.Z = FMath::Min(Velocity.Z + JetpackAcceleration * deltaTime, JetpackMaxRiseSpeed);
		}

		// Directional thrust: holding a movement key while jetting pushes you that way. Only the
		// steering contribution is capped, so momentum carried in from a ski run is never clamped.
		const FVector SteerDirection = Acceleration.GetSafeNormal2D();
		if (!SteerDirection.IsNearlyZero())
		{
			const FVector HorizontalBefore(Velocity.X, Velocity.Y, 0.f);
			const FVector Steered = HorizontalBefore + SteerDirection * JetpackDirectionalThrust * deltaTime;

			// Allow the steer up to its own cap, or up to whatever speed was already carried.
			const float AllowedSpeed = FMath::Max(JetpackMaxSteerSpeed, HorizontalBefore.Size());
			const FVector Clamped = Steered.GetClampedToMaxSize(AllowedSpeed);

			Velocity.X = Clamped.X;
			Velocity.Y = Clamped.Y;
		}
	}

	Super::PhysFalling(deltaTime, Iterations);
}

void UTribesMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	const bool bCanJet = bWantsToJetpack && Energy > 0.f;

	// Firing the jetpack from the ground has to break the floor constraint first.
	if (bCanJet && IsMovingOnGround())
	{
		SetMovementMode(MOVE_Falling);
	}

	// Ignition burst on the rising edge only. Applied as a floor rather than an addition so it
	// still feels immediate when fired while already falling.
	if (bCanJet && !bWasJetpacking && JetpackBurstImpulse > 0.f)
	{
		Velocity.Z = FMath::Max(Velocity.Z + JetpackBurstImpulse, JetpackBurstImpulse);
		Energy = FMath::Max(0.f, Energy - JetpackBurstEnergyCost);
	}

	bWasJetpacking = bCanJet;

	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
}

void UTribesMovementComponent::UpdateEnergy(float DeltaTime)
{
	if (DeltaTime <= 0.f)
	{
		return;
	}

	if (bWantsToJetpack && Energy > 0.f)
	{
		Energy -= JetpackEnergyDrainPerSecond * DeltaTime;
	}
	else
	{
		const float Regen = IsSkiing() ? EnergyRegenPerSecondSkiing : EnergyRegenPerSecond;
		Energy += Regen * DeltaTime;
	}

	Energy = FMath::Clamp(Energy, 0.f, MaxEnergy);
}

void UTribesMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Simulated proxies receive energy via replication on the owning character; only the
	// authority and the predicting client run the pool forward themselves.
	if (CharacterOwner && (CharacterOwner->HasAuthority() || CharacterOwner->IsLocallyControlled()))
	{
		UpdateEnergy(DeltaTime);
	}
}

// -------------------------------------------------------------------- Network prediction

void UTribesMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);

	bWantsToSki = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToJetpack = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UTribesMovementComponent::GetPredictionData_Client() const
{
	if (ClientPredictionData == nullptr)
	{
		UTribesMovementComponent* MutableThis = const_cast<UTribesMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FNetworkPredictionData_Client_Tribes(*this);
		MutableThis->ClientPredictionData->MaxSmoothNetUpdateDist = 92.f;
		MutableThis->ClientPredictionData->NoSmoothNetUpdateDist = 140.f;
	}

	return ClientPredictionData;
}

FSavedMove_Tribes::FSavedMove_Tribes()
{
	bSavedWantsToSki = false;
	bSavedWantsToJetpack = false;
}

void FSavedMove_Tribes::Clear()
{
	Super::Clear();

	bSavedWantsToSki = false;
	bSavedWantsToJetpack = false;
}

uint8 FSavedMove_Tribes::GetCompressedFlags() const
{
	uint8 Result = Super::GetCompressedFlags();

	if (bSavedWantsToSki)
	{
		Result |= FLAG_Custom_0;
	}
	if (bSavedWantsToJetpack)
	{
		Result |= FLAG_Custom_1;
	}

	return Result;
}

bool FSavedMove_Tribes::CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const
{
	const FSavedMove_Tribes* NewTribesMove = static_cast<const FSavedMove_Tribes*>(NewMove.Get());

	// Never merge moves across a change in ski or jetpack state; the physics differ too much.
	if (bSavedWantsToSki != NewTribesMove->bSavedWantsToSki ||
		bSavedWantsToJetpack != NewTribesMove->bSavedWantsToJetpack)
	{
		return false;
	}

	return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
}

void FSavedMove_Tribes::SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData)
{
	Super::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);

	if (const UTribesMovementComponent* Movement = Cast<UTribesMovementComponent>(C->GetCharacterMovement()))
	{
		bSavedWantsToSki = Movement->bWantsToSki;
		bSavedWantsToJetpack = Movement->bWantsToJetpack;
	}
}

void FSavedMove_Tribes::PrepMoveFor(ACharacter* C)
{
	Super::PrepMoveFor(C);

	if (UTribesMovementComponent* Movement = Cast<UTribesMovementComponent>(C->GetCharacterMovement()))
	{
		Movement->bWantsToSki = bSavedWantsToSki;
		Movement->bWantsToJetpack = bSavedWantsToJetpack;
	}
}

FNetworkPredictionData_Client_Tribes::FNetworkPredictionData_Client_Tribes(const UCharacterMovementComponent& ClientMovement)
	: Super(ClientMovement)
{
}

FSavedMovePtr FNetworkPredictionData_Client_Tribes::AllocateNewMove()
{
	return FSavedMovePtr(new FSavedMove_Tribes());
}

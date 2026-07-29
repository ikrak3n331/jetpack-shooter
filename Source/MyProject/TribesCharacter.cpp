#include "TribesCharacter.h"
#include "TribesMovementComponent.h"
#include "TribesFlag.h"
#include "TribesProjectile.h"
#include "TribesPlayerState.h"
#include "TribesGameMode.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimInstance.h"
#include "UObject/ConstructorHelpers.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Engine/World.h"

ATribesCharacter::ATribesCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTribesMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	TribesMovement = Cast<UTribesMovementComponent>(GetCharacterMovement());

	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	FirstPersonCamera->bUsePawnControlRotation = true;

	// The third-person mesh is for other players to see; hide it from the owner.
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -96.f));
	GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// The mannequin drives animation but is never drawn: the armour is what you see. It still has
	// to tick its pose while invisible, or every attached piece would freeze in the reference pose.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannequinMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (MannequinMesh.Succeeded())
	{
		GetMesh()->SetSkeletalMesh(MannequinMesh.Object);
	}

	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimBlueprint(
		TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	if (AnimBlueprint.Succeeded())
	{
		GetMesh()->SetAnimInstanceClass(AnimBlueprint.Class);
	}

	GetMesh()->SetVisibility(false, /*bPropagateToChildren=*/false);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	BuildArmour();

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	ProjectileClass = ATribesProjectile::StaticClass();

	bReplicates = true;
	SetReplicateMovement(true);
}

void ATribesCharacter::BuildArmour()
{
	// Each source mesh is ~98uu tall and centred on its pivot, so scale is (desired length / 98)
	// and pieces attached to limb bones need pushing half their own length down the bone. On the
	// mannequin skeleton a bone's +X axis runs toward its child, i.e. down the limb.
	struct FArmourSpec
	{
		TObjectPtr<UStaticMeshComponent>* Component;
		const TCHAR* ComponentName;
		const TCHAR* MeshPath;
		const TCHAR* Bone;
		FVector Offset;
		FRotator Rotation;
		float Scale;
		bool bMirror;
	};

	const FArmourSpec Specs[] =
	{
		{ &Helmet, TEXT("Helmet"), TEXT("/Game/Tribes/Characters/Meshes/Armored_Combat_Helmet.Armored_Combat_Helmet"),
			TEXT("head"), FVector(6.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.32f, false },

		{ &UpperBody, TEXT("UpperBody"), TEXT("/Game/Tribes/Characters/Meshes/Base_Upper_Body.Base_Upper_Body"),
			TEXT("spine_03"), FVector(6.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.62f, false },

		{ &Waist, TEXT("Waist"), TEXT("/Game/Tribes/Characters/Meshes/Waist_Hip_Module.Waist_Hip_Module"),
			TEXT("pelvis"), FVector(0.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.55f, false },

		{ &ArmLeft, TEXT("ArmLeft"), TEXT("/Game/Tribes/Characters/Meshes/Armored_Gauntlets_and_Sleeves_Left.Armored_Gauntlets_and_Sleeves_Left"),
			TEXT("upperarm_l"), FVector(32.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.66f, false },

		// No right-arm asset exists, so the left mesh is mirrored on Y. A negative scale flips the
		// winding order, which Unreal compensates for automatically on static meshes.
		{ &ArmRight, TEXT("ArmRight"), TEXT("/Game/Tribes/Characters/Meshes/Armored_Gauntlets_and_Sleeves_Left.Armored_Gauntlets_and_Sleeves_Left"),
			TEXT("upperarm_r"), FVector(32.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.66f, true },

		{ &LegLeft, TEXT("LegLeft"), TEXT("/Game/Tribes/Characters/Meshes/Armored_Greaves_and_Boots_Left.Armored_Greaves_and_Boots_Left"),
			TEXT("thigh_l"), FVector(45.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.92f, false },

		{ &LegRight, TEXT("LegRight"), TEXT("/Game/Tribes/Characters/Meshes/Armored_Greaves_and_Boots_Right.Armored_Greaves_and_Boots_Right"),
			TEXT("thigh_r"), FVector(45.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), 0.92f, false },
	};

	for (const FArmourSpec& Spec : Specs)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Spec.ComponentName);
		if (!Component)
		{
			continue;
		}

		Component->SetupAttachment(GetMesh(), Spec.Bone);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetOwnerNoSee(true);
		Component->SetRelativeLocation(Spec.Offset);
		Component->SetRelativeRotation(Spec.Rotation);

		const float S = Spec.Scale;
		Component->SetRelativeScale3D(FVector(S, Spec.bMirror ? -S : S, S));

		if (UStaticMesh* ArmourMesh = LoadObject<UStaticMesh>(nullptr, Spec.MeshPath))
		{
			Component->SetStaticMesh(ArmourMesh);
		}

		*Spec.Component = Component;
	}
}

void ATribesCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATribesCharacter, Health);
	DOREPLIFETIME(ATribesCharacter, Ammo);
	DOREPLIFETIME(ATribesCharacter, CarriedFlag);
	DOREPLIFETIME(ATribesCharacter, bIsDead);
}

void ATribesCharacter::BeginPlay()
{
	Super::BeginPlay();

	Health = MaxHealth;
	Ammo = MaxAmmo;

	if (!TribesMovement)
	{
		TribesMovement = Cast<UTribesMovementComponent>(GetCharacterMovement());
	}
}

float ATribesCharacter::GetHealthPercent() const
{
	return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f;
}

ETribesTeam ATribesCharacter::GetTeam() const
{
	if (const ATribesPlayerState* TribesPS = GetPlayerState<ATribesPlayerState>())
	{
		return TribesPS->GetTeam();
	}
	return ETribesTeam::None;
}

// -------------------------------------------------------------------- Input setup

void ATribesCharacter::EnsureInputAssets()
{
	// Anything already assigned in a Blueprint wins; the rest is built here so the game is
	// playable with no input assets in the content browser at all.
	if (!MoveAction)
	{
		MoveAction = NewObject<UInputAction>(this, TEXT("IA_Move_Runtime"));
		MoveAction->ValueType = EInputActionValueType::Axis2D;
	}
	if (!LookAction)
	{
		LookAction = NewObject<UInputAction>(this, TEXT("IA_Look_Runtime"));
		LookAction->ValueType = EInputActionValueType::Axis2D;
	}
	if (!SkiAction)
	{
		SkiAction = NewObject<UInputAction>(this, TEXT("IA_Ski_Runtime"));
		SkiAction->ValueType = EInputActionValueType::Boolean;
	}
	if (!JetpackAction)
	{
		JetpackAction = NewObject<UInputAction>(this, TEXT("IA_Jetpack_Runtime"));
		JetpackAction->ValueType = EInputActionValueType::Boolean;
	}
	if (!FireAction)
	{
		FireAction = NewObject<UInputAction>(this, TEXT("IA_Fire_Runtime"));
		FireAction->ValueType = EInputActionValueType::Boolean;
	}
	if (!ReloadAction)
	{
		ReloadAction = NewObject<UInputAction>(this, TEXT("IA_Reload_Runtime"));
		ReloadAction->ValueType = EInputActionValueType::Boolean;
	}

	if (MappingContext)
	{
		return;
	}

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Tribes_Runtime"));

	// WASD into a 2D vector: X is strafe, Y is forward.
	MappingContext->MapKey(MoveAction, EKeys::D);

	{
		FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(MoveAction, EKeys::A);
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
	}
	{
		FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(MoveAction, EKeys::W);
		Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(MappingContext));
	}
	{
		FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(MoveAction, EKeys::S);
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
		Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(MappingContext));
	}

	MappingContext->MapKey(LookAction, EKeys::Mouse2D);

	// Tribes: Ascend defaults. Space skis, right mouse jets.
	MappingContext->MapKey(SkiAction, EKeys::SpaceBar);
	MappingContext->MapKey(JetpackAction, EKeys::RightMouseButton);
	MappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
	MappingContext->MapKey(ReloadAction, EKeys::R);
}

void ATribesCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	EnsureInputAssets();

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->ClearAllMappings();
			Subsystem->AddMappingContext(MappingContext, 0);
		}
	}
}

void ATribesCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	EnsureInputAssets();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}

	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATribesCharacter::Input_Move);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATribesCharacter::Input_Look);

	Input->BindAction(SkiAction, ETriggerEvent::Started, this, &ATribesCharacter::Input_SkiStart);
	Input->BindAction(SkiAction, ETriggerEvent::Completed, this, &ATribesCharacter::Input_SkiStop);

	Input->BindAction(JetpackAction, ETriggerEvent::Started, this, &ATribesCharacter::Input_JetpackStart);
	Input->BindAction(JetpackAction, ETriggerEvent::Completed, this, &ATribesCharacter::Input_JetpackStop);

	Input->BindAction(FireAction, ETriggerEvent::Started, this, &ATribesCharacter::Input_Fire);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &ATribesCharacter::Input_Reload);
}

// -------------------------------------------------------------------- Input handlers

void ATribesCharacter::Input_Move(const FInputActionValue& Value)
{
	if (bIsDead || !Controller)
	{
		return;
	}

	const FVector2D MovementVector = Value.Get<FVector2D>();
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);

	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), MovementVector.Y);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), MovementVector.X);
}

void ATribesCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D LookVector = Value.Get<FVector2D>();

	AddControllerYawInput(LookVector.X);
	AddControllerPitchInput(-LookVector.Y);
}

void ATribesCharacter::Input_SkiStart()
{
	if (TribesMovement && !bIsDead)
	{
		TribesMovement->bWantsToSki = true;
	}
}

void ATribesCharacter::Input_SkiStop()
{
	if (TribesMovement)
	{
		TribesMovement->bWantsToSki = false;
	}
}

void ATribesCharacter::Input_JetpackStart()
{
	if (TribesMovement && !bIsDead)
	{
		TribesMovement->bWantsToJetpack = true;
	}
}

void ATribesCharacter::Input_JetpackStop()
{
	if (TribesMovement)
	{
		TribesMovement->bWantsToJetpack = false;
	}
}

// -------------------------------------------------------------------- Weapon

void ATribesCharacter::Input_Fire()
{
	if (bIsDead || bReloading || !FirstPersonCamera)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (World->GetTimeSeconds() - LastFireTime < FireInterval)
	{
		return;
	}

	if (Ammo <= 0)
	{
		Input_Reload();
		return;
	}

	LastFireTime = World->GetTimeSeconds();

	const FVector MuzzleLocation = FirstPersonCamera->GetComponentLocation() + FirstPersonCamera->GetForwardVector() * 80.f;
	const FVector FireDirection = FirstPersonCamera->GetForwardVector();

	Server_Fire(MuzzleLocation, FireDirection);
}

void ATribesCharacter::Server_Fire_Implementation(FVector_NetQuantize MuzzleLocation, FVector_NetQuantizeNormal FireDirection)
{
	if (bIsDead || Ammo <= 0 || !ProjectileClass)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	--Ammo;
	OnRep_Ammo();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ATribesProjectile* Projectile = World->SpawnActor<ATribesProjectile>(
		ProjectileClass, MuzzleLocation, FireDirection.Rotation(), SpawnParams);

	if (Projectile)
	{
		// Inherit the shooter's velocity so shots fired while skiing lead correctly.
		Projectile->InitVelocity(FireDirection, GetVelocity());
	}
}

void ATribesCharacter::Input_Reload()
{
	if (bIsDead || bReloading || Ammo >= MaxAmmo)
	{
		return;
	}

	Server_Reload();
}

void ATribesCharacter::Server_Reload_Implementation()
{
	if (bIsDead || bReloading || Ammo >= MaxAmmo)
	{
		return;
	}

	bReloading = true;
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &ATribesCharacter::FinishReload, ReloadTime, false);
}

void ATribesCharacter::FinishReload()
{
	bReloading = false;
	Ammo = MaxAmmo;
	OnRep_Ammo();
}

void ATribesCharacter::OnRep_Ammo()
{
	// Hook for UI/FX. The HUD polls Ammo directly, so nothing is required here yet.
}

// -------------------------------------------------------------------- Damage & death

float ATribesCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead || !HasAuthority())
	{
		return 0.f;
	}

	const float ActualDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (ActualDamage <= 0.f)
	{
		return 0.f;
	}

	Health = FMath::Max(0.f, Health - ActualDamage);
	OnRep_Health();

	if (Health <= 0.f)
	{
		Die(EventInstigator);
	}

	return ActualDamage;
}

void ATribesCharacter::OnRep_Health()
{
	// Hook for hit feedback. HUD polls Health directly.
}

void ATribesCharacter::Die(AController* Killer)
{
	if (bIsDead)
	{
		return;
	}

	bIsDead = true;

	DropFlag();

	if (TribesMovement)
	{
		TribesMovement->bWantsToSki = false;
		TribesMovement->bWantsToJetpack = false;
		TribesMovement->DisableMovement();
	}

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (ATribesGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ATribesGameMode>() : nullptr)
	{
		GameMode->OnCharacterKilled(this, Killer);
	}
}

// -------------------------------------------------------------------- Flag carrying

void ATribesCharacter::SetCarriedFlag(ATribesFlag* InFlag)
{
	CarriedFlag = InFlag;
}

void ATribesCharacter::DropFlag()
{
	if (CarriedFlag)
	{
		CarriedFlag->Drop();
		CarriedFlag = nullptr;
	}
}

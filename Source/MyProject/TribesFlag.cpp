#include "TribesFlag.h"
#include "TribesCharacter.h"
#include "TribesGameMode.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

ATribesFlag::ATribesFlag()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetRelativeScale3D(FVector(0.25f, 0.25f, 1.6f));
	RootComponent = MeshComponent;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(ConeMesh.Object);
	}

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	PickupSphere->SetupAttachment(MeshComponent);
	PickupSphere->InitSphereRadius(140.f);
	PickupSphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	PickupSphere->OnComponentBeginOverlap.AddDynamic(this, &ATribesFlag::OnPickupOverlap);

	bReplicates = true;
	SetReplicateMovement(true);
}

void ATribesFlag::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATribesFlag, State);
	DOREPLIFETIME(ATribesFlag, Carrier);
	DOREPLIFETIME(ATribesFlag, Team);
}

void ATribesFlag::BeginPlay()
{
	Super::BeginPlay();

	HomeTransform = GetActorTransform();
	ApplyTeamColor();
}

void ATribesFlag::ApplyTeamColor()
{
	if (!MeshComponent)
	{
		return;
	}

	if (UMaterialInstanceDynamic* Dynamic = MeshComponent->CreateDynamicMaterialInstance(0))
	{
		// Works with the engine default material's BaseColor parameter set.
		Dynamic->SetVectorParameterValue(TEXT("Color"), TribesTeam::GetColor(Team));
		Dynamic->SetVectorParameterValue(TEXT("BaseColor"), TribesTeam::GetColor(Team));
	}
}

void ATribesFlag::OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority())
	{
		return;
	}

	ATribesCharacter* Character = Cast<ATribesCharacter>(OtherActor);
	if (!Character || !Character->IsAlive())
	{
		return;
	}

	const ETribesTeam CharacterTeam = Character->GetTeam();
	if (CharacterTeam == ETribesTeam::None)
	{
		return;
	}

	if (CharacterTeam != Team)
	{
		// Enemy flag: grab it, unless someone already has it.
		if (State != EFlagState::Carried)
		{
			PickUp(Character);
		}
		return;
	}

	// Own flag.
	if (State == EFlagState::Dropped)
	{
		ReturnHome();
		return;
	}

	if (State == EFlagState::AtBase)
	{
		ATribesFlag* HeldFlag = Character->GetCarriedFlag();
		if (HeldFlag && HeldFlag->GetTeam() != Team)
		{
			if (ATribesGameMode* GameMode = GetWorld()->GetAuthGameMode<ATribesGameMode>())
			{
				GameMode->ScoreCapture(Character, HeldFlag);
			}
		}
	}
}

void ATribesFlag::PickUp(ATribesCharacter* Character)
{
	if (!Character)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(AutoReturnTimer);

	State = EFlagState::Carried;
	Carrier = Character;
	Character->SetCarriedFlag(this);

	AttachToComponent(Character->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	SetActorRelativeLocation(FVector(-40.f, 0.f, 60.f));
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	OnRep_State();
}

void ATribesFlag::Drop()
{
	if (!HasAuthority() || State != EFlagState::Carried)
	{
		return;
	}

	const FVector DropLocation = Carrier ? Carrier->GetActorLocation() : GetActorLocation();

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorLocation(DropLocation);

	State = EFlagState::Dropped;
	Carrier = nullptr;

	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	GetWorldTimerManager().SetTimer(AutoReturnTimer, this, &ATribesFlag::ReturnHome, AutoReturnTime, false);

	OnRep_State();
}

void ATribesFlag::ReturnHome()
{
	if (!HasAuthority())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(AutoReturnTimer);

	if (Carrier)
	{
		Carrier->SetCarriedFlag(nullptr);
		Carrier = nullptr;
	}

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorTransform(HomeTransform);

	State = EFlagState::AtBase;
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	OnRep_State();
}

void ATribesFlag::OnRep_State()
{
	// Hook for flag FX / HUD pings. The HUD reads State directly from the game state.
}

#include "TribesProjectile.h"
#include "TribesCharacter.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

ATribesProjectile::ATribesProjectile()
{
	PrimaryActorTick.bCanEverTick = false;

	CollisionComponent = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionComponent"));
	CollisionComponent->InitSphereRadius(16.f);
	CollisionComponent->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	CollisionComponent->SetNotifyRigidBodyCollision(true);
	CollisionComponent->OnComponentHit.AddDynamic(this, &ATribesProjectile::OnHit);
	RootComponent = CollisionComponent;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComponent"));
	MeshComponent->SetupAttachment(CollisionComponent);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetRelativeScale3D(FVector(0.35f, 0.35f, 0.12f));

	// Placeholder visual; swap for a real disc mesh later.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(CylinderMesh.Object);
	}

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionComponent;
	ProjectileMovement->InitialSpeed = ProjectileSpeed;
	ProjectileMovement->MaxSpeed = 0.f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->ProjectileGravityScale = 0.15f;

	InitialLifeSpan = 6.f;

	bReplicates = true;
	SetReplicateMovement(true);
}

void ATribesProjectile::InitVelocity(const FVector& ShootDirection, const FVector& InheritedVelocity)
{
	if (!ProjectileMovement)
	{
		return;
	}

	ProjectileMovement->MaxSpeed = 0.f;
	ProjectileMovement->Velocity = ShootDirection.GetSafeNormal() * ProjectileSpeed + InheritedVelocity;
}

void ATribesProjectile::OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	FVector NormalImpulse, const FHitResult& Hit)
{
	if (OtherActor == this || OtherActor == GetInstigator())
	{
		return;
	}

	const FVector ImpactPoint(Hit.ImpactPoint);
	Detonate(ImpactPoint.IsZero() ? GetActorLocation() : ImpactPoint);
}

void ATribesProjectile::Detonate(const FVector& Location)
{
	if (HasAuthority())
	{
		TArray<AActor*> IgnoredActors;
		IgnoredActors.Add(this);

		UGameplayStatics::ApplyRadialDamage(
			this,
			BaseDamage,
			Location,
			DamageRadius,
			nullptr,
			IgnoredActors,
			this,
			GetInstigatorController(),
			/*bDoFullDamage=*/false);

		// Knockback is applied separately so it also affects the shooter (disc jumping).
		TArray<AActor*> Overlapping;
		UGameplayStatics::GetAllActorsOfClass(this, ATribesCharacter::StaticClass(), Overlapping);

		for (AActor* Actor : Overlapping)
		{
			ATribesCharacter* Character = Cast<ATribesCharacter>(Actor);
			if (!Character)
			{
				continue;
			}

			const FVector Offset = Character->GetActorLocation() - Location;
			const float Distance = Offset.Size();
			if (Distance > DamageRadius)
			{
				continue;
			}

			const float Falloff = 1.f - (Distance / DamageRadius);
			FVector Impulse = Offset.GetSafeNormal() * KnockbackStrength * Falloff;
			Impulse.Z = FMath::Max(Impulse.Z, KnockbackStrength * 0.45f * Falloff);

			if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
			{
				Movement->AddImpulse(Impulse, /*bVelocityChange=*/true);
			}
		}
	}

	Destroy();
}

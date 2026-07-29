#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TribesProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;

/**
 * Spinfusor-style disc: a fast but travel-time projectile that does radial damage and heavy
 * knockback on impact. Travel time is the point, since it is what makes leading a skiing target
 * the core skill of the game.
 */
UCLASS()
class MYPROJECT_API ATribesProjectile : public AActor
{
	GENERATED_BODY()

public:
	ATribesProjectile();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<USphereComponent> CollisionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tribes")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Damage")
	float BaseDamage = 700.f;

	/** Damage falls off to zero at this radius. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Damage")
	float DamageRadius = 320.f;

	/** Impulse applied to characters caught in the blast. This is what enables disc jumps. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Damage")
	float KnockbackStrength = 900.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tribes|Damage")
	float ProjectileSpeed = 7000.f;

	/** Sets launch direction, adding the shooter's own velocity so shots inherit momentum. */
	void InitVelocity(const FVector& ShootDirection, const FVector& InheritedVelocity);

protected:
	UFUNCTION()
	void OnHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		FVector NormalImpulse, const FHitResult& Hit);

	void Detonate(const FVector& Location);
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130Projectile.generated.h"

class USceneComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FAC130OnProjectileImpact, EAC130WeaponType, WeaponType, FVector, ImpactLocation, float, BlastRadiusCm, AActor*, HitActor);

UCLASS()
class AC130_API AAC130Projectile : public AActor
{
	GENERATED_BODY()

public:
	AAC130Projectile();

	virtual void Tick(float DeltaTime) override;

	void InitializeProjectile(const FAC130WeaponSpec& InSpec, const FVector& InInitialVelocity);

	UPROPERTY(BlueprintAssignable, Category = "AC130|Weapons")
	FAC130OnProjectileImpact OnProjectileImpact;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics")
	float GravityCmPerSecSq = 980.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics")
	float MaxFlightLifetimeSec = 15.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> TracerMesh;

private:
	EAC130WeaponType WeaponType = EAC130WeaponType::Cannon25mm;
	FVector Velocity = FVector::ZeroVector;
	float BlastRadiusCm = 250.0f;
	float BaseDamage = 35.0f;
	float BlastDurationSec = 0.55f;
	float TracerScale = 2.0f;

	bool bHasImpacted = false;
	float FlightElapsedSec = 0.0f;
	float ImpactElapsedSec = 0.0f;

	void HandleImpact(const FVector& ImpactPoint, AActor* HitActor);
	void UpdateBlastFlash(float DeltaTime);
};
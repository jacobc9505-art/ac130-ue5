#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130Projectile.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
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

	void InitializeProjectile(const FAC130WeaponSpec& InSpec, const FVector& InInitialVelocity, const FVector& InTargetLocation, float InExpectedFlightTimeSec);

	UPROPERTY(BlueprintAssignable, Category = "AC130|Weapons")
	FAC130OnProjectileImpact OnProjectileImpact;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics")
	float GravityCmPerSecSq = 980.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ballistics")
	float MaxFlightLifetimeSec = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
	float TracerRevealDelaySec = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Visuals")
	float TracerRevealTravelCm = 7000.0f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> TracerMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseVisualMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicVisualMaterial = nullptr;

private:
	EAC130WeaponType WeaponType = EAC130WeaponType::Cannon25mm;
	FVector Velocity = FVector::ZeroVector;
	FVector SpawnOrigin = FVector::ZeroVector;
	FVector TargetImpactLocation = FVector::ZeroVector;
	FVector FullTracerScale = FVector::OneVector;
	float ExpectedFlightTimeSec = 2.0f;
	float BlastRadiusCm = 250.0f;
	float BaseDamage = 35.0f;
	float BlastDurationSec = 1.25f;
	float TracerScale = 1.8f;

	bool bHasImpacted = false;
	bool bTracerVisible = false;
	float FlightElapsedSec = 0.0f;
	float TracerVisibleElapsedSec = 0.0f;
	float ImpactElapsedSec = 0.0f;

	void ApplyBrightVisualMaterial(const FLinearColor& BrightColor);
	void HandleImpact(const FVector& ImpactPoint, AActor* HitActor);
	void UpdateBlastFlash(float DeltaTime);
};
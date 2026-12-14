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

	/** Cylinder; local -Z points along travel so mesh V=1 (cylinder bottom) is the bright nose of M_VFX_TracerStreak. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> TracerMesh;

	/** Sphere explosion core shown at impact. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BlastMesh;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseVisualMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TracerMat25 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TracerMat40 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> TracerMat105 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ExplosionMat25 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ExplosionMat40 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ExplosionMat105 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TracerMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ExplosionMID = nullptr;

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
	float VfxFlightElapsedSec = 0.0f;
	float VfxTravelDistCm = 0.0f;

	UMaterialInterface* GetTracerMaterialFor(EAC130WeaponType Type) const;
	UMaterialInterface* GetExplosionMaterialFor(EAC130WeaponType Type) const;
	void HandleImpact(const FVector& ImpactPoint, AActor* HitActor);
	void UpdateBlastFlash(float DeltaTime);
};
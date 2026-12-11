#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130WeaponComponent.generated.h"

class AAC130Projectile;
class UAC130WeaponConfig;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAC130OnWeaponChanged, EAC130WeaponType, NewWeapon);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAC130OnWeaponFired, EAC130WeaponType, WeaponType, FVector, SpawnLocation, FVector, TargetLocation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FAC130OnWeaponImpact, EAC130WeaponType, WeaponType, FVector, ImpactLocation, float, BlastRadiusCm, AActor*, HitActor);

UCLASS(ClassGroup = (AC130), meta = (BlueprintSpawnableComponent))
class AC130_API UAC130WeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAC130WeaponComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons")
	TObjectPtr<UAC130WeaponConfig> WeaponConfig = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons")
	TSubclassOf<AAC130Projectile> ProjectileClass;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapons")
	EAC130WeaponType CurrentWeapon = EAC130WeaponType::Cannon25mm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapons", meta = (ClampMin = "1000.0"))
	float AimTraceRangeCm = 1000000.0f;

	UPROPERTY(BlueprintAssignable, Category = "Weapons")
	FAC130OnWeaponChanged OnWeaponChanged;

	UPROPERTY(BlueprintAssignable, Category = "Weapons")
	FAC130OnWeaponFired OnWeaponFired;

	UPROPERTY(BlueprintAssignable, Category = "Weapons")
	FAC130OnWeaponImpact OnWeaponImpact;

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	void SelectWeapon(EAC130WeaponType NewWeapon);

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	void CycleWeapon();

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	void StartFire();

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	void StopFire();

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	bool FireSingleShot();

	UFUNCTION(BlueprintCallable, Category = "AC130|Weapons")
	void Reload();

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	EAC130WeaponType GetCurrentWeapon() const { return CurrentWeapon; }

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	FAC130WeaponSpec GetCurrentWeaponSpec() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	int32 GetCurrentAmmo() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	int32 GetCurrentClipSize() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	bool IsReloading() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	float GetReloadTimeRemaining() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	float GetEstimatedTimeOfFlight(float SlantRangeMeters) const;

private:
	struct FWeaponRuntimeState
	{
		int32 CurrentAmmo = 0;
		bool bIsReloading = false;
		float ReloadTimeRemaining = 0.0f;
		float FireCooldownRemaining = 0.0f;
	};

	TMap<EAC130WeaponType, FWeaponRuntimeState> WeaponStates;
	bool bIsFiring = false;
	bool bStatesInitialized = false;

	void EnsureStatesInitialized();
	FAC130WeaponSpec ResolveWeaponSpec(EAC130WeaponType Type) const;
	bool ResolveAimOriginAndTarget(FVector& OutSpawnLocation, FVector& OutTargetLocation) const;

	UFUNCTION()
	void HandleProjectileImpact(EAC130WeaponType WeaponType, FVector ImpactLocation, float BlastRadiusCm, AActor* HitActor);
};
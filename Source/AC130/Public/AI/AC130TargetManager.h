#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AI/AC130TargetTypes.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130TargetManager.generated.h"

class AAC130GroundTarget;

UCLASS()
class AC130_API AAC130TargetManager : public AActor
{
	GENERATED_BODY()

public:
	AAC130TargetManager();

	virtual void BeginPlay() override;

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	int32 GetTotalTargetCount() const;

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	int32 GetAliveTargetCount() const;

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	int32 GetDestroyedTargetCount() const;

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	FVector GetFirstAliveTargetLocation() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	float GetLastHitWorldTime() const { return LastHitWorldTime; }

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	float GetLastKillWorldTime() const { return LastKillWorldTime; }

protected:
	UPROPERTY(Transient)
	TArray<TObjectPtr<AAC130GroundTarget>> ManagedTargets;

private:
	float LastHitWorldTime = -10.0f;
	float LastKillWorldTime = -10.0f;

	void SpawnTestRangeScenario();
	AAC130GroundTarget* SpawnGroundTarget(EAC130TargetKind Kind, const FVector& SpawnLoc, const TArray<FVector>& Waypoints, bool bHighValueTarget = false);
	void BindGunshipWeaponImpacts();

	UFUNCTION()
	void HandleTargetDamaged(AAC130GroundTarget* Target, float DamageApplied, bool bWasKilled);

	UFUNCTION()
	void HandleTargetDestroyed(AAC130GroundTarget* Target, EAC130TargetKind TargetKind, FVector DestroyedLocation);

	UFUNCTION()
	void HandleWeaponImpact(EAC130WeaponType WeaponType, FVector ImpactLocation, float BlastRadiusCm, AActor* HitActor);
};
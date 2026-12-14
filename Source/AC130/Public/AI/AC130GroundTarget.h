#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AI/AC130TargetTypes.h"
#include "AC130GroundTarget.generated.h"

class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAC130OnTargetDamaged, AAC130GroundTarget*, Target, float, DamageApplied, bool, bWasKilled);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAC130OnTargetDestroyed, AAC130GroundTarget*, Target, EAC130TargetKind, TargetKind, FVector, DestroyedLocation);

UCLASS()
class AC130_API AAC130GroundTarget : public AActor
{
	GENERATED_BODY()

public:
	AAC130GroundTarget();

	virtual void Tick(float DeltaTime) override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	void ConfigureTarget(EAC130TargetKind InKind, const TArray<FVector>& InWaypoints, bool bInHighValueTarget = false);

	UFUNCTION(BlueprintCallable, Category = "AC130|Targets")
	void NotifyNearbyImpact(const FVector& ImpactLocation, float AlertRadiusCm = 4500.0f);

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	bool IsAlive() const { return TargetState != EAC130TargetState::Destroyed; }

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	EAC130TargetKind GetTargetKind() const { return TargetKind; }

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	EAC130TargetState GetTargetState() const { return TargetState; }

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	float GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "AC130|Targets")
	float GetMaxHealth() const { return MaxHealth; }

	UPROPERTY(BlueprintAssignable, Category = "AC130|Targets")
	FAC130OnTargetDamaged OnTargetDamaged;

	UPROPERTY(BlueprintAssignable, Category = "AC130|Targets")
	FAC130OnTargetDestroyed OnTargetDestroyed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AC130|Targets")
	TArray<FVector> PatrolWaypoints;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UBoxComponent> HitBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> PrimaryMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> SecondaryMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> CookOffMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WreckSmokeA;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WreckSmokeB;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> WreckSmokeMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WreckSmokeMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> BaseMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CookOffMaterial = nullptr;

private:
	EAC130TargetKind TargetKind = EAC130TargetKind::Vehicle;
	EAC130TargetState TargetState = EAC130TargetState::Patrolling;
	bool bHighValueTarget = false;

	float MaxHealth = 100.0f;
	float CurrentHealth = 100.0f;
	float PatrolSpeedCmPerSec = 950.0f;
	float AlertSpeedMultiplier = 1.45f;
	float AlertTimeRemaining = 0.0f;
	int32 CurrentWaypointIndex = 0;

	bool bCookOffActive = false;
	float CookOffElapsedSec = 0.0f;
	float CookOffDurationSec = 1.0f;
	float CookOffPeakScale = 7.0f;

	void ApplySilhouetteAndThermal();
	void HandleDestroyed();
	void ActivateWreckSmoke();
	void UpdatePatrol(float DeltaTime);
	void UpdateCookOff(float DeltaTime);
};
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AC130GunshipPawn.generated.h"

class UAC130OrbitConfig;
class UAC130SensorComponent;
class UAC130WeaponComponent;
class UCameraComponent;
class USceneComponent;

UCLASS()
class AC130_API AAC130GunshipPawn : public APawn
{
	GENERATED_BODY()

public:
	AAC130GunshipPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Orbit")
	FVector OrbitCenter = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	TObjectPtr<UAC130OrbitConfig> OrbitConfig = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera", meta = (ClampMin = "1.0"))
	float SlewSpeedCmPerSec = 15000.0f;

	UFUNCTION(BlueprintCallable, Category = "AC130|Camera")
	void SlewCamera(const FVector2D& InputAxis, float DeltaTime);

	UFUNCTION(BlueprintCallable, Category = "AC130|Camera")
	void SetSlewOffset(const FVector& NewSlewOffset);

	UFUNCTION(BlueprintCallable, Category = "AC130|Camera")
	void ResetSlew();

	UFUNCTION(BlueprintCallable, Category = "AC130|Camera")
	void AdjustZoom(float FOVDelta);

	UFUNCTION(BlueprintCallable, Category = "AC130|Camera")
	void SetZoomFOV(float NewFOV);

	UFUNCTION(BlueprintPure, Category = "AC130|Camera")
	FVector GetTargetWorldLocation() const;

	UFUNCTION(BlueprintPure, Category = "AC130|Camera")
	float GetCurrentFOV() const { return CurrentFOV; }

	UFUNCTION(BlueprintPure, Category = "AC130|Camera")
	UCameraComponent* GetSensorCamera() const { return SensorCamera.Get(); }

	UFUNCTION(BlueprintPure, Category = "AC130|Sensor")
	UAC130SensorComponent* GetSensorComponent() const { return SensorComponent.Get(); }

	UFUNCTION(BlueprintPure, Category = "AC130|Weapons")
	UAC130WeaponComponent* GetWeaponComponent() const { return WeaponComponent.Get(); }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> OrbitRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> SensorCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAC130SensorComponent> SensorComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UAC130WeaponComponent> WeaponComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Orbit")
	float CurrentOrbitAngleDeg = 0.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	FVector SlewOffset = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	float CurrentFOV = 38.0f;

private:
	float GetOrbitRadiusCm() const;
	float GetAltitudeCm() const;
	float GetAngularSpeedDegPerSec() const;
	float GetBankAngleDeg() const;
	float GetDefaultFOV() const;
	float GetMinFOV() const;
	float GetMaxFOV() const;
	float GetMaxSlewOffsetCm() const;

	void UpdateOrbitTransform(float DeltaTime);
};
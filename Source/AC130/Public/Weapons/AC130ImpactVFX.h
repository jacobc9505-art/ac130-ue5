#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130ImpactVFX.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMeshComponent;

/** Short-lived ground impact VFX: shockwave ring (40mm/105mm only) + dust puff. Self-destroys; hard lifespan failsafe. */
UCLASS()
class AC130_API AAC130ImpactVFX : public AActor
{
	GENERATED_BODY()

public:
	AAC130ImpactVFX();

	virtual void Tick(float DeltaTime) override;

	void InitializeImpact(EAC130WeaponType InWeaponType, float InBlastRadiusCm);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VFX")
	float ShockwaveDurationSec = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VFX")
	float DustDurationSec = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "VFX")
	float HardLifetimeSec = 4.0f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> RootScene;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ShockwaveMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DustMeshA;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> DustMeshB;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ShockwaveMat105 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ShockwaveMat40 = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> DustMat = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ShockwaveMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DustMID = nullptr;

private:
	float ElapsedSec = 0.0f;
	bool bHasShockwave = false;
	bool bInitialized = false;
};
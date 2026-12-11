#pragma once

#include "CoreMinimal.h"
#include "AC130WeaponTypes.generated.h"

UENUM(BlueprintType)
enum class EAC130WeaponType : uint8
{
	Cannon25mm UMETA(DisplayName = "25mm GAU-12"),
	Bofors40mm UMETA(DisplayName = "40mm Bofors"),
	Howitzer105mm UMETA(DisplayName = "105mm Howitzer")
};

USTRUCT(BlueprintType)
struct AC130_API FAC130WeaponSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	EAC130WeaponType WeaponType = EAC130WeaponType::Cannon25mm;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FText DisplayName = FText::FromString(TEXT("25MM GAU-12"));

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.02"))
	float FireIntervalSec = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "1"))
	int32 ClipSize = 100;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = "0.1"))
	float ReloadTimeSec = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ballistics", meta = (ClampMin = "1000.0"))
	float ProjectileSpeedCmPerSec = 110000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ballistics", meta = (ClampMin = "50.0"))
	float BlastRadiusCm = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ballistics", meta = (ClampMin = "1.0"))
	float BaseDamage = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ballistics", meta = (ClampMin = "0.0"))
	float SpreadDeg = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	bool bAutomatic = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals", meta = (ClampMin = "0.2"))
	float TracerScale = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visuals", meta = (ClampMin = "0.1"))
	float BlastDurationSec = 0.55f;
};
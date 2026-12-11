#pragma once

#include "CoreMinimal.h"
#include "Materials/MaterialInterface.h"
#include "AC130SensorTypes.generated.h"

UENUM(BlueprintType)
enum class EAC130SensorMode : uint8
{
	Daylight UMETA(DisplayName = "Daylight"),
	FLIR_WhiteHot UMETA(DisplayName = "FLIR White Hot"),
	FLIR_BlackHot UMETA(DisplayName = "FLIR Black Hot"),
	NVG UMETA(DisplayName = "NVG")
};

USTRUCT(BlueprintType)
struct AC130_API FAC130SensorProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sensor")
	EAC130SensorMode Mode = EAC130SensorMode::Daylight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sensor")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sensor")
	TObjectPtr<UMaterialInterface> PostProcessMaterial = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sensor")
	float ExposureBiasOffset = 0.0f;
};
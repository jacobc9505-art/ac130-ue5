#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "AC130OrbitConfig.generated.h"

UCLASS(BlueprintType)
class AC130_API UAC130OrbitConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "1000.0"))
	float OrbitRadiusCm = 100000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "1000.0"))
	float AltitudeCm = 100000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit")
	float AngularSpeedDegPerSec = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Orbit", meta = (ClampMin = "-89.0", ClampMax = "89.0"))
	float BankAngleDeg = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1.0", ClampMax = "170.0"))
	float DefaultFOV = 60.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1.0", ClampMax = "170.0"))
	float MinFOV = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1.0", ClampMax = "170.0"))
	float MaxFOV = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.0"))
	float MaxSlewOffsetCm = 50000.0f;
};
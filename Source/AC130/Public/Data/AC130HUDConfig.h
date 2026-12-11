#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sensors/AC130SensorTypes.h"
#include "AC130HUDConfig.generated.h"

UCLASS(BlueprintType)
class AC130_API UAC130HUDConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reticle", meta = (ClampMin = "8.0"))
	float ReticleArmLength = 44.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reticle", meta = (ClampMin = "2.0"))
	float ReticleCenterGap = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reticle", meta = (ClampMin = "1.0"))
	float ReticleLineThickness = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reticle", meta = (ClampMin = "0", ClampMax = "12"))
	int32 ReticleTickCount = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Reticle", meta = (ClampMin = "2.0"))
	float ReticleTickLength = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compass", meta = (ClampMin = "160.0"))
	float CompassWidthPx = 440.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compass", meta = (ClampMin = "30.0", ClampMax = "180.0"))
	float CompassRangeDeg = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Compass", meta = (ClampMin = "8.0"))
	float CompassTopOffsetPx = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float HUDOpacity = 0.90f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style", meta = (ClampMin = "0.5", ClampMax = "3.0"))
	float FontScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style")
	FVector2D ShadowOffsetPx = FVector2D(1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style")
	FLinearColor ShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.78f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Style")
	FLinearColor PanelBackgroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.36f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor DaylightColor = FLinearColor(0.95f, 0.97f, 0.95f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor FLIRWhiteHotColor = FLinearColor(0.96f, 0.96f, 0.96f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor FLIRBlackHotColor = FLinearColor(0.92f, 0.96f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Colors")
	FLinearColor NVGColor = FLinearColor(0.45f, 1.0f, 0.55f, 1.0f);

	UFUNCTION(BlueprintPure, Category = "AC130|HUD")
	FLinearColor GetColorForSensorMode(EAC130SensorMode Mode) const;
};
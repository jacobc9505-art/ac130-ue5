#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sensors/AC130SensorTypes.h"
#include "AC130SensorComponent.generated.h"

class UAC130SensorConfig;
class UCameraComponent;
class UMaterialInterface;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAC130OnSensorModeChanged, EAC130SensorMode, NewMode);

UCLASS(ClassGroup = (AC130), meta = (BlueprintSpawnableComponent))
class AC130_API UAC130SensorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAC130SensorComponent();

	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sensor")
	TObjectPtr<UAC130SensorConfig> SensorConfig = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sensor")
	EAC130SensorMode CurrentMode = EAC130SensorMode::Daylight;

	UPROPERTY(BlueprintAssignable, Category = "Sensor")
	FAC130OnSensorModeChanged OnSensorModeChanged;

	UFUNCTION(BlueprintCallable, Category = "AC130|Sensor")
	void SetSensorMode(EAC130SensorMode NewMode);

	UFUNCTION(BlueprintCallable, Category = "AC130|Sensor")
	void CycleSensorMode();

	UFUNCTION(BlueprintPure, Category = "AC130|Sensor")
	EAC130SensorMode GetCurrentSensorMode() const { return CurrentMode; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> ActiveBlendableMaterial = nullptr;

	bool bHasSavedExposureState = false;
	bool bSavedOverrideAutoExposureBias = false;
	float SavedAutoExposureBias = 0.0f;

	UCameraComponent* ResolveSensorCamera() const;
	void ApplyCurrentMode();
};
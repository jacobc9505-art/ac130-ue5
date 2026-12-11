#include "Sensors/AC130SensorComponent.h"
#include "Camera/CameraComponent.h"
#include "Core/AC130GunshipPawn.h"
#include "Data/AC130SensorConfig.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace AC130SensorDefaults
{
	static const TCHAR* DefaultSensorConfigPath = TEXT("/Game/AC130/Data/DA_SensorConfig_OptionA.DA_SensorConfig_OptionA");
}

UAC130SensorComponent::UAC130SensorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UAC130SensorConfig> DefaultConfigFinder(AC130SensorDefaults::DefaultSensorConfigPath);
	if (DefaultConfigFinder.Succeeded())
	{
		SensorConfig = DefaultConfigFinder.Object;
	}
}

void UAC130SensorComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!SensorConfig)
	{
		SensorConfig = LoadObject<UAC130SensorConfig>(nullptr, AC130SensorDefaults::DefaultSensorConfigPath);
	}

	ApplyCurrentMode();
}

void UAC130SensorComponent::SetSensorMode(EAC130SensorMode NewMode)
{
	if (CurrentMode == NewMode)
	{
		return;
	}

	CurrentMode = NewMode;
	ApplyCurrentMode();
	OnSensorModeChanged.Broadcast(CurrentMode);
}

void UAC130SensorComponent::CycleSensorMode()
{
	EAC130SensorMode NextMode = EAC130SensorMode::Daylight;
	switch (CurrentMode)
	{
	case EAC130SensorMode::Daylight:
		NextMode = EAC130SensorMode::FLIR_WhiteHot;
		break;
	case EAC130SensorMode::FLIR_WhiteHot:
		NextMode = EAC130SensorMode::FLIR_BlackHot;
		break;
	case EAC130SensorMode::FLIR_BlackHot:
		NextMode = EAC130SensorMode::NVG;
		break;
	case EAC130SensorMode::NVG:
	default:
		NextMode = EAC130SensorMode::Daylight;
		break;
	}

	SetSensorMode(NextMode);
}

UCameraComponent* UAC130SensorComponent::ResolveSensorCamera() const
{
	if (const AAC130GunshipPawn* GunshipPawn = Cast<AAC130GunshipPawn>(GetOwner()))
	{
		return GunshipPawn->GetSensorCamera();
	}

	return nullptr;
}

void UAC130SensorComponent::ApplyCurrentMode()
{
	UCameraComponent* Camera = ResolveSensorCamera();
	if (!Camera)
	{
		return;
	}

	// Remove previous sensor blendable cleanly
	if (ActiveBlendableMaterial)
	{
		Camera->PostProcessSettings.WeightedBlendables.Array.RemoveAll(
			[this](const FWeightedBlendable& Entry)
			{
				return Entry.Object == ActiveBlendableMaterial.Get();
			});
		ActiveBlendableMaterial = nullptr;
	}

	const FAC130SensorProfile* Profile = SensorConfig ? SensorConfig->FindProfile(CurrentMode) : nullptr;
	if (!Profile)
	{
		if (bHasSavedExposureState)
		{
			Camera->PostProcessSettings.bOverride_AutoExposureBias = bSavedOverrideAutoExposureBias;
			Camera->PostProcessSettings.AutoExposureBias = SavedAutoExposureBias;
		}
		return;
	}

	if (Profile->PostProcessMaterial)
	{
		Camera->PostProcessSettings.WeightedBlendables.Array.Add(
			FWeightedBlendable(1.0f, Profile->PostProcessMaterial.Get()));
		ActiveBlendableMaterial = Profile->PostProcessMaterial;
	}

	if (!bHasSavedExposureState)
	{
		bSavedOverrideAutoExposureBias = Camera->PostProcessSettings.bOverride_AutoExposureBias;
		SavedAutoExposureBias = Camera->PostProcessSettings.AutoExposureBias;
		bHasSavedExposureState = true;
	}

	if (!FMath::IsNearlyZero(Profile->ExposureBiasOffset))
	{
		Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
		Camera->PostProcessSettings.AutoExposureBias = SavedAutoExposureBias + Profile->ExposureBiasOffset;
	}
	else
	{
		Camera->PostProcessSettings.bOverride_AutoExposureBias = bSavedOverrideAutoExposureBias;
		Camera->PostProcessSettings.AutoExposureBias = SavedAutoExposureBias;
	}
}
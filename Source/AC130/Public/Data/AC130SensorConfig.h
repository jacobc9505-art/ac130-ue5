#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Sensors/AC130SensorTypes.h"
#include "AC130SensorConfig.generated.h"

UCLASS(BlueprintType)
class AC130_API UAC130SensorConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sensors")
	TArray<FAC130SensorProfile> Profiles;

	const FAC130SensorProfile* FindProfile(EAC130SensorMode Mode) const;
};
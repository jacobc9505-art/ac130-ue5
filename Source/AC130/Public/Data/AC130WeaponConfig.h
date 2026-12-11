#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130WeaponConfig.generated.h"

UCLASS(BlueprintType)
class AC130_API UAC130WeaponConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UAC130WeaponConfig();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapons")
	TArray<FAC130WeaponSpec> Weapons;

	const FAC130WeaponSpec* FindWeaponSpec(EAC130WeaponType Type) const;

	static FAC130WeaponSpec GetDefaultSpec(EAC130WeaponType Type);
};
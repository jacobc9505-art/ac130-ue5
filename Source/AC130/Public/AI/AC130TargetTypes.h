#pragma once

#include "CoreMinimal.h"
#include "AC130TargetTypes.generated.h"

UENUM(BlueprintType)
enum class EAC130TargetKind : uint8
{
	Vehicle        UMETA(DisplayName = "Light Vehicle"),
	ArmoredVehicle UMETA(DisplayName = "Armored Vehicle"),
	Infantry       UMETA(DisplayName = "Infantry")
};

UENUM(BlueprintType)
enum class EAC130TargetState : uint8
{
	Patrolling UMETA(DisplayName = "Patrolling"),
	Alerted    UMETA(DisplayName = "Alerted"),
	Destroyed  UMETA(DisplayName = "Destroyed")
};
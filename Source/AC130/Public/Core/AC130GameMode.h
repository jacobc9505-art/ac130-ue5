#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AC130GameMode.generated.h"

UCLASS()
class AC130_API AAC130GameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAC130GameMode();

protected:
	virtual void BeginPlay() override;
};
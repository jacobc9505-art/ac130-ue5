#include "Core/AC130GameMode.h"
#include "AI/AC130TargetManager.h"
#include "Core/AC130GunshipPawn.h"
#include "Core/AC130PlayerController.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HUD/AC130HUD.h"

AAC130GameMode::AAC130GameMode()
{
	DefaultPawnClass = AAC130GunshipPawn::StaticClass();
	PlayerControllerClass = AAC130PlayerController::StaticClass();
	HUDClass = AAC130HUD::StaticClass();
}

void AAC130GameMode::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		if (!UGameplayStatics::GetActorOfClass(World, AAC130TargetManager::StaticClass()))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<AAC130TargetManager>(AAC130TargetManager::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
		}
	}
}
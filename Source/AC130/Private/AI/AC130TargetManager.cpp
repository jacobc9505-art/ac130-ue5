#include "AI/AC130TargetManager.h"
#include "AI/AC130GroundTarget.h"
#include "Core/AC130GunshipPawn.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Weapons/AC130WeaponComponent.h"

AAC130TargetManager::AAC130TargetManager()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAC130TargetManager::BeginPlay()
{
	Super::BeginPlay();

	SpawnTestRangeScenario();
	BindGunshipWeaponImpacts();
}

void AAC130TargetManager::SpawnTestRangeScenario()
{
	// 1. Stationary Armored HVT near the open center pad (easy to engage & verify)
	SpawnGroundTarget(EAC130TargetKind::ArmoredVehicle, FVector(0.0f, 0.0f, 0.0f), {}, true);

	// 2. Three patrolling vehicles looping perimeter routes clear of compound buildings (120m-180m)
	const TArray<FVector> PerimeterLoopA = {
		FVector(-13000.0f, -13000.0f, 0.0f),
		FVector( 13000.0f, -13000.0f, 0.0f),
		FVector( 13000.0f,  13000.0f, 0.0f),
		FVector(-13000.0f,  13000.0f, 0.0f)
	};
	SpawnGroundTarget(EAC130TargetKind::Vehicle, PerimeterLoopA[0], PerimeterLoopA);

	const TArray<FVector> PerimeterLoopB = {
		FVector( 17500.0f,  17500.0f, 0.0f),
		FVector(-17500.0f,  17500.0f, 0.0f),
		FVector(-17500.0f, -17500.0f, 0.0f),
		FVector( 17500.0f, -17500.0f, 0.0f)
	};
	SpawnGroundTarget(EAC130TargetKind::ArmoredVehicle, PerimeterLoopB[0], PerimeterLoopB);

	const TArray<FVector> PerimeterLoopC = {
		FVector(-15000.0f, 11500.0f, 0.0f),
		FVector( 15000.0f, 11500.0f, 0.0f),
		FVector( 15000.0f, 15500.0f, 0.0f),
		FVector(-15000.0f, 15500.0f, 0.0f)
	};
	SpawnGroundTarget(EAC130TargetKind::Vehicle, PerimeterLoopC[0], PerimeterLoopC);

	// 3. Two infantry patrol groups (3 units each) patrolling open compound lanes
	for (int32 i = 0; i < 3; ++i)
	{
		const float OffsetX = static_cast<float>(i - 1) * 450.0f;
		const TArray<FVector> SouthLane = {
			FVector(-5500.0f + OffsetX, -9500.0f, 0.0f),
			FVector( 5500.0f + OffsetX, -9500.0f, 0.0f)
		};
		SpawnGroundTarget(EAC130TargetKind::Infantry, FVector(OffsetX, -9500.0f, 0.0f), SouthLane);
	}

	for (int32 i = 0; i < 3; ++i)
	{
		const float OffsetY = static_cast<float>(i - 1) * 450.0f;
		const TArray<FVector> WestLane = {
			FVector(-9500.0f, -5000.0f + OffsetY, 0.0f),
			FVector(-9500.0f,  5000.0f + OffsetY, 0.0f)
		};
		SpawnGroundTarget(EAC130TargetKind::Infantry, FVector(-9500.0f, OffsetY, 0.0f), WestLane);
	}
}

AAC130GroundTarget* AAC130TargetManager::SpawnGroundTarget(EAC130TargetKind Kind, const FVector& SpawnLoc, const TArray<FVector>& Waypoints, bool bHighValueTarget)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAC130GroundTarget* Target = World->SpawnActor<AAC130GroundTarget>(AAC130GroundTarget::StaticClass(), SpawnLoc, FRotator::ZeroRotator, SpawnParams);
	if (!Target)
	{
		return nullptr;
	}

	Target->ConfigureTarget(Kind, Waypoints, bHighValueTarget);
	Target->OnTargetDamaged.AddDynamic(this, &AAC130TargetManager::HandleTargetDamaged);
	Target->OnTargetDestroyed.AddDynamic(this, &AAC130TargetManager::HandleTargetDestroyed);

	ManagedTargets.Add(Target);
	return Target;
}

void AAC130TargetManager::BindGunshipWeaponImpacts()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (AAC130GunshipPawn* Gunship = Cast<AAC130GunshipPawn>(UGameplayStatics::GetActorOfClass(World, AAC130GunshipPawn::StaticClass())))
	{
		if (UAC130WeaponComponent* WeaponComp = Gunship->FindComponentByClass<UAC130WeaponComponent>())
		{
			WeaponComp->OnWeaponImpact.AddDynamic(this, &AAC130TargetManager::HandleWeaponImpact);
		}
	}
}

int32 AAC130TargetManager::GetTotalTargetCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AAC130GroundTarget>& Target : ManagedTargets)
	{
		if (IsValid(Target))
		{
			++Count;
		}
	}
	return Count;
}

int32 AAC130TargetManager::GetAliveTargetCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AAC130GroundTarget>& Target : ManagedTargets)
	{
		if (IsValid(Target) && Target->IsAlive())
		{
			++Count;
		}
	}
	return Count;
}

int32 AAC130TargetManager::GetDestroyedTargetCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AAC130GroundTarget>& Target : ManagedTargets)
	{
		if (IsValid(Target) && !Target->IsAlive())
		{
			++Count;
		}
	}
	return Count;
}

FVector AAC130TargetManager::GetFirstAliveTargetLocation() const
{
	for (const TObjectPtr<AAC130GroundTarget>& Target : ManagedTargets)
	{
		if (IsValid(Target) && Target->IsAlive())
		{
			return Target->GetActorLocation();
		}
	}
	return FVector::ZeroVector;
}

void AAC130TargetManager::HandleTargetDamaged(AAC130GroundTarget* Target, float DamageApplied, bool bWasKilled)
{
	if (const UWorld* World = GetWorld())
	{
		const float Now = World->GetTimeSeconds();
		LastHitWorldTime = Now;
		if (bWasKilled)
		{
			LastKillWorldTime = Now;
		}
	}
}

void AAC130TargetManager::HandleTargetDestroyed(AAC130GroundTarget* Target, EAC130TargetKind TargetKind, FVector DestroyedLocation)
{
	if (const UWorld* World = GetWorld())
	{
		LastKillWorldTime = World->GetTimeSeconds();
	}
}

void AAC130TargetManager::HandleWeaponImpact(EAC130WeaponType WeaponType, FVector ImpactLocation, float BlastRadiusCm, AActor* HitActor)
{
	const float AlertRadiusCm = FMath::Max(4500.0f, BlastRadiusCm * 3.0f);
	for (const TObjectPtr<AAC130GroundTarget>& Target : ManagedTargets)
	{
		if (IsValid(Target) && Target->IsAlive())
		{
			Target->NotifyNearbyImpact(ImpactLocation, AlertRadiusCm);
		}
	}
}
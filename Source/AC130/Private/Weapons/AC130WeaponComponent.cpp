#include "Weapons/AC130WeaponComponent.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Core/AC130GunshipPawn.h"
#include "Data/AC130WeaponConfig.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Weapons/AC130Projectile.h"

UAC130WeaponComponent::UAC130WeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	ProjectileClass = AAC130Projectile::StaticClass();
}

void UAC130WeaponComponent::BeginPlay()
{
	Super::BeginPlay();

	EnsureStatesInitialized();
}

void UAC130WeaponComponent::EnsureStatesInitialized()
{
	if (bStatesInitialized)
	{
		return;
	}

	const EAC130WeaponType AllTypes[] = {
		EAC130WeaponType::Cannon25mm,
		EAC130WeaponType::Bofors40mm,
		EAC130WeaponType::Howitzer105mm
	};

	for (EAC130WeaponType Type : AllTypes)
	{
		const FAC130WeaponSpec Spec = ResolveWeaponSpec(Type);
		FWeaponRuntimeState State;
		State.CurrentAmmo = Spec.ClipSize;
		WeaponStates.Add(Type, State);
	}

	bStatesInitialized = true;
}

void UAC130WeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	EnsureStatesInitialized();

	for (TPair<EAC130WeaponType, FWeaponRuntimeState>& Pair : WeaponStates)
	{
		FWeaponRuntimeState& State = Pair.Value;
		if (State.FireCooldownRemaining > 0.0f)
		{
			State.FireCooldownRemaining = FMath::Max(0.0f, State.FireCooldownRemaining - DeltaTime);
		}

		if (State.bIsReloading)
		{
			State.ReloadTimeRemaining -= DeltaTime;
			if (State.ReloadTimeRemaining <= 0.0f)
			{
				const FAC130WeaponSpec Spec = ResolveWeaponSpec(Pair.Key);
				State.CurrentAmmo = Spec.ClipSize;
				State.bIsReloading = false;
				State.ReloadTimeRemaining = 0.0f;
			}
		}
	}

	if (bIsFiring)
	{
		const FAC130WeaponSpec CurrentSpec = ResolveWeaponSpec(CurrentWeapon);
		if (CurrentSpec.bAutomatic)
		{
			FireSingleShot();
		}
	}
}

void UAC130WeaponComponent::SelectWeapon(EAC130WeaponType NewWeapon)
{
	EnsureStatesInitialized();

	if (CurrentWeapon == NewWeapon)
	{
		return;
	}

	CurrentWeapon = NewWeapon;
	bIsFiring = false;
	OnWeaponChanged.Broadcast(CurrentWeapon);
}

void UAC130WeaponComponent::CycleWeapon()
{
	EAC130WeaponType NextWeapon = EAC130WeaponType::Cannon25mm;
	switch (CurrentWeapon)
	{
	case EAC130WeaponType::Cannon25mm:
		NextWeapon = EAC130WeaponType::Bofors40mm;
		break;
	case EAC130WeaponType::Bofors40mm:
		NextWeapon = EAC130WeaponType::Howitzer105mm;
		break;
	case EAC130WeaponType::Howitzer105mm:
	default:
		NextWeapon = EAC130WeaponType::Cannon25mm;
		break;
	}

	SelectWeapon(NextWeapon);
}

void UAC130WeaponComponent::StartFire()
{
	EnsureStatesInitialized();
	bIsFiring = true;
	FireSingleShot();
}

void UAC130WeaponComponent::StopFire()
{
	bIsFiring = false;
}

bool UAC130WeaponComponent::FireSingleShot()
{
	EnsureStatesInitialized();

	FWeaponRuntimeState* State = WeaponStates.Find(CurrentWeapon);
	if (!State || State->bIsReloading || State->FireCooldownRemaining > 0.0f)
	{
		return false;
	}

	if (State->CurrentAmmo <= 0)
	{
		Reload();
		return false;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	FVector SpawnLocation = FVector::ZeroVector;
	FVector TargetLocation = FVector::ZeroVector;
	if (!ResolveAimOriginAndTarget(SpawnLocation, TargetLocation))
	{
		return false;
	}

	const FAC130WeaponSpec Spec = ResolveWeaponSpec(CurrentWeapon);
	const float SpeedCm = FMath::Max(1000.0f, Spec.ProjectileSpeedCmPerSec);
	const float DistanceCm = FVector::Dist(SpawnLocation, TargetLocation);
	const float ExpectedTofSec = FMath::Max(0.05f, DistanceCm / SpeedCm);

	// Exact ballistic launch velocity so P(ExpectedTofSec) == TargetLocation under gravity
	constexpr float GravityCmPerSecSq = 980.0f;
	FVector InitialVelocity = (TargetLocation - SpawnLocation) / ExpectedTofSec
		+ FVector(0.0f, 0.0f, 0.5f * GravityCmPerSecSq * ExpectedTofSec);

	if (Spec.SpreadDeg > 0.0f)
	{
		const float LaunchSpeed = InitialVelocity.Size();
		const FVector SpreadDir = FMath::VRandCone(InitialVelocity.GetSafeNormal(), FMath::DegreesToRadians(Spec.SpreadDeg));
		InitialVelocity = SpreadDir * LaunchSpeed;
	}

	UClass* ClassToSpawn = ProjectileClass ? ProjectileClass.Get() : AAC130Projectile::StaticClass();
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.Instigator = Cast<APawn>(GetOwner());
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AAC130Projectile* Projectile = World->SpawnActor<AAC130Projectile>(ClassToSpawn, SpawnLocation, InitialVelocity.Rotation(), SpawnParams);
	if (!Projectile)
	{
		return false;
	}

	Projectile->OnProjectileImpact.AddDynamic(this, &UAC130WeaponComponent::HandleProjectileImpact);
	Projectile->InitializeProjectile(Spec, InitialVelocity, TargetLocation, ExpectedTofSec);

	State->CurrentAmmo = FMath::Max(0, State->CurrentAmmo - 1);
	State->FireCooldownRemaining = Spec.FireIntervalSec;

	OnWeaponFired.Broadcast(CurrentWeapon, SpawnLocation, TargetLocation);

	if (State->CurrentAmmo <= 0)
	{
		Reload();
	}

	return true;
}

void UAC130WeaponComponent::Reload()
{
	EnsureStatesInitialized();

	FWeaponRuntimeState* State = WeaponStates.Find(CurrentWeapon);
	if (!State || State->bIsReloading)
	{
		return;
	}

	const FAC130WeaponSpec Spec = ResolveWeaponSpec(CurrentWeapon);
	if (State->CurrentAmmo >= Spec.ClipSize)
	{
		return;
	}

	State->bIsReloading = true;
	State->ReloadTimeRemaining = Spec.ReloadTimeSec;
}

FAC130WeaponSpec UAC130WeaponComponent::GetCurrentWeaponSpec() const
{
	return ResolveWeaponSpec(CurrentWeapon);
}

int32 UAC130WeaponComponent::GetCurrentAmmo() const
{
	if (const FWeaponRuntimeState* State = WeaponStates.Find(CurrentWeapon))
	{
		return State->CurrentAmmo;
	}

	return ResolveWeaponSpec(CurrentWeapon).ClipSize;
}

int32 UAC130WeaponComponent::GetCurrentClipSize() const
{
	return ResolveWeaponSpec(CurrentWeapon).ClipSize;
}

bool UAC130WeaponComponent::IsReloading() const
{
	if (const FWeaponRuntimeState* State = WeaponStates.Find(CurrentWeapon))
	{
		return State->bIsReloading;
	}

	return false;
}

float UAC130WeaponComponent::GetReloadTimeRemaining() const
{
	if (const FWeaponRuntimeState* State = WeaponStates.Find(CurrentWeapon))
	{
		return State->ReloadTimeRemaining;
	}

	return 0.0f;
}

float UAC130WeaponComponent::GetEstimatedTimeOfFlight(float SlantRangeMeters) const
{
	if (SlantRangeMeters <= 0.0f)
	{
		return 0.0f;
	}

	const FAC130WeaponSpec Spec = ResolveWeaponSpec(CurrentWeapon);
	const float SpeedMetersPerSec = FMath::Max(10.0f, Spec.ProjectileSpeedCmPerSec * 0.01f);
	return SlantRangeMeters / SpeedMetersPerSec;
}

FAC130WeaponSpec UAC130WeaponComponent::ResolveWeaponSpec(EAC130WeaponType Type) const
{
	if (WeaponConfig)
	{
		if (const FAC130WeaponSpec* Found = WeaponConfig->FindWeaponSpec(Type))
		{
			return *Found;
		}
	}

	return UAC130WeaponConfig::GetDefaultSpec(Type);
}

bool UAC130WeaponComponent::ResolveAimOriginAndTarget(FVector& OutSpawnLocation, FVector& OutTargetLocation) const
{
	const AAC130GunshipPawn* GunshipPawn = Cast<AAC130GunshipPawn>(GetOwner());
	if (!GunshipPawn)
	{
		return false;
	}

	const UCameraComponent* Camera = GunshipPawn->GetSensorCamera();
	if (!Camera)
	{
		return false;
	}

	const FVector CamLoc = Camera->GetComponentLocation();
	const FVector CamForward = Camera->GetForwardVector();

	// Spawn 50m downrange along aim ray (and 3m below sensor pod) so tracers stay clear of camera near plane
	OutSpawnLocation = CamLoc + CamForward * 5000.0f - FVector(0.0f, 0.0f, 300.0f);

	const FVector TraceEnd = CamLoc + CamForward * AimTraceRangeCm;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AC130WeaponAimTrace), true);
		QueryParams.AddIgnoredActor(GunshipPawn);

		bool bHit = World->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_Visibility, QueryParams);
		if (!bHit)
		{
			FCollisionObjectQueryParams ObjParams;
			ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
			ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			bHit = World->LineTraceSingleByObjectType(Hit, CamLoc, TraceEnd, ObjParams, QueryParams);
		}

		if (bHit)
		{
			OutTargetLocation = Hit.ImpactPoint;
			return true;
		}
	}

	// Ground-plane ray intersection fallback if no collision hit
	if (CamForward.Z < -0.01f)
	{
		const float GroundZ = GunshipPawn->OrbitCenter.Z;
		const float RayT = (GroundZ - CamLoc.Z) / CamForward.Z;
		if (RayT > 0.0f)
		{
			OutTargetLocation = CamLoc + CamForward * FMath::Clamp(RayT, 100.0f, AimTraceRangeCm);
			return true;
		}
	}

	OutTargetLocation = GunshipPawn->GetTargetWorldLocation();
	return true;
}

void UAC130WeaponComponent::HandleProjectileImpact(EAC130WeaponType WeaponType, FVector ImpactLocation, float BlastRadiusCm, AActor* HitActor)
{
	OnWeaponImpact.Broadcast(WeaponType, ImpactLocation, BlastRadiusCm, HitActor);
}
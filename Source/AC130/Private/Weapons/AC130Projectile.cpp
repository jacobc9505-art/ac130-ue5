#include "Weapons/AC130Projectile.h"
#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/AC130ImpactVFX.h"

// Frame-stall guard: VFX clocks advance by at most 1/30s per tick, so a hitch slows an effect instead of skipping it.
static constexpr float AC130MaxVfxDeltaSec = 1.0f / 30.0f;

#define AC130_VFX_MI(Name) TEXT("/Game/AC130/Materials/VFX/Instances/" Name "." Name)

AAC130Projectile::AAC130Projectile()
{
	PrimaryActorTick.bCanEverTick = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	TracerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TracerMesh"));
	TracerMesh->SetupAttachment(RootScene);
	TracerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TracerMesh->SetCastShadow(false);
	TracerMesh->SetBoundsScale(4.0f);
	TracerMesh->SetRenderCustomDepth(true);
	TracerMesh->SetCustomDepthStencilValue(1);
	TracerMesh->SetVisibility(false, false);
	// Cylinder local -Z -> actor +X (travel direction); cylinder V runs 0 (top, +Z) -> 1 (bottom, -Z) = nose
	TracerMesh->SetRelativeRotation(FRotationMatrix::MakeFromZX(FVector(-1.0f, 0.0f, 0.0f), FVector(0.0f, 0.0f, 1.0f)).Rotator());

	BlastMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlastMesh"));
	BlastMesh->SetupAttachment(RootScene);
	BlastMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BlastMesh->SetCastShadow(false);
	BlastMesh->SetBoundsScale(4.0f);
	BlastMesh->SetRenderCustomDepth(true);
	BlastMesh->SetCustomDepthStencilValue(1);
	BlastMesh->SetVisibility(false, false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderFinder.Succeeded()) { TracerMesh->SetStaticMesh(CylinderFinder.Object); }

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded()) { BlastMesh->SetStaticMesh(SphereFinder.Object); }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMatFinder.Succeeded()) { BaseVisualMaterial = BasicMatFinder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Tracer25Finder(AC130_VFX_MI("MI_VFX_Tracer_25mm"));
	if (Tracer25Finder.Succeeded()) { TracerMat25 = Tracer25Finder.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Tracer40Finder(AC130_VFX_MI("MI_VFX_Tracer_40mm"));
	if (Tracer40Finder.Succeeded()) { TracerMat40 = Tracer40Finder.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Tracer105Finder(AC130_VFX_MI("MI_VFX_Tracer_105mm"));
	if (Tracer105Finder.Succeeded()) { TracerMat105 = Tracer105Finder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Explosion25Finder(AC130_VFX_MI("MI_VFX_Explosion_25mm"));
	if (Explosion25Finder.Succeeded()) { ExplosionMat25 = Explosion25Finder.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Explosion40Finder(AC130_VFX_MI("MI_VFX_Explosion_40mm"));
	if (Explosion40Finder.Succeeded()) { ExplosionMat40 = Explosion40Finder.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Explosion105Finder(AC130_VFX_MI("MI_VFX_Explosion_105mm"));
	if (Explosion105Finder.Succeeded()) { ExplosionMat105 = Explosion105Finder.Object; }
}

UMaterialInterface* AAC130Projectile::GetTracerMaterialFor(EAC130WeaponType Type) const
{
	switch (Type)
	{
	case EAC130WeaponType::Howitzer105mm: return TracerMat105;
	case EAC130WeaponType::Bofors40mm:    return TracerMat40;
	default:                              return TracerMat25;
	}
}

UMaterialInterface* AAC130Projectile::GetExplosionMaterialFor(EAC130WeaponType Type) const
{
	switch (Type)
	{
	case EAC130WeaponType::Howitzer105mm: return ExplosionMat105;
	case EAC130WeaponType::Bofors40mm:    return ExplosionMat40;
	default:                              return ExplosionMat25;
	}
}

void AAC130Projectile::InitializeProjectile(const FAC130WeaponSpec& InSpec, const FVector& InInitialVelocity, const FVector& InTargetLocation, float InExpectedFlightTimeSec)
{
	WeaponType = InSpec.WeaponType;
	BlastRadiusCm = InSpec.BlastRadiusCm;
	BaseDamage = InSpec.BaseDamage;
	BlastDurationSec = FMath::Max(0.40f, InSpec.BlastDurationSec);
	TracerScale = FMath::Max(1.0f, InSpec.TracerScale);
	Velocity = InInitialVelocity;
	SpawnOrigin = GetActorLocation();
	TargetImpactLocation = InTargetLocation;
	ExpectedFlightTimeSec = FMath::Max(0.05f, InExpectedFlightTimeSec);
	bHasImpacted = false;
	bTracerVisible = false;
	FlightElapsedSec = 0.0f;
	TracerVisibleElapsedSec = 0.0f;
	ImpactElapsedSec = 0.0f;
	VfxFlightElapsedSec = 0.0f;
	VfxTravelDistCm = 0.0f;

	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}

	if (TracerMesh)
	{
		// Same streak size as before (15m-26m long x 1.5m-3.2m wide); cylinder is 100cm tall/wide, length on local Z
		const float LengthScale = FMath::Clamp(TracerScale * 10.0f, 15.0f, 26.0f);
		const float WidthScale = FMath::Clamp(TracerScale, 1.5f, 3.2f);
		FullTracerScale = FVector(WidthScale, WidthScale, LengthScale);
		TracerMesh->SetRelativeScale3D(FullTracerScale * 0.25f);
		TracerMesh->SetVisibility(false, false);

		UMaterialInterface* TracerParent = GetTracerMaterialFor(WeaponType);
		if (!TracerParent)
		{
			UE_LOG(LogTemp, Warning, TEXT("AC130_VFX_MISSING: tracer material for Weapon=%d, using BasicShapeMaterial"), static_cast<int32>(WeaponType));
			TracerParent = BaseVisualMaterial;
		}
		if (TracerParent)
		{
			TracerMID = UMaterialInstanceDynamic::Create(TracerParent, this);
			TracerMesh->SetMaterial(0, TracerMID);
		}
		TracerMesh->SetRenderCustomDepth(true);
		TracerMesh->SetCustomDepthStencilValue(1);
	}
}

void AAC130Projectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bHasImpacted)
	{
		UpdateBlastFlash(DeltaTime);
		return;
	}

	FlightElapsedSec += DeltaTime;
	if (FlightElapsedSec >= MaxFlightLifetimeSec)
	{
		Destroy();
		return;
	}

	const FVector OldLocation = GetActorLocation();
	Velocity.Z -= GravityCmPerSecSq * DeltaTime;
	const FVector NewLocation = OldLocation + Velocity * DeltaTime;

	if (TracerMesh)
	{
		// Tracer reveal (timer, distance, ramp) runs on the stall-guarded VFX clock; flight/ballistics above stay on real time
		const float VfxDelta = FMath::Min(DeltaTime, AC130MaxVfxDeltaSec);
		VfxFlightElapsedSec += VfxDelta;
		VfxTravelDistCm += FVector::Dist(OldLocation, NewLocation) * ((DeltaTime > KINDA_SMALL_NUMBER) ? FMath::Min(1.0f, VfxDelta / DeltaTime) : 1.0f);

		if (!bTracerVisible)
		{
			if (VfxFlightElapsedSec >= TracerRevealDelaySec || VfxTravelDistCm >= TracerRevealTravelCm)
			{
				bTracerVisible = true;
				TracerVisibleElapsedSec = 0.0f;
				TracerMesh->SetVisibility(true, false);
			}
		}

		if (bTracerVisible)
		{
			TracerVisibleElapsedSec += VfxDelta;
			const float RampAlpha = FMath::Clamp(TracerVisibleElapsedSec / 0.06f, 0.0f, 1.0f);
			TracerMesh->SetRelativeScale3D(FullTracerScale * FMath::Lerp(0.25f, 1.0f, RampAlpha));
		}
	}

	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AC130ProjectileTrace), true);
		QueryParams.AddIgnoredActor(this);
		if (AActor* OwnerActor = GetOwner())
		{
			QueryParams.AddIgnoredActor(OwnerActor);
		}

		bool bHit = World->LineTraceSingleByChannel(Hit, OldLocation, NewLocation, ECC_Visibility, QueryParams);
		if (!bHit)
		{
			FCollisionObjectQueryParams ObjParams;
			ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
			ObjParams.AddObjectTypesToQuery(ECC_WorldDynamic);
			bHit = World->LineTraceSingleByObjectType(Hit, OldLocation, NewLocation, ObjParams, QueryParams);
		}

		if (bHit)
		{
			HandleImpact(Hit.ImpactPoint, Hit.GetActor());
			return;
		}
	}

	// Fallback ground-plane check so shells never tunnel past terrain even if a graybox mesh lacks collision
	const float GroundZ = FMath::Min(0.0f, TargetImpactLocation.Z);
	if (NewLocation.Z <= TargetImpactLocation.Z || NewLocation.Z <= GroundZ)
	{
		const float PlaneZ = (NewLocation.Z <= TargetImpactLocation.Z) ? TargetImpactLocation.Z : GroundZ;
		const float Denom = OldLocation.Z - NewLocation.Z;
		const float Alpha = (FMath::Abs(Denom) > KINDA_SMALL_NUMBER) ? FMath::Clamp((OldLocation.Z - PlaneZ) / Denom, 0.0f, 1.0f) : 1.0f;
		const FVector CrossPoint = FMath::Lerp(OldLocation, NewLocation, Alpha);
		HandleImpact(CrossPoint, nullptr);
		return;
	}

	SetActorLocation(NewLocation);
	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}
}

void AAC130Projectile::HandleImpact(const FVector& ImpactPoint, AActor* HitActor)
{
	bHasImpacted = true;
	ImpactElapsedSec = 0.0f;
	Velocity = FVector::ZeroVector;
	// Hard failsafe: projectile never outlives its bloom by more than 1s
	SetLifeSpan(BlastDurationSec + 1.0f);

	UE_LOG(LogTemp, Display, TEXT("AC130_IMPACT: Weapon=%d Loc=(%.0f,%.0f,%.0f) TOF=%.2fs"),
		static_cast<int32>(WeaponType), ImpactPoint.X, ImpactPoint.Y, ImpactPoint.Z, FlightElapsedSec);

	// Raise bloom center slightly so dome reads cleanly above terrain
	const FVector BloomCenter = ImpactPoint + FVector(0.0f, 0.0f, BlastRadiusCm * 0.20f);
	SetActorLocation(BloomCenter);
	SetActorRotation(FRotator::ZeroRotator);

	TArray<AActor*> IgnoredActors;
	if (AActor* OwnerActor = GetOwner())
	{
		IgnoredActors.Add(OwnerActor);
	}

	UGameplayStatics::ApplyRadialDamage(
		this,
		BaseDamage,
		ImpactPoint + FVector(0.0f, 0.0f, 80.0f),
		BlastRadiusCm,
		nullptr,
		IgnoredActors,
		this,
		GetInstigatorController(),
		false,
		ECC_Visibility);

	OnProjectileImpact.Broadcast(WeaponType, ImpactPoint, BlastRadiusCm, HitActor);

	if (TracerMesh)
	{
		TracerMesh->SetVisibility(false, false);
	}

	if (BlastMesh)
	{
		UMaterialInterface* ExplosionParent = GetExplosionMaterialFor(WeaponType);
		if (!ExplosionParent)
		{
			UE_LOG(LogTemp, Warning, TEXT("AC130_VFX_MISSING: explosion material for Weapon=%d, using BasicShapeMaterial"), static_cast<int32>(WeaponType));
			ExplosionParent = BaseVisualMaterial;
		}
		if (ExplosionParent)
		{
			ExplosionMID = UMaterialInstanceDynamic::Create(ExplosionParent, this);
			ExplosionMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
			BlastMesh->SetMaterial(0, ExplosionMID);
		}

		// Sphere mesh radius is 50cm -> scale = BlastRadiusCm / 50.0f (25mm: 5.0+, 40mm: 12.0, 105mm: 36.0)
		const float PeakScale = FMath::Max(5.0f, BlastRadiusCm / 50.0f);
		BlastMesh->SetRelativeScale3D(FVector(PeakScale * 0.35f));
		BlastMesh->SetRenderCustomDepth(true);
		BlastMesh->SetCustomDepthStencilValue(1);
		BlastMesh->SetVisibility(true, false);
	}

	// Ground shockwave (40mm/105mm) + dust puff live on their own short-lived actor
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters VfxParams;
		VfxParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AAC130ImpactVFX* ImpactVfx = World->SpawnActor<AAC130ImpactVFX>(AAC130ImpactVFX::StaticClass(), ImpactPoint, FRotator::ZeroRotator, VfxParams))
		{
			ImpactVfx->InitializeImpact(WeaponType, BlastRadiusCm, BlastDurationSec);
		}
	}
}

void AAC130Projectile::UpdateBlastFlash(float DeltaTime)
{
	// Stall-guarded bloom clock (Progress + scale envelope). The SetLifeSpan failsafe stays on real time.
	ImpactElapsedSec += FMath::Min(DeltaTime, AC130MaxVfxDeltaSec);
	if (ImpactElapsedSec >= BlastDurationSec)
	{
		Destroy();
		return;
	}

	if (ExplosionMID)
	{
		ExplosionMID->SetScalarParameterValue(TEXT("Progress"), FMath::Clamp(ImpactElapsedSec / BlastDurationSec, 0.0f, 1.0f));
	}

	if (BlastMesh)
	{
		// Rapid expand over 0.15s, hold bright peak for 0.60s (scaled proportionally if BlastDurationSec < 1.55s), shrink out over remainder
		const float ExpandTime = FMath::Min(0.15f, BlastDurationSec * 0.15f);
		const float HoldTime = FMath::Min(0.60f, BlastDurationSec * 0.40f);
		const float PeakScale = FMath::Max(5.0f, BlastRadiusCm / 50.0f);

		float ScaleFactor = 1.0f;
		if (ImpactElapsedSec < ExpandTime)
		{
			ScaleFactor = FMath::Lerp(0.35f, 1.0f, ImpactElapsedSec / FMath::Max(0.01f, ExpandTime));
		}
		else if (ImpactElapsedSec < (ExpandTime + HoldTime))
		{
			ScaleFactor = 1.0f;
		}
		else
		{
			const float ShrinkDuration = FMath::Max(0.05f, BlastDurationSec - ExpandTime - HoldTime);
			const float ShrinkAlpha = FMath::Clamp((ImpactElapsedSec - ExpandTime - HoldTime) / ShrinkDuration, 0.0f, 1.0f);
			ScaleFactor = FMath::Lerp(1.0f, 0.08f, ShrinkAlpha);
		}

		BlastMesh->SetRelativeScale3D(FVector(PeakScale * ScaleFactor));
	}
}
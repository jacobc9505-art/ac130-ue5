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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMeshFinder.Succeeded())
	{
		TracerMesh->SetStaticMesh(SphereMeshFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMatFinder.Succeeded())
	{
		BaseVisualMaterial = BasicMatFinder.Object;
		TracerMesh->SetMaterial(0, BaseVisualMaterial);
	}
}

void AAC130Projectile::ApplyBrightVisualMaterial(const FLinearColor& BrightColor)
{
	if (!TracerMesh)
	{
		return;
	}

	if (!BaseVisualMaterial)
	{
		BaseVisualMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	if (BaseVisualMaterial && !DynamicVisualMaterial)
	{
		DynamicVisualMaterial = UMaterialInstanceDynamic::Create(BaseVisualMaterial, this);
		if (DynamicVisualMaterial)
		{
			TracerMesh->SetMaterial(0, DynamicVisualMaterial);
		}
	}

	if (DynamicVisualMaterial)
	{
		DynamicVisualMaterial->SetVectorParameterValue(TEXT("Color"), BrightColor);
	}

	TracerMesh->SetRenderCustomDepth(true);
	TracerMesh->SetCustomDepthStencilValue(1);
	TracerMesh->MarkRenderStateDirty();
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

	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}

	if (TracerMesh)
	{
		// 100cm-diameter sphere scaled to an unmistakably visible 18m-25m x 1.8m-3.2m tracer streak at 1414m
		const float LengthScale = FMath::Clamp(TracerScale * 10.0f, 15.0f, 26.0f);
		const float WidthScale = FMath::Clamp(TracerScale, 1.5f, 3.2f);
		FullTracerScale = FVector(LengthScale, WidthScale, WidthScale);
		TracerMesh->SetRelativeScale3D(FullTracerScale * 0.25f);
		TracerMesh->SetVisibility(false, false);
		ApplyBrightVisualMaterial(FLinearColor(18.0f, 11.0f, 2.5f, 1.0f));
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
		if (!bTracerVisible)
		{
			const float TravelDistCm = FVector::Dist(SpawnOrigin, NewLocation);
			if (FlightElapsedSec >= TracerRevealDelaySec || TravelDistCm >= TracerRevealTravelCm)
			{
				bTracerVisible = true;
				TracerVisibleElapsedSec = 0.0f;
				TracerMesh->SetVisibility(true, false);
			}
		}

		if (bTracerVisible)
		{
			TracerVisibleElapsedSec += DeltaTime;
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
	bTracerVisible = true;
	ImpactElapsedSec = 0.0f;
	Velocity = FVector::ZeroVector;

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
		// Sphere mesh radius is 50cm -> scale = BlastRadiusCm / 50.0f (25mm: 5.0+, 40mm: 12.0, 105mm: 36.0)
		const float PeakScale = FMath::Max(5.0f, BlastRadiusCm / 50.0f);
		TracerMesh->SetVisibility(true, false);
		TracerMesh->SetRelativeScale3D(FVector(PeakScale * 0.35f));
		ApplyBrightVisualMaterial(FLinearColor(30.0f, 18.0f, 6.0f, 1.0f));
	}
}

void AAC130Projectile::UpdateBlastFlash(float DeltaTime)
{
	ImpactElapsedSec += DeltaTime;
	if (ImpactElapsedSec >= BlastDurationSec)
	{
		Destroy();
		return;
	}

	if (TracerMesh)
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

		TracerMesh->SetRelativeScale3D(FVector(PeakScale * ScaleFactor));
	}
}
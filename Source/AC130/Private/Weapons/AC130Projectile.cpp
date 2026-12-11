#include "Weapons/AC130Projectile.h"
#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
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
	TracerMesh->SetRenderCustomDepth(true);
	TracerMesh->SetCustomDepthStencilValue(1);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMeshFinder.Succeeded())
	{
		TracerMesh->SetStaticMesh(SphereMeshFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> EmissiveMatFinder(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	if (EmissiveMatFinder.Succeeded())
	{
		TracerMesh->SetMaterial(0, EmissiveMatFinder.Object);
	}
}

void AAC130Projectile::InitializeProjectile(const FAC130WeaponSpec& InSpec, const FVector& InInitialVelocity)
{
	WeaponType = InSpec.WeaponType;
	BlastRadiusCm = InSpec.BlastRadiusCm;
	BaseDamage = InSpec.BaseDamage;
	BlastDurationSec = FMath::Max(0.15f, InSpec.BlastDurationSec);
	TracerScale = FMath::Max(0.5f, InSpec.TracerScale);
	Velocity = InInitialVelocity;
	bHasImpacted = false;
	FlightElapsedSec = 0.0f;
	ImpactElapsedSec = 0.0f;

	if (!Velocity.IsNearlyZero())
	{
		SetActorRotation(Velocity.Rotation());
	}

	if (TracerMesh)
	{
		// Elongated tracer bolt along forward X axis
		TracerMesh->SetRelativeScale3D(FVector(TracerScale * 2.8f, TracerScale * 0.65f, TracerScale * 0.65f));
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

	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AC130ProjectileTrace), true);
		QueryParams.AddIgnoredActor(this);
		if (AActor* OwnerActor = GetOwner())
		{
			QueryParams.AddIgnoredActor(OwnerActor);
		}

		if (World->LineTraceSingleByChannel(Hit, OldLocation, NewLocation, ECC_Visibility, QueryParams))
		{
			HandleImpact(Hit.ImpactPoint, Hit.GetActor());
			return;
		}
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

	SetActorLocation(ImpactPoint);
	SetActorRotation(FRotator::ZeroRotator);

	TArray<AActor*> IgnoredActors;
	if (AActor* OwnerActor = GetOwner())
	{
		IgnoredActors.Add(OwnerActor);
	}

	UGameplayStatics::ApplyRadialDamage(
		this,
		BaseDamage,
		ImpactPoint,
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
		const float InitialScale = FMath::Max(1.0f, (BlastRadiusCm / 50.0f) * 0.25f);
		TracerMesh->SetRelativeScale3D(FVector(InitialScale));
		TracerMesh->SetRenderCustomDepth(true);
		TracerMesh->SetCustomDepthStencilValue(1);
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
		const float Alpha = FMath::Clamp(ImpactElapsedSec / BlastDurationSec, 0.0f, 1.0f);
		// Sphere mesh has 50cm radius; scale smoothly up to full blast radius then contract
		const float MaxSphereScale = FMath::Max(1.5f, BlastRadiusCm / 50.0f);
		float ScaleFactor = 1.0f;
		if (Alpha < 0.25f)
		{
			ScaleFactor = FMath::Lerp(0.25f, 1.0f, Alpha / 0.25f);
		}
		else if (Alpha < 0.45f)
		{
			ScaleFactor = 1.0f;
		}
		else
		{
			ScaleFactor = FMath::Lerp(1.0f, 0.08f, (Alpha - 0.45f) / 0.55f);
		}

		TracerMesh->SetRelativeScale3D(FVector(MaxSphereScale * ScaleFactor));
	}
}
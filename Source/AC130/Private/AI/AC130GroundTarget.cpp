#include "AI/AC130GroundTarget.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAC130GroundTarget::AAC130GroundTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(true);

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(RootScene);
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionObjectType(ECC_WorldDynamic);
	HitBox->SetCollisionResponseToAllChannels(ECR_Block);
	HitBox->SetGenerateOverlapEvents(true);
	HitBox->SetBoxExtent(FVector(300.0f, 160.0f, 140.0f));
	HitBox->SetRelativeLocation(FVector(0.0f, 0.0f, 140.0f));

	PrimaryMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PrimaryMesh"));
	PrimaryMesh->SetupAttachment(RootScene);
	PrimaryMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimaryMesh->SetCastShadow(true);
	PrimaryMesh->SetBoundsScale(4.0f);

	SecondaryMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SecondaryMesh"));
	SecondaryMesh->SetupAttachment(RootScene);
	SecondaryMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SecondaryMesh->SetCastShadow(true);
	SecondaryMesh->SetBoundsScale(4.0f);

	CookOffMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CookOffMesh"));
	CookOffMesh->SetupAttachment(RootScene);
	CookOffMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CookOffMesh->SetCastShadow(false);
	CookOffMesh->SetBoundsScale(4.0f);
	CookOffMesh->SetVisibility(false, false);

	WreckSmokeA = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WreckSmokeA"));
	WreckSmokeB = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WreckSmokeB"));
	for (UStaticMeshComponent* SmokeComp : { WreckSmokeA.Get(), WreckSmokeB.Get() })
	{
		SmokeComp->SetupAttachment(RootScene);
		SmokeComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SmokeComp->SetCastShadow(false);
		SmokeComp->SetRenderCustomDepth(false);
		SmokeComp->SetBoundsScale(2.0f);
		SmokeComp->SetUsingAbsoluteRotation(true);
		SmokeComp->SetVisibility(false, false);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		WreckSmokeA->SetStaticMesh(PlaneFinder.Object);
		WreckSmokeB->SetStaticMesh(PlaneFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WreckSmokeFinder(TEXT("/Game/AC130/Materials/VFX/Instances/MI_VFX_Smoke_Wreck.MI_VFX_Smoke_Wreck"));
	if (WreckSmokeFinder.Succeeded())
	{
		WreckSmokeMaterial = WreckSmokeFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		CubeMesh = CubeFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderFinder.Succeeded())
	{
		CylinderMesh = CylinderFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereFinder.Succeeded())
	{
		SphereMesh = SphereFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMatFinder.Succeeded())
	{
		BaseMaterial = BasicMatFinder.Object;
	}
}

void AAC130GroundTarget::ConfigureTarget(EAC130TargetKind InKind, const TArray<FVector>& InWaypoints, bool bInHighValueTarget)
{
	TargetKind = InKind;
	TargetState = EAC130TargetState::Patrolling;
	PatrolWaypoints = InWaypoints;
	CurrentWaypointIndex = 0;
	bHighValueTarget = bInHighValueTarget;
	AlertTimeRemaining = 0.0f;
	bCookOffActive = false;
	CookOffElapsedSec = 0.0f;

	switch (TargetKind)
	{
	case EAC130TargetKind::ArmoredVehicle:
		MaxHealth = 250.0f;
		PatrolSpeedCmPerSec = 820.0f;
		CookOffPeakScale = 10.0f;
		break;

	case EAC130TargetKind::Infantry:
		MaxHealth = 30.0f;
		PatrolSpeedCmPerSec = 250.0f;
		CookOffPeakScale = 3.0f;
		break;

	case EAC130TargetKind::Vehicle:
	default:
		MaxHealth = 100.0f;
		PatrolSpeedCmPerSec = 980.0f;
		CookOffPeakScale = 7.5f;
		break;
	}

	CurrentHealth = MaxHealth;

	if (PatrolWaypoints.Num() >= 2)
	{
		const FVector InitDir = (PatrolWaypoints[1] - PatrolWaypoints[0]).GetSafeNormal2D();
		if (!InitDir.IsNearlyZero())
		{
			SetActorRotation(InitDir.Rotation());
		}
		CurrentWaypointIndex = 1;
	}

	ApplySilhouetteAndThermal();
}

void AAC130GroundTarget::ApplySilhouetteAndThermal()
{
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	if (BaseMaterial && !BodyMaterial)
	{
		BodyMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	}

	if (BaseMaterial && !CookOffMaterial)
	{
		CookOffMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
		if (CookOffMaterial)
		{
			CookOffMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(26.0f, 14.0f, 3.5f, 1.0f));
		}
	}

	FLinearColor AliveColor(0.55f, 0.50f, 0.38f, 1.0f);

	switch (TargetKind)
	{
	case EAC130TargetKind::ArmoredVehicle:
		AliveColor = bHighValueTarget ? FLinearColor(0.70f, 0.58f, 0.36f, 1.0f) : FLinearColor(0.46f, 0.48f, 0.38f, 1.0f);
		if (PrimaryMesh && CubeMesh)
		{
			PrimaryMesh->SetStaticMesh(CubeMesh);
			PrimaryMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
			PrimaryMesh->SetRelativeScale3D(FVector(7.4f, 3.6f, 1.8f));
		}
		if (SecondaryMesh && CylinderMesh)
		{
			SecondaryMesh->SetStaticMesh(CylinderMesh);
			SecondaryMesh->SetRelativeLocation(FVector(-30.0f, 0.0f, 230.0f));
			SecondaryMesh->SetRelativeScale3D(FVector(2.8f, 2.8f, 1.1f));
		}
		if (HitBox)
		{
			HitBox->SetBoxExtent(FVector(400.0f, 210.0f, 170.0f));
			HitBox->SetRelativeLocation(FVector(0.0f, 0.0f, 170.0f));
		}
		break;

	case EAC130TargetKind::Infantry:
		AliveColor = FLinearColor(0.62f, 0.58f, 0.46f, 1.0f);
		if (PrimaryMesh && CylinderMesh)
		{
			PrimaryMesh->SetStaticMesh(CylinderMesh);
			PrimaryMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f));
			PrimaryMesh->SetRelativeScale3D(FVector(0.95f, 0.95f, 1.75f));
		}
		if (SecondaryMesh && SphereMesh)
		{
			SecondaryMesh->SetStaticMesh(SphereMesh);
			SecondaryMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 215.0f));
			SecondaryMesh->SetRelativeScale3D(FVector(0.80f, 0.80f, 0.80f));
		}
		if (HitBox)
		{
			HitBox->SetBoxExtent(FVector(120.0f, 120.0f, 140.0f));
			HitBox->SetRelativeLocation(FVector(0.0f, 0.0f, 130.0f));
		}
		break;

	case EAC130TargetKind::Vehicle:
	default:
		AliveColor = FLinearColor(0.56f, 0.52f, 0.42f, 1.0f);
		if (PrimaryMesh && CubeMesh)
		{
			PrimaryMesh->SetStaticMesh(CubeMesh);
			PrimaryMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 85.0f));
			PrimaryMesh->SetRelativeScale3D(FVector(5.8f, 2.6f, 1.4f));
		}
		if (SecondaryMesh && CubeMesh)
		{
			SecondaryMesh->SetStaticMesh(CubeMesh);
			SecondaryMesh->SetRelativeLocation(FVector(110.0f, 0.0f, 195.0f));
			SecondaryMesh->SetRelativeScale3D(FVector(2.4f, 2.3f, 1.1f));
		}
		if (HitBox)
		{
			HitBox->SetBoxExtent(FVector(320.0f, 160.0f, 140.0f));
			HitBox->SetRelativeLocation(FVector(0.0f, 0.0f, 140.0f));
		}
		break;
	}

	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(TEXT("Color"), AliveColor);
	}

	auto SetupAliveMesh = [this](UStaticMeshComponent* MeshComp)
	{
		if (!MeshComp)
		{
			return;
		}
		if (BodyMaterial)
		{
			MeshComp->SetMaterial(0, BodyMaterial);
		}
		MeshComp->SetRenderCustomDepth(true);
		MeshComp->SetCustomDepthStencilValue(1);
		MeshComp->MarkRenderStateDirty();
	};

	SetupAliveMesh(PrimaryMesh);
	SetupAliveMesh(SecondaryMesh);

	if (CookOffMesh && SphereMesh)
	{
		CookOffMesh->SetStaticMesh(SphereMesh);
		CookOffMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 160.0f));
		if (CookOffMaterial)
		{
			CookOffMesh->SetMaterial(0, CookOffMaterial);
		}
		CookOffMesh->SetVisibility(false, false);
		CookOffMesh->SetRenderCustomDepth(false);
	}
}

void AAC130GroundTarget::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (TargetState == EAC130TargetState::Destroyed)
	{
		UpdateCookOff(DeltaTime);
		return;
	}

	if (TargetState == EAC130TargetState::Alerted)
	{
		AlertTimeRemaining -= DeltaTime;
		if (AlertTimeRemaining <= 0.0f)
		{
			AlertTimeRemaining = 0.0f;
			TargetState = EAC130TargetState::Patrolling;
		}
	}

	UpdatePatrol(DeltaTime);
}

void AAC130GroundTarget::UpdatePatrol(float DeltaTime)
{
	if (PatrolWaypoints.Num() < 2)
	{
		return;
	}

	const FVector CurrentLoc = GetActorLocation();
	const FVector TargetWp = PatrolWaypoints[CurrentWaypointIndex];
	FVector ToTarget = TargetWp - CurrentLoc;
	ToTarget.Z = 0.0f;

	const float Dist2D = ToTarget.Size();
	if (Dist2D <= 150.0f)
	{
		CurrentWaypointIndex = (CurrentWaypointIndex + 1) % PatrolWaypoints.Num();
		return;
	}

	const FVector MoveDir = ToTarget / Dist2D;
	const float Speed = PatrolSpeedCmPerSec * (TargetState == EAC130TargetState::Alerted ? AlertSpeedMultiplier : 1.0f);
	const float Step = FMath::Min(Dist2D, Speed * DeltaTime);

	SetActorLocation(CurrentLoc + MoveDir * Step);

	const FRotator DesiredRot = MoveDir.Rotation();
	const FRotator NewRot = FMath::RInterpTo(GetActorRotation(), DesiredRot, DeltaTime, 5.0f);
	SetActorRotation(NewRot);
}

void AAC130GroundTarget::UpdateCookOff(float DeltaTime)
{
	if (!bCookOffActive || !CookOffMesh)
	{
		return;
	}

	CookOffElapsedSec += DeltaTime;
	if (CookOffElapsedSec >= CookOffDurationSec)
	{
		bCookOffActive = false;
		CookOffMesh->SetVisibility(false, false);
		CookOffMesh->SetRenderCustomDepth(false);
		CookOffMesh->MarkRenderStateDirty();
		return;
	}

	const float Alpha = FMath::Clamp(CookOffElapsedSec / FMath::Max(0.05f, CookOffDurationSec), 0.0f, 1.0f);
	float ScaleFactor = 1.0f;
	if (Alpha < 0.20f)
	{
		ScaleFactor = FMath::Lerp(0.30f, 1.0f, Alpha / 0.20f);
	}
	else if (Alpha < 0.55f)
	{
		ScaleFactor = 1.0f;
	}
	else
	{
		ScaleFactor = FMath::Lerp(1.0f, 0.05f, (Alpha - 0.55f) / 0.45f);
	}

	CookOffMesh->SetRelativeScale3D(FVector(CookOffPeakScale * ScaleFactor));
}

void AAC130GroundTarget::NotifyNearbyImpact(const FVector& ImpactLocation, float AlertRadiusCm)
{
	if (!IsAlive())
	{
		return;
	}

	if (FVector::DistSquared(GetActorLocation(), ImpactLocation) <= FMath::Square(AlertRadiusCm))
	{
		TargetState = EAC130TargetState::Alerted;
		AlertTimeRemaining = 6.0f;
	}
}

float AAC130GroundTarget::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!IsAlive() || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	const float AppliedDamage = FMath::Min(CurrentHealth, DamageAmount);
	CurrentHealth = FMath::Max(0.0f, CurrentHealth - DamageAmount);

	if (CurrentHealth <= 0.0f)
	{
		HandleDestroyed();
		OnTargetDamaged.Broadcast(this, AppliedDamage, true);
	}
	else
	{
		TargetState = EAC130TargetState::Alerted;
		AlertTimeRemaining = 6.0f;
		OnTargetDamaged.Broadcast(this, AppliedDamage, false);
	}

	return AppliedDamage;
}

void AAC130GroundTarget::HandleDestroyed()
{
	TargetState = EAC130TargetState::Destroyed;
	bCookOffActive = true;
	CookOffElapsedSec = 0.0f;

	const FVector Loc = GetActorLocation();
	UE_LOG(LogTemp, Display, TEXT("AC130_TARGET_DESTROYED: %s Kind=%d Loc=(%.0f,%.0f,%.0f)"),
		*GetName(), static_cast<int32>(TargetKind), Loc.X, Loc.Y, Loc.Z);

	if (HitBox)
	{
		HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// Tilt & char-darken wreck; turn OFF CustomDepth so FLIR distinguishes cold wrecks from hot live targets
	AddActorLocalRotation(FRotator(10.0f, 0.0f, 16.0f));
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.04f, 0.04f, 0.04f, 1.0f));
	}

	auto CoolWreckMesh = [](UStaticMeshComponent* MeshComp)
	{
		if (!MeshComp)
		{
			return;
		}
		MeshComp->SetRenderCustomDepth(false);
		MeshComp->SetCustomDepthStencilValue(0);
		MeshComp->MarkRenderStateDirty();
	};

	CoolWreckMesh(PrimaryMesh);
	CoolWreckMesh(SecondaryMesh);

	if (CookOffMesh)
	{
		CookOffMesh->SetVisibility(true, false);
		CookOffMesh->SetRenderCustomDepth(true);
		CookOffMesh->SetCustomDepthStencilValue(1);
		CookOffMesh->SetRelativeScale3D(FVector(CookOffPeakScale * 0.30f));
		CookOffMesh->MarkRenderStateDirty();
	}

	ActivateWreckSmoke();

	OnTargetDestroyed.Broadcast(this, TargetKind, Loc);
}
void AAC130GroundTarget::ActivateWreckSmoke()
{
	if (!WreckSmokeA || !WreckSmokeB)
	{
		return;
	}

	if (!WreckSmokeMaterial)
	{
		UE_LOG(LogTemp, Warning, TEXT("AC130_VFX_MISSING: MI_VFX_Smoke_Wreck"));
		return;
	}

	WreckSmokeMID = UMaterialInstanceDynamic::Create(WreckSmokeMaterial, this);
	WreckSmokeMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
	// Plane local Y -> world -Z makes mesh V increase downward; M_VFX_SmokePlume pans toward lower V for positive ScrollSpeed => rises
	const float DefaultScroll = WreckSmokeMID->K2_GetScalarParameterValue(TEXT("ScrollSpeed"));
	WreckSmokeMID->SetScalarParameterValue(TEXT("ScrollSpeed"), FMath::Abs(DefaultScroll));

	float WidthCm = 750.0f;
	float HeightCm = 2500.0f;
	switch (TargetKind)
	{
	case EAC130TargetKind::ArmoredVehicle: WidthCm = 900.0f; HeightCm = 3000.0f; break;
	case EAC130TargetKind::Infantry:       WidthCm = 300.0f; HeightCm = 900.0f;  break;
	default: break;
	}

	const FVector Scale(WidthCm / 100.0f, HeightCm / 100.0f, 1.0f);
	const FVector WorldCenter = GetActorLocation() + FVector(0.0f, 0.0f, HeightCm * 0.5f + 50.0f);
	const FVector Down(0.0f, 0.0f, -1.0f);

	WreckSmokeA->SetMaterial(0, WreckSmokeMID);
	WreckSmokeA->SetWorldLocationAndRotation(WorldCenter, FRotationMatrix::MakeFromXY(FVector(1.0f, 0.0f, 0.0f), Down).Rotator());
	WreckSmokeA->SetWorldScale3D(Scale);
	WreckSmokeA->SetVisibility(true, false);

	WreckSmokeB->SetMaterial(0, WreckSmokeMID);
	WreckSmokeB->SetWorldLocationAndRotation(WorldCenter, FRotationMatrix::MakeFromXY(FVector(0.0f, 1.0f, 0.0f), Down).Rotator());
	WreckSmokeB->SetWorldScale3D(Scale);
	WreckSmokeB->SetVisibility(true, false);
}
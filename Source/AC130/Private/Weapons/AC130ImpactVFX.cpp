#include "Weapons/AC130ImpactVFX.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

static void AC130ConfigureVfxMesh(UStaticMeshComponent* Mesh)
{
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetRenderCustomDepth(false);
	Mesh->SetBoundsScale(2.0f);
	Mesh->SetVisibility(false, false);
}

AAC130ImpactVFX::AAC130ImpactVFX()
{
	PrimaryActorTick.bCanEverTick = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	ShockwaveMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShockwaveMesh"));
	ShockwaveMesh->SetupAttachment(RootScene);
	AC130ConfigureVfxMesh(ShockwaveMesh);

	DustMeshA = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DustMeshA"));
	DustMeshA->SetupAttachment(RootScene);
	AC130ConfigureVfxMesh(DustMeshA);

	DustMeshB = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DustMeshB"));
	DustMeshB->SetupAttachment(RootScene);
	AC130ConfigureVfxMesh(DustMeshB);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneFinder.Succeeded())
	{
		ShockwaveMesh->SetStaticMesh(PlaneFinder.Object);
		DustMeshA->SetStaticMesh(PlaneFinder.Object);
		DustMeshB->SetStaticMesh(PlaneFinder.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shock105Finder(TEXT("/Game/AC130/Materials/VFX/Instances/MI_VFX_Shockwave_105mm.MI_VFX_Shockwave_105mm"));
	if (Shock105Finder.Succeeded()) { ShockwaveMat105 = Shock105Finder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Shock40Finder(TEXT("/Game/AC130/Materials/VFX/Instances/MI_VFX_Shockwave_40mm.MI_VFX_Shockwave_40mm"));
	if (Shock40Finder.Succeeded()) { ShockwaveMat40 = Shock40Finder.Object; }

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DustFinder(TEXT("/Game/AC130/Materials/VFX/Instances/MI_VFX_Smoke_Impact.MI_VFX_Smoke_Impact"));
	if (DustFinder.Succeeded()) { DustMat = DustFinder.Object; }
}

void AAC130ImpactVFX::InitializeImpact(EAC130WeaponType InWeaponType, float InBlastRadiusCm, float InBlastDurationSec)
{
	const float RadiusCm = FMath::Max(100.0f, InBlastRadiusCm);
	ElapsedSec = 0.0f;
	bInitialized = true;
	SetActorRotation(FRotator::ZeroRotator);

	// 40mm/105mm dust starts when the fireball's shrink phase begins (end of rise + peak hold in AAC130Projectile::UpdateBlastFlash).
	// 25mm dust is unchanged: starts at impact.
	DustDelaySec = 0.0f;
	if (InWeaponType != EAC130WeaponType::Cannon25mm)
	{
		const float BlastDuration = FMath::Max(0.40f, InBlastDurationSec);
		const float ExpandTime = FMath::Min(0.15f, BlastDuration * 0.15f);
		const float HoldTime = FMath::Min(0.60f, BlastDuration * 0.40f);
		DustDelaySec = ExpandTime + HoldTime;
	}
	bDustStarted = (DustDelaySec <= 0.0f);
	SetLifeSpan(HardLifetimeSec + DustDelaySec);

	// Shockwave: flat ground ring (Plane lies in XY, normal +Z), outer radius ~2.5x blast radius => plane width 5x radius
	UMaterialInterface* ShockParent = nullptr;
	if (InWeaponType == EAC130WeaponType::Howitzer105mm) { ShockParent = ShockwaveMat105; }
	else if (InWeaponType == EAC130WeaponType::Bofors40mm) { ShockParent = ShockwaveMat40; }

	bHasShockwave = (ShockParent != nullptr);
	if (InWeaponType != EAC130WeaponType::Cannon25mm && !ShockParent)
	{
		UE_LOG(LogTemp, Warning, TEXT("AC130_VFX_MISSING: shockwave material for Weapon=%d"), static_cast<int32>(InWeaponType));
	}

	if (bHasShockwave && ShockwaveMesh)
	{
		ShockwaveMID = UMaterialInstanceDynamic::Create(ShockParent, this);
		ShockwaveMesh->SetMaterial(0, ShockwaveMID);
		ShockwaveMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
		const float PlaneScale = (RadiusCm * 2.5f * 2.0f) / 100.0f;
		ShockwaveMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 30.0f));
		ShockwaveMesh->SetRelativeRotation(FRotator::ZeroRotator);
		ShockwaveMesh->SetRelativeScale3D(FVector(PlaneScale, PlaneScale, 1.0f));
		ShockwaveMesh->SetVisibility(true, false);
	}

	// Dust puff: two crossed vertical Planes. Plane local Y is mapped to world -Z, so mesh V (V = 0.5 + y/100)
	// increases DOWNWARD; M_VFX_SmokePlume pans the pattern toward lower V for positive ScrollSpeed => it rises.
	if (DustMat && DustMeshA && DustMeshB)
	{
		DustMID = UMaterialInstanceDynamic::Create(DustMat, this);
		DustMID->SetScalarParameterValue(TEXT("Progress"), 0.0f);
		const float DefaultScroll = DustMID->K2_GetScalarParameterValue(TEXT("ScrollSpeed"));
		DustMID->SetScalarParameterValue(TEXT("ScrollSpeed"), FMath::Abs(DefaultScroll));

		const float WidthCm = RadiusCm * 2.2f;
		const float HeightCm = RadiusCm * 1.6f;
		const FVector Scale(WidthCm / 100.0f, HeightCm / 100.0f, 1.0f);
		const FVector Center(0.0f, 0.0f, HeightCm * 0.5f);

		DustMeshA->SetMaterial(0, DustMID);
		DustMeshA->SetRelativeLocationAndRotation(Center, FRotationMatrix::MakeFromXY(FVector(1.0f, 0.0f, 0.0f), FVector(0.0f, 0.0f, -1.0f)).Rotator());
		DustMeshA->SetRelativeScale3D(Scale);
		DustMeshA->SetVisibility(bDustStarted, false);

		DustMeshB->SetMaterial(0, DustMID);
		DustMeshB->SetRelativeLocationAndRotation(Center, FRotationMatrix::MakeFromXY(FVector(0.0f, 1.0f, 0.0f), FVector(0.0f, 0.0f, -1.0f)).Rotator());
		DustMeshB->SetRelativeScale3D(Scale);
		DustMeshB->SetVisibility(bDustStarted, false);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("AC130_VFX_MISSING: MI_VFX_Smoke_Impact"));
	}
}

void AAC130ImpactVFX::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bInitialized)
	{
		return;
	}

	// Frame-stall guard: ring + dust clocks advance by at most 1/30s per tick. SetLifeSpan failsafe stays on real time.
	const float VfxDelta = FMath::Min(DeltaTime, 1.0f / 30.0f);
	ElapsedSec += VfxDelta;

	if (bHasShockwave && ShockwaveMID && ShockwaveMesh)
	{
		const float ShockProgress = FMath::Clamp(ElapsedSec / FMath::Max(0.05f, ShockwaveDurationSec), 0.0f, 1.0f);
		ShockwaveMID->SetScalarParameterValue(TEXT("Progress"), ShockProgress);
		if (ShockProgress >= 1.0f)
		{
			ShockwaveMesh->SetVisibility(false, false);
			bHasShockwave = false;
		}
	}

	const float DustElapsedSec = ElapsedSec - DustDelaySec;
	if (!bDustStarted && DustElapsedSec >= 0.0f)
	{
		bDustStarted = true;
		if (DustMeshA) { DustMeshA->SetVisibility(true, false); }
		if (DustMeshB) { DustMeshB->SetVisibility(true, false); }
	}

	if (DustMID)
	{
		DustMID->SetScalarParameterValue(TEXT("Progress"), bDustStarted ? FMath::Clamp(DustElapsedSec / FMath::Max(0.05f, DustDurationSec), 0.0f, 1.0f) : 0.0f);
	}

	if (DustElapsedSec >= DustDurationSec)
	{
		Destroy();
	}
}
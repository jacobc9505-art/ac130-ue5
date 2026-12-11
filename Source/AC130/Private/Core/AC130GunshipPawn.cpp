#include "Core/AC130GunshipPawn.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Data/AC130OrbitConfig.h"
#include "Sensors/AC130SensorComponent.h"
#include "Weapons/AC130WeaponComponent.h"

namespace AC130OrbitDefaults
{
	constexpr float OrbitRadiusCm = 100000.0f;
	constexpr float AltitudeCm = 100000.0f;
	constexpr float AngularSpeedDegPerSec = 5.0f;
	constexpr float BankAngleDeg = 0.0f;
	constexpr float DefaultFOV = 38.0f;
	constexpr float MinFOV = 10.0f;
	constexpr float MaxFOV = 90.0f;
	constexpr float MaxSlewOffsetCm = 50000.0f;
}

AAC130GunshipPawn::AAC130GunshipPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	OrbitRoot = CreateDefaultSubobject<USceneComponent>(TEXT("OrbitRoot"));
	SetRootComponent(OrbitRoot);

	SensorCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("SensorCamera"));
	SensorCamera->SetupAttachment(OrbitRoot);
	SensorCamera->bUsePawnControlRotation = false;

	SensorComponent = CreateDefaultSubobject<UAC130SensorComponent>(TEXT("SensorComponent"));
	WeaponComponent = CreateDefaultSubobject<UAC130WeaponComponent>(TEXT("WeaponComponent"));
}

void AAC130GunshipPawn::BeginPlay()
{
	Super::BeginPlay();

	SetZoomFOV(GetDefaultFOV());
	UpdateOrbitTransform(0.0f);
}

void AAC130GunshipPawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateOrbitTransform(DeltaTime);
}

void AAC130GunshipPawn::SlewCamera(const FVector2D& InputAxis, float DeltaTime)
{
	if (InputAxis.IsNearlyZero() || DeltaTime <= 0.0f)
	{
		return;
	}

	const FVector CameraForward = SensorCamera ? SensorCamera->GetForwardVector() : GetActorForwardVector();
	const FVector CameraRight = SensorCamera ? SensorCamera->GetRightVector() : GetActorRightVector();

	FVector GroundForward(CameraForward.X, CameraForward.Y, 0.0f);
	if (!GroundForward.Normalize())
	{
		GroundForward = FVector::ForwardVector;
	}

	FVector GroundRight(CameraRight.X, CameraRight.Y, 0.0f);
	if (!GroundRight.Normalize())
	{
		GroundRight = FVector::RightVector;
	}

	const FVector DeltaMove = (GroundRight * InputAxis.X + GroundForward * InputAxis.Y) * (SlewSpeedCmPerSec * DeltaTime);
	SetSlewOffset(SlewOffset + DeltaMove);
}

void AAC130GunshipPawn::SetSlewOffset(const FVector& NewSlewOffset)
{
	FVector ClampedOffset(NewSlewOffset.X, NewSlewOffset.Y, 0.0f);
	const float MaxOffset = GetMaxSlewOffsetCm();
	const float SizeSq = ClampedOffset.SizeSquared2D();
	if (MaxOffset > 0.0f && SizeSq > FMath::Square(MaxOffset))
	{
		ClampedOffset = ClampedOffset.GetSafeNormal2D() * MaxOffset;
	}
	else if (MaxOffset <= 0.0f)
	{
		ClampedOffset = FVector::ZeroVector;
	}

	SlewOffset = ClampedOffset;
}

void AAC130GunshipPawn::ResetSlew()
{
	SlewOffset = FVector::ZeroVector;
}

void AAC130GunshipPawn::AdjustZoom(float FOVDelta)
{
	if (FMath::IsNearlyZero(FOVDelta))
	{
		return;
	}

	SetZoomFOV(CurrentFOV + FOVDelta);
}

void AAC130GunshipPawn::SetZoomFOV(float NewFOV)
{
	const float MinVal = GetMinFOV();
	const float MaxVal = FMath::Max(MinVal, GetMaxFOV());
	CurrentFOV = FMath::Clamp(NewFOV, MinVal, MaxVal);

	if (SensorCamera)
	{
		SensorCamera->SetFieldOfView(CurrentFOV);
	}
}

FVector AAC130GunshipPawn::GetTargetWorldLocation() const
{
	return OrbitCenter + SlewOffset;
}

float AAC130GunshipPawn::GetOrbitRadiusCm() const
{
	return OrbitConfig ? OrbitConfig->OrbitRadiusCm : AC130OrbitDefaults::OrbitRadiusCm;
}

float AAC130GunshipPawn::GetAltitudeCm() const
{
	return OrbitConfig ? OrbitConfig->AltitudeCm : AC130OrbitDefaults::AltitudeCm;
}

float AAC130GunshipPawn::GetAngularSpeedDegPerSec() const
{
	return OrbitConfig ? OrbitConfig->AngularSpeedDegPerSec : AC130OrbitDefaults::AngularSpeedDegPerSec;
}

float AAC130GunshipPawn::GetBankAngleDeg() const
{
	return OrbitConfig ? OrbitConfig->BankAngleDeg : AC130OrbitDefaults::BankAngleDeg;
}

float AAC130GunshipPawn::GetDefaultFOV() const
{
	return OrbitConfig ? OrbitConfig->DefaultFOV : AC130OrbitDefaults::DefaultFOV;
}

float AAC130GunshipPawn::GetMinFOV() const
{
	return OrbitConfig ? OrbitConfig->MinFOV : AC130OrbitDefaults::MinFOV;
}

float AAC130GunshipPawn::GetMaxFOV() const
{
	return OrbitConfig ? OrbitConfig->MaxFOV : AC130OrbitDefaults::MaxFOV;
}

float AAC130GunshipPawn::GetMaxSlewOffsetCm() const
{
	return OrbitConfig ? OrbitConfig->MaxSlewOffsetCm : AC130OrbitDefaults::MaxSlewOffsetCm;
}

void AAC130GunshipPawn::UpdateOrbitTransform(float DeltaTime)
{
	const float AngularSpeed = GetAngularSpeedDegPerSec();
	CurrentOrbitAngleDeg = FMath::Fmod(CurrentOrbitAngleDeg + AngularSpeed * DeltaTime, 360.0f);

	const float AngleRad = FMath::DegreesToRadians(CurrentOrbitAngleDeg);
	const float RadiusCm = GetOrbitRadiusCm();
	const float AltitudeCm = GetAltitudeCm();

	const FVector NewLocation(
		OrbitCenter.X + RadiusCm * FMath::Cos(AngleRad),
		OrbitCenter.Y + RadiusCm * FMath::Sin(AngleRad),
		OrbitCenter.Z + AltitudeCm
	);

	const float DirectionSign = (AngularSpeed < 0.0f) ? -1.0f : 1.0f;
	const FVector Tangent(-FMath::Sin(AngleRad) * DirectionSign, FMath::Cos(AngleRad) * DirectionSign, 0.0f);
	FRotator PawnRotation = Tangent.Rotation();
	PawnRotation.Roll = GetBankAngleDeg();

	SetActorLocationAndRotation(NewLocation, PawnRotation);

	if (SensorCamera)
	{
		const FVector LookTarget = GetTargetWorldLocation();
		const FRotator LookAtRotation = (LookTarget - NewLocation).Rotation();
		SensorCamera->SetWorldRotation(LookAtRotation);
	}
}
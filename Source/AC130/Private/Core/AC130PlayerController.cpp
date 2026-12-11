#include "Core/AC130PlayerController.h"
#include "Core/AC130GunshipPawn.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/HUD.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Sensors/AC130SensorComponent.h"
#include "Sensors/AC130SensorTypes.h"
#include "Weapons/AC130WeaponComponent.h"
#include "Weapons/AC130WeaponTypes.h"

AAC130PlayerController::AAC130PlayerController()
{
	bShowMouseCursor = false;
}

void AAC130PlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (DefaultMappingContext)
	{
		if (ULocalPlayer* LocalPlayer = GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Subsystem->AddMappingContext(DefaultMappingContext, 0);
			}
		}
	}
}

void AAC130PlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (SlewAction)
		{
			EnhancedInput->BindAction(SlewAction, ETriggerEvent::Triggered, this, &AAC130PlayerController::HandleSlewInput);
		}
		if (ZoomAction)
		{
			EnhancedInput->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &AAC130PlayerController::HandleZoomInput);
		}
		if (IA_CycleSensorMode)
		{
			EnhancedInput->BindAction(IA_CycleSensorMode, ETriggerEvent::Started, this, &AAC130PlayerController::HandleCycleSensorModeInput);
		}
	}
}

void AAC130PlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	if (WasInputKeyJustPressed(EKeys::H))
	{
		if (AHUD* PlayerHUD = GetHUD())
		{
			PlayerHUD->ShowHUD();
		}
	}

	if (DefaultMappingContext != nullptr)
	{
		return;
	}

	AAC130GunshipPawn* GunshipPawn = GetPawn<AAC130GunshipPawn>();
	if (!GunshipPawn)
	{
		return;
	}

	FVector2D SlewAxis = FVector2D::ZeroVector;
	if (IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) { SlewAxis.X += 1.0f; }
	if (IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left))  { SlewAxis.X -= 1.0f; }
	if (IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up))    { SlewAxis.Y += 1.0f; }
	if (IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down))  { SlewAxis.Y -= 1.0f; }

	if (!SlewAxis.IsNearlyZero())
	{
		GunshipPawn->SlewCamera(SlewAxis.GetSafeNormal(), DeltaTime);
	}

	float FOVDelta = 0.0f;
	if (IsInputKeyDown(EKeys::E) || IsInputKeyDown(EKeys::Equals)) { FOVDelta -= KeyboardZoomSpeedDegPerSec * DeltaTime; }
	if (IsInputKeyDown(EKeys::Z) || IsInputKeyDown(EKeys::Hyphen)) { FOVDelta += KeyboardZoomSpeedDegPerSec * DeltaTime; }
	if (WasInputKeyJustPressed(EKeys::MouseScrollUp))   { FOVDelta -= ZoomStepDeg; }
	if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { FOVDelta += ZoomStepDeg; }

	if (!FMath::IsNearlyZero(FOVDelta))
	{
		GunshipPawn->AdjustZoom(FOVDelta);
	}

	if (WasInputKeyJustPressed(EKeys::BackSpace))
	{
		GunshipPawn->ResetSlew();
	}

	if (UAC130SensorComponent* SensorComp = GunshipPawn->GetSensorComponent())
	{
		if (WasInputKeyJustPressed(EKeys::V))
		{
			SensorComp->CycleSensorMode();
		}
		else if (WasInputKeyJustPressed(EKeys::One))
		{
			SensorComp->SetSensorMode(EAC130SensorMode::Daylight);
		}
		else if (WasInputKeyJustPressed(EKeys::Two))
		{
			SensorComp->SetSensorMode(EAC130SensorMode::FLIR_WhiteHot);
		}
		else if (WasInputKeyJustPressed(EKeys::Three))
		{
			SensorComp->SetSensorMode(EAC130SensorMode::FLIR_BlackHot);
		}
		else if (WasInputKeyJustPressed(EKeys::Four))
		{
			SensorComp->SetSensorMode(EAC130SensorMode::NVG);
		}
	}

	if (UAC130WeaponComponent* WeaponComp = GunshipPawn->GetWeaponComponent())
	{
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton) || WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			WeaponComp->StartFire();
		}
		if (WasInputKeyJustReleased(EKeys::LeftMouseButton) || WasInputKeyJustReleased(EKeys::SpaceBar))
		{
			if (!IsInputKeyDown(EKeys::LeftMouseButton) && !IsInputKeyDown(EKeys::SpaceBar))
			{
				WeaponComp->StopFire();
			}
		}

		if (WasInputKeyJustPressed(EKeys::Q) || WasInputKeyJustPressed(EKeys::Tab))
		{
			WeaponComp->CycleWeapon();
		}
		else if (WasInputKeyJustPressed(EKeys::F1))
		{
			WeaponComp->SelectWeapon(EAC130WeaponType::Cannon25mm);
		}
		else if (WasInputKeyJustPressed(EKeys::F2))
		{
			WeaponComp->SelectWeapon(EAC130WeaponType::Bofors40mm);
		}
		else if (WasInputKeyJustPressed(EKeys::F3))
		{
			WeaponComp->SelectWeapon(EAC130WeaponType::Howitzer105mm);
		}

		if (WasInputKeyJustPressed(EKeys::R))
		{
			WeaponComp->Reload();
		}
	}
}

void AAC130PlayerController::HandleSlewInput(const FInputActionValue& Value)
{
	if (AAC130GunshipPawn* GunshipPawn = GetPawn<AAC130GunshipPawn>())
	{
		const FVector2D AxisValue = Value.Get<FVector2D>();
		GunshipPawn->SlewCamera(AxisValue, GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f);
	}
}

void AAC130PlayerController::HandleZoomInput(const FInputActionValue& Value)
{
	if (AAC130GunshipPawn* GunshipPawn = GetPawn<AAC130GunshipPawn>())
	{
		const float ZoomInput = Value.Get<float>();
		GunshipPawn->AdjustZoom(-ZoomInput * ZoomStepDeg);
	}
}

void AAC130PlayerController::HandleCycleSensorModeInput(const FInputActionValue& Value)
{
	if (AAC130GunshipPawn* GunshipPawn = GetPawn<AAC130GunshipPawn>())
	{
		if (UAC130SensorComponent* SensorComp = GunshipPawn->GetSensorComponent())
		{
			SensorComp->CycleSensorMode();
		}
	}
}
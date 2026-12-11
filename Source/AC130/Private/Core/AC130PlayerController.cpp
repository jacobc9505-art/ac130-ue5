#include "Core/AC130PlayerController.h"
#include "Core/AC130GunshipPawn.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"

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
	}
}

void AAC130PlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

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
	if (IsInputKeyDown(EKeys::E)) { FOVDelta -= KeyboardZoomSpeedDegPerSec * DeltaTime; }
	if (IsInputKeyDown(EKeys::Q)) { FOVDelta += KeyboardZoomSpeedDegPerSec * DeltaTime; }
	if (WasInputKeyJustPressed(EKeys::MouseScrollUp))   { FOVDelta -= ZoomStepDeg; }
	if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { FOVDelta += ZoomStepDeg; }

	if (!FMath::IsNearlyZero(FOVDelta))
	{
		GunshipPawn->AdjustZoom(FOVDelta);
	}

	if (WasInputKeyJustPressed(EKeys::R))
	{
		GunshipPawn->ResetSlew();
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
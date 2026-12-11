#include "HUD/AC130HUD.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Core/AC130GunshipPawn.h"
#include "Data/AC130HUDConfig.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Sensors/AC130SensorComponent.h"

AAC130HUD::AAC130HUD()
{
	bShowHUD = true;
}

void AAC130HUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas || !bShowHUD)
	{
		return;
	}

	UFont* HUDFont = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (!HUDFont)
	{
		return;
	}

	const AAC130GunshipPawn* GunshipPawn = Cast<AAC130GunshipPawn>(GetOwningPawn());
	const UCameraComponent* SensorCamera = GunshipPawn ? GunshipPawn->GetSensorCamera() : nullptr;
	const UAC130SensorComponent* SensorComp = GunshipPawn ? GunshipPawn->GetSensorComponent() : nullptr;

	const EAC130SensorMode CurrentMode = SensorComp ? SensorComp->GetCurrentSensorMode() : EAC130SensorMode::Daylight;
	const FResolvedHUDStyle Style = ResolveStyle(CurrentMode);

	float CurrentFOV = 38.0f;
	if (GunshipPawn)
	{
		CurrentFOV = GunshipPawn->GetCurrentFOV();
	}
	else if (SensorCamera)
	{
		CurrentFOV = SensorCamera->FieldOfView;
	}

	float HeadingDeg = 0.0f;
	if (SensorCamera)
	{
		HeadingDeg = FRotator::ClampAxis(SensorCamera->GetComponentRotation().Yaw);
	}
	else if (const APlayerController* PC = GetOwningPlayerController())
	{
		HeadingDeg = FRotator::ClampAxis(PC->GetControlRotation().Yaw);
	}

	DrawCompassTape(Style, HUDFont, HeadingDeg);
	DrawReticle(Style, HUDFont, CurrentFOV);
	DrawSensorBadge(Style, HUDFont, CurrentMode);
	DrawTelemetryBlock(Style, HUDFont, GunshipPawn, SensorCamera);
}

AAC130HUD::FResolvedHUDStyle AAC130HUD::ResolveStyle(EAC130SensorMode Mode) const
{
	FResolvedHUDStyle Style;
	if (HUDConfig)
	{
		Style.ReticleArmLength = HUDConfig->ReticleArmLength;
		Style.ReticleCenterGap = HUDConfig->ReticleCenterGap;
		Style.ReticleLineThickness = HUDConfig->ReticleLineThickness;
		Style.ReticleTickCount = HUDConfig->ReticleTickCount;
		Style.ReticleTickLength = HUDConfig->ReticleTickLength;
		Style.CompassWidthPx = HUDConfig->CompassWidthPx;
		Style.CompassRangeDeg = HUDConfig->CompassRangeDeg;
		Style.CompassTopOffsetPx = HUDConfig->CompassTopOffsetPx;
		Style.FontScale = HUDConfig->FontScale;
		Style.ShadowOffsetPx = HUDConfig->ShadowOffsetPx;
		Style.ForegroundColor = HUDConfig->GetColorForSensorMode(Mode);
		Style.ShadowColor = HUDConfig->ShadowColor;
		Style.PanelBackgroundColor = HUDConfig->PanelBackgroundColor;
		return Style;
	}

	FLinearColor BaseColor(0.95f, 0.97f, 0.95f, 1.0f);
	switch (Mode)
	{
	case EAC130SensorMode::FLIR_WhiteHot:
		BaseColor = FLinearColor(0.96f, 0.96f, 0.96f, 1.0f);
		break;
	case EAC130SensorMode::FLIR_BlackHot:
		BaseColor = FLinearColor(0.92f, 0.96f, 1.0f, 1.0f);
		break;
	case EAC130SensorMode::NVG:
		BaseColor = FLinearColor(0.45f, 1.0f, 0.55f, 1.0f);
		break;
	case EAC130SensorMode::Daylight:
	default:
		break;
	}
	BaseColor.A = 0.90f;
	Style.ForegroundColor = BaseColor;
	return Style;
}

void AAC130HUD::DrawReticle(const FResolvedHUDStyle& Style, UFont* Font, float CurrentFOV)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float Gap = Style.ReticleCenterGap;
	const float Arm = Style.ReticleArmLength;
	const float Thickness = Style.ReticleLineThickness;

	// Main crosshair arms with open center gap
	DrawShadowedLine(CX - Gap - Arm, CY, CX - Gap, CY, Style, Thickness);
	DrawShadowedLine(CX + Gap, CY, CX + Gap + Arm, CY, Style, Thickness);
	DrawShadowedLine(CX, CY - Gap - Arm, CX, CY - Gap, Style, Thickness);
	DrawShadowedLine(CX, CY + Gap, CX, CY + Gap + Arm, Style, Thickness);

	// Mil-dot / stadia ticks along each arm
	if (Style.ReticleTickCount > 0)
	{
		const float HalfTick = Style.ReticleTickLength * 0.5f;
		const float Step = Arm / static_cast<float>(Style.ReticleTickCount + 1);
		for (int32 Index = 1; Index <= Style.ReticleTickCount; ++Index)
		{
			const float Dist = Gap + Step * static_cast<float>(Index);
			const float TickHalf = (Index % 2 == 0) ? HalfTick : (HalfTick * 0.65f);
			DrawShadowedLine(CX - Dist, CY - TickHalf, CX - Dist, CY + TickHalf, Style, 1.0f);
			DrawShadowedLine(CX + Dist, CY - TickHalf, CX + Dist, CY + TickHalf, Style, 1.0f);
			DrawShadowedLine(CX - TickHalf, CY - Dist, CX + TickHalf, CY - Dist, Style, 1.0f);
			DrawShadowedLine(CX - TickHalf, CY + Dist, CX + TickHalf, CY + Dist, Style, 1.0f);
		}
	}

	// Outer framing brackets
	const float BoxHalfW = Gap + Arm + 26.0f;
	const float BoxHalfH = Gap + Arm + 18.0f;
	const float CornerLen = 14.0f;

	// Top-left
	DrawShadowedLine(CX - BoxHalfW, CY - BoxHalfH, CX - BoxHalfW + CornerLen, CY - BoxHalfH, Style, Thickness);
	DrawShadowedLine(CX - BoxHalfW, CY - BoxHalfH, CX - BoxHalfW, CY - BoxHalfH + CornerLen, Style, Thickness);
	// Top-right
	DrawShadowedLine(CX + BoxHalfW, CY - BoxHalfH, CX + BoxHalfW - CornerLen, CY - BoxHalfH, Style, Thickness);
	DrawShadowedLine(CX + BoxHalfW, CY - BoxHalfH, CX + BoxHalfW, CY - BoxHalfH + CornerLen, Style, Thickness);
	// Bottom-left
	DrawShadowedLine(CX - BoxHalfW, CY + BoxHalfH, CX - BoxHalfW + CornerLen, CY + BoxHalfH, Style, Thickness);
	DrawShadowedLine(CX - BoxHalfW, CY + BoxHalfH, CX - BoxHalfW, CY + BoxHalfH - CornerLen, Style, Thickness);
	// Bottom-right
	DrawShadowedLine(CX + BoxHalfW, CY + BoxHalfH, CX + BoxHalfW - CornerLen, CY + BoxHalfH, Style, Thickness);
	DrawShadowedLine(CX + BoxHalfW, CY + BoxHalfH, CX + BoxHalfW, CY + BoxHalfH - CornerLen, Style, Thickness);

	// Live FOV / Zoom readout beneath bottom-right bracket
	const TCHAR* ZoomTag = TEXT("WIDE");
	if (CurrentFOV <= 16.0f)
	{
		ZoomTag = TEXT("NARROW");
	}
	else if (CurrentFOV <= 28.0f)
	{
		ZoomTag = TEXT("MED");
	}

	const FString FOVText = FString::Printf(TEXT("%s  %.1f\u00B0"), ZoomTag, CurrentFOV);
	DrawShadowedText(FOVText, CX + BoxHalfW - 4.0f, CY + BoxHalfH + 8.0f, Style, Font, Style.FontScale * 0.95f, true, false);
}

void AAC130HUD::DrawCompassTape(const FResolvedHUDStyle& Style, UFont* Font, float HeadingDeg)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float TapeW = FMath::Min(Style.CompassWidthPx, Canvas->ClipX * 0.65f);
	const float HalfW = TapeW * 0.5f;
	const float TapeTop = Style.CompassTopOffsetPx;
	const float TapeH = 26.0f;
	const float TapeBottom = TapeTop + TapeH;
	const float LeftX = CX - HalfW;
	const float RightX = CX + HalfW;

	// Subtle dark backing strip and baseline
	DrawRect(Style.PanelBackgroundColor, LeftX, TapeTop, TapeW, TapeH);
	DrawShadowedLine(LeftX, TapeBottom, RightX, TapeBottom, Style, 1.25f);

	const float HalfRangeDeg = Style.CompassRangeDeg * 0.5f;
	const float PixelsPerDeg = TapeW / Style.CompassRangeDeg;

	const int32 StartTick = FMath::FloorToInt((HeadingDeg - HalfRangeDeg) / 5.0f) * 5;
	const int32 EndTick = FMath::CeilToInt((HeadingDeg + HalfRangeDeg) / 5.0f) * 5;

	for (int32 TickDeg = StartTick; TickDeg <= EndTick; TickDeg += 5)
	{
		const float DeltaDeg = static_cast<float>(TickDeg) - HeadingDeg;
		const float X = CX + DeltaDeg * PixelsPerDeg;
		if (X < LeftX + 2.0f || X > RightX - 2.0f)
		{
			continue;
		}

		int32 NormalizedDeg = TickDeg % 360;
		if (NormalizedDeg < 0)
		{
			NormalizedDeg += 360;
		}

		const bool bIsMajor = (NormalizedDeg % 15 == 0);
		const float TickH = bIsMajor ? 8.0f : 4.5f;
		DrawShadowedLine(X, TapeBottom - TickH, X, TapeBottom, Style, bIsMajor ? 1.25f : 1.0f);

		const FString Label = GetCompassTickLabel(NormalizedDeg);
		if (!Label.IsEmpty())
		{
			DrawShadowedText(Label, X, TapeTop + 3.0f, Style, Font, Style.FontScale * 0.90f, true, false);
		}
	}

	// Center index marker
	DrawShadowedLine(CX, TapeBottom + 1.0f, CX - 5.0f, TapeBottom + 7.0f, Style, 1.5f);
	DrawShadowedLine(CX, TapeBottom + 1.0f, CX + 5.0f, TapeBottom + 7.0f, Style, 1.5f);

	// Center numeric heading box
	const int32 DisplayHeading = FMath::RoundToInt(HeadingDeg) % 360;
	const FString HeadingText = FString::Printf(TEXT("HDG %03d\u00B0"), DisplayHeading);
	const float BoxW = 86.0f;
	const float BoxH = 20.0f;
	const float BoxX = CX - BoxW * 0.5f;
	const float BoxY = TapeBottom + 9.0f;

	DrawPanelBox(BoxX, BoxY, BoxW, BoxH, Style);
	DrawShadowedText(HeadingText, CX, BoxY + BoxH * 0.5f, Style, Font, Style.FontScale, true, true);
}

void AAC130HUD::DrawSensorBadge(const FResolvedHUDStyle& Style, UFont* Font, EAC130SensorMode Mode)
{
	const float X = 24.0f;
	const float Y = 24.0f;
	const float W = 206.0f;
	const float H = 46.0f;

	DrawPanelBox(X, Y, W, H, Style);

	const FString ModeText = FString::Printf(TEXT("SENSOR: %s"), *GetSensorModeLabel(Mode));
	DrawShadowedText(ModeText, X + 10.0f, Y + 7.0f, Style, Font, Style.FontScale * 1.05f, false, false);

	const FString HintText = TEXT("[V] CYCLE  [1-4] MODE  [H] HUD");
	DrawShadowedText(HintText, X + 10.0f, Y + 25.0f, Style, Font, Style.FontScale * 0.80f, false, false);
}

void AAC130HUD::DrawTelemetryBlock(const FResolvedHUDStyle& Style, UFont* Font, const AAC130GunshipPawn* GunshipPawn, const UCameraComponent* Camera)
{
	const float X = 24.0f;
	const float W = 176.0f;
	const float H = 68.0f;
	const float Y = FMath::Max(24.0f, Canvas->ClipY - H - 24.0f);

	DrawPanelBox(X, Y, W, H, Style);

	FString AltText = TEXT("ALT   ---");
	FString ElText = TEXT("EL    ---");
	FString RngText = TEXT("RNG   ---");

	if (GunshipPawn)
	{
		const float AltFeet = GunshipPawn->GetActorLocation().Z * 0.0328084f;
		AltText = FString::Printf(TEXT("ALT   %5.0f FT"), AltFeet);
	}

	if (Camera)
	{
		const FVector CamLoc = Camera->GetComponentLocation();
		const FRotator CamRot = Camera->GetComponentRotation();
		ElText = FString::Printf(TEXT("EL    %+5.1f\u00B0"), CamRot.Pitch);

		if (UWorld* World = GetWorld())
		{
			FHitResult Hit;
			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AC130HUDRangeTrace), true);
			if (GunshipPawn)
			{
				QueryParams.AddIgnoredActor(GunshipPawn);
			}

			const FVector TraceEnd = CamLoc + CamRot.Vector() * MaxRangeTraceCm;
			if (World->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_Visibility, QueryParams))
			{
				const float RangeMeters = Hit.Distance * 0.01f;
				RngText = FString::Printf(TEXT("RNG   %5.0f M"), RangeMeters);
			}
		}
	}

	DrawShadowedText(AltText, X + 10.0f, Y + 8.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(ElText, X + 10.0f, Y + 27.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(RngText, X + 10.0f, Y + 46.0f, Style, Font, Style.FontScale, false, false);
}

void AAC130HUD::DrawShadowedLine(float X1, float Y1, float X2, float Y2, const FResolvedHUDStyle& Style, float Thickness)
{
	DrawLine(X1 + Style.ShadowOffsetPx.X, Y1 + Style.ShadowOffsetPx.Y, X2 + Style.ShadowOffsetPx.X, Y2 + Style.ShadowOffsetPx.Y, Style.ShadowColor, Thickness);
	DrawLine(X1, Y1, X2, Y2, Style.ForegroundColor, Thickness);
}

void AAC130HUD::DrawShadowedText(const FString& Text, float X, float Y, const FResolvedHUDStyle& Style, UFont* Font, float Scale, bool bCenterX, bool bCenterY)
{
	float DrawX = X;
	float DrawY = Y;

	if (bCenterX || bCenterY)
	{
		float TextW = 0.0f;
		float TextH = 0.0f;
		GetTextSize(Text, TextW, TextH, Font, Scale);
		if (bCenterX)
		{
			DrawX -= TextW * 0.5f;
		}
		if (bCenterY)
		{
			DrawY -= TextH * 0.5f;
		}
	}

	DrawText(Text, Style.ShadowColor, DrawX + Style.ShadowOffsetPx.X, DrawY + Style.ShadowOffsetPx.Y, Font, Scale, false);
	DrawText(Text, Style.ForegroundColor, DrawX, DrawY, Font, Scale, false);
}

void AAC130HUD::DrawPanelBox(float X, float Y, float W, float H, const FResolvedHUDStyle& Style)
{
	DrawRect(Style.PanelBackgroundColor, X, Y, W, H);
	DrawShadowedLine(X, Y, X + W, Y, Style, 1.0f);
	DrawShadowedLine(X, Y + H, X + W, Y + H, Style, 1.0f);
	DrawShadowedLine(X, Y, X, Y + H, Style, 1.0f);
	DrawShadowedLine(X + W, Y, X + W, Y + H, Style, 1.0f);
}

FString AAC130HUD::GetSensorModeLabel(EAC130SensorMode Mode)
{
	switch (Mode)
	{
	case EAC130SensorMode::FLIR_WhiteHot:
		return TEXT("FLIR WH");
	case EAC130SensorMode::FLIR_BlackHot:
		return TEXT("FLIR BH");
	case EAC130SensorMode::NVG:
		return TEXT("NVG");
	case EAC130SensorMode::Daylight:
	default:
		return TEXT("DAY");
	}
}

FString AAC130HUD::GetCompassTickLabel(int32 NormalizedDeg)
{
	switch (NormalizedDeg)
	{
	case 0:   return TEXT("N");
	case 45:  return TEXT("NE");
	case 90:  return TEXT("E");
	case 135: return TEXT("SE");
	case 180: return TEXT("S");
	case 225: return TEXT("SW");
	case 270: return TEXT("W");
	case 315: return TEXT("NW");
	default:
		if (NormalizedDeg % 30 == 0)
		{
			return FString::Printf(TEXT("%03d"), NormalizedDeg);
		}
		return FString();
	}
}
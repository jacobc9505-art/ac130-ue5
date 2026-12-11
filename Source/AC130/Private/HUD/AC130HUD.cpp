#include "HUD/AC130HUD.h"
#include "AI/AC130TargetManager.h"
#include "Kismet/GameplayStatics.h"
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
#include "Weapons/AC130WeaponComponent.h"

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
	const UAC130WeaponComponent* WeaponComp = GunshipPawn ? GunshipPawn->GetWeaponComponent() : nullptr;

	const EAC130SensorMode CurrentMode = SensorComp ? SensorComp->GetCurrentSensorMode() : EAC130SensorMode::Daylight;
	const EAC130WeaponType ActiveWeapon = WeaponComp ? WeaponComp->GetCurrentWeapon() : EAC130WeaponType::Cannon25mm;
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

	const float SlantRangeMeters = ComputeSlantRangeMeters(GunshipPawn, SensorCamera);

	DrawCompassTape(Style, HUDFont, HeadingDeg);
	DrawReticle(Style, HUDFont, CurrentFOV, ActiveWeapon);
	DrawSensorBadge(Style, HUDFont, CurrentMode);
	DrawTelemetryBlock(Style, HUDFont, GunshipPawn, SensorCamera, SlantRangeMeters);
	DrawWeaponPanel(Style, HUDFont, WeaponComp, SlantRangeMeters);
	DrawTargetStatusPanel();
	DrawHitKillFeedback();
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
	BaseColor.A = 0.92f;
	Style.ForegroundColor = BaseColor;
	return Style;
}

float AAC130HUD::ComputeSlantRangeMeters(const AAC130GunshipPawn* GunshipPawn, const UCameraComponent* Camera) const
{
	if (!Camera)
	{
		return -1.0f;
	}

	if (UWorld* World = GetWorld())
	{
		const FVector CamLoc = Camera->GetComponentLocation();
		const FVector TraceEnd = CamLoc + Camera->GetForwardVector() * MaxRangeTraceCm;

		FHitResult Hit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AC130HUDRangeTrace), true);
		if (GunshipPawn)
		{
			QueryParams.AddIgnoredActor(GunshipPawn);
		}

		if (World->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_Visibility, QueryParams))
		{
			return Hit.Distance * 0.01f;
		}
	}

	return -1.0f;
}

void AAC130HUD::DrawReticle(const FResolvedHUDStyle& Style, UFont* Font, float CurrentFOV, EAC130WeaponType ActiveWeapon)
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const float Thickness = Style.ReticleLineThickness;

	float Gap = Style.ReticleCenterGap;
	float Arm = Style.ReticleArmLength;
	int32 TickCount = Style.ReticleTickCount;
	float BoxPadW = 26.0f;
	float BoxPadH = 18.0f;
	float CornerLen = 14.0f;

	switch (ActiveWeapon)
	{
	case EAC130WeaponType::Cannon25mm:
		Gap = FMath::Max(6.0f, Style.ReticleCenterGap * 0.70f);
		Arm = Style.ReticleArmLength * 0.78f;
		TickCount = FMath::Min(Style.ReticleTickCount, 3);
		BoxPadW = 16.0f;
		BoxPadH = 12.0f;
		CornerLen = 10.0f;
		break;

	case EAC130WeaponType::Howitzer105mm:
		Gap = Style.ReticleCenterGap * 1.35f;
		Arm = Style.ReticleArmLength * 1.25f;
		TickCount = Style.ReticleTickCount;
		BoxPadW = 38.0f;
		BoxPadH = 28.0f;
		CornerLen = 20.0f;
		break;

	case EAC130WeaponType::Bofors40mm:
	default:
		break;
	}

	// Main crosshair arms with 2px dark outline
	DrawOutlinedLine(CX - Gap - Arm, CY, CX - Gap, CY, Style, Thickness);
	DrawOutlinedLine(CX + Gap, CY, CX + Gap + Arm, CY, Style, Thickness);
	DrawOutlinedLine(CX, CY - Gap - Arm, CX, CY - Gap, Style, Thickness);
	DrawOutlinedLine(CX, CY + Gap, CX, CY + Gap + Arm, Style, Thickness);

	// Mil-dot / stadia ticks along each arm
	if (TickCount > 0)
	{
		const float HalfTick = Style.ReticleTickLength * 0.5f;
		const float Step = Arm / static_cast<float>(TickCount + 1);
		for (int32 Index = 1; Index <= TickCount; ++Index)
		{
			const float Dist = Gap + Step * static_cast<float>(Index);
			const float TickHalf = (Index % 2 == 0) ? HalfTick : (HalfTick * 0.65f);
			DrawOutlinedLine(CX - Dist, CY - TickHalf, CX - Dist, CY + TickHalf, Style, 1.0f);
			DrawOutlinedLine(CX + Dist, CY - TickHalf, CX + Dist, CY + TickHalf, Style, 1.0f);
			DrawOutlinedLine(CX - TickHalf, CY - Dist, CX + TickHalf, CY - Dist, Style, 1.0f);
			DrawOutlinedLine(CX - TickHalf, CY + Dist, CX + TickHalf, CY + Dist, Style, 1.0f);
		}
	}

	// 105mm wide outer blast-ring segmented octagon
	if (ActiveWeapon == EAC130WeaponType::Howitzer105mm)
	{
		const float BlastRingRadius = Gap + Arm * 0.72f;
		constexpr int32 RingSegments = 16;
		for (int32 Seg = 0; Seg < RingSegments; Seg += 2)
		{
			const float A0 = (2.0f * PI * static_cast<float>(Seg)) / static_cast<float>(RingSegments);
			const float A1 = (2.0f * PI * static_cast<float>(Seg + 1)) / static_cast<float>(RingSegments);
			const float X0 = CX + FMath::Cos(A0) * BlastRingRadius;
			const float Y0 = CY + FMath::Sin(A0) * BlastRingRadius;
			const float X1 = CX + FMath::Cos(A1) * BlastRingRadius;
			const float Y1 = CY + FMath::Sin(A1) * BlastRingRadius;
			DrawOutlinedLine(X0, Y0, X1, Y1, Style, 1.25f);
		}
	}

	// Outer framing brackets with strong dark outline
	const float BoxHalfW = Gap + Arm + BoxPadW;
	const float BoxHalfH = Gap + Arm + BoxPadH;

	// Top-left
	DrawOutlinedLine(CX - BoxHalfW, CY - BoxHalfH, CX - BoxHalfW + CornerLen, CY - BoxHalfH, Style, Thickness);
	DrawOutlinedLine(CX - BoxHalfW, CY - BoxHalfH, CX - BoxHalfW, CY - BoxHalfH + CornerLen, Style, Thickness);
	// Top-right
	DrawOutlinedLine(CX + BoxHalfW, CY - BoxHalfH, CX + BoxHalfW - CornerLen, CY - BoxHalfH, Style, Thickness);
	DrawOutlinedLine(CX + BoxHalfW, CY - BoxHalfH, CX + BoxHalfW, CY - BoxHalfH + CornerLen, Style, Thickness);
	// Bottom-left
	DrawOutlinedLine(CX - BoxHalfW, CY + BoxHalfH, CX - BoxHalfW + CornerLen, CY + BoxHalfH, Style, Thickness);
	DrawOutlinedLine(CX - BoxHalfW, CY + BoxHalfH, CX - BoxHalfW, CY + BoxHalfH - CornerLen, Style, Thickness);
	// Bottom-right
	DrawOutlinedLine(CX + BoxHalfW, CY + BoxHalfH, CX + BoxHalfW - CornerLen, CY + BoxHalfH, Style, Thickness);
	DrawOutlinedLine(CX + BoxHalfW, CY + BoxHalfH, CX + BoxHalfW, CY + BoxHalfH - CornerLen, Style, Thickness);

	// Live FOV / Zoom readout in subtle dark backing pill beneath bottom-right bracket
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
	const float FOVScale = Style.FontScale * 0.95f;
	float TextW = 0.0f;
	float TextH = 0.0f;
	GetTextSize(FOVText, TextW, TextH, Font, FOVScale);

	const float PillPadX = 6.0f;
	const float PillPadY = 3.0f;
	const float PillW = TextW + PillPadX * 2.0f;
	const float PillH = TextH + PillPadY * 2.0f;
	const float PillX = CX + BoxHalfW - PillW;
	const float PillY = CY + BoxHalfH + 6.0f;

	DrawPanelBox(PillX, PillY, PillW, PillH, Style);
	DrawShadowedText(FOVText, PillX + PillW * 0.5f, PillY + PillH * 0.5f, Style, Font, FOVScale, true, true);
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

	DrawOutlinedLine(CX, TapeBottom + 1.0f, CX - 5.0f, TapeBottom + 7.0f, Style, 1.5f);
	DrawOutlinedLine(CX, TapeBottom + 1.0f, CX + 5.0f, TapeBottom + 7.0f, Style, 1.5f);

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

void AAC130HUD::DrawTelemetryBlock(const FResolvedHUDStyle& Style, UFont* Font, const AAC130GunshipPawn* GunshipPawn, const UCameraComponent* Camera, float SlantRangeMeters)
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
		const FRotator CamRot = Camera->GetComponentRotation();
		ElText = FString::Printf(TEXT("EL    %+5.1f\u00B0"), CamRot.Pitch);
	}

	if (SlantRangeMeters > 0.0f)
	{
		RngText = FString::Printf(TEXT("RNG   %5.0f M"), SlantRangeMeters);
	}

	DrawShadowedText(AltText, X + 10.0f, Y + 8.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(ElText, X + 10.0f, Y + 27.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(RngText, X + 10.0f, Y + 46.0f, Style, Font, Style.FontScale, false, false);
}

void AAC130HUD::DrawWeaponPanel(const FResolvedHUDStyle& Style, UFont* Font, const UAC130WeaponComponent* WeaponComp, float SlantRangeMeters)
{
	const float W = 242.0f;
	const float H = 82.0f;
	const float X = FMath::Max(24.0f, Canvas->ClipX - W - 24.0f);
	const float Y = FMath::Max(24.0f, Canvas->ClipY - H - 24.0f);

	DrawPanelBox(X, Y, W, H, Style);

	const EAC130WeaponType ActiveWeapon = WeaponComp ? WeaponComp->GetCurrentWeapon() : EAC130WeaponType::Cannon25mm;
	const FString WeaponName = GetWeaponLabel(ActiveWeapon);

	FString AmmoLine = TEXT("AMMO  ---");
	FString TofLine = TEXT("TOF   ---");

	if (WeaponComp)
	{
		if (WeaponComp->IsReloading())
		{
			AmmoLine = FString::Printf(TEXT("RELOAD  %.1fS"), WeaponComp->GetReloadTimeRemaining());
		}
		else
		{
			AmmoLine = FString::Printf(TEXT("AMMO  %d/%d"), WeaponComp->GetCurrentAmmo(), WeaponComp->GetCurrentClipSize());
		}

		if (SlantRangeMeters > 0.0f)
		{
			const float TofSec = WeaponComp->GetEstimatedTimeOfFlight(SlantRangeMeters);
			TofLine = FString::Printf(TEXT("TOF   %.1fS"), TofSec);
		}
	}

	const FString HintLine = TEXT("[LMB] FIRE  [Q/F1-F3] WPN  [R] RLD");

	DrawShadowedText(WeaponName, X + 10.0f, Y + 7.0f, Style, Font, Style.FontScale * 1.05f, false, false);
	DrawShadowedText(AmmoLine, X + 10.0f, Y + 26.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(TofLine, X + 10.0f, Y + 44.0f, Style, Font, Style.FontScale, false, false);
	DrawShadowedText(HintLine, X + 10.0f, Y + 63.0f, Style, Font, Style.FontScale * 0.78f, false, false);
}

void AAC130HUD::DrawOutlinedLine(float X1, float Y1, float X2, float Y2, const FResolvedHUDStyle& Style, float Thickness)
{
	// 2px thicker dark outline + subtle offset for crisp readability on bright Daylight / FLIR Black-Hot
	DrawLine(X1, Y1, X2, Y2, Style.ShadowColor, Thickness + 2.5f);
	DrawLine(X1 + Style.ShadowOffsetPx.X, Y1 + Style.ShadowOffsetPx.Y, X2 + Style.ShadowOffsetPx.X, Y2 + Style.ShadowOffsetPx.Y, Style.ShadowColor, Thickness + 1.0f);
	DrawLine(X1, Y1, X2, Y2, Style.ForegroundColor, Thickness);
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

FString AAC130HUD::GetWeaponLabel(EAC130WeaponType WeaponType)
{
	switch (WeaponType)
	{
	case EAC130WeaponType::Bofors40mm:
		return TEXT("40MM BOFORS");
	case EAC130WeaponType::Howitzer105mm:
		return TEXT("105MM HOWITZER");
	case EAC130WeaponType::Cannon25mm:
	default:
		return TEXT("25MM GAU-12");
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
AAC130TargetManager* AAC130HUD::ResolveTargetManager()
{
	if (CachedTargetManager.IsValid())
	{
		return CachedTargetManager.Get();
	}

	if (UWorld* World = GetWorld())
	{
		CachedTargetManager = Cast<AAC130TargetManager>(UGameplayStatics::GetActorOfClass(World, AAC130TargetManager::StaticClass()));
	}

	return CachedTargetManager.Get();
}

void AAC130HUD::DrawTargetStatusPanel()
{
	if (!Canvas)
	{
		return;
	}

	AAC130TargetManager* TargetMgr = ResolveTargetManager();
	if (!TargetMgr)
	{
		return;
	}

	const int32 AliveCount = TargetMgr->GetAliveTargetCount();
	const int32 TotalCount = TargetMgr->GetTotalTargetCount();
	const int32 KillCount = TargetMgr->GetDestroyedTargetCount();

	const float PanelW = 196.0f;
	const float PanelH = 54.0f;
	const float PanelX = Canvas->ClipX - PanelW - 22.0f;
	const float PanelY = 18.0f;

	const FLinearColor BgColor(0.02f, 0.03f, 0.04f, 0.72f);
	const FLinearColor BorderColor(0.85f, 0.90f, 0.92f, 0.65f);
	const FLinearColor TextColor(0.95f, 0.98f, 0.96f, 0.96f);

	DrawRect(BgColor, PanelX, PanelY, PanelW, PanelH);
	DrawLine(PanelX, PanelY, PanelX + PanelW, PanelY, BorderColor, 1.0f);
	DrawLine(PanelX, PanelY + PanelH, PanelX + PanelW, PanelY + PanelH, BorderColor, 1.0f);
	DrawLine(PanelX, PanelY, PanelX, PanelY + PanelH, BorderColor, 1.0f);
	DrawLine(PanelX + PanelW, PanelY, PanelX + PanelW, PanelY + PanelH, BorderColor, 1.0f);

	const FString TargetsLine = FString::Printf(TEXT("TARGETS: %d / %d"), AliveCount, TotalCount);
	const FString KillsLine = FString::Printf(TEXT("KILLS:   %d"), KillCount);

	DrawText(TargetsLine, TextColor, PanelX + 12.0f, PanelY + 8.0f, nullptr, 1.05f, false);
	DrawText(KillsLine, TextColor, PanelX + 12.0f, PanelY + 28.0f, nullptr, 1.05f, false);
}

void AAC130HUD::DrawHitKillFeedback()
{
	if (!Canvas)
	{
		return;
	}

	const UWorld* World = GetWorld();
	AAC130TargetManager* TargetMgr = ResolveTargetManager();
	if (!World || !TargetMgr)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	const float KillAge = Now - TargetMgr->GetLastKillWorldTime();
	const float HitAge = Now - TargetMgr->GetLastHitWorldTime();
	constexpr float DisplayDurationSec = 1.5f;

	FString BannerText;
	float Age = 99.0f;
	FLinearColor AccentColor(0.98f, 0.95f, 0.72f, 1.0f);

	if (KillAge >= 0.0f && KillAge <= DisplayDurationSec)
	{
		BannerText = TEXT("TARGET DESTROYED");
		Age = KillAge;
		AccentColor = FLinearColor(1.0f, 0.38f, 0.24f, 1.0f);
	}
	else if (HitAge >= 0.0f && HitAge <= DisplayDurationSec)
	{
		BannerText = TEXT("HIT");
		Age = HitAge;
		AccentColor = FLinearColor(0.98f, 0.96f, 0.78f, 1.0f);
	}
	else
	{
		return;
	}

	const float FadeAlpha = (Age > 1.1f) ? FMath::Clamp(1.0f - (Age - 1.1f) / 0.4f, 0.0f, 1.0f) : 1.0f;
	AccentColor.A = FadeAlpha;

	float TextW = 0.0f;
	float TextH = 0.0f;
	GetTextSize(BannerText, TextW, TextH, nullptr, 1.15f);

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;
	const float PillW = TextW + 24.0f;
	const float PillH = TextH + 10.0f;
	const float PillX = CenterX - PillW * 0.5f;
	const float PillY = CenterY + 68.0f;

	DrawRect(FLinearColor(0.02f, 0.03f, 0.04f, 0.78f * FadeAlpha), PillX, PillY, PillW, PillH);
	DrawText(BannerText, AccentColor, PillX + 12.0f, PillY + 5.0f, nullptr, 1.15f, false);
}
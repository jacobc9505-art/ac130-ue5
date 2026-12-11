#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Sensors/AC130SensorTypes.h"
#include "Weapons/AC130WeaponTypes.h"
#include "AC130HUD.generated.h"

class AAC130GunshipPawn;
class UAC130HUDConfig;
class UAC130WeaponComponent;
class UCameraComponent;
class UFont;

UCLASS()
class AC130_API AAC130HUD : public AHUD
{
	GENERATED_BODY()

public:
	AAC130HUD();

	virtual void DrawHUD() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	TObjectPtr<UAC130HUDConfig> HUDConfig = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD", meta = (ClampMin = "1000.0"))
	float MaxRangeTraceCm = 1000000.0f;

private:
	struct FResolvedHUDStyle
	{
		float ReticleArmLength = 44.0f;
		float ReticleCenterGap = 12.0f;
		float ReticleLineThickness = 1.5f;
		int32 ReticleTickCount = 4;
		float ReticleTickLength = 6.0f;
		float CompassWidthPx = 440.0f;
		float CompassRangeDeg = 90.0f;
		float CompassTopOffsetPx = 24.0f;
		float FontScale = 1.0f;
		FVector2D ShadowOffsetPx = FVector2D(1.0f, 1.0f);
		FLinearColor ForegroundColor = FLinearColor(0.95f, 0.97f, 0.95f, 0.90f);
		FLinearColor ShadowColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.85f);
		FLinearColor PanelBackgroundColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.40f);
	};

	FResolvedHUDStyle ResolveStyle(EAC130SensorMode Mode) const;
	float ComputeSlantRangeMeters(const AAC130GunshipPawn* GunshipPawn, const UCameraComponent* Camera) const;

	void DrawReticle(const FResolvedHUDStyle& Style, UFont* Font, float CurrentFOV, EAC130WeaponType ActiveWeapon);
	void DrawCompassTape(const FResolvedHUDStyle& Style, UFont* Font, float HeadingDeg);
	void DrawSensorBadge(const FResolvedHUDStyle& Style, UFont* Font, EAC130SensorMode Mode);
	void DrawTelemetryBlock(const FResolvedHUDStyle& Style, UFont* Font, const AAC130GunshipPawn* GunshipPawn, const UCameraComponent* Camera, float SlantRangeMeters);
	void DrawWeaponPanel(const FResolvedHUDStyle& Style, UFont* Font, const UAC130WeaponComponent* WeaponComp, float SlantRangeMeters);

	void DrawOutlinedLine(float X1, float Y1, float X2, float Y2, const FResolvedHUDStyle& Style, float Thickness);
	void DrawShadowedLine(float X1, float Y1, float X2, float Y2, const FResolvedHUDStyle& Style, float Thickness);
	void DrawShadowedText(const FString& Text, float X, float Y, const FResolvedHUDStyle& Style, UFont* Font, float Scale, bool bCenterX = false, bool bCenterY = false);
	void DrawPanelBox(float X, float Y, float W, float H, const FResolvedHUDStyle& Style);

	static FString GetSensorModeLabel(EAC130SensorMode Mode);
	static FString GetWeaponLabel(EAC130WeaponType WeaponType);
	static FString GetCompassTickLabel(int32 NormalizedDeg);

	TWeakObjectPtr<class AAC130TargetManager> CachedTargetManager;
	class AAC130TargetManager* ResolveTargetManager();
	void DrawTargetStatusPanel();
	void DrawHitKillFeedback();};
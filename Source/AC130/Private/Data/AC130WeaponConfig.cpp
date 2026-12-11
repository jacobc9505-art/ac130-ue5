#include "Data/AC130WeaponConfig.h"

UAC130WeaponConfig::UAC130WeaponConfig()
{
	Weapons.Add(GetDefaultSpec(EAC130WeaponType::Cannon25mm));
	Weapons.Add(GetDefaultSpec(EAC130WeaponType::Bofors40mm));
	Weapons.Add(GetDefaultSpec(EAC130WeaponType::Howitzer105mm));
}

const FAC130WeaponSpec* UAC130WeaponConfig::FindWeaponSpec(EAC130WeaponType Type) const
{
	for (const FAC130WeaponSpec& Spec : Weapons)
	{
		if (Spec.WeaponType == Type)
		{
			return &Spec;
		}
	}

	return nullptr;
}

FAC130WeaponSpec UAC130WeaponConfig::GetDefaultSpec(EAC130WeaponType Type)
{
	FAC130WeaponSpec Spec;
	switch (Type)
	{
	case EAC130WeaponType::Bofors40mm:
		Spec.WeaponType = EAC130WeaponType::Bofors40mm;
		Spec.DisplayName = FText::FromString(TEXT("40MM BOFORS"));
		Spec.FireIntervalSec = 0.50f;
		Spec.ClipSize = 4;
		Spec.ReloadTimeSec = 2.0f;
		Spec.ProjectileSpeedCmPerSec = 85000.0f;
		Spec.BlastRadiusCm = 600.0f;
		Spec.BaseDamage = 120.0f;
		Spec.SpreadDeg = 0.18f;
		Spec.bAutomatic = true;
		Spec.TracerScale = 3.4f;
		Spec.BlastDurationSec = 0.85f;
		break;

	case EAC130WeaponType::Howitzer105mm:
		Spec.WeaponType = EAC130WeaponType::Howitzer105mm;
		Spec.DisplayName = FText::FromString(TEXT("105MM HOWITZER"));
		Spec.FireIntervalSec = 0.50f;
		Spec.ClipSize = 1;
		Spec.ReloadTimeSec = 4.5f;
		Spec.ProjectileSpeedCmPerSec = 47000.0f;
		Spec.BlastRadiusCm = 1800.0f;
		Spec.BaseDamage = 400.0f;
		Spec.SpreadDeg = 0.08f;
		Spec.bAutomatic = false;
		Spec.TracerScale = 5.5f;
		Spec.BlastDurationSec = 1.20f;
		break;

	case EAC130WeaponType::Cannon25mm:
	default:
		Spec.WeaponType = EAC130WeaponType::Cannon25mm;
		Spec.DisplayName = FText::FromString(TEXT("25MM GAU-12"));
		Spec.FireIntervalSec = 0.06f;
		Spec.ClipSize = 100;
		Spec.ReloadTimeSec = 2.5f;
		Spec.ProjectileSpeedCmPerSec = 110000.0f;
		Spec.BlastRadiusCm = 250.0f;
		Spec.BaseDamage = 35.0f;
		Spec.SpreadDeg = 0.35f;
		Spec.bAutomatic = true;
		Spec.TracerScale = 2.0f;
		Spec.BlastDurationSec = 0.55f;
		break;
	}

	return Spec;
}
#include "Data/AC130HUDConfig.h"

FLinearColor UAC130HUDConfig::GetColorForSensorMode(EAC130SensorMode Mode) const
{
	FLinearColor BaseColor = DaylightColor;
	switch (Mode)
	{
	case EAC130SensorMode::FLIR_WhiteHot:
		BaseColor = FLIRWhiteHotColor;
		break;
	case EAC130SensorMode::FLIR_BlackHot:
		BaseColor = FLIRBlackHotColor;
		break;
	case EAC130SensorMode::NVG:
		BaseColor = NVGColor;
		break;
	case EAC130SensorMode::Daylight:
	default:
		BaseColor = DaylightColor;
		break;
	}

	BaseColor.A = FMath::Clamp(BaseColor.A * HUDOpacity, 0.0f, 1.0f);
	return BaseColor;
}
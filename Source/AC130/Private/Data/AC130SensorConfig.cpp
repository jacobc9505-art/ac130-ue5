#include "Data/AC130SensorConfig.h"

const FAC130SensorProfile* UAC130SensorConfig::FindProfile(EAC130SensorMode Mode) const
{
	for (const FAC130SensorProfile& Profile : Profiles)
	{
		if (Profile.Mode == Mode)
		{
			return &Profile;
		}
	}

	return nullptr;
}
#include "Core/AC130GameMode.h"
#include "Core/AC130GunshipPawn.h"
#include "Core/AC130PlayerController.h"

AAC130GameMode::AAC130GameMode()
{
	DefaultPawnClass = AAC130GunshipPawn::StaticClass();
	PlayerControllerClass = AAC130PlayerController::StaticClass();
}
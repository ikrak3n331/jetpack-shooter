#include "TribesPlayerController.h"

ATribesPlayerController::ATribesPlayerController()
{
	bShowMouseCursor = false;
}

void ATribesPlayerController::BeginPlay()
{
	Super::BeginPlay();

	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
}

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TribesPlayerController.generated.h"

UCLASS()
class MYPROJECT_API ATribesPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATribesPlayerController();

protected:
	virtual void BeginPlay() override;
};

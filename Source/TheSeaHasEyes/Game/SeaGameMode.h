#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "SeaGameMode.generated.h"

// Spawns the encounter director in any level, possesses the lantern pawn and uses the encounter HUD.
UCLASS()
class ASeaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASeaGameMode();
	virtual void StartPlay() override;
};

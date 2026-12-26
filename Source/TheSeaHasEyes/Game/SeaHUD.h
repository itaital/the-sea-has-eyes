#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"

#include "SeaHUD.generated.h"

// Draws the optional debug overlay (F1), the opening line and the end cards.
UCLASS()
class ASeaHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};

// The keeper: fixed in the lantern room. Mouse or A/D turns the wheel, Space
// works the shutter, R restarts, Tab toggles the debug overlay, P saves a recording.
// (F1-F5 are left alone: Unreal binds them to view modes in development builds.)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "SeaLanternPawn.generated.h"

class ASeaEncounterDirector;
class UCameraComponent;

UCLASS()
class ASeaLanternPawn : public APawn
{
	GENERATED_BODY()

public:
	ASeaLanternPawn();

	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(EditAnywhere, Category = "Sea|Input")
	float MouseDegreesPerUnit = 0.35f;

private:
	ASeaEncounterDirector* GetDirector();
	void OnMouseX(float Value);
	void OnTurnLeft(float Value);
	void OnTurnRight(float Value);
	void OnShutter();
	void OnRestart();
	void OnDebug();
	void OnSave();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	TWeakObjectPtr<ASeaEncounterDirector> Director;
	float LeftHeld = 0.0f;
	float RightHeld = 0.0f;
};

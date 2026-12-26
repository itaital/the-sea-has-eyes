#include "Game/SeaLanternPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

#include "Game/SeaEncounterDirector.h"

ASeaLanternPawn::ASeaLanternPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("LanternRoomCamera"));
	Camera->SetupAttachment(RootComponent);
	// Behind and above the lens, looking out to sea (+X).
	Camera->SetRelativeLocation(FVector(-700.0, 0.0, 4250.0));
	Camera->SetRelativeRotation(FRotator(-7.0, 0.0, 0.0));
	Camera->SetFieldOfView(75.0f);
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
}

void ASeaLanternPawn::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	if (APlayerController* PC = Cast<APlayerController>(NewController))
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
}

ASeaEncounterDirector* ASeaLanternPawn::GetDirector()
{
	if (!Director.IsValid())
	{
		for (TActorIterator<ASeaEncounterDirector> It(GetWorld()); It; ++It)
		{
			Director = *It;
			break;
		}
	}
	return Director.Get();
}

void ASeaLanternPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	// Direct key bindings: the project needs no input mapping assets.
	PlayerInputComponent->BindAxisKey(EKeys::MouseX, this, &ASeaLanternPawn::OnMouseX);
	PlayerInputComponent->BindAxisKey(EKeys::A, this, &ASeaLanternPawn::OnTurnLeft);
	PlayerInputComponent->BindAxisKey(EKeys::D, this, &ASeaLanternPawn::OnTurnRight);
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ASeaLanternPawn::OnShutter);
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &ASeaLanternPawn::OnRestart);
	PlayerInputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ASeaLanternPawn::OnDebug);
	PlayerInputComponent->BindKey(EKeys::P, IE_Pressed, this, &ASeaLanternPawn::OnSave);
}

void ASeaLanternPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ASeaEncounterDirector* D = GetDirector())
	{
		D->SetTurnAxis(RightHeld - LeftHeld);
		// The keeper's head follows the lens a little.
		const float Beam = D->GetEncounter().GetState().BeamDeg;
		Camera->SetRelativeRotation(FRotator(-7.0f, Beam * 0.45f, 0.0f));
	}
}

void ASeaLanternPawn::OnMouseX(float Value)
{
	if (Value != 0.0f)
	{
		if (ASeaEncounterDirector* D = GetDirector())
		{
			D->AddAimDegrees(Value * MouseDegreesPerUnit);
		}
	}
}

void ASeaLanternPawn::OnTurnLeft(float Value)
{
	LeftHeld = Value;
}

void ASeaLanternPawn::OnTurnRight(float Value)
{
	RightHeld = Value;
}

void ASeaLanternPawn::OnShutter()
{
	if (ASeaEncounterDirector* D = GetDirector())
	{
		D->RequestShutterToggle();
	}
}

void ASeaLanternPawn::OnRestart()
{
	if (ASeaEncounterDirector* D = GetDirector())
	{
		D->RequestRestart();
	}
}

void ASeaLanternPawn::OnDebug()
{
	if (ASeaEncounterDirector* D = GetDirector())
	{
		D->ToggleDebug();
	}
}

void ASeaLanternPawn::OnSave()
{
	if (ASeaEncounterDirector* D = GetDirector())
	{
		D->SaveRecording();
	}
}

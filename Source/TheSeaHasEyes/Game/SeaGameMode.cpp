#include "Game/SeaGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"

#include "Game/SeaEncounterDirector.h"
#include "Game/SeaHUD.h"
#include "Game/SeaLanternPawn.h"

ASeaGameMode::ASeaGameMode()
{
	DefaultPawnClass = ASeaLanternPawn::StaticClass();
	HUDClass = ASeaHUD::StaticClass();
}

void ASeaGameMode::StartPlay()
{
	UWorld* World = GetWorld();
	if (World && !TActorIterator<ASeaEncounterDirector>(World))
	{
		World->SpawnActor<ASeaEncounterDirector>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	Super::StartPlay();
}

#include "Game/SeaHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"

#include "Game/SeaEncounterDirector.h"
#include "Sim/SeaPresentation.h"

void ASeaHUD::DrawHUD()
{
	Super::DrawHUD();
	ASeaEncounterDirector* Director = nullptr;
	for (TActorIterator<ASeaEncounterDirector> It(GetWorld()); It; ++It)
	{
		Director = *It;
		break;
	}
	if (!Director || !Canvas)
	{
		return;
	}
	const SeaSim::Encounter& E = Director->GetEncounter();
	const SeaSim::State& S = E.GetState();
	UFont* Small = GEngine->GetSmallFont();
	UFont* Large = GEngine->GetLargeFont();
	const float CenterX = Canvas->ClipX * 0.5f;

	if (Director->GetPresentationSeconds() < 5.0f)
	{
		DrawText(TEXT("Get the ferry home."), FLinearColor(0.9f, 0.9f, 0.9f), CenterX - 90.0f, 60.0f, Large, 1.2f);
	}

	if (Director->IsDebugVisible())
	{
		std::vector<std::string> Lines = SeaSim::DebugOverlayLines(E);
		if (Director->IsReplaying())
		{
			Lines.emplace_back("REPLAY");
		}
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.7f), 8.0f, 8.0f, 720.0f, 12.0f + static_cast<float>(Lines.size()) * 18.0f);
		for (int32 Index = 0; Index < static_cast<int32>(Lines.size()); ++Index)
		{
			DrawText(UTF8_TO_TCHAR(Lines[Index].c_str()), FLinearColor(0.55f, 0.9f, 0.55f), 14.0f, 12.0f + Index * 18.0f, Small);
		}
		DrawRect(S.Phase == SeaSim::PredatorPhase::Warning ? FLinearColor::Red : FLinearColor(0.6f, 0.25f, 0.15f), 740.0f, 12.0f,
			240.0f * S.Danger, 12.0f);
	}

	if (S.Result != SeaSim::Outcome::InProgress)
	{
		const SeaSim::EndCard Card = SeaSim::EndCardFor(S.Result);
		const FString Title = UTF8_TO_TCHAR(Card.Title);
		const FString Line = UTF8_TO_TCHAR(Card.Line);
		float TitleW = 0.0f, TitleH = 0.0f, LineW = 0.0f, LineH = 0.0f;
		GetTextSize(Title, TitleW, TitleH, Large, 2.0f);
		GetTextSize(Line, LineW, LineH, Large, 1.0f);
		DrawText(Title, FLinearColor(Card.R, Card.G, Card.B), CenterX - TitleW * 0.5f, Canvas->ClipY * 0.3f, Large, 2.0f);
		DrawText(Line, FLinearColor(0.85f, 0.85f, 0.85f), CenterX - LineW * 0.5f, Canvas->ClipY * 0.3f + TitleH + 12.0f, Large, 1.0f);
		DrawText(TEXT("R to try again"), FLinearColor(0.6f, 0.6f, 0.6f), CenterX - 50.0f, Canvas->ClipY * 0.3f + TitleH + LineH + 30.0f, Small);
	}
}

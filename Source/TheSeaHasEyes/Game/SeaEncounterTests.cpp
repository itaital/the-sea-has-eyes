// Unreal automation tests for the portable simulation (Session Frontend > Automation,
// filter "TheSeaHasEyes"). The full suite lives in Tests/SeaTests.cpp (standalone);
// these confirm the same code behaves identically when built by UnrealBuildTool.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "Sim/SeaEncounter.h"
#include "Sim/SeaReplay.h"

#include <string>

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSeaWinningReplayTest, "TheSeaHasEyes.Encounter.WinningReplayFromFreshRun",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FSeaWinningReplayTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Recordings"), TEXT("winning_run.seareplay"));
	FString Text;
	if (!TestTrue(TEXT("recording exists"), FFileHelper::LoadFileToString(Text, *Path)))
	{
		return false;
	}
	SeaSim::Replay Rec;
	std::string Error;
	if (!TestTrue(TEXT("recording parses"), SeaSim::Replay::FromText(std::string(TCHAR_TO_UTF8(*Text)), Rec, &Error)))
	{
		return false;
	}
	SeaSim::Outcome Result = SeaSim::Outcome::InProgress;
	uint64_t Fingerprint = 0;
	TestTrue(TEXT("fresh run reproduces the recording bit-for-bit"), SeaSim::VerifyReplay(Rec, SeaSim::Tuning(), &Result, &Fingerprint));
	TestTrue(TEXT("fresh run docks"), Result == SeaSim::Outcome::Docked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSeaDarknessTest, "TheSeaHasEyes.Encounter.PermanentDarknessGrounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FSeaDarknessTest::RunTest(const FString& Parameters)
{
	SeaSim::Encounter E;
	for (int32 Step = 0; Step < 60 * 120 && E.GetState().Result == SeaSim::Outcome::InProgress; ++Step)
	{
		E.Step(SeaSim::InputFrame());
	}
	TestTrue(TEXT("grounded"), E.GetState().Result == SeaSim::Outcome::Grounded);
	TestEqual(TEXT("at the first gate"), E.GetState().GroundedAtGate, 0);
	TestEqual(TEXT("darkness never wakes the predator"), E.GetState().Danger, 0.0f);
	return true;
}

#endif

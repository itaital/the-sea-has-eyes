// The Sea Has Eyes - simulation tests. Standalone; run via .\build.ps1 -Test
#include "../Source/TheSeaHasEyes/Sim/SeaClock.h"
#include "../Source/TheSeaHasEyes/Sim/SeaEncounter.h"
#include "../Source/TheSeaHasEyes/Sim/SeaReplay.h"
#include "../Tools/SeaPolicies.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace SeaSim;
using namespace SeaPolicy;

namespace
{
int GFailures = 0;
int GChecks = 0;
const char* GCurrentTest = "";
std::string GRecordingPath = "Recordings/winning_run.seareplay";

#define SEA_CHECK(Cond, ...)                                                       \
	do                                                                             \
	{                                                                              \
		++GChecks;                                                                 \
		if (!(Cond))                                                               \
		{                                                                          \
			++GFailures;                                                           \
			std::printf("  FAIL [%s] %s:%d: %s -- ", GCurrentTest, __FILE__, __LINE__, #Cond); \
			std::printf(__VA_ARGS__);                                              \
			std::printf("\n");                                                     \
		}                                                                          \
	} while (0)

int StepsFor(const Encounter& E, float Seconds)
{
	return static_cast<int>(std::lround(Seconds / E.GetTuning().FixedStepSeconds));
}

InputFrame Aim(const Encounter& E, float BearingDeg, bool Toggle = false)
{
	InputFrame In;
	In.AimDeltaDeg = AimToward(E, BearingDeg);
	In.ToggleShutter = Toggle;
	return In;
}

// Steps with Make(E) until Until(E) or MaxSeconds. Returns true if Until was met.
bool StepUntil(Encounter& E, float MaxSeconds, const std::function<InputFrame(const Encounter&)>& Make,
	const std::function<bool(const Encounter&)>& Until)
{
	for (int Index = 0; Index < StepsFor(E, MaxSeconds); ++Index)
	{
		E.Step(Make(E));
		if (Until(E))
		{
			return true;
		}
	}
	return false;
}

void SetShutter(Encounter& E, bool Open)
{
	if (E.GetState().ShutterOpen != Open)
	{
		InputFrame In;
		In.ToggleShutter = true;
		E.Step(In);
	}
}

bool LoadText(const std::string& Path, std::string& Out)
{
	std::ifstream File(Path, std::ios::binary);
	if (!File)
	{
		return false;
	}
	std::ostringstream Buffer;
	Buffer << File.rdbuf();
	Out = Buffer.str();
	return true;
}

Replay RecordPolicy(Policy& P, Encounter& E)
{
	ReplayRecorder Recorder;
	RunPolicy(E, P, 200.0f, [&](const InputFrame& In, const Encounter&) { Recorder.Record(In); });
	return Recorder.Finish(E);
}

// ---------------------------------------------------------------------------

void TestContinuousLight()
{
	Encounter E;
	ContinuousLightPolicy P;
	bool SawWarningOnFerry = false;
	RunPolicy(E, P, 200.0f, [&](const InputFrame&, const Encounter& Enc) {
		if (Enc.GetState().EventsThisStep & Events::PredatorWarning)
		{
			SawWarningOnFerry = Enc.GetState().StrikeTarget == Target::Ferry;
		}
	});
	const State& S = E.GetState();
	SEA_CHECK(S.Result == Outcome::Devoured, "result %s", ToString(S.Result));
	SEA_CHECK(SawWarningOnFerry, "warning should have targeted the ferry");
	SEA_CHECK(S.Acknowledgements == 1, "acks %d (light does reach the captain)", S.Acknowledgements);
	const float Expected = 1.0f / E.GetTuning().DangerRisePerSecond + E.GetTuning().WarningSeconds;
	SEA_CHECK(std::fabs(S.TimeSeconds - Expected) < 0.2f, "devoured at %.2f, expected ~%.2f", S.TimeSeconds, Expected);
}

void TestPermanentDarkness()
{
	Encounter E;
	DarknessPolicy P;
	float MaxDanger = 0.0f;
	RunPolicy(E, P, 200.0f, [&](const InputFrame&, const Encounter& Enc) {
		MaxDanger = std::fmax(MaxDanger, Enc.GetState().Danger);
	});
	const State& S = E.GetState();
	SEA_CHECK(S.Result == Outcome::Grounded, "result %s", ToString(S.Result));
	SEA_CHECK(S.GroundedAtGate == 0, "grounded at gate %d", S.GroundedAtGate);
	SEA_CHECK(MaxDanger == 0.0f, "darkness never attracts the predator (max %.3f)", MaxDanger);
	const float GateTime = E.GateDistance(0) / E.GetTuning().FerrySpeed;
	SEA_CHECK(std::fabs(S.TimeSeconds - GateTime) < 0.05f, "grounded at %.2f, gate at %.2f", S.TimeSeconds, GateTime);
}

void TestRapidFlashing()
{
	for (int Period : {4, 6, 12, 20, 40})
	{
		Encounter E;
		RapidFlashPolicy P(Period);
		float LowestDrop = 0.0f;
		float Previous = 0.0f;
		RunPolicy(E, P, 200.0f, [&](const InputFrame&, const Encounter& Enc) {
			const State& S = Enc.GetState();
			if (S.Phase == PredatorPhase::Stalking)
			{
				LowestDrop = std::fmin(LowestDrop, S.Danger - Previous);
			}
			Previous = S.Danger;
		});
		const State& S = E.GetState();
		SEA_CHECK(S.Result != Outcome::Docked, "flashing every %d steps must not win", Period);
		SEA_CHECK(S.Acknowledgements == 0, "flashing every %d steps gave the captain a heading (%d acks)", Period, S.Acknowledgements);
		SEA_CHECK(LowestDrop >= 0.0f, "flashing every %d steps lowered danger by %.4f", Period, -LowestDrop);
	}
}

void TestShortFlashesKeepDanger()
{
	Encounter E;
	const Tuning& T = E.GetTuning();
	SetShutter(E, true);
	StepUntil(E, 3.0f, [](const Encounter& Enc) { return Aim(Enc, FerryBearing(Enc)); }, [](const Encounter&) { return false; });
	const float Built = E.GetState().Danger;
	SEA_CHECK(Built > 0.3f, "danger after 3 s of light: %.3f", Built);

	float Lowest = Built;
	for (int Cycle = 0; Cycle < 12; ++Cycle)
	{
		SetShutter(E, false);
		for (int Index = 0; Index < StepsFor(E, 0.5f); ++Index)
		{
			E.Step({});
			Lowest = std::fmin(Lowest, E.GetState().Danger);
		}
		SetShutter(E, true);
		E.Step({});
	}
	SEA_CHECK(Lowest >= Built, "short flashes reduced danger from %.4f to %.4f", Built, Lowest);
	SEA_CHECK(E.GetState().Danger > Built, "flashing still adds danger (%.4f -> %.4f)", Built, E.GetState().Danger);

	// Only a long darkness lets attention fade, and slowly.
	SetShutter(E, false);
	const float BeforeDark = E.GetState().Danger;
	for (int Index = 0; Index < StepsFor(E, T.DangerDecayDelaySeconds - 0.1f); ++Index)
	{
		E.Step({});
	}
	SEA_CHECK(E.GetState().Danger == BeforeDark, "no fading before the decay delay");
	for (int Index = 0; Index < StepsFor(E, 6.0f); ++Index)
	{
		E.Step({});
	}
	const float Faded = BeforeDark - E.GetState().Danger;
	SEA_CHECK(Faded > 0.0f && Faded < 0.05f, "long darkness fades danger only slightly (%.4f)", Faded);
}

void TestSignalAndCoast()
{
	Encounter E;
	const Tuning& T = E.GetTuning();
	SetShutter(E, true);
	const bool Acked = StepUntil(
		E, 10.0f, [](const Encounter& Enc) { return Aim(Enc, FerryBearing(Enc)); },
		[](const Encounter& Enc) { return (Enc.GetState().EventsThisStep & Events::CaptainAcknowledged) != 0; });
	SEA_CHECK(Acked, "captain acknowledges sustained light");
	SEA_CHECK(std::fabs(E.GetState().TimeSeconds - T.SignalSeconds) < 0.5f, "ack after %.2f s", E.GetState().TimeSeconds);

	SetShutter(E, false);
	const float DarkFrom = E.GetState().TimeSeconds;
	const bool Lost = StepUntil(
		E, 20.0f, [](const Encounter&) { return InputFrame(); },
		[](const Encounter& Enc) { return (Enc.GetState().EventsThisStep & Events::CaptainLostHeading) != 0; });
	SEA_CHECK(Lost, "captain loses the heading after coasting");
	const float Coasted = E.GetState().TimeSeconds - DarkFrom;
	SEA_CHECK(std::fabs(Coasted - T.CoastSeconds) < 0.05f, "coasted %.2f s, expected %.2f", Coasted, T.CoastSeconds);
	SEA_CHECK(E.GetState().Result == Outcome::InProgress, "losing the heading is not yet a grounding");
	SEA_CHECK(E.GetState().SignalProgress == 0.0f, "the heading must be signalled again");
}

// The canonical decoy: shutter, swing, light the buoy, go dark, wait for the strike.
// Leaves E right after the strike on the buoy.
void PerformDiversion(Encounter& E, float* OutBlindSeconds)
{
	SetShutter(E, true);
	const bool Warned = StepUntil(
		E, 15.0f, [](const Encounter& Enc) { return Aim(Enc, FerryBearing(Enc)); },
		[](const Encounter& Enc) { return Enc.GetState().Phase == PredatorPhase::Warning; });
	SEA_CHECK(Warned, "prolonged light triggers the warning");
	SEA_CHECK(E.GetState().StrikeTarget == Target::Ferry, "warning targets the last bright target (ferry)");
	const float WarnedAt = E.GetState().TimeSeconds;

	SetShutter(E, false);
	bool LitDuringSwing = false;
	StepUntil(
		E, 5.0f, [](const Encounter& Enc) { return Aim(Enc, BuoyBearing(Enc)); },
		[&](const Encounter& Enc) {
			LitDuringSwing |= Enc.GetState().LitTarget != Target::None;
			return std::fabs(Enc.GetState().BeamDeg - BuoyBearing(Enc)) < 0.5f;
		});
	SEA_CHECK(!LitDuringSwing, "a shuttered swing lights nothing");

	SetShutter(E, true);
	const bool Retargeted = StepUntil(
		E, 2.0f, [](const Encounter& Enc) { return Aim(Enc, BuoyBearing(Enc)); },
		[](const Encounter& Enc) { return Enc.GetState().StrikeTarget == Target::Buoy; });
	SEA_CHECK(Retargeted, "lighting the buoy redirects the wake");
	SetShutter(E, false);

	const bool Struck = StepUntil(
		E, 6.0f, [](const Encounter& Enc) { return Aim(Enc, FerryBearing(Enc)); },
		[](const Encounter& Enc) { return (Enc.GetState().EventsThisStep & Events::PredatorStruckBuoy) != 0; });
	SEA_CHECK(Struck, "predator strikes the buoy");
	SEA_CHECK(std::fabs(E.GetState().TimeSeconds - WarnedAt - E.GetTuning().WarningSeconds) < 0.05f, "strike lands after the full warning");
	if (OutBlindSeconds)
	{
		*OutBlindSeconds = E.GetState().TimeSeconds - WarnedAt;
	}
}

void TestBuoyDiversion()
{
	Encounter E;
	const Tuning& T = E.GetTuning();
	float Blind = 0.0f;
	PerformDiversion(E, &Blind);
	const State& S = E.GetState();
	SEA_CHECK(S.Result == Outcome::InProgress, "ferry survives the diversion (%s)", ToString(S.Result));
	SEA_CHECK(S.Diversions == 1, "diversions %d", S.Diversions);
	SEA_CHECK(S.Danger == T.DangerAfterFeed, "danger reset to %.2f (is %.2f)", T.DangerAfterFeed, S.Danger);
	SEA_CHECK(S.Phase == PredatorPhase::Sated, "predator sated");
	SEA_CHECK(std::fabs(S.BuoyCooldownSeconds - T.BuoyCooldownSeconds) < 1e-4f, "buoy cooldown %.2f", S.BuoyCooldownSeconds);
	SEA_CHECK(S.LastBrightTarget == Target::None, "buoy no longer bright");
	SEA_CHECK(Blind > 4.0f, "the ferry sailed blind during the decoy (%.2f s)", Blind);
}

void TestBuoyCooldownBlocksSecondDiversion()
{
	Encounter E;
	PerformDiversion(E, nullptr);
	SetShutter(E, true);
	const bool Warned = StepUntil(
		E, 20.0f, [](const Encounter& Enc) { return Aim(Enc, FerryBearing(Enc)); },
		[](const Encounter& Enc) { return Enc.GetState().Phase == PredatorPhase::Warning || Enc.GetState().Result != Outcome::InProgress; });
	SEA_CHECK(Warned && E.GetState().Phase == PredatorPhase::Warning, "second warning arrives");
	SEA_CHECK(!E.BuoyAvailable(), "buoy still under water (%.2f s left)", E.GetState().BuoyCooldownSeconds);

	bool BuoyEverLit = false;
	StepUntil(
		E, 10.0f, [](const Encounter& Enc) { return Aim(Enc, BuoyBearing(Enc)); },
		[&](const Encounter& Enc) {
			BuoyEverLit |= Enc.GetState().LitTarget == Target::Buoy;
			return Enc.GetState().Result != Outcome::InProgress;
		});
	SEA_CHECK(!BuoyEverLit, "a buoy on cooldown cannot be lit as a decoy");
	SEA_CHECK(E.GetState().Result == Outcome::Devoured, "no decoy -> ferry devoured (%s)", ToString(E.GetState().Result));
}

void TestBuoyResurfaces()
{
	Tuning Slow;
	Slow.FerrySpeed = 0.5f; // keep the ferry far from the first gate for this test
	Encounter E(Slow);
	PerformDiversion(E, nullptr);
	const float StruckAt = E.GetState().TimeSeconds;
	const bool Back = StepUntil(
		E, 40.0f, [](const Encounter&) { return InputFrame(); },
		[](const Encounter& Enc) { return (Enc.GetState().EventsThisStep & Events::BuoyResurfaced) != 0; });
	SEA_CHECK(Back, "buoy resurfaces");
	SEA_CHECK(std::fabs(E.GetState().TimeSeconds - StruckAt - Slow.BuoyCooldownSeconds) < 0.05f, "after %.2f s",
		E.GetState().TimeSeconds - StruckAt);
	SEA_CHECK(E.BuoyAvailable(), "buoy available again");
}

void TestStrikeOnEmptyWater()
{
	Encounter E;
	const float Empty = 70.0f;
	StepUntil(E, 5.0f, [&](const Encounter& Enc) { return Aim(Enc, Empty); },
		[&](const Encounter& Enc) { return std::fabs(Enc.GetState().BeamDeg - Empty) < 0.5f; });
	SetShutter(E, true);
	const bool Struck = StepUntil(
		E, 15.0f, [&](const Encounter& Enc) { return Aim(Enc, Empty); },
		[](const Encounter& Enc) { return (Enc.GetState().EventsThisStep & Events::PredatorStruckWater) != 0; });
	SEA_CHECK(Struck, "lighting only open water still draws a strike");
	SEA_CHECK(E.GetState().Result == Outcome::InProgress, "but nothing is lost");
	SEA_CHECK(E.GetState().Danger == E.GetTuning().DangerAfterMiss, "hungry predator keeps %.2f danger", E.GetState().Danger);
}

void TestNoBuoyCannotWin()
{
	for (float Lead : {0.0f, 2.0f, 5.0f, 10.0f, 20.0f})
	{
		for (int Reaction : {1, 18})
		{
			Encounter E;
			KeeperPolicy K;
			K.UseBuoy = false;
			K.SignalLeadSeconds = Lead;
			K.DecisionEverySteps = Reaction;
			SEA_CHECK(RunPolicy(E, K) != Outcome::Docked, "ferry-only play won (lead %.0f, reaction %d)", Lead, Reaction);
		}
	}
	Encounter E;
	OneButtonPolicy One;
	SEA_CHECK(RunPolicy(E, One) != Outcome::Docked, "holding one button won");
}

void TestKeeperWinsInAboutNinetySeconds()
{
	int Wins = 0;
	for (int Reaction : {1, 6, 18, 30})
	{
		Encounter E;
		KeeperPolicy K;
		K.SignalLeadSeconds = 10.0f;
		K.DecisionEverySteps = Reaction;
		if (RunPolicy(E, K) == Outcome::Docked)
		{
			++Wins;
			SEA_CHECK(std::fabs(E.GetState().TimeSeconds - 90.0f) < 1.0f, "docked at %.2f", E.GetState().TimeSeconds);
			SEA_CHECK(E.GetState().Diversions >= 1, "win used the decoy (%d)", E.GetState().Diversions);
			SEA_CHECK(E.GetState().Acknowledgements >= 3, "three gates signalled (%d)", E.GetState().Acknowledgements);
		}
	}
	SEA_CHECK(Wins == 4, "reactive keeper with 0..0.5 s reaction wins (%d/4)", Wins);
}

void TestThreeDistinctEndStates()
{
	std::set<Outcome> Seen;
	{
		Encounter E;
		DarknessPolicy P;
		Seen.insert(RunPolicy(E, P));
	}
	{
		Encounter E;
		ContinuousLightPolicy P;
		Seen.insert(RunPolicy(E, P));
	}
	{
		Encounter E;
		KeeperPolicy P;
		P.SignalLeadSeconds = 10.0f;
		Seen.insert(RunPolicy(E, P));
	}
	SEA_CHECK(Seen.count(Outcome::Grounded) && Seen.count(Outcome::Devoured) && Seen.count(Outcome::Docked) && Seen.size() == 3,
		"saw %zu distinct end states", Seen.size());
}

void TestDeterminismAndFrameRateIndependence()
{
	auto RunAtFps = [](float Fps, uint64_t& OutFingerprint, uint64_t& OutTrace) {
		Encounter E;
		KeeperPolicy K;
		K.SignalLeadSeconds = 10.0f;
		K.DecisionEverySteps = 18;
		FixedStepClock Clock(E.GetTuning().FixedStepSeconds);
		OutTrace = 1469598103934665603ull;
		for (int Frame = 0; Frame < static_cast<int>(200.0f * Fps) && E.GetState().Result == Outcome::InProgress; ++Frame)
		{
			const int Steps = Clock.Advance(1.0f / Fps);
			for (int Index = 0; Index < Steps && E.GetState().Result == Outcome::InProgress; ++Index)
			{
				E.Step(K.Decide(E));
				OutTrace = (OutTrace ^ E.Fingerprint()) * 1099511628211ull;
			}
		}
		OutFingerprint = E.Fingerprint();
		return E.GetState().Result;
	};
	uint64_t F60 = 0, T60 = 0, F60b = 0, T60b = 0, F30 = 0, T30 = 0, F144 = 0, T144 = 0;
	const Outcome R60 = RunAtFps(60.0f, F60, T60);
	RunAtFps(60.0f, F60b, T60b);
	const Outcome R30 = RunAtFps(30.0f, F30, T30);
	const Outcome R144 = RunAtFps(144.0f, F144, T144);
	SEA_CHECK(T60 == T60b && F60 == F60b, "same inputs -> identical step-by-step trace");
	SEA_CHECK(R60 == Outcome::Docked, "reference run docks (%s)", ToString(R60));
	SEA_CHECK(R30 == R60 && T30 == T60, "30 fps render matches the 60 fps simulation trace");
	SEA_CHECK(R144 == R60 && T144 == T60, "144 fps render matches the 60 fps simulation trace");
}

void TestReplayRoundTrip()
{
	Encounter E;
	KeeperPolicy K;
	K.SignalLeadSeconds = 10.0f;
	const Replay Rec = RecordPolicy(K, E);
	Replay Parsed;
	std::string Error;
	SEA_CHECK(Replay::FromText(Rec.ToText(), Parsed, &Error), "parse: %s", Error.c_str());
	SEA_CHECK(Parsed.Entries.size() == Rec.Entries.size() && Parsed.StepCount == Rec.StepCount, "entries survive the text format");
	SEA_CHECK(VerifyReplay(Parsed, Tuning()), "parsed replay reproduces the run");
}

void TestRecordedWinningRunFromFreshStart()
{
	std::string Text;
	SEA_CHECK(LoadText(GRecordingPath, Text), "recording %s exists (run SeaProbe --record)", GRecordingPath.c_str());
	if (Text.empty())
	{
		return;
	}
	Replay Rec;
	std::string Error;
	SEA_CHECK(Replay::FromText(Text, Rec, &Error), "parse: %s", Error.c_str());
	SEA_CHECK(Rec.ExpectedResult == Outcome::Docked, "the recording claims a win");
	Outcome Result = Outcome::InProgress;
	uint64_t Fingerprint = 0;
	SEA_CHECK(VerifyReplay(Rec, Tuning(), &Result, &Fingerprint), "fresh run: %s, fingerprint %016llx vs %016llx", ToString(Result),
		static_cast<unsigned long long>(Fingerprint), static_cast<unsigned long long>(Rec.ExpectedFingerprint));
	SEA_CHECK(Result == Outcome::Docked, "fresh run docks");

	Encounter E;
	ReplayPlayer Player(Rec);
	while (!Player.Finished())
	{
		E.Step(Player.Next());
	}
	SEA_CHECK(E.GetState().Diversions >= 1, "the recorded win uses the buoy decoy");
	std::printf("  recorded win: %u steps (%.2f s), %zu input changes, %d acks, %d warnings, %d diversions, %.1f s lit\n", Rec.StepCount,
		E.GetState().TimeSeconds, Rec.Entries.size(), E.GetState().Acknowledgements, E.GetState().Warnings, E.GetState().Diversions,
		E.GetState().LitSecondsTotal);
}

void TestLossThenRestart()
{
	std::string Text;
	Replay Win;
	SEA_CHECK(LoadText(GRecordingPath, Text) && Replay::FromText(Text, Win), "recording loads");

	Encounter E;
	ContinuousLightPolicy Lose;
	SEA_CHECK(RunPolicy(E, Lose) == Outcome::Devoured, "first attempt is lost");

	InputFrame Restart;
	Restart.Restart = true;
	E.Step(Restart);
	const Encounter Fresh;
	const State& S = E.GetState();
	SEA_CHECK(S.Result == Outcome::InProgress && S.Tick == 0, "restart returns to a running encounter at step 0");
	SEA_CHECK(S.EventsThisStep == Events::Restarted, "restart event raised");
	SEA_CHECK(S.Danger == 0.0f && S.FerryDistance == 0.0f && S.Diversions == 0 && S.BeamDeg == Fresh.GetState().BeamDeg &&
			S.ShutterOpen == Fresh.GetState().ShutterOpen && E.BuoyAvailable(),
		"restart clears danger, ferry, buoy and beam");

	ReplayPlayer Player(Win);
	while (!Player.Finished())
	{
		E.Step(Player.Next());
	}
	SEA_CHECK(E.GetState().Result == Outcome::Docked, "after restart the winning inputs win again (%s)", ToString(E.GetState().Result));
	SEA_CHECK(E.Fingerprint() == Win.ExpectedFingerprint, "restarted run is bit-identical to a fresh run");

	// The same story inside a single recording: lose in the dark, press restart, win.
	Replay Combined;
	{
		Encounter Rec;
		ReplayRecorder Recorder;
		DarknessPolicy Dark;
		RunPolicy(Rec, Dark, 200.0f, [&](const InputFrame& In, const Encounter&) { Recorder.Record(In); });
		Recorder.Record(Restart);
		Rec.Step(Restart);
		ReplayPlayer Again(Win);
		while (!Again.Finished())
		{
			const InputFrame In = Again.Next();
			Recorder.Record(In);
			Rec.Step(In);
		}
		Combined = Recorder.Finish(Rec);
	}
	Outcome Result = Outcome::InProgress;
	SEA_CHECK(VerifyReplay(Combined, Tuning(), &Result) && Result == Outcome::Docked, "lose-restart-win recording replays (%s)",
		ToString(Result));
}
} // namespace

int main(int Argc, char** Argv)
{
	if (Argc > 1)
	{
		GRecordingPath = Argv[1];
	}
	struct Case
	{
		const char* Name;
		void (*Fn)();
	};
	const Case Cases[] = {
		{"continuous light", TestContinuousLight},
		{"permanent darkness", TestPermanentDarkness},
		{"rapid flashing", TestRapidFlashing},
		{"short flashes keep danger", TestShortFlashesKeepDanger},
		{"signal and coast", TestSignalAndCoast},
		{"buoy diversion", TestBuoyDiversion},
		{"buoy cooldown blocks second diversion", TestBuoyCooldownBlocksSecondDiversion},
		{"buoy resurfaces", TestBuoyResurfaces},
		{"strike on empty water", TestStrikeOnEmptyWater},
		{"ferry-only play cannot win", TestNoBuoyCannotWin},
		{"keeper wins in ~90 s", TestKeeperWinsInAboutNinetySeconds},
		{"three distinct end states", TestThreeDistinctEndStates},
		{"determinism + frame-rate independence", TestDeterminismAndFrameRateIndependence},
		{"replay round trip", TestReplayRoundTrip},
		{"recorded winning run from fresh start", TestRecordedWinningRunFromFreshStart},
		{"loss then restart", TestLossThenRestart},
	};
	for (const Case& C : Cases)
	{
		GCurrentTest = C.Name;
		const int Before = GFailures;
		C.Fn();
		std::printf("%s %s\n", GFailures == Before ? "PASS" : "FAIL", C.Name);
	}
	std::printf("\n%d checks, %d failures\n", GChecks, GFailures);
	return GFailures == 0 ? 0 : 1;
}

// Tuning probe: plays the encounter with scripted policies and prints how each
// one fares. Used to tune SeaTuning.h; not a test (see Tests/SeaTests.cpp).
#include "SeaPolicies.h"
#include "../Source/TheSeaHasEyes/Sim/SeaReplay.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace SeaSim;
using namespace SeaPolicy;

namespace
{
void PrintRun(const char* Name, Policy& P, bool Timeline)
{
	Encounter E;
	RunPolicy(E, P, 200.0f, [&](const InputFrame&, const Encounter& Enc) {
		if (!Timeline)
		{
			return;
		}
		const State& S = Enc.GetState();
		const uint32_t Ev = S.EventsThisStep;
		const uint32_t Interesting = Events::CaptainAcknowledged | Events::CaptainLostHeading | Events::GatePassed |
			Events::PredatorWarning | Events::PredatorRetargeted | Events::PredatorStruckBuoy | Events::PredatorStruckFerry |
			Events::PredatorStruckWater | Events::BuoyResurfaced | Events::FerryGrounded | Events::FerryDocked;
		if (Ev & Interesting)
		{
			std::printf("    t=%6.2f ev=0x%04x gate=%d danger=%.2f coast=%.2f last=%s strike=%s\n", S.TimeSeconds, Ev, S.NextGate,
				S.Danger, S.CoastSeconds, ToString(S.LastBrightTarget), ToString(S.StrikeTarget));
		}
	});
	const State& S = E.GetState();
	std::printf("%-34s %-9s t=%6.2f gate=%d acks=%d warnings=%d diversions=%d lit=%5.1fs\n", Name, ToString(S.Result),
		S.TimeSeconds, S.NextGate, S.Acknowledgements, S.Warnings, S.Diversions, S.LitSecondsTotal);
}
} // namespace

int main(int Argc, char** Argv)
{
	const bool Timeline = Argc > 1 && std::strcmp(Argv[1], "--timeline") == 0;
	if (Argc > 2 && std::strcmp(Argv[1], "--record") == 0)
	{
		// Default: the reference winning run - a keeper who signals with margin, reacts to the
		// eye within ~0.3 s by shuttering, swinging to the buoy, lighting it and going dark.
		// Optional third argument "continuous" or "dark" records a losing run instead.
		const char* Which = Argc > 3 ? Argv[3] : "keeper";
		KeeperPolicy Keeper;
		Keeper.SignalLeadSeconds = 10.0f;
		Keeper.DecisionEverySteps = 18;
		Keeper.BaitBeforeSignal = false;
		ContinuousLightPolicy Continuous;
		DarknessPolicy Dark;
		Policy* Chosen = &Keeper;
		if (std::strcmp(Which, "continuous") == 0)
		{
			Chosen = &Continuous;
		}
		else if (std::strcmp(Which, "dark") == 0)
		{
			Chosen = &Dark;
		}
		Encounter E;
		ReplayRecorder Recorder;
		RunPolicy(E, *Chosen, 200.0f, [&](const InputFrame& In, const Encounter&) { Recorder.Record(In); });
		const Replay Rec = Recorder.Finish(E);
		FILE* File = nullptr;
		if (fopen_s(&File, Argv[2], "wb") != 0 || !File)
		{
			std::printf("cannot write %s\n", Argv[2]);
			return 2;
		}
		const std::string Text = Rec.ToText();
		std::fwrite(Text.data(), 1, Text.size(), File);
		std::fclose(File);
		std::printf("recorded %s: %u steps, %zu input changes, result %s, diversions %d, fingerprint %016llx\n", Argv[2], Rec.StepCount,
			Rec.Entries.size(), ToString(Rec.ExpectedResult), E.GetState().Diversions,
			static_cast<unsigned long long>(Rec.ExpectedFingerprint));
		return Rec.ExpectedResult == (Chosen == &Keeper ? Outcome::Docked : Rec.ExpectedResult) ? 0 : 1;
	}
	if (Argc > 1 && std::strcmp(Argv[1], "--sweep") == 0)
	{
		// Win counts per policy family for a grid of the most sensitive tuning values.
		std::printf("rise  coast cool  | dark+cont flash noBuoy | react(lead5,10,20 x reaction .1,.3,.5) | bait(same)\n");
		for (float Rise : {1.0f / 5.0f, 1.0f / 6.0f, 1.0f / 7.0f, 1.0f / 8.0f})
			for (float Coast : {6.0f, 8.0f, 10.0f})
				for (float Cool : {20.0f, 25.0f, 30.0f})
				{
					Tuning T;
					T.DangerRisePerSecond = Rise;
					T.CoastSeconds = Coast;
					T.BuoyCooldownSeconds = Cool;
					auto Wins = [&](Policy& P) {
						Encounter E(T);
						return RunPolicy(E, P) == Outcome::Docked ? 1 : 0;
					};
					DarknessPolicy D;
					ContinuousLightPolicy C;
					int Bad = Wins(D) + Wins(C);
					int Flash = 0;
					for (int Period : {6, 12, 20, 40})
					{
						RapidFlashPolicy F(Period);
						Flash += Wins(F);
					}
					int NoBuoy = 0;
					for (float Lead : {0.0f, 2.0f, 5.0f, 10.0f, 20.0f})
					{
						KeeperPolicy K;
						K.UseBuoy = false;
						K.SignalLeadSeconds = Lead;
						NoBuoy += Wins(K);
					}
					int React = 0;
					int Bait = 0;
					for (float Lead : {5.0f, 10.0f, 20.0f})
						for (int Reaction : {6, 18, 30})
							for (bool UseBait : {false, true})
							{
								KeeperPolicy K;
								K.SignalLeadSeconds = Lead;
								K.DecisionEverySteps = Reaction;
								K.BaitBeforeSignal = UseBait;
								(UseBait ? Bait : React) += Wins(K);
							}
					std::printf("1/%.0f  %5.1f %5.1f |    %d       %d      %d    |  %d/9  |  %d/9\n", 1.0f / Rise, Coast, Cool, Bad,
						Flash, NoBuoy, React, Bait);
				}
		return 0;
	}
	{
		Encounter E;
		std::printf("Route %.1f m, gates at %.1f / %.1f / %.1f s, dock at %.1f s\n", E.RouteLength(),
			E.GateDistance(0) / E.GetTuning().FerrySpeed, E.GateDistance(1) / E.GetTuning().FerrySpeed,
			E.GateDistance(2) / E.GetTuning().FerrySpeed, E.RouteLength() / E.GetTuning().FerrySpeed);
	}

	DarknessPolicy Dark;
	PrintRun("permanent darkness", Dark, Timeline);
	ContinuousLightPolicy Continuous;
	PrintRun("continuous light on ferry", Continuous, Timeline);
	OneButtonPolicy OneButton;
	PrintRun("one button (shutter open, no wheel)", OneButton, Timeline);
	for (int Period : {6, 12, 20, 40})
	{
		RapidFlashPolicy Flash(Period);
		char Name[64];
		std::snprintf(Name, sizeof(Name), "rapid flashing every %d steps", Period);
		PrintRun(Name, Flash, Timeline);
	}
	for (float Lead : {0.0f, 2.0f, 5.0f, 10.0f, 20.0f})
	{
		KeeperPolicy NoBuoy;
		NoBuoy.UseBuoy = false;
		NoBuoy.SignalLeadSeconds = Lead;
		char Name[64];
		std::snprintf(Name, sizeof(Name), "keeper, no buoy, lead %.0fs", Lead);
		PrintRun(Name, NoBuoy, Timeline);
	}
	for (int Reaction : {1, 6, 12, 18, 24, 36})
	{
		for (bool Bait : {false, true})
		{
			KeeperPolicy Keeper;
			Keeper.DecisionEverySteps = Reaction;
			Keeper.BaitBeforeSignal = Bait;
			char Name[64];
			std::snprintf(Name, sizeof(Name), "keeper+buoy react %.2fs %s", Reaction / 60.0f, Bait ? "bait" : "react");
			PrintRun(Name, Keeper, Timeline);
		}
	}
	return 0;
}

// Scripted players for tests, tuning probes and recording generation.
// Standalone tooling only (not compiled into the Unreal module).
// Policies read state a player can perceive: where the ferry/buoy are, the
// ferry's lamps (signal / acknowledgement / coast), the predator's eye and wake.
#pragma once

#include "../Source/TheSeaHasEyes/Sim/SeaEncounter.h"

#include <cmath>

namespace SeaPolicy
{
using namespace SeaSim;

inline float Clamp(float V, float Lo, float Hi)
{
	return V < Lo ? Lo : (V > Hi ? Hi : V);
}

// Mouse-style aiming: move the wheel toward a bearing, limited per step like a hand.
inline float AimToward(const Encounter& E, float DesiredDeg, float MaxDegPerStep = 2.5f)
{
	return Clamp(DesiredDeg - E.GetState().WheelDeg, -MaxDegPerStep, MaxDegPerStep);
}

inline float FerryBearing(const Encounter& E)
{
	return Encounter::BearingDeg(E.GetState().FerryPosition);
}

inline float BuoyBearing(const Encounter& E)
{
	return Encounter::BearingDeg(E.GetTuning().BuoyPosition);
}

struct Policy
{
	virtual ~Policy() = default;
	virtual InputFrame Decide(const Encounter& E) = 0;
};

// Never opens the shutter.
struct DarknessPolicy : Policy
{
	InputFrame Decide(const Encounter&) override { return {}; }
};

// Opens the shutter once and keeps the beam on the ferry for the whole run.
struct ContinuousLightPolicy : Policy
{
	InputFrame Decide(const Encounter& E) override
	{
		InputFrame In;
		In.AimDeltaDeg = AimToward(E, FerryBearing(E));
		In.ToggleShutter = !E.GetState().ShutterOpen;
		return In;
	}
};

// "Hold one button": opens the shutter and never touches the wheel.
struct OneButtonPolicy : Policy
{
	InputFrame Decide(const Encounter& E) override
	{
		InputFrame In;
		In.ToggleShutter = !E.GetState().ShutterOpen;
		return In;
	}
};

// Tracks the ferry and hammers Space every PeriodSteps steps.
struct RapidFlashPolicy : Policy
{
	explicit RapidFlashPolicy(int InPeriodSteps) : PeriodSteps(InPeriodSteps) {}
	InputFrame Decide(const Encounter& E) override
	{
		InputFrame In;
		In.AimDeltaDeg = AimToward(E, FerryBearing(E));
		In.ToggleShutter = (Counter++ % PeriodSteps) == 0;
		return In;
	}
	int PeriodSteps;
	int Counter = 0;
};

// A careful keeper. With UseBuoy=false it is the best ferry-only play we know.
struct KeeperPolicy : Policy
{
	bool UseBuoy = true;
	bool BaitBeforeSignal = true;   // feed the predator on the buoy before a long signal
	int DecisionEverySteps = 1;     // >1 models slower human reactions
	float SignalLeadSeconds = 5.0f; // finish the signal this long before the gate
	int MinStepsBetweenToggles = 6;

	InputFrame Decide(const Encounter& E) override
	{
		const State& S = E.GetState();
		const Tuning& T = E.GetTuning();
		if (StepCounter++ % DecisionEverySteps == 0)
		{
			Plan(E);
		}

		InputFrame In;
		In.AimDeltaDeg = AimToward(E, AimAtBuoy ? BuoyBearing(E) : FerryBearing(E));
		const float AimBearing = AimAtBuoy ? BuoyBearing(E) : FerryBearing(E);
		const bool Aligned = std::fabs(S.BeamDeg - AimBearing) < T.BeamHalfAngleDeg * 0.6f;
		const bool Open = WantLight && Aligned;
		++StepsSinceToggle;
		if (Open != S.ShutterOpen && (StepsSinceToggle >= MinStepsBetweenToggles || !Open))
		{
			In.ToggleShutter = true;
			StepsSinceToggle = 0;
		}
		return In;
	}

	void Plan(const Encounter& E)
	{
		const State& S = E.GetState();
		const Tuning& T = E.GetTuning();
		AimAtBuoy = false;
		WantLight = false;

		if (S.Phase == PredatorPhase::Warning)
		{
			if (UseBuoy && E.BuoyAvailable() && S.LastBrightTarget != Target::Buoy)
			{
				AimAtBuoy = true;
				WantLight = true;
			}
			// Decoy set (or impossible): stay dark, wait for the strike, re-aim at the ferry.
			return;
		}
		if (S.NextGate >= GateCount)
		{
			return; // harbour leg: the captain can see the harbour lights
		}

		const float ToGate = E.SecondsToNextGate();
		if (!S.HeadingKnown)
		{
			const float SignalLeft = (1.0f - S.SignalProgress) * T.SignalSeconds;
			const bool CanGainDanger = S.Phase == PredatorPhase::Stalking;
			const float DangerAfterSignal = S.Danger + (CanGainDanger ? SignalLeft * T.DangerRisePerSecond : 0.0f);
			const float BaitSeconds = (1.0f - S.Danger) / T.DangerRisePerSecond + T.WarningSeconds + 1.0f;
			if (UseBuoy && BaitBeforeSignal && CanGainDanger && E.BuoyAvailable() && DangerAfterSignal >= 0.98f &&
				ToGate > BaitSeconds + SignalLeft + 1.5f && S.SignalProgress < 0.05f)
			{
				AimAtBuoy = true; // bait: draw the warning onto the buoy before signalling
				WantLight = true;
				return;
			}
			WantLight = ToGate <= SignalLeft + SignalLeadSeconds || S.SignalProgress > 0.0f;
			return;
		}
		// Heading known: top up the coast (with a margin) only if it would run out before the gate.
		const float Goal = std::fmin(T.CoastSeconds, ToGate + CoastMarginSeconds);
		if (S.CoastSeconds < 2.5f && S.CoastSeconds < Goal)
		{
			Refilling = true;
		}
		if (S.CoastSeconds >= Goal - 0.05f)
		{
			Refilling = false;
		}
		WantLight = Refilling;
	}

	float CoastMarginSeconds = 3.0f;
	bool Refilling = false;
	bool AimAtBuoy = false;
	bool WantLight = false;
	int StepCounter = 0;
	int StepsSinceToggle = 1000;
};

// Runs a policy on a fresh encounter until it ends (or MaxSeconds).
template <typename OnStepFn>
inline Outcome RunPolicy(Encounter& E, Policy& P, float MaxSeconds, OnStepFn&& OnStep)
{
	const int MaxSteps = static_cast<int>(MaxSeconds / E.GetTuning().FixedStepSeconds);
	for (int Index = 0; Index < MaxSteps && E.GetState().Result == Outcome::InProgress; ++Index)
	{
		const InputFrame In = P.Decide(E);
		E.Step(In);
		OnStep(In, E);
	}
	return E.GetState().Result;
}

inline Outcome RunPolicy(Encounter& E, Policy& P, float MaxSeconds = 200.0f)
{
	return RunPolicy(E, P, MaxSeconds, [](const InputFrame&, const Encounter&) {});
}
} // namespace SeaPolicy

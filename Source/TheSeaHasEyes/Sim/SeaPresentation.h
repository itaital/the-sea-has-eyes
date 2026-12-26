// The Sea Has Eyes - presentation rules shared by every renderer.
// How the simulation's state is *shown*: the captain's lamp language and the
// predator's eye. Pure functions of State; no rendering API.
#pragma once

#include "SeaEncounter.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace SeaSim
{
struct LampLook
{
	float Brightness = 0.0f; // 0..1
	float R = 0.0f;          // colour 0..1
	float G = 0.0f;
	float B = 0.0f;
};

// The ferry's lamps are the captain's voice:
//  - reading your light: blinking, faster as the signal builds
//  - acknowledged: three bright white flashes
//  - coasting on a known heading: steady warm light that dims as the coast runs out,
//    stuttering in the last seconds
//  - lost / no heading: a dim red glow
//  - harbour leg: steady warm light
inline LampLook FerryLamps(const State& S, const Tuning& T, float ClockSeconds)
{
	const LampLook Warm = {1.0f, 1.0f, 0.84f, 0.55f};
	const LampLook Lost = {0.25f, 0.6f, 0.15f, 0.1f};
	if (S.SecondsSinceAck < 1.2f)
	{
		return std::fmod(S.SecondsSinceAck, 0.4f) < 0.2f ? LampLook{1.0f, 1.0f, 1.0f, 0.92f} : Lost;
	}
	if (S.NextGate >= GateCount)
	{
		return Warm;
	}
	if (S.HeadingKnown)
	{
		if (S.CoastSeconds < 2.5f && std::fmod(ClockSeconds, 0.5f) < 0.2f)
		{
			return Lost;
		}
		LampLook Look = Warm;
		Look.Brightness = 0.35f + 0.65f * (S.CoastSeconds / T.CoastSeconds);
		return Look;
	}
	if (S.SignalProgress > 0.0f)
	{
		const float Hz = 1.0f + 5.0f * S.SignalProgress;
		return std::fmod(ClockSeconds * Hz, 1.0f) < 0.5f ? Warm : Lost;
	}
	return Lost;
}

// 0 = closed, 1 = wide open. The eye starts opening at 30% attention and is
// fully open (and red) during a warning.
inline float PredatorEyeOpen(const State& S)
{
	if (S.Phase == PredatorPhase::Warning)
	{
		return 1.0f;
	}
	const float Open = (S.Danger - 0.3f) / 0.7f;
	return Open < 0.0f ? 0.0f : (Open > 1.0f ? 1.0f : Open);
}

inline bool PredatorIsHunting(const State& S)
{
	return S.Phase == PredatorPhase::Warning;
}

struct EndCard
{
	const char* Title = "";
	const char* Line = "";
	float R = 1.0f, G = 1.0f, B = 1.0f;
};

// The three distinct end states.
inline EndCard EndCardFor(Outcome Result)
{
	switch (Result)
	{
	case Outcome::Docked:
		return {"THE FERRY IS HOME", "Its lamps blink twice at the lighthouse. Somewhere below, the sea closes its eye.", 1.0f, 0.84f, 0.55f};
	case Outcome::Grounded:
		return {"AGROUND ON THE REEF", "The captain never saw the gap.", 1.0f, 0.63f, 0.24f};
	case Outcome::Devoured:
		return {"THE SEA HAS EYES", "The ferry's lamps go out one by one.", 1.0f, 0.27f, 0.2f};
	default:
		return {};
	}
}

// Optional debug overlay text, identical in every presentation layer.
inline std::vector<std::string> DebugOverlayLines(const Encounter& E)
{
	const State& S = E.GetState();
	char Buf[200];
	std::vector<std::string> Lines;
	std::snprintf(Buf, sizeof(Buf), "t %.2f s   step %u   result %s", S.TimeSeconds, S.Tick, ToString(S.Result));
	Lines.emplace_back(Buf);
	std::snprintf(Buf, sizeof(Buf), "beam %.1f deg  wheel %.1f deg  shutter %s  lit %s  last bright %s", S.BeamDeg, S.WheelDeg,
		S.ShutterOpen ? "open" : "closed", ToString(S.LitTarget), ToString(S.LastBrightTarget));
	Lines.emplace_back(Buf);
	std::snprintf(Buf, sizeof(Buf), "gate %d/3  next in %.1f s  signal %.0f%%  heading %s  coast %.1f s", S.NextGate, E.SecondsToNextGate(),
		S.SignalProgress * 100.0f, S.HeadingKnown ? "KNOWN" : "-", S.CoastSeconds);
	Lines.emplace_back(Buf);
	std::snprintf(Buf, sizeof(Buf), "danger %.2f  predator %s %.1f s  strike target %s  dark %.1f s", S.Danger, ToString(S.Phase), S.PhaseSeconds,
		ToString(S.StrikeTarget), S.DarkSeconds);
	Lines.emplace_back(Buf);
	std::snprintf(Buf, sizeof(Buf), "buoy %s %.1f s   acks %d  warnings %d  diversions %d  lit %.1f s", E.BuoyAvailable() ? "ready" : "under",
		S.BuoyCooldownSeconds, S.Acknowledgements, S.Warnings, S.Diversions, S.LitSecondsTotal);
	Lines.emplace_back(Buf);
	return Lines;
}
} // namespace SeaSim

// The Sea Has Eyes - encounter tuning.
// Every gameplay number for the first encounter lives here. Nothing else in the
// simulation, the Unreal presentation or the Win32 greybox hard-codes a value
// that changes how the encounter plays.
//
// World units are metres on a flat sea plane. The lighthouse lantern sits at
// (0, 0); +Y points out to sea, +X points east (to the player's right).
// Bearings are degrees: 0 = straight out to sea, positive = right.
#pragma once

#include <array>

namespace SeaSim
{
struct Vec2
{
	float X = 0.0f;
	float Y = 0.0f;
};

struct Tuning
{
	// ---- Clock -----------------------------------------------------------
	float FixedStepSeconds = 1.0f / 60.0f;

	// ---- Searchlight (wheel + shutter) -----------------------------------
	float BeamMinDeg = -80.0f;
	float BeamMaxDeg = 80.0f;
	float BeamStartDeg = 20.0f;
	float WheelTurnDegPerSecond = 55.0f;   // A/D held
	float BeamSlewDegPerSecond = 70.0f;    // heavy lens: max real rotation speed
	float BeamHalfAngleDeg = 3.5f;
	float BeamRange = 650.0f;
	bool ShutterStartsOpen = false;

	// ---- Ferry route and reef gates ---------------------------------------
	// Waypoint 0 is the spawn, waypoints 1..3 are the reef gates, waypoint 4 is the dock.
	std::array<Vec2, 5> Route = {{
		{210.0f, 525.0f},
		{90.0f, 390.0f},
		{-100.0f, 260.0f},
		{60.0f, 130.0f},
		{-30.0f, 40.0f},
	}};
	float FerrySpeed = 8.27f;        // ~90 s from spawn to dock
	float FerryRadius = 9.0f;        // light hit radius
	float GateGapWidth = 26.0f;      // presentation only: open water between the two reef rocks
	float GateRockRadius = 12.0f;    // presentation only

	// ---- Captain: signalling and coasting ---------------------------------
	float SignalSeconds = 3.0f;      // sustained light needed for the next heading
	float SignalDecayRatio = 2.0f;   // progress lost per dark second, relative to gain
	float CoastSeconds = 8.0f;       // darkness the ship survives after an acknowledgement
	float CoastRefillRatio = 2.0f;   // coast seconds regained per lit second

	// ---- Predator ----------------------------------------------------------
	float DangerRisePerSecond = 1.0f / 7.0f;   // shutter open (1/8 makes the buoy optional - see docs)
	float DangerDecayDelaySeconds = 4.0f;      // darkness before attention fades at all
	float DangerDecayPerSecond = 0.005f;       // after the delay
	float BrightRegisterSeconds = 0.05f;       // continuous light before a target counts as "bright"
	float WarningSeconds = 5.0f;               // eye + wake visible before the strike
	float EmergeDistance = 140.0f;             // wake starts this far beyond its target
	float SatedSeconds = 5.0f;                 // no danger gain after feeding on the buoy
	float DangerAfterFeed = 0.0f;
	float DangerAfterMiss = 0.5f;              // struck empty water

	// ---- Reflective buoy ---------------------------------------------------
	Vec2 BuoyPosition = {-200.0f, 200.0f};
	float BuoyRadius = 5.0f;
	float BuoyCooldownSeconds = 25.0f;         // dragged under after absorbing a strike
};
} // namespace SeaSim

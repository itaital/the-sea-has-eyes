// The Sea Has Eyes - first encounter simulation.
// Portable, deterministic, fixed-step. No engine, platform or allocation
// dependencies: the same file is compiled by UnrealBuildTool (game module) and
// by the standalone MSVC build used for tests and the Win32 greybox.
#pragma once

#include "SeaTuning.h"

#include <cstdint>

namespace SeaSim
{
enum class Outcome : uint8_t
{
	InProgress,
	Docked,    // win: the ferry reached the harbour
	Grounded,  // loss: the ferry reached a reef gate without a heading
	Devoured,  // loss: the predator struck the ferry
};

enum class Target : uint8_t
{
	None,
	Ferry,
	Buoy,
};

enum class PredatorPhase : uint8_t
{
	Stalking,  // attention (Danger) builds while the shutter is open
	Warning,   // eye open, wake running at the last bright target
	Sated,     // just fed on the buoy; ignores the light for a moment
};

// One fixed step of player intent. The presentation layer converts device
// input (mouse, A/D, Space, R) into exactly one of these per simulation step.
struct InputFrame
{
	float TurnAxis = 0.0f;      // -1..1, wheel left/right (A/D)
	float AimDeltaDeg = 0.0f;   // direct wheel delta this step (mouse)
	bool ToggleShutter = false; // edge: Space pressed this step
	bool Restart = false;       // edge: restart pressed this step
};

// Event bits raised during the last Step(); presentation reacts to these.
namespace Events
{
constexpr uint32_t ShutterOpened = 1u << 0;
constexpr uint32_t ShutterClosed = 1u << 1;
constexpr uint32_t CaptainAcknowledged = 1u << 2;
constexpr uint32_t CaptainLostHeading = 1u << 3;
constexpr uint32_t GatePassed = 1u << 4;
constexpr uint32_t PredatorWarning = 1u << 5;
constexpr uint32_t PredatorRetargeted = 1u << 6;
constexpr uint32_t PredatorStruckBuoy = 1u << 7;
constexpr uint32_t PredatorStruckFerry = 1u << 8;
constexpr uint32_t PredatorStruckWater = 1u << 9;
constexpr uint32_t BuoyResurfaced = 1u << 10;
constexpr uint32_t FerryGrounded = 1u << 11;
constexpr uint32_t FerryDocked = 1u << 12;
constexpr uint32_t Restarted = 1u << 13;
} // namespace Events

constexpr int GateCount = 3;

struct State
{
	uint32_t Tick = 0;
	float TimeSeconds = 0.0f;
	Outcome Result = Outcome::InProgress;
	uint32_t EventsThisStep = 0;

	// Searchlight
	float BeamDeg = 0.0f;         // actual lens bearing
	float WheelDeg = 0.0f;        // where the wheel asks the lens to go
	bool ShutterOpen = false;
	Target LitTarget = Target::None;   // in the beam right now
	float LitStreakSeconds = 0.0f;
	Target LastBrightTarget = Target::None;
	float DarkSeconds = 0.0f;     // continuous shutter-closed time

	// Ferry and captain
	float FerryDistance = 0.0f;   // metres travelled along the route
	Vec2 FerryPosition;
	float FerryHeadingDeg = 0.0f; // course bearing, same convention as the beam
	int NextGate = 0;             // 0..2 = next reef gate, 3 = harbour leg
	float SignalProgress = 0.0f;  // 0..1 towards the next heading
	bool HeadingKnown = false;
	float CoastSeconds = 0.0f;    // darkness left before the captain loses the heading
	float SecondsSinceAck = 1000.0f;
	int GroundedAtGate = -1;

	// Predator
	float Danger = 0.0f;          // 0..1 attention
	PredatorPhase Phase = PredatorPhase::Stalking;
	float PhaseSeconds = 0.0f;    // remaining warning / sated time
	Target StrikeTarget = Target::None; // what the wake is currently running at
	Vec2 WakePosition;

	// Buoy
	float BuoyCooldownSeconds = 0.0f;

	// Stats (for tests, debug overlay and playtest notes)
	int Acknowledgements = 0;
	int Warnings = 0;
	int Diversions = 0;
	float LitSecondsTotal = 0.0f;
};

class Encounter
{
public:
	explicit Encounter(const Tuning& InTuning = Tuning());

	void Reset();
	void Step(const InputFrame& Input);

	const State& GetState() const { return S; }
	const Tuning& GetTuning() const { return T; }

	// Geometry helpers shared by every presentation layer.
	float RouteLength() const { return Cumulative[4]; }
	float GateDistance(int Gate) const { return Cumulative[Gate + 1]; }
	Vec2 PositionAt(float Distance, float* OutHeadingDeg = nullptr) const;
	void GateRocks(int Gate, Vec2& OutLeft, Vec2& OutRight) const;
	bool BuoyAvailable() const { return S.BuoyCooldownSeconds <= 0.0f; }
	Vec2 TargetPosition(Target Which) const;
	float SecondsToNextGate() const;
	bool IsInBeam(Vec2 Position, float Radius) const;

	// Stable fingerprint of the full state (determinism tests, replay proof).
	uint64_t Fingerprint() const;

	static float BearingDeg(Vec2 To);

private:
	void StepBeam(const InputFrame& Input, float Dt);
	void StepLighting(float Dt);
	void StepCaptain(float Dt);
	void StepFerry(float Dt);
	void StepPredator(float Dt);
	void StepBuoy(float Dt);
	void BeginWarning();
	void Strike();

	Tuning T;
	State S;
	float Cumulative[5] = {};
};

const char* ToString(Outcome Value);
const char* ToString(Target Value);
const char* ToString(PredatorPhase Value);
} // namespace SeaSim

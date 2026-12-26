#include "SeaEncounter.h"

#include <cmath>

namespace SeaSim
{
namespace
{
constexpr float SeaPi = 3.14159265358979f;
constexpr float SeaRadToDeg = 180.0f / SeaPi;

float SeaClamp(float Value, float Lo, float Hi)
{
	return Value < Lo ? Lo : (Value > Hi ? Hi : Value);
}

float SeaLength(Vec2 V)
{
	return std::sqrt(V.X * V.X + V.Y * V.Y);
}

float SeaWrapDeg(float Deg)
{
	while (Deg > 180.0f)
	{
		Deg -= 360.0f;
	}
	while (Deg < -180.0f)
	{
		Deg += 360.0f;
	}
	return Deg;
}

void SeaHashBytes(uint64_t& Hash, const void* Data, size_t Size)
{
	const unsigned char* Bytes = static_cast<const unsigned char*>(Data);
	for (size_t Index = 0; Index < Size; ++Index)
	{
		Hash ^= Bytes[Index];
		Hash *= 1099511628211ull;
	}
}

template <typename ValueType>
void SeaHashValue(uint64_t& Hash, ValueType Value)
{
	SeaHashBytes(Hash, &Value, sizeof(Value));
}
} // namespace

Encounter::Encounter(const Tuning& InTuning)
	: T(InTuning)
{
	Cumulative[0] = 0.0f;
	for (int Index = 1; Index < 5; ++Index)
	{
		const Vec2 A = T.Route[Index - 1];
		const Vec2 B = T.Route[Index];
		Cumulative[Index] = Cumulative[Index - 1] + SeaLength({B.X - A.X, B.Y - A.Y});
	}
	Reset();
}

void Encounter::Reset()
{
	S = State();
	S.BeamDeg = T.BeamStartDeg;
	S.WheelDeg = T.BeamStartDeg;
	S.ShutterOpen = T.ShutterStartsOpen;
	S.FerryPosition = PositionAt(0.0f, &S.FerryHeadingDeg);
	S.WakePosition = S.FerryPosition;
}

float Encounter::BearingDeg(Vec2 To)
{
	return std::atan2(To.X, To.Y) * SeaRadToDeg;
}

Vec2 Encounter::PositionAt(float Distance, float* OutHeadingDeg) const
{
	int Segment = 0;
	while (Segment < 3 && Distance > Cumulative[Segment + 1])
	{
		++Segment;
	}
	const Vec2 A = T.Route[Segment];
	const Vec2 B = T.Route[Segment + 1];
	const float SegmentLength = Cumulative[Segment + 1] - Cumulative[Segment];
	const float Alpha = SegmentLength > 0.0f ? SeaClamp((Distance - Cumulative[Segment]) / SegmentLength, 0.0f, 1.0f) : 1.0f;
	if (OutHeadingDeg)
	{
		*OutHeadingDeg = BearingDeg({B.X - A.X, B.Y - A.Y});
	}
	return {A.X + (B.X - A.X) * Alpha, A.Y + (B.Y - A.Y) * Alpha};
}

void Encounter::GateRocks(int Gate, Vec2& OutLeft, Vec2& OutRight) const
{
	const Vec2 A = T.Route[Gate];
	const Vec2 G = T.Route[Gate + 1];
	const Vec2 D = {G.X - A.X, G.Y - A.Y};
	const float Len = SeaLength(D);
	const Vec2 N = {-D.Y / Len, D.X / Len};
	const float Offset = T.GateGapWidth * 0.5f + T.GateRockRadius;
	OutLeft = {G.X + N.X * Offset, G.Y + N.Y * Offset};
	OutRight = {G.X - N.X * Offset, G.Y - N.Y * Offset};
}

Vec2 Encounter::TargetPosition(Target Which) const
{
	switch (Which)
	{
	case Target::Ferry:
		return S.FerryPosition;
	case Target::Buoy:
		return T.BuoyPosition;
	default:
	{
		const float Rad = S.BeamDeg / SeaRadToDeg;
		const float Reach = T.BeamRange * 0.5f;
		return {std::sin(Rad) * Reach, std::cos(Rad) * Reach};
	}
	}
}

float Encounter::SecondsToNextGate() const
{
	const float Goal = S.NextGate < GateCount ? GateDistance(S.NextGate) : RouteLength();
	return (Goal - S.FerryDistance) / T.FerrySpeed;
}

bool Encounter::IsInBeam(Vec2 Position, float Radius) const
{
	const float Distance = SeaLength(Position);
	if (Distance > T.BeamRange + Radius)
	{
		return false;
	}
	if (Distance <= Radius)
	{
		return true;
	}
	const float Offset = std::fabs(SeaWrapDeg(BearingDeg(Position) - S.BeamDeg));
	const float Allowance = T.BeamHalfAngleDeg + std::atan(Radius / Distance) * SeaRadToDeg;
	return Offset <= Allowance;
}

void Encounter::Step(const InputFrame& Input)
{
	S.EventsThisStep = 0;
	if (Input.Restart)
	{
		Reset();
		S.EventsThisStep = Events::Restarted;
		return;
	}

	const float Dt = T.FixedStepSeconds;
	++S.Tick;
	S.TimeSeconds = static_cast<float>(S.Tick) * Dt;

	StepBeam(Input, Dt);
	if (S.Result != Outcome::InProgress)
	{
		S.LitTarget = Target::None;
		return;
	}
	StepLighting(Dt);
	StepCaptain(Dt);
	StepFerry(Dt);
	if (S.Result == Outcome::InProgress)
	{
		StepPredator(Dt);
	}
	StepBuoy(Dt);
}

void Encounter::StepBeam(const InputFrame& Input, float Dt)
{
	if (Input.ToggleShutter)
	{
		S.ShutterOpen = !S.ShutterOpen;
		S.EventsThisStep |= S.ShutterOpen ? Events::ShutterOpened : Events::ShutterClosed;
	}
	const float Turn = SeaClamp(Input.TurnAxis, -1.0f, 1.0f) * T.WheelTurnDegPerSecond * Dt;
	S.WheelDeg = SeaClamp(S.WheelDeg + Input.AimDeltaDeg + Turn, T.BeamMinDeg, T.BeamMaxDeg);
	const float MaxStep = T.BeamSlewDegPerSecond * Dt;
	S.BeamDeg += SeaClamp(S.WheelDeg - S.BeamDeg, -MaxStep, MaxStep);
}

void Encounter::StepLighting(float Dt)
{
	Target Lit = Target::None;
	if (S.ShutterOpen)
	{
		const bool FerryLit = IsInBeam(S.FerryPosition, T.FerryRadius);
		const bool BuoyLit = BuoyAvailable() && IsInBeam(T.BuoyPosition, T.BuoyRadius);
		if (FerryLit && BuoyLit)
		{
			const float FerryOffset = std::fabs(SeaWrapDeg(BearingDeg(S.FerryPosition) - S.BeamDeg));
			const float BuoyOffset = std::fabs(SeaWrapDeg(BearingDeg(T.BuoyPosition) - S.BeamDeg));
			Lit = BuoyOffset < FerryOffset ? Target::Buoy : Target::Ferry;
		}
		else if (FerryLit)
		{
			Lit = Target::Ferry;
		}
		else if (BuoyLit)
		{
			Lit = Target::Buoy;
		}
		S.DarkSeconds = 0.0f;
		S.LitSecondsTotal += Dt;
	}
	else
	{
		S.DarkSeconds += Dt;
	}

	if (Lit != S.LitTarget)
	{
		S.LitStreakSeconds = 0.0f;
	}
	S.LitTarget = Lit;
	if (Lit != Target::None)
	{
		S.LitStreakSeconds += Dt;
		if (S.LitStreakSeconds + 1e-4f >= T.BrightRegisterSeconds)
		{
			S.LastBrightTarget = Lit;
		}
	}
}

void Encounter::StepCaptain(float Dt)
{
	S.SecondsSinceAck += Dt;
	if (S.NextGate >= GateCount)
	{
		return;
	}
	const bool Lit = S.LitTarget == Target::Ferry;
	if (!S.HeadingKnown)
	{
		const float Rate = Dt / T.SignalSeconds;
		S.SignalProgress = Lit ? S.SignalProgress + Rate : S.SignalProgress - Rate * T.SignalDecayRatio;
		S.SignalProgress = SeaClamp(S.SignalProgress, 0.0f, 1.0f);
		if (S.SignalProgress >= 1.0f)
		{
			S.HeadingKnown = true;
			S.CoastSeconds = T.CoastSeconds;
			S.SecondsSinceAck = 0.0f;
			++S.Acknowledgements;
			S.EventsThisStep |= Events::CaptainAcknowledged;
		}
		return;
	}

	if (Lit)
	{
		S.CoastSeconds = SeaClamp(S.CoastSeconds + Dt * T.CoastRefillRatio, 0.0f, T.CoastSeconds);
	}
	else
	{
		S.CoastSeconds -= Dt;
		if (S.CoastSeconds <= 0.0f)
		{
			S.CoastSeconds = 0.0f;
			S.HeadingKnown = false;
			S.SignalProgress = 0.0f;
			S.EventsThisStep |= Events::CaptainLostHeading;
		}
	}
}

void Encounter::StepFerry(float Dt)
{
	S.FerryDistance += T.FerrySpeed * Dt;
	if (S.NextGate < GateCount && S.FerryDistance >= GateDistance(S.NextGate))
	{
		if (S.HeadingKnown)
		{
			++S.NextGate;
			S.HeadingKnown = false;
			S.SignalProgress = 0.0f;
			S.CoastSeconds = 0.0f;
			S.EventsThisStep |= Events::GatePassed;
		}
		else
		{
			S.FerryDistance = GateDistance(S.NextGate);
			S.GroundedAtGate = S.NextGate;
			S.Result = Outcome::Grounded;
			S.EventsThisStep |= Events::FerryGrounded;
		}
	}
	if (S.Result == Outcome::InProgress && S.FerryDistance >= RouteLength())
	{
		S.FerryDistance = RouteLength();
		S.Result = Outcome::Docked;
		S.EventsThisStep |= Events::FerryDocked;
	}
	S.FerryPosition = PositionAt(S.FerryDistance, &S.FerryHeadingDeg);
}

void Encounter::BeginWarning()
{
	S.Phase = PredatorPhase::Warning;
	S.PhaseSeconds = T.WarningSeconds;
	S.Danger = 1.0f;
	S.StrikeTarget = S.LastBrightTarget;
	++S.Warnings;
	const Vec2 Goal = TargetPosition(S.StrikeTarget);
	const float Len = SeaLength(Goal);
	const float Scale = Len > 0.0f ? (Len + T.EmergeDistance) / Len : 1.0f;
	S.WakePosition = {Goal.X * Scale, Goal.Y * Scale};
	S.EventsThisStep |= Events::PredatorWarning;
}

void Encounter::Strike()
{
	switch (S.LastBrightTarget)
	{
	case Target::Ferry:
		S.Result = Outcome::Devoured;
		S.EventsThisStep |= Events::PredatorStruckFerry;
		return;
	case Target::Buoy:
		++S.Diversions;
		S.Danger = T.DangerAfterFeed;
		S.Phase = PredatorPhase::Sated;
		S.PhaseSeconds = T.SatedSeconds;
		S.BuoyCooldownSeconds = T.BuoyCooldownSeconds;
		S.LastBrightTarget = Target::None;
		if (S.LitTarget == Target::Buoy)
		{
			S.LitTarget = Target::None;
			S.LitStreakSeconds = 0.0f;
		}
		S.EventsThisStep |= Events::PredatorStruckBuoy;
		return;
	default:
		S.Danger = T.DangerAfterMiss;
		S.Phase = PredatorPhase::Stalking;
		S.PhaseSeconds = 0.0f;
		S.EventsThisStep |= Events::PredatorStruckWater;
		return;
	}
}

void Encounter::StepPredator(float Dt)
{
	const bool Fading = !S.ShutterOpen && S.DarkSeconds >= T.DangerDecayDelaySeconds;
	switch (S.Phase)
	{
	case PredatorPhase::Stalking:
		if (S.ShutterOpen)
		{
			S.Danger += T.DangerRisePerSecond * Dt;
		}
		else if (Fading)
		{
			S.Danger -= T.DangerDecayPerSecond * Dt;
		}
		S.Danger = SeaClamp(S.Danger, 0.0f, 1.0f);
		if (S.Danger >= 1.0f)
		{
			BeginWarning();
		}
		break;

	case PredatorPhase::Warning:
	{
		if (S.StrikeTarget != S.LastBrightTarget)
		{
			S.StrikeTarget = S.LastBrightTarget;
			S.EventsThisStep |= Events::PredatorRetargeted;
		}
		const Vec2 Goal = TargetPosition(S.StrikeTarget);
		const float Fraction = S.PhaseSeconds > Dt ? Dt / S.PhaseSeconds : 1.0f;
		S.WakePosition.X += (Goal.X - S.WakePosition.X) * Fraction;
		S.WakePosition.Y += (Goal.Y - S.WakePosition.Y) * Fraction;
		S.PhaseSeconds -= Dt;
		if (S.PhaseSeconds <= 1e-5f)
		{
			S.PhaseSeconds = 0.0f;
			Strike();
		}
		break;
	}

	case PredatorPhase::Sated:
		if (Fading)
		{
			S.Danger = SeaClamp(S.Danger - T.DangerDecayPerSecond * Dt, 0.0f, 1.0f);
		}
		S.PhaseSeconds -= Dt;
		if (S.PhaseSeconds <= 1e-5f)
		{
			S.PhaseSeconds = 0.0f;
			S.Phase = PredatorPhase::Stalking;
		}
		break;
	}
}

void Encounter::StepBuoy(float Dt)
{
	if (S.BuoyCooldownSeconds > 0.0f && !(S.EventsThisStep & Events::PredatorStruckBuoy))
	{
		S.BuoyCooldownSeconds -= Dt;
		if (S.BuoyCooldownSeconds <= 1e-5f)
		{
			S.BuoyCooldownSeconds = 0.0f;
			S.EventsThisStep |= Events::BuoyResurfaced;
		}
	}
}

uint64_t Encounter::Fingerprint() const
{
	uint64_t Hash = 1469598103934665603ull;
	SeaHashValue(Hash, S.Tick);
	SeaHashValue(Hash, S.TimeSeconds);
	SeaHashValue(Hash, static_cast<uint8_t>(S.Result));
	SeaHashValue(Hash, S.EventsThisStep);
	SeaHashValue(Hash, S.BeamDeg);
	SeaHashValue(Hash, S.WheelDeg);
	SeaHashValue(Hash, S.ShutterOpen);
	SeaHashValue(Hash, static_cast<uint8_t>(S.LitTarget));
	SeaHashValue(Hash, S.LitStreakSeconds);
	SeaHashValue(Hash, static_cast<uint8_t>(S.LastBrightTarget));
	SeaHashValue(Hash, S.DarkSeconds);
	SeaHashValue(Hash, S.FerryDistance);
	SeaHashValue(Hash, S.FerryPosition.X);
	SeaHashValue(Hash, S.FerryPosition.Y);
	SeaHashValue(Hash, S.FerryHeadingDeg);
	SeaHashValue(Hash, S.NextGate);
	SeaHashValue(Hash, S.SignalProgress);
	SeaHashValue(Hash, S.HeadingKnown);
	SeaHashValue(Hash, S.CoastSeconds);
	SeaHashValue(Hash, S.SecondsSinceAck);
	SeaHashValue(Hash, S.GroundedAtGate);
	SeaHashValue(Hash, S.Danger);
	SeaHashValue(Hash, static_cast<uint8_t>(S.Phase));
	SeaHashValue(Hash, S.PhaseSeconds);
	SeaHashValue(Hash, static_cast<uint8_t>(S.StrikeTarget));
	SeaHashValue(Hash, S.WakePosition.X);
	SeaHashValue(Hash, S.WakePosition.Y);
	SeaHashValue(Hash, S.BuoyCooldownSeconds);
	SeaHashValue(Hash, S.Acknowledgements);
	SeaHashValue(Hash, S.Warnings);
	SeaHashValue(Hash, S.Diversions);
	SeaHashValue(Hash, S.LitSecondsTotal);
	return Hash;
}

const char* ToString(Outcome Value)
{
	switch (Value)
	{
	case Outcome::InProgress: return "InProgress";
	case Outcome::Docked: return "Docked";
	case Outcome::Grounded: return "Grounded";
	case Outcome::Devoured: return "Devoured";
	}
	return "?";
}

const char* ToString(Target Value)
{
	switch (Value)
	{
	case Target::None: return "None";
	case Target::Ferry: return "Ferry";
	case Target::Buoy: return "Buoy";
	}
	return "?";
}

const char* ToString(PredatorPhase Value)
{
	switch (Value)
	{
	case PredatorPhase::Stalking: return "Stalking";
	case PredatorPhase::Warning: return "Warning";
	case PredatorPhase::Sated: return "Sated";
	}
	return "?";
}
} // namespace SeaSim

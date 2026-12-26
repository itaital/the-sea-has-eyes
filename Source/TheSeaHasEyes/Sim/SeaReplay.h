// The Sea Has Eyes - input recording and replay.
// A recording is the list of per-step InputFrames that differ from "keep the
// previous wheel axis, no mouse delta, no button edges". Replaying it into a
// freshly constructed Encounter reproduces the run bit-for-bit.
#pragma once

#include "SeaEncounter.h"

#include <cstdint>
#include <string>
#include <vector>

namespace SeaSim
{
struct ReplayEntry
{
	uint32_t Step = 0; // index of the Step() call this frame was fed to (0-based)
	InputFrame Input;
};

struct Replay
{
	std::vector<ReplayEntry> Entries;
	uint32_t StepCount = 0;            // total Step() calls in the run
	Outcome ExpectedResult = Outcome::InProgress;
	uint64_t ExpectedFingerprint = 0;  // Encounter::Fingerprint() after the last step

	std::string ToText() const;
	static bool FromText(const std::string& Text, Replay& Out, std::string* OutError = nullptr);
};

class ReplayRecorder
{
public:
	void Clear();
	void Record(const InputFrame& Input); // call once per Step(), in order
	Replay Finish(const Encounter& Final) const;

private:
	Replay Data;
	float HeldAxis = 0.0f;
};

class ReplayPlayer
{
public:
	explicit ReplayPlayer(const Replay& InReplay);
	bool Finished() const { return NextStep >= Source.StepCount; }
	InputFrame Next();

private:
	const Replay& Source;
	size_t Cursor = 0;
	uint32_t NextStep = 0;
	float HeldAxis = 0.0f;
};

// Runs a replay on a fresh encounter. Returns true when the result and the
// final fingerprint both match what the recording claims.
bool VerifyReplay(const Replay& InReplay, const Tuning& InTuning, Outcome* OutResult = nullptr, uint64_t* OutFingerprint = nullptr);
} // namespace SeaSim

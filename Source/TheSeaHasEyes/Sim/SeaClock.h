// The Sea Has Eyes - fixed-step clock used by every presentation layer.
// Render frames feed real time in; the clock says how many fixed simulation
// steps to run and how far between steps the renderer currently is.
#pragma once

namespace SeaSim
{
class FixedStepClock
{
public:
	explicit FixedStepClock(float InStepSeconds, int InMaxStepsPerFrame = 8)
		: StepSeconds(InStepSeconds), MaxStepsPerFrame(InMaxStepsPerFrame)
	{
	}

	// Returns the number of Step() calls to make for this render frame.
	int Advance(float FrameSeconds)
	{
		if (FrameSeconds > 0.0f)
		{
			Accumulator += FrameSeconds;
		}
		int Steps = 0;
		while (Accumulator >= StepSeconds && Steps < MaxStepsPerFrame)
		{
			Accumulator -= StepSeconds;
			++Steps;
		}
		if (Steps == MaxStepsPerFrame && Accumulator > StepSeconds)
		{
			Accumulator = 0.0f; // hitch: drop time rather than spiral
		}
		return Steps;
	}

	// 0..1 interpolation factor between the previous and the current step.
	float Alpha() const { return Accumulator / StepSeconds; }
	void Reset() { Accumulator = 0.0f; }

private:
	float StepSeconds;
	int MaxStepsPerFrame;
	float Accumulator = 0.0f;
};
} // namespace SeaSim

#include "SeaReplay.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace SeaSim
{
namespace
{
bool SeaIsDefaultFrame(const InputFrame& Input, float HeldAxis)
{
	return Input.TurnAxis == HeldAxis && Input.AimDeltaDeg == 0.0f && !Input.ToggleShutter && !Input.Restart;
}

bool SeaParseOutcome(const std::string& Name, Outcome& Out)
{
	for (Outcome Candidate : {Outcome::InProgress, Outcome::Docked, Outcome::Grounded, Outcome::Devoured})
	{
		if (Name == ToString(Candidate))
		{
			Out = Candidate;
			return true;
		}
	}
	return false;
}

std::vector<std::string> SeaSplit(const std::string& Line)
{
	std::vector<std::string> Tokens;
	size_t Pos = 0;
	while (Pos < Line.size())
	{
		while (Pos < Line.size() && (Line[Pos] == ' ' || Line[Pos] == '\t'))
		{
			++Pos;
		}
		const size_t Begin = Pos;
		while (Pos < Line.size() && Line[Pos] != ' ' && Line[Pos] != '\t')
		{
			++Pos;
		}
		if (Pos > Begin)
		{
			Tokens.push_back(Line.substr(Begin, Pos - Begin));
		}
	}
	return Tokens;
}
} // namespace

std::string Replay::ToText() const
{
	std::string Text = "SEAREPLAY 1\n";
	char Line[160];
	std::snprintf(Line, sizeof(Line), "steps %u\nresult %s\nfingerprint %016llx\n", StepCount, ToString(ExpectedResult),
		static_cast<unsigned long long>(ExpectedFingerprint));
	Text += Line;
	Text += "# f <step> <turnAxis> <aimDeltaDeg> <toggleShutter> <restart>; the turn axis is held until changed\n";
	for (const ReplayEntry& Entry : Entries)
	{
		std::snprintf(Line, sizeof(Line), "f %u %.9g %.9g %d %d\n", Entry.Step, Entry.Input.TurnAxis, Entry.Input.AimDeltaDeg,
			Entry.Input.ToggleShutter ? 1 : 0, Entry.Input.Restart ? 1 : 0);
		Text += Line;
	}
	Text += "end\n";
	return Text;
}

bool Replay::FromText(const std::string& Text, Replay& Out, std::string* OutError)
{
	auto Fail = [OutError](const std::string& Message) {
		if (OutError)
		{
			*OutError = Message;
		}
		return false;
	};

	Out = Replay();
	bool SawHeader = false;
	bool SawEnd = false;
	uint32_t LastStep = 0;
	size_t LineStart = 0;
	while (LineStart < Text.size() && !SawEnd)
	{
		size_t LineEnd = Text.find('\n', LineStart);
		if (LineEnd == std::string::npos)
		{
			LineEnd = Text.size();
		}
		std::string Line = Text.substr(LineStart, LineEnd - LineStart);
		LineStart = LineEnd + 1;
		if (!Line.empty() && Line.back() == '\r')
		{
			Line.pop_back();
		}
		if (Line.empty() || Line[0] == '#')
		{
			continue;
		}
		const std::vector<std::string> Tokens = SeaSplit(Line);
		const std::string& Key = Tokens[0];
		if (!SawHeader)
		{
			if (Key != "SEAREPLAY" || Tokens.size() < 2 || Tokens[1] != "1")
			{
				return Fail("missing 'SEAREPLAY 1' header");
			}
			SawHeader = true;
		}
		else if (Key == "steps" && Tokens.size() == 2)
		{
			Out.StepCount = static_cast<uint32_t>(std::strtoul(Tokens[1].c_str(), nullptr, 10));
		}
		else if (Key == "result" && Tokens.size() == 2)
		{
			if (!SeaParseOutcome(Tokens[1], Out.ExpectedResult))
			{
				return Fail("unknown result '" + Tokens[1] + "'");
			}
		}
		else if (Key == "fingerprint" && Tokens.size() == 2)
		{
			Out.ExpectedFingerprint = std::strtoull(Tokens[1].c_str(), nullptr, 16);
		}
		else if (Key == "f")
		{
			if (Tokens.size() != 6)
			{
				return Fail("bad frame line: " + Line);
			}
			ReplayEntry Entry;
			Entry.Step = static_cast<uint32_t>(std::strtoul(Tokens[1].c_str(), nullptr, 10));
			Entry.Input.TurnAxis = std::strtof(Tokens[2].c_str(), nullptr);
			Entry.Input.AimDeltaDeg = std::strtof(Tokens[3].c_str(), nullptr);
			Entry.Input.ToggleShutter = Tokens[4] != "0";
			Entry.Input.Restart = Tokens[5] != "0";
			if (!Out.Entries.empty() && Entry.Step <= LastStep)
			{
				return Fail("frame steps must increase: " + Line);
			}
			LastStep = Entry.Step;
			Out.Entries.push_back(Entry);
		}
		else if (Key == "end")
		{
			SawEnd = true;
		}
		else
		{
			return Fail("unknown line: " + Line);
		}
	}
	if (!SawHeader || !SawEnd)
	{
		return Fail("truncated replay");
	}
	if (!Out.Entries.empty() && Out.Entries.back().Step >= Out.StepCount)
	{
		return Fail("frame beyond step count");
	}
	return true;
}
void ReplayRecorder::Clear()
{
	Data = Replay();
	HeldAxis = 0.0f;
}

void ReplayRecorder::Record(const InputFrame& Input)
{
	if (!SeaIsDefaultFrame(Input, HeldAxis))
	{
		Data.Entries.push_back({Data.StepCount, Input});
		HeldAxis = Input.TurnAxis;
	}
	++Data.StepCount;
}

Replay ReplayRecorder::Finish(const Encounter& Final) const
{
	Replay Result = Data;
	Result.ExpectedResult = Final.GetState().Result;
	Result.ExpectedFingerprint = Final.Fingerprint();
	return Result;
}

ReplayPlayer::ReplayPlayer(const Replay& InReplay)
	: Source(InReplay)
{
}

InputFrame ReplayPlayer::Next()
{
	InputFrame Frame;
	Frame.TurnAxis = HeldAxis;
	if (Cursor < Source.Entries.size() && Source.Entries[Cursor].Step == NextStep)
	{
		Frame = Source.Entries[Cursor].Input;
		HeldAxis = Frame.TurnAxis;
		++Cursor;
	}
	++NextStep;
	return Frame;
}

bool VerifyReplay(const Replay& InReplay, const Tuning& InTuning, Outcome* OutResult, uint64_t* OutFingerprint)
{
	Encounter Fresh(InTuning);
	ReplayPlayer Player(InReplay);
	while (!Player.Finished())
	{
		Fresh.Step(Player.Next());
	}
	if (OutResult)
	{
		*OutResult = Fresh.GetState().Result;
	}
	if (OutFingerprint)
	{
		*OutFingerprint = Fresh.Fingerprint();
	}
	return Fresh.GetState().Result == InReplay.ExpectedResult && Fresh.Fingerprint() == InReplay.ExpectedFingerprint;
}
} // namespace SeaSim

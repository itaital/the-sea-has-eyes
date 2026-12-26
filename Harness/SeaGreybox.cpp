// The Sea Has Eyes - Win32 greybox.
// A playable top-down greybox of the first encounter that needs nothing but
// Windows and MSVC. It is a presentation layer only: all rules live in the
// portable simulation (Source/TheSeaHasEyes/Sim), stepped at a fixed rate.
//
//   SeaGreybox.exe                                   play
//   SeaGreybox.exe --replay <file> [--speed N] [--exit-on-end] [--shot <sec> <file.bmp>]...
//
// Controls: mouse (click to grab, Esc to release) or A/D / arrows turn the wheel,
// Space toggles the shutter, R restarts, Tab (or F1) toggles the debug overlay,
// P (or F5) saves the current attempt to Recordings/last_run.seareplay.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include "../Source/TheSeaHasEyes/Sim/SeaClock.h"
#include "../Source/TheSeaHasEyes/Sim/SeaEncounter.h"
#include "../Source/TheSeaHasEyes/Sim/SeaPresentation.h"
#include "../Source/TheSeaHasEyes/Sim/SeaReplay.h"

#include <cmath>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace SeaSim;

namespace
{
constexpr int ClientW = 1280;
constexpr int ClientH = 800;
constexpr int PanelH = 120;
constexpr float PxPerMetre = 1.15f;
constexpr float MouseDegPerPixel = 0.12f;
constexpr float Pi = 3.14159265f;

struct ShotRequest
{
	float AtSeconds;
	std::wstring Path;
	bool Done = false;
};

struct App
{
	HWND Window = nullptr;
	HDC BackDC = nullptr;
	HBITMAP BackBitmap = nullptr;
	HFONT Font = nullptr;
	HFONT BigFont = nullptr;

	std::unique_ptr<Encounter> Sim;
	State Previous;
	FixedStepClock Clock{1.0f / 60.0f};
	ReplayRecorder Recorder;

	// Latched device input, consumed by the next simulation step.
	float PendingAimDeg = 0.0f;
	bool PendingToggle = false;
	bool PendingRestart = false;
	bool MouseGrabbed = false;
	bool ShowDebug = false;
	std::wstring Toast;
	float ToastSeconds = 0.0f;

	// Replay / automation
	Replay LoadedReplay;
	std::unique_ptr<ReplayPlayer> Player;
	float Speed = 1.0f;
	bool ExitOnEnd = false;
	int ExitCode = 0;
	std::vector<ShotRequest> Shots;

	// Presentation-only memory
	std::deque<Vec2> WakeTrail;
	float SplashSeconds = 0.0f;
	Vec2 SplashAt;
	float RealSeconds = 0.0f;
	float EndSeconds = 0.0f;
};

App GApp;

POINT ToScreen(Vec2 W)
{
	return {static_cast<LONG>(ClientW * 0.5f + W.X * PxPerMetre), static_cast<LONG>((ClientH - PanelH - 10) - W.Y * PxPerMetre)};
}

COLORREF Mix(COLORREF A, COLORREF B, float T)
{
	T = T < 0.0f ? 0.0f : (T > 1.0f ? 1.0f : T);
	auto L = [T](int X, int Y) { return static_cast<BYTE>(X + (Y - X) * T); };
	return RGB(L(GetRValue(A), GetRValue(B)), L(GetGValue(A), GetGValue(B)), L(GetBValue(A), GetBValue(B)));
}

void FillCircle(HDC Dc, POINT C, int R, COLORREF Fill, COLORREF Edge)
{
	HBRUSH Brush = CreateSolidBrush(Fill);
	HPEN Pen = CreatePen(PS_SOLID, 1, Edge);
	HGDIOBJ OldB = SelectObject(Dc, Brush);
	HGDIOBJ OldP = SelectObject(Dc, Pen);
	Ellipse(Dc, C.x - R, C.y - R, C.x + R + 1, C.y + R + 1);
	SelectObject(Dc, OldB);
	SelectObject(Dc, OldP);
	DeleteObject(Brush);
	DeleteObject(Pen);
}

void RingCircle(HDC Dc, POINT C, int R, COLORREF Edge, int Width = 1)
{
	HPEN Pen = CreatePen(PS_SOLID, Width, Edge);
	HGDIOBJ OldP = SelectObject(Dc, Pen);
	HGDIOBJ OldB = SelectObject(Dc, GetStockObject(NULL_BRUSH));
	Ellipse(Dc, C.x - R, C.y - R, C.x + R + 1, C.y + R + 1);
	SelectObject(Dc, OldB);
	SelectObject(Dc, OldP);
	DeleteObject(Pen);
}

void Line(HDC Dc, POINT A, POINT B, COLORREF Color, int Width = 1)
{
	HPEN Pen = CreatePen(PS_SOLID, Width, Color);
	HGDIOBJ Old = SelectObject(Dc, Pen);
	MoveToEx(Dc, A.x, A.y, nullptr);
	LineTo(Dc, B.x, B.y);
	SelectObject(Dc, Old);
	DeleteObject(Pen);
}

void Polygon(HDC Dc, const POINT* Points, int Count, COLORREF Fill, COLORREF Edge)
{
	HBRUSH Brush = CreateSolidBrush(Fill);
	HPEN Pen = CreatePen(PS_SOLID, 1, Edge);
	HGDIOBJ OldB = SelectObject(Dc, Brush);
	HGDIOBJ OldP = SelectObject(Dc, Pen);
	::Polygon(Dc, Points, Count);
	SelectObject(Dc, OldB);
	SelectObject(Dc, OldP);
	DeleteObject(Brush);
	DeleteObject(Pen);
}

void Text(HDC Dc, int X, int Y, const std::wstring& S, COLORREF Color, HFONT Font = nullptr, UINT Align = TA_LEFT)
{
	HGDIOBJ Old = SelectObject(Dc, Font ? Font : GApp.Font);
	SetTextColor(Dc, Color);
	SetBkMode(Dc, TRANSPARENT);
	SetTextAlign(Dc, Align);
	TextOutW(Dc, X, Y, S.c_str(), static_cast<int>(S.size()));
	SelectObject(Dc, Old);
}

Vec2 Lerp(Vec2 A, Vec2 B, float T)
{
	return {A.X + (B.X - A.X) * T, A.Y + (B.Y - A.Y) * T};
}

Vec2 FromBearing(float Deg, float Dist)
{
	const float R = Deg * Pi / 180.0f;
	return {std::sin(R) * Dist, std::cos(R) * Dist};
}

// ---- Presentation of simulation state --------------------------------------

COLORREF FerryLampColor(const State& S, const Tuning& T, float RealSeconds)
{
	const LampLook Look = FerryLamps(S, T, RealSeconds);
	auto C = [&](float V) { return static_cast<BYTE>(std::fmin(255.0f, V * Look.Brightness * 255.0f)); };
	return RGB(C(Look.R), C(Look.G), C(Look.B));
}

void DrawSea(HDC Dc, const Encounter& E, const State& S, float Alpha)
{
	const Tuning& T = E.GetTuning();
	RECT Sea = {0, 0, ClientW, ClientH - PanelH};
	HBRUSH Water = CreateSolidBrush(RGB(10, 20, 34));
	FillRect(Dc, &Sea, Water);
	DeleteObject(Water);

	// Swell lines for motion.
	for (int Row = 0; Row < 14; ++Row)
	{
		const int Y = 30 + Row * 48;
		const int Shift = static_cast<int>(std::fmod(GApp.RealSeconds * 12.0f + Row * 37.0f, 96.0f));
		for (int X = -96 + Shift; X < ClientW; X += 96)
		{
			Line(Dc, {X, Y}, {X + 30, Y - 3}, RGB(22, 38, 58));
		}
	}

	// Shore and lighthouse.
	RECT Shore = {0, ClientH - PanelH - 10, ClientW, ClientH - PanelH};
	HBRUSH Rock = CreateSolidBrush(RGB(30, 30, 32));
	FillRect(Dc, &Shore, Rock);
	DeleteObject(Rock);

	// Beam.
	const float BeamDeg = GApp.Previous.BeamDeg + (S.BeamDeg - GApp.Previous.BeamDeg) * Alpha;
	const POINT Origin = ToScreen({0.0f, 0.0f});
	const POINT L = ToScreen(FromBearing(BeamDeg - T.BeamHalfAngleDeg, T.BeamRange));
	const POINT R = ToScreen(FromBearing(BeamDeg + T.BeamHalfAngleDeg, T.BeamRange));
	if (S.ShutterOpen)
	{
		const POINT Cone[3] = {Origin, L, R};
		Polygon(Dc, Cone, 3, RGB(120, 104, 60), RGB(200, 170, 100));
	}
	else
	{
		Line(Dc, Origin, L, RGB(40, 46, 60));
		Line(Dc, Origin, R, RGB(40, 46, 60));
	}

	// Reef: a broken line of rocks with one gap per gate.
	for (int Gate = 0; Gate < GateCount; ++Gate)
	{
		Vec2 A, B;
		E.GateRocks(Gate, A, B);
		const Vec2 Dir = {A.X - B.X, A.Y - B.Y};
		for (int K = 0; K < 4; ++K)
		{
			const float Off = 1.0f + K * 0.9f;
			const Vec2 PA = {A.X + Dir.X * (Off - 1.0f) * 0.55f, A.Y + Dir.Y * (Off - 1.0f) * 0.55f};
			const Vec2 PB = {B.X - Dir.X * (Off - 1.0f) * 0.55f, B.Y - Dir.Y * (Off - 1.0f) * 0.55f};
			const int Radius = static_cast<int>(T.GateRockRadius * PxPerMetre * (K == 0 ? 1.0f : 0.8f));
			FillCircle(Dc, ToScreen(PA), Radius, RGB(48, 50, 52), RGB(90, 96, 100));
			FillCircle(Dc, ToScreen(PB), Radius, RGB(48, 50, 52), RGB(90, 96, 100));
		}
		const bool Passed = Gate < S.NextGate;
		if (GApp.ShowDebug)
		{
			Text(Dc, ToScreen(T.Route[Gate + 1]).x + 30, ToScreen(T.Route[Gate + 1]).y - 8,
				std::wstring(L"gate ") + std::to_wstring(Gate + 1) + (Passed ? L" passed" : L""), RGB(120, 140, 160));
		}
	}
	if (GApp.ShowDebug)
	{
		for (int Index = 0; Index < 4; ++Index)
		{
			Line(Dc, ToScreen(T.Route[Index]), ToScreen(T.Route[Index + 1]), RGB(40, 70, 70));
		}
	}

	// Dock.
	const POINT Dock = ToScreen(T.Route[4]);
	RECT Pier = {Dock.x - 26, Dock.y - 6, Dock.x + 26, Dock.y + 6};
	HBRUSH Wood = CreateSolidBrush(RGB(70, 55, 40));
	FillRect(Dc, &Pier, Wood);
	DeleteObject(Wood);
	FillCircle(Dc, {Dock.x + 30, Dock.y}, 3, RGB(255, 200, 120), RGB(255, 200, 120));

	// Buoy.
	const POINT Buoy = ToScreen(T.BuoyPosition);
	if (E.BuoyAvailable())
	{
		const bool Lit = S.LitTarget == Target::Buoy;
		const bool Bait = S.LastBrightTarget == Target::Buoy;
		FillCircle(Dc, Buoy, 7, RGB(190, 30, 30), RGB(250, 80, 80));
		const bool Blink = std::fmod(GApp.RealSeconds, 1.6f) < 0.25f;
		FillCircle(Dc, {Buoy.x, Buoy.y - 3}, 2, Blink ? RGB(255, 90, 90) : RGB(90, 20, 20), RGB(255, 90, 90));
		if (Lit || Bait)
		{
			RingCircle(Dc, Buoy, 13 + static_cast<int>(std::fmod(GApp.RealSeconds * 20.0f, 8.0f)), RGB(255, 240, 220), 2);
		}
	}
	else
	{
		RingCircle(Dc, Buoy, 6 + static_cast<int>(std::fmod(GApp.RealSeconds * 6.0f, 10.0f)), RGB(60, 80, 100));
	}

	// Ferry.
	const Vec2 FerryPos = Lerp(GApp.Previous.FerryPosition, S.FerryPosition, Alpha);
	const float H = S.FerryHeadingDeg * Pi / 180.0f;
	const Vec2 Fwd = {std::sin(H), std::cos(H)};
	const Vec2 Side = {Fwd.Y, -Fwd.X};
	auto Hull = [&](float F, float Sd) {
		F *= 1.6f; // drawn larger than its light radius so it reads at this zoom
		Sd *= 1.6f;
		return ToScreen({FerryPos.X + Fwd.X * F + Side.X * Sd, FerryPos.Y + Fwd.Y * F + Side.Y * Sd});
	};
	const bool FerryLit = S.LitTarget == Target::Ferry;
	const POINT HullPts[5] = {Hull(12, 0), Hull(6, 4.5f), Hull(-10, 4.5f), Hull(-10, -4.5f), Hull(6, -4.5f)};
	Polygon(Dc, HullPts, 5, FerryLit ? RGB(200, 200, 190) : RGB(80, 84, 90), RGB(160, 160, 160));
	const COLORREF Lamp = FerryLampColor(S, T, GApp.RealSeconds);
	for (float F : {-6.0f, -2.0f, 2.0f})
	{
		FillCircle(Dc, Hull(F, 0.0f), 2, Lamp, Lamp);
	}
	if (S.Result == Outcome::Grounded)
	{
		RingCircle(Dc, ToScreen(FerryPos), 22, RGB(255, 160, 60), 2);
	}

	// Predator: an eye on the horizon that opens with attention, a wake when it hunts.
	const POINT EyeAt = ToScreen({250.0f, 520.0f});
	const float Open = PredatorEyeOpen(S);
	const int EyeW = S.Phase == PredatorPhase::Warning ? 60 : 44;
	const int EyeH = static_cast<int>(2 + Open * (S.Phase == PredatorPhase::Warning ? 26 : 18));
	const COLORREF Iris = S.Phase == PredatorPhase::Warning ? RGB(255, 60, 30) : Mix(RGB(80, 60, 20), RGB(255, 170, 40), Open);
	{
		HBRUSH Brush = CreateSolidBrush(RGB(20, 16, 12));
		HPEN Pen = CreatePen(PS_SOLID, 2, Mix(RGB(40, 40, 40), Iris, Open));
		HGDIOBJ OB = SelectObject(Dc, Brush);
		HGDIOBJ OP = SelectObject(Dc, Pen);
		Ellipse(Dc, EyeAt.x - EyeW, EyeAt.y - EyeH, EyeAt.x + EyeW, EyeAt.y + EyeH);
		SelectObject(Dc, OB);
		SelectObject(Dc, OP);
		DeleteObject(Brush);
		DeleteObject(Pen);
		if (Open > 0.05f)
		{
			FillCircle(Dc, EyeAt, static_cast<int>(EyeH * 0.8f), Iris, Iris);
			RECT Slit = {EyeAt.x - 2, EyeAt.y - EyeH + 2, EyeAt.x + 2, EyeAt.y + EyeH - 2};
			HBRUSH Black = CreateSolidBrush(RGB(0, 0, 0));
			FillRect(Dc, &Slit, Black);
			DeleteObject(Black);
		}
	}
	if (S.Phase == PredatorPhase::Warning)
	{
		for (size_t Index = 0; Index < GApp.WakeTrail.size(); ++Index)
		{
			const int Radius = 2 + static_cast<int>(Index / 6);
			RingCircle(Dc, ToScreen(GApp.WakeTrail[GApp.WakeTrail.size() - 1 - Index]), Radius, RGB(150, 190, 210));
		}
		const POINT Head = ToScreen(S.WakePosition);
		FillCircle(Dc, Head, 6, RGB(230, 245, 255), RGB(255, 255, 255));
		Line(Dc, Head, ToScreen(GApp.Sim->TargetPosition(S.StrikeTarget)), RGB(90, 30, 30));
	}
	if (GApp.SplashSeconds > 0.0f)
	{
		const int Radius = static_cast<int>((1.5f - GApp.SplashSeconds) * 40.0f) + 6;
		RingCircle(Dc, ToScreen(GApp.SplashAt), Radius, RGB(230, 240, 255), 3);
	}
}

void DrawPanel(HDC Dc, const Encounter& E, const State& S)
{
	RECT Panel = {0, ClientH - PanelH, ClientW, ClientH};
	HBRUSH Iron = CreateSolidBrush(RGB(28, 24, 22));
	FillRect(Dc, &Panel, Iron);
	DeleteObject(Iron);

	// Brass wheel: spokes rotate with the wheel.
	const POINT Hub = {ClientW / 2 - 140, ClientH - PanelH / 2};
	RingCircle(Dc, Hub, 44, RGB(181, 140, 70), 6);
	for (int Spoke = 0; Spoke < 5; ++Spoke)
	{
		const float A = (S.WheelDeg * 4.0f + Spoke * 72.0f) * Pi / 180.0f;
		Line(Dc, Hub, {Hub.x + static_cast<LONG>(std::sin(A) * 44), Hub.y - static_cast<LONG>(std::cos(A) * 44)}, RGB(160, 120, 60), 4);
	}
	FillCircle(Dc, Hub, 8, RGB(200, 160, 90), RGB(120, 90, 40));
	Text(Dc, Hub.x - 60, ClientH - 18, L"A \u25C4 wheel \u25BA D  (or mouse)", RGB(150, 130, 100), nullptr, TA_CENTER);

	// Red shutter lever.
	const POINT Pivot = {ClientW / 2 + 60, ClientH - 30};
	const POINT Tip = S.ShutterOpen ? POINT{Pivot.x + 30, Pivot.y - 60} : POINT{Pivot.x - 30, Pivot.y - 60};
	Line(Dc, Pivot, Tip, RGB(170, 30, 25), 9);
	FillCircle(Dc, Pivot, 7, RGB(60, 60, 60), RGB(90, 90, 90));
	Text(Dc, Pivot.x + 40, ClientH - 18, S.ShutterOpen ? L"SPACE  shutter OPEN" : L"SPACE  shutter closed", RGB(170, 110, 100), nullptr, TA_CENTER);

	// Pressure gauge doubles as a clock face (no numbers: just a needle).
	const POINT Gauge = {ClientW / 2 + 260, ClientH - PanelH / 2};
	FillCircle(Dc, Gauge, 38, RGB(220, 210, 185), RGB(120, 90, 50));
	const float Frac = S.TimeSeconds / (E.RouteLength() / E.GetTuning().FerrySpeed);
	const float NeedleA = (-120.0f + 240.0f * std::fmin(1.0f, Frac)) * Pi / 180.0f;
	Line(Dc, Gauge, {Gauge.x + static_cast<LONG>(std::sin(NeedleA) * 30), Gauge.y - static_cast<LONG>(std::cos(NeedleA) * 30)},
		RGB(30, 30, 30), 2);
	Text(Dc, ClientW - 16, ClientH - 18, L"R restart   Tab debug", RGB(90, 90, 90), nullptr, TA_RIGHT);
}

std::wstring Widen(const std::string& S)
{
	return std::wstring(S.begin(), S.end());
}

void DrawDebug(HDC Dc, const Encounter& E, const State& S)
{
	std::vector<std::string> Lines = DebugOverlayLines(E);
	if (GApp.Player)
	{
		Lines.push_back("REPLAY x" + std::to_string(static_cast<int>(GApp.Speed)));
	}
	RECT Box = {8, 8, 640, 14 + static_cast<LONG>(Lines.size()) * 18};
	HBRUSH Back = CreateSolidBrush(RGB(0, 0, 0));
	FillRect(Dc, &Box, Back);
	DeleteObject(Back);
	for (size_t Index = 0; Index < Lines.size(); ++Index)
	{
		Text(Dc, 14, 10 + static_cast<int>(Index) * 18, Widen(Lines[Index]), RGB(140, 230, 140));
	}
	RECT Bar = {650, 12, 650 + static_cast<LONG>(200 * S.Danger), 24};
	HBRUSH Red = CreateSolidBrush(S.Phase == PredatorPhase::Warning ? RGB(255, 40, 40) : RGB(160, 60, 40));
	FillRect(Dc, &Bar, Red);
	DeleteObject(Red);
}

void DrawEnd(HDC Dc, const State& S)
{
	if (S.Result == Outcome::InProgress)
	{
		return;
	}
	const EndCard Card = EndCardFor(S.Result);
	const COLORREF Color = RGB(static_cast<BYTE>(Card.R * 255), static_cast<BYTE>(Card.G * 255), static_cast<BYTE>(Card.B * 255));
	Text(Dc, ClientW / 2, 250, Widen(Card.Title), Color, GApp.BigFont, TA_CENTER);
	Text(Dc, ClientW / 2, 310, Widen(Card.Line), RGB(210, 210, 210), nullptr, TA_CENTER);
	Text(Dc, ClientW / 2, 340, L"R to try again", RGB(150, 150, 150), nullptr, TA_CENTER);
}
void Render(float Alpha)
{
	HDC Dc = GApp.BackDC;
	const Encounter& E = *GApp.Sim;
	const State& S = E.GetState();
	DrawSea(Dc, E, S, Alpha);
	DrawPanel(Dc, E, S);
	if (GApp.ShowDebug)
	{
		DrawDebug(Dc, E, S);
	}
	DrawEnd(Dc, S);
	if (GApp.ToastSeconds > 0.0f)
	{
		Text(Dc, ClientW / 2, 40, GApp.Toast, RGB(230, 230, 230), nullptr, TA_CENTER);
	}
}

void SaveBmp(const std::wstring& Path)
{
	BITMAPINFO Info = {};
	Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	Info.bmiHeader.biWidth = ClientW;
	Info.bmiHeader.biHeight = ClientH;
	Info.bmiHeader.biPlanes = 1;
	Info.bmiHeader.biBitCount = 24;
	Info.bmiHeader.biCompression = BI_RGB;
	const int Stride = ((ClientW * 3 + 3) / 4) * 4;
	std::vector<unsigned char> Pixels(static_cast<size_t>(Stride) * ClientH);
	GetDIBits(GApp.BackDC, GApp.BackBitmap, 0, ClientH, Pixels.data(), &Info, DIB_RGB_COLORS);
	BITMAPFILEHEADER File = {};
	File.bfType = 0x4D42;
	File.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
	File.bfSize = File.bfOffBits + static_cast<DWORD>(Pixels.size());
	std::ofstream Out(Path, std::ios::binary);
	Out.write(reinterpret_cast<const char*>(&File), sizeof(File));
	Out.write(reinterpret_cast<const char*>(&Info.bmiHeader), sizeof(BITMAPINFOHEADER));
	Out.write(reinterpret_cast<const char*>(Pixels.data()), static_cast<std::streamsize>(Pixels.size()));
}

void SaveRecording()
{
	CreateDirectoryW(L"Recordings", nullptr);
	const Replay Rec = GApp.Recorder.Finish(*GApp.Sim);
	std::ofstream Out("Recordings/last_run.seareplay", std::ios::binary);
	const std::string TextData = Rec.ToText();
	Out.write(TextData.data(), static_cast<std::streamsize>(TextData.size()));
	GApp.Toast = L"Saved Recordings/last_run.seareplay";
	GApp.ToastSeconds = 2.5f;
}

InputFrame BuildInput()
{
	InputFrame In;
	if (GApp.Player)
	{
		return GApp.Player->Finished() ? InputFrame() : GApp.Player->Next();
	}
	const bool Focus = GetForegroundWindow() == GApp.Window;
	if (Focus)
	{
		const bool Left = (GetAsyncKeyState('A') & 0x8000) || (GetAsyncKeyState(VK_LEFT) & 0x8000);
		const bool Right = (GetAsyncKeyState('D') & 0x8000) || (GetAsyncKeyState(VK_RIGHT) & 0x8000);
		In.TurnAxis = (Right ? 1.0f : 0.0f) - (Left ? 1.0f : 0.0f);
	}
	In.AimDeltaDeg = GApp.PendingAimDeg;
	In.ToggleShutter = GApp.PendingToggle;
	In.Restart = GApp.PendingRestart;
	GApp.PendingAimDeg = 0.0f;
	GApp.PendingToggle = false;
	GApp.PendingRestart = false;
	return In;
}

void PollMouse()
{
	if (!GApp.MouseGrabbed || GetForegroundWindow() != GApp.Window)
	{
		return;
	}
	RECT Rect;
	GetClientRect(GApp.Window, &Rect);
	POINT Center = {(Rect.right - Rect.left) / 2, (Rect.bottom - Rect.top) / 2};
	ClientToScreen(GApp.Window, &Center);
	POINT Now;
	GetCursorPos(&Now);
	GApp.PendingAimDeg += static_cast<float>(Now.x - Center.x) * MouseDegPerPixel;
	SetCursorPos(Center.x, Center.y);
}

void SetGrab(bool Grab)
{
	GApp.MouseGrabbed = Grab;
	ShowCursor(Grab ? FALSE : TRUE);
	if (Grab)
	{
		RECT Rect;
		GetClientRect(GApp.Window, &Rect);
		POINT Center = {(Rect.right - Rect.left) / 2, (Rect.bottom - Rect.top) / 2};
		ClientToScreen(GApp.Window, &Center);
		SetCursorPos(Center.x, Center.y);
	}
}

void Tick(float FrameSeconds)
{
	GApp.RealSeconds += FrameSeconds;
	GApp.ToastSeconds -= FrameSeconds;
	GApp.SplashSeconds -= FrameSeconds;
	PollMouse();
	const int Steps = GApp.Clock.Advance(FrameSeconds * GApp.Speed);
	for (int Index = 0; Index < Steps; ++Index)
	{
		if (GApp.Player && GApp.Player->Finished())
		{
			break; // a replay ends exactly where it was recorded
		}
		const InputFrame In = BuildInput();
		GApp.Previous = GApp.Sim->GetState();
		GApp.Sim->Step(In);
		const State& S = GApp.Sim->GetState();
		if (In.Restart)
		{
			GApp.Recorder.Clear();
			GApp.Previous = S;
			GApp.WakeTrail.clear();
			GApp.EndSeconds = 0.0f;
		}
		else
		{
			GApp.Recorder.Record(In);
		}
		if (S.Phase == PredatorPhase::Warning && (S.Tick % 3) == 0)
		{
			GApp.WakeTrail.push_back(S.WakePosition);
			if (GApp.WakeTrail.size() > 60)
			{
				GApp.WakeTrail.pop_front();
			}
		}
		if (S.EventsThisStep & (Events::PredatorStruckBuoy | Events::PredatorStruckFerry | Events::PredatorStruckWater))
		{
			GApp.SplashSeconds = 1.5f;
			GApp.SplashAt = S.WakePosition;
			GApp.WakeTrail.clear();
		}
		for (ShotRequest& Shot : GApp.Shots)
		{
			if (!Shot.Done && S.TimeSeconds >= Shot.AtSeconds)
			{
				Shot.Done = true;
				Render(1.0f);
				SaveBmp(Shot.Path);
			}
		}
	}
	if (GApp.Sim->GetState().Result != Outcome::InProgress)
	{
		GApp.EndSeconds += FrameSeconds;
	}
}

LRESULT CALLBACK WndProc(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam)
{
	switch (Msg)
	{
	case WM_KEYDOWN:
	{
		const bool Repeat = (LParam & (1 << 30)) != 0;
		if (WParam == VK_SPACE && !Repeat)
		{
			GApp.PendingToggle = true;
		}
		else if (WParam == 'R' && !Repeat)
		{
			GApp.PendingRestart = true;
		}
		else if ((WParam == VK_F1 || WParam == VK_TAB) && !Repeat)
		{
			GApp.ShowDebug = !GApp.ShowDebug;
		}
		else if ((WParam == VK_F5 || WParam == 'P') && !Repeat)
		{
			SaveRecording();
		}
		else if (WParam == VK_ESCAPE)
		{
			if (GApp.MouseGrabbed)
			{
				SetGrab(false);
			}
		}
		return 0;
	}
	case WM_LBUTTONDOWN:
		if (!GApp.MouseGrabbed && !GApp.Player)
		{
			SetGrab(true);
		}
		return 0;
	case WM_KILLFOCUS:
		if (GApp.MouseGrabbed)
		{
			SetGrab(false);
		}
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
	{
		PAINTSTRUCT Paint;
		HDC Dc = BeginPaint(Hwnd, &Paint);
		BitBlt(Dc, 0, 0, ClientW, ClientH, GApp.BackDC, 0, 0, SRCCOPY);
		EndPaint(Hwnd, &Paint);
		return 0;
	}
	case WM_DESTROY:
		PostQuitMessage(GApp.ExitCode);
		return 0;
	default:
		return DefWindowProcW(Hwnd, Msg, WParam, LParam);
	}
}

bool ParseArgs()
{
	int Argc = 0;
	LPWSTR* Argv = CommandLineToArgvW(GetCommandLineW(), &Argc);
	for (int Index = 1; Index < Argc; ++Index)
	{
		const std::wstring Arg = Argv[Index];
		if (Arg == L"--replay" && Index + 1 < Argc)
		{
			std::ifstream File(Argv[++Index], std::ios::binary);
			std::ostringstream Buffer;
			Buffer << File.rdbuf();
			std::string Error;
			if (!Replay::FromText(Buffer.str(), GApp.LoadedReplay, &Error))
			{
				MessageBoxA(nullptr, Error.c_str(), "Replay", MB_ICONERROR);
				return false;
			}
			GApp.Player = std::make_unique<ReplayPlayer>(GApp.LoadedReplay);
		}
		else if (Arg == L"--speed" && Index + 1 < Argc)
		{
			GApp.Speed = static_cast<float>(_wtof(Argv[++Index]));
		}
		else if (Arg == L"--exit-on-end")
		{
			GApp.ExitOnEnd = true;
		}
		else if (Arg == L"--shot" && Index + 2 < Argc)
		{
			ShotRequest Shot;
			Shot.AtSeconds = static_cast<float>(_wtof(Argv[Index + 1]));
			Shot.Path = Argv[Index + 2];
			GApp.Shots.push_back(Shot);
			Index += 2;
		}
		else if (Arg == L"--debug")
		{
			GApp.ShowDebug = true;
		}
	}
	LocalFree(Argv);
	return true;
}
} // namespace

int WINAPI wWinMain(HINSTANCE Instance, HINSTANCE, PWSTR, int Show)
{
	if (!ParseArgs())
	{
		return 2;
	}
	GApp.Sim = std::make_unique<Encounter>();
	GApp.Clock = FixedStepClock(GApp.Sim->GetTuning().FixedStepSeconds);
	GApp.Previous = GApp.Sim->GetState();
	if (GApp.Speed > 1.0f)
	{
		GApp.Clock = FixedStepClock(GApp.Sim->GetTuning().FixedStepSeconds, static_cast<int>(8 * GApp.Speed));
	}

	WNDCLASSW Class = {};
	Class.lpfnWndProc = WndProc;
	Class.hInstance = Instance;
	Class.hCursor = LoadCursor(nullptr, IDC_ARROW);
	Class.lpszClassName = L"SeaHasEyesGreybox";
	RegisterClassW(&Class);
	RECT Rect = {0, 0, ClientW, ClientH};
	const DWORD Style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRect(&Rect, Style, FALSE);
	GApp.Window = CreateWindowW(Class.lpszClassName, L"The Sea Has Eyes - greybox (Get the ferry home.)", Style, CW_USEDEFAULT,
		CW_USEDEFAULT, Rect.right - Rect.left, Rect.bottom - Rect.top, nullptr, nullptr, Instance, nullptr);
	HDC WindowDC = GetDC(GApp.Window);
	GApp.BackDC = CreateCompatibleDC(WindowDC);
	GApp.BackBitmap = CreateCompatibleBitmap(WindowDC, ClientW, ClientH);
	SelectObject(GApp.BackDC, GApp.BackBitmap);
	ReleaseDC(GApp.Window, WindowDC);
	GApp.Font = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
	GApp.BigFont = CreateFontW(48, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Georgia");
	ShowWindow(GApp.Window, Show);
	GApp.Toast = L"Get the ferry home.";
	GApp.ToastSeconds = 5.0f;

	LARGE_INTEGER Freq, Last, Now;
	QueryPerformanceFrequency(&Freq);
	QueryPerformanceCounter(&Last);
	MSG Msg = {};
	bool Running = true;
	while (Running)
	{
		while (PeekMessageW(&Msg, nullptr, 0, 0, PM_REMOVE))
		{
			if (Msg.message == WM_QUIT)
			{
				Running = false;
				break;
			}
			TranslateMessage(&Msg);
			DispatchMessageW(&Msg);
		}
		if (!Running)
		{
			break;
		}
		QueryPerformanceCounter(&Now);
		float Dt = static_cast<float>(Now.QuadPart - Last.QuadPart) / static_cast<float>(Freq.QuadPart);
		Last = Now;
		Dt = Dt > 0.1f ? 0.1f : Dt;
		Tick(Dt);
		Render(GApp.Clock.Alpha());
		InvalidateRect(GApp.Window, nullptr, FALSE);
		UpdateWindow(GApp.Window);

		const State& S = GApp.Sim->GetState();
		const bool ReplayDone = GApp.Player && GApp.Player->Finished();
		if (GApp.ExitOnEnd && (S.Result != Outcome::InProgress || ReplayDone) && (GApp.EndSeconds > 0.5f || ReplayDone))
		{
			bool ShotsDone = true;
			for (const ShotRequest& Shot : GApp.Shots)
			{
				ShotsDone &= Shot.Done;
			}
			if (ShotsDone)
			{
				GApp.ExitCode = S.Result == Outcome::Docked ? 0 : 1;
				if (GApp.Player)
				{
					GApp.ExitCode = (S.Result == GApp.LoadedReplay.ExpectedResult && GApp.Sim->Fingerprint() == GApp.LoadedReplay.ExpectedFingerprint) ? 0 : 1;
				}
				DestroyWindow(GApp.Window);
			}
		}
		Sleep(1);
	}
	DeleteObject(GApp.Font);
	DeleteObject(GApp.BigFont);
	DeleteObject(GApp.BackBitmap);
	DeleteDC(GApp.BackDC);
	return static_cast<int>(Msg.wParam);
}

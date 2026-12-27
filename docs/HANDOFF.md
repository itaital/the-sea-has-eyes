# The Sea Has Eyes: handoff for the Unreal Engine pass

This document is for the next engineer or agent (expected: **Codex on a Windows PC with Unreal Engine 5
installed**). It assumes you have none of the earlier conversation. Read it top to bottom before
changing anything.

---

## 1. What this is

**Premise.** Windows PC · Unreal Engine 5 · C++ · single-player lighthouse thriller.

> Seventeen years ago, your father was blamed for switching off the lighthouse on the night a ferry
> disappeared. Tonight that ferry requests permission to dock. Over the radio, you hear your own
> eight-year-old voice.

**Scope: one encounter only.** The player is fixed inside a lantern room and has three things:
- **one wheel**: mouse or A/D turns a searchlight;
- **one shutter**: Space toggles it;
- **one reflective buoy**.

A ferry approaches three reef gates over about 90 s. The rules:
- **Signal.** Before each gate, the beam must stay on the ferry long enough for the captain to read
  the next safe heading.
- **Coast.** After that the ferry can sail in darkness for a limited time. Missing a turn grounds it.
- **Predator.** Prolonged light attracts a predator. After a visible warning (eye plus wake) it attacks
  the **last bright target**.
- **Decoy.** The buoy can draw the attack away and then has a cooldown. Every second spent on the decoy
  leaves the ferry sailing blind.
- **Flashes.** Short flashes must not reset accumulated danger.
- **Feedback.** The captain acknowledges through the ferry's lamps. Danger shows through the predator's
  eye and wake.
- **Extras.** An optional debug overlay, a restart, and three distinct end states.

**How it will be judged.** Give the build to a friend with no instructions beyond **"Get the ferry
home."** Watch:
- whether they discover the decoy;
- whether they choose to play again after losing.

If they win by holding one button, tune the encounter before adding another ship.

**Hard limits.** Stop after this encounter. No campaign, inventory, accounts, online services, new
ships or extra levels. Do not install tools or buy or download assets; use engine basic shapes only.
Reuse the locally installed UE5 version.

Visual direction, from the concept art: a lantern room with a big Fresnel lens, a brass wheel, a red
shutter lever and a pressure gauge. A storm at night, a red buoy, a small steamer ferry with lit
windows, and a gigantic creature whose single amber eye opens in the storm. The current build is a
greybox; mood art is out of scope unless trivially cheap.

---

## 2. Current state (what you are inheriting)

| Piece | Path | State |
|---|---|---|
| Fixed-step simulation (all rules) | `Source/TheSeaHasEyes/Sim/` | **Verified**: MSVC 19.52, `/W4 /WX`, 115/115 checks |
| Tuning, every gameplay number | `Source/TheSeaHasEyes/Sim/SeaTuning.h` | Tuned with scripted players (`docs/ENCOUNTER.md`) |
| Standalone tests | `Tests/SeaTests.cpp` | **Verified** passing |
| Recorded winning input sequence | `Recordings/winning_run.seareplay` | **Verified** bit-exact from a fresh run, including under `/fp:fast` and `/arch:AVX2` |
| Win32 playable greybox | `Harness/SeaGreybox.cpp` | **Verified** builds; replays verified; live keys smoke-tested |
| UE5 project + presentation | `TheSeaHasEyes.uproject`, `Source/*.Target.cs`, `Source/TheSeaHasEyes/TheSeaHasEyes.Build.cs`, `Source/TheSeaHasEyes/Game/*`, `Config/*.ini` | **NEVER COMPILED.** No engine on the authoring machine. This is your job. |

---

## 3. Architecture

### 3.1 Simulation vs presentation

```
 device input --> [presentation: UE pawn / Win32 window] --latched--> InputFrame (one per 1/60 s step)
                                                                          |
                                                    SeaSim::Encounter::Step(InputFrame)   <- all rules
                                                                          |
               [presentation reads SeaSim::State, interpolates, draws] <--+
```

- The **simulation** (`namespace SeaSim`) is plain C++17/20. It has no Unreal, OS, exception or RTTI
  dependency and does not allocate during `Step`.
- It only advances in `Encounter::Step(const InputFrame&)` at a fixed 60 Hz.
- Renderers accumulate real time in `SeaSim::FixedStepClock` and run as many steps as fit. They latch
  device input until the next step and interpolate drawing with `Clock.Alpha()`.
- **The presentation must never change gameplay.** If something feels wrong, change `SeaTuning.h` or
  `SeaEncounter.cpp` and keep the standalone tests green.
- The **same `.cpp` files** are compiled by UnrealBuildTool (as part of the game module) and by the
  standalone MSVC build.

### 3.2 File-by-file map

| File | Purpose |
|---|---|
| `Source/TheSeaHasEyes/Sim/SeaTuning.h` | `struct Tuning`: **the only place to change numbers**. It holds the beam limits and slew speed, beam cone and range, ferry route waypoints (spawn, three gates, dock) and speed, signal and coast times, danger rise/decay, warning length, sated time, buoy position and cooldown, and presentation-only gate rock sizes. |
| `Sim/SeaEncounter.h/.cpp` | `Encounter`: `Reset()`, `Step()`, `GetState()`, geometry helpers (`PositionAt`, `GateRocks`, `TargetPosition`, `IsInBeam`, `SecondsToNextGate`) and `Fingerprint()` (a hash of the full state). `State` holds everything a renderer needs. `Events::*` bits are raised each step for audio and visual cues. |
| `Sim/SeaClock.h` | `FixedStepClock`: real time → number of steps, plus the interpolation alpha. |
| `Sim/SeaReplay.h/.cpp` | Text replay format: `ReplayRecorder`, `ReplayPlayer`, `Replay::ToText/FromText`, and `VerifyReplay()`, which replays into a fresh encounter and compares the outcome and fingerprint. |
| `Sim/SeaPresentation.h` | Shared *display rules*: the ferry lamp language (`FerryLamps`), eye openness, end-card text and colours (`EndCardFor`), and the debug overlay lines (`DebugOverlayLines`). Both renderers use it. |
| `Game/SeaGameMode.h/.cpp` | `ASeaGameMode`: pawn = `ASeaLanternPawn`, HUD = `ASeaHUD`. It spawns `ASeaEncounterDirector` in `StartPlay` if none exists, so **any level works**. |
| `Game/SeaEncounterDirector.h/.cpp` | `ASeaEncounterDirector`: owns the `Encounter` and steps it in `Tick`. In `BeginPlay` it builds all greybox geometry at runtime (`/Engine/BasicShapes/*` with dynamic instances of `BasicShapeMaterial`, `Color` parameter), plus the spotlight beam, lamps, buoy, eye, wake foam, moonlight and volumetric fog. It records input for P-to-save and supports `-SeaReplay=<file> [-SeaReplayExit]`. Coordinates: sim metres (x east, y seaward) → UE cm with **UE X = sim Y, UE Y = sim X**, so a sim bearing equals a UE yaw. |
| `Game/SeaLanternPawn.h/.cpp` | `ASeaLanternPawn`: a fixed camera in the lantern room and **legacy direct key bindings** (`BindAxisKey(MouseX/A/D)`, `BindKey(SpaceBar/R/Tab/P)`). No input assets are needed. |
| `Game/SeaHUD.h/.cpp` | `ASeaHUD`: the opening line "Get the ferry home.", the debug overlay (Tab) with a danger bar, and the three end cards. |
| `Game/SeaEncounterTests.cpp` | Two UE automation tests: `TheSeaHasEyes.Encounter.WinningReplayFromFreshRun` and `TheSeaHasEyes.Encounter.PermanentDarknessGrounds`. |
| `TheSeaHasEyes.cpp` | `IMPLEMENT_PRIMARY_GAME_MODULE`. |
| `TheSeaHasEyes.Build.cs` | Depends on Core, CoreUObject, Engine and InputCore. Adds the module dir to include paths (`"Sim/..."`, `"Game/..."`). |
| `Config/DefaultEngine.ini` | Global game mode `/Script/TheSeaHasEyes.SeaGameMode`; startup/default map `/Engine/Maps/Entry`; volumetric fog on; auto exposure off; fog grid Z = 128. |
| `Config/DefaultInput.ini` | Forces the classic `PlayerInput`/`InputComponent` classes (the pawn uses legacy bindings) and captures the mouse permanently. |
| `Tests/SeaTests.cpp` | **The main test suite.** 16 cases, listed in §6. |
| `Tools/SeaPolicies.h` | Scripted players: darkness, continuous light, one-button, rapid flashing, keeper with/without the buoy. |
| `Tools/SeaProbe.cpp` | Tuning table (no args), `--sweep` (tuning grid), `--timeline`, `--record <file> [keeper|continuous|dark]`. |
| `Harness/SeaGreybox.cpp` | Win32 GDI top-down greybox. Playable, with `--replay`, `--speed`, `--exit-on-end`, `--shot`, `--debug`. |
| `build.cmd` / `build.ps1` | Standalone build: `build.cmd`, `build.cmd -Test`, `build.cmd -Probe`. |
| `docs/ENCOUNTER.md` | Rules in detail, presentation language, tuning evidence, recorded-run timeline, playtest protocol. |

### 3.3 Rules in one screen (current tuning)

- **Beam.** Range −80°..+80°. The wheel turns at 55°/s (A/D), and the lens slews at no more than
  70°/s. The cone is a 3.5° half-angle and 650 m long.
- **Ferry.** 8.27 m/s. It reaches gate 1 at 21.8 s, gate 2 at 49.7 s, gate 3 at 74.6 s and the dock
  at 90.0 s.
- **Signal.** 3 s of light on the ferry. Dark time decays it 2× faster, so flashing below 67% duty
  never gets through.
- **Acknowledgement.** Coast 8 s; each lit second adds back 2 s. An empty coast means the heading is
  lost and must be re-signalled.
- **Gate check.** Arriving at a gate without a heading = **Grounded**.
- **Danger.** Rises 1/7 per second whenever the shutter is open, on anything. It fades only after 4 s
  of unbroken darkness, and then at 0.005/s.
- **Warning.** At full danger the predator warns for 5 s (eye open, wake running at the *last bright
  target*). Then it strikes that target:
  - **Ferry** → **Devoured**.
  - **Buoy** → danger 0, sated 5 s, buoy under for 25 s.
  - **Nothing ever lit** → it strikes water, and danger stays 0.5.
- **Win.** The ferry reaches the dock → **Docked**.

---

## 4. Build and run the portable part first (5 minutes, no editor)

Prerequisite: Visual Studio 2022+ with "Desktop development with C++". It comes with UE anyway.

```bat
build.cmd -Test
```

Expected output ends with:
```
PASS recorded winning run from fresh start
PASS loss then restart

115 checks, 0 failures
```

Then:

```bat
Build\SeaGreybox.exe                                                    :: play it (click to grab mouse, Esc releases)
Build\SeaGreybox.exe --replay Recordings\winning_run.seareplay --debug  :: watch the recorded win
Build\SeaGreybox.exe --replay Recordings\winning_run.seareplay --speed 8 --exit-on-end
echo %ERRORLEVEL%                                                       :: 0 = result and fingerprint match
Build\SeaProbe.exe                                                      :: scripted-player outcome table
```

If `build.ps1` is blocked by execution policy, always use `build.cmd`, which passes `-ExecutionPolicy
Bypass`. `build.ps1` finds `vcvars64.bat` with `vswhere`.

**Rule: these tests must stay green after every change you make.**

---

## 5. Unreal: what is unverified and the most likely failures (ranked)

Nothing in `Source/TheSeaHasEyes/Game/`, the targets, `Build.cs` or the ini files has been compiled or
run. An API read-through found no definite errors, but expect a few. Ranked by likelihood × impact:

1. **Engine-version API drift** (high). Check these against your installed version:
   - `UExponentialHeightFogComponent::SetFogInscatteringColor`: deprecated in some 5.x versions in
     favour of `SetFogInscatteringLuminance`. Use whichever exists.
   - `ULocalLightComponent::SetIntensityUnits(ELightUnits::Candelas)`.
   - `ULightComponent::SetVolumetricScatteringIntensity`.
   - `UExponentialHeightFogComponent::SetVolumetricFogDistance`.
   - `EAutomationTestFlags` usage in `SeaEncounterTests.cpp`. UE 5.5+ changed it to an enum class and
     may want `EAutomationTestFlags_ApplicationContextMask` / `EAutomationTestFlags::ProductFilter`.
   - `FPlatformMisc::RequestExitWithStatus(bool, uint8)`.
   Fix the call; do not remove the feature.
2. **UBT strictness on the portable sim** (medium). UBT force-includes the shared PCH (CoreMinimal and
   friends) before `Sim/*.cpp`. The sim avoids `PI`, `check` and `verify`, and has no shadowed
   variables under `/W4`. If UBT complains (IWYU, shadowing, deprecated CRT calls such as `snprintf`
   or `fopen_s`, or `size_t`→`float` conversions), fix it **in the sim with standard C++** and rerun
   `build.cmd -Test`. Do not add UE types to `Sim/`. If UBT objects to the missing PCH include in
   `Sim/*.cpp`, add `PCHUsage = PCHUsageMode.NoPCHs` only as a last resort.
3. **Legacy input under Enhanced Input** (medium). The pawn uses `BindAxisKey` and `BindKey`.
   `Config/DefaultInput.ini` forces the classic input classes.
   - If bindings don't fire: check Project Settings → Input → Default Classes (Player Input =
     `PlayerInput`, Input Component = `InputComponent`).
   - **Or** port the pawn to Enhanced Input (see §7.4). Enhanced Input requires `.uasset` Input
     Actions and an Input Mapping Context created in the editor, and `EnhancedInput` added to `Build.cs`.
   - Either is fine; keep the same keys: mouse X / A / D, Space, R, Tab, P.
   - Avoid F1–F5: development builds use them for view modes, and F1 = wireframe.
4. **Default map** (medium). `/Engine/Maps/Entry` might not exist or might be unsuitable in your engine
   build. Fallback (§7.3): create `Content/Maps/Encounter.umap` (Empty Level) and set it as the editor
   startup map and game default map. The game mode spawns everything, so place no actors.
5. **Visual tuning of the greybox** (high likelihood, low risk). With auto exposure off, the scene may
   be pitch black or blown out. These values are guesses:
   - beam intensity 4,000,000 cd, ferry lamp 20,000 cd, eye glow up to 400,000 cd;
   - moonlight 0.4 lux;
   - fog density 0.03;
   - camera at (−700, 0, 4250) cm, pitch −7°, FOV 75;
   - sea plane 1.4 km.

   Adjust these **presentation constants in `SeaEncounterDirector.cpp`** / `SeaLanternPawn.cpp`. They
   are not gameplay tuning. Requirements:
   - the beam must be clearly visible out to the reef (~650 m);
   - the ferry lamps must read at that distance;
   - the eye must be unmistakable when it opens.
6. **Mouse sensitivity** (low). `ASeaLanternPawn::MouseDegreesPerUnit = 0.35`. The lens slew limit
   (70°/s) is in the sim and caps speed anyway.
7. **No PlayerStart** (low). `FindPlayerStart` falls back to WorldSettings at the origin, and the pawn
   re-positions itself to the origin in `PossessedBy`. If no pawn spawns, add a PlayerStart at
   (0,0,0) facing +X.
8. **Replay determinism inside UE** (low). The standalone suite passes with `/fp:fast`,
   `/fp:fast /arch:AVX2`, `/fp:precise /arch:AVX2` and `/O1`. If the UE automation test reports a
   fingerprint mismatch but the result is still `Docked`, record the compiler flags and report it. Do
   **not** re-record to hide it.

---

## 6. Acceptance checks (mirror the original brief)

All of these must hold at the end. The first column is the automated proof; the last column is what
you should also *see* in PIE.

| # | Check | Automated proof | Expected | In PIE |
|---|---|---|---|---|
| 1 | Continuous light | `continuous light` | **Devoured** at ≈12.0 s (7 s to full danger + 5 s warning); the captain *did* acknowledge once | Hold the beam on the ferry, shutter open: lamps blink then flash white; eye opens; red warning; wake runs at the ferry; "THE SEA HAS EYES" |
| 2 | Permanent darkness | `permanent darkness` + UE `PermanentDarknessGrounds` | **Grounded** at gate 1 (21.85 s); danger stays 0 | Never press Space: ferry hits the first reef; "AGROUND ON THE REEF" |
| 3 | Rapid flashing | `rapid flashing` (periods 4–40 steps), `short flashes keep danger` | 0 acknowledgements, never wins; danger never drops while flashing | Spam Space while tracking: lamps never give the triple white flash; eye keeps opening |
| 4 | Buoy diversion | `buoy diversion`, `buoy cooldown blocks second diversion`, `buoy resurfaces` | Wake retargets to the buoy, strike lands on the buoy, danger → 0, buoy under 25 s, ferry survives; second warning inside cooldown = devoured | On the red eye: Space (close), swing to the buoy, Space (light it, buoy glints), Space (dark), wait; splash at the buoy; ferry lives |
| 5 | Loss and restart | `loss then restart` | After a loss, R returns to the exact fresh state (step 0); the winning inputs then win again bit-for-bit | Lose, press R: ferry, beam, danger and buoy all reset and the run starts again |
| 6 | Recorded winning sequence | `recorded winning run from fresh start`, UE `WinningReplayFromFreshRun`, `-SeaReplay` run | **Docked** at 90.00 s, 3 acks, 1 warning, 1 diversion, fingerprint **`43c3794eac75e719`** | `UnrealEditor.exe <uproject> -game -SeaReplay=Recordings/winning_run.seareplay -SeaReplayExit -log` → log line `Replay finished: Docked, fingerprint 43c3794eac75e719, MATCHES the recording`, exit code 0 |
| 7 | Three distinct end states | `three distinct end states` | Docked, Grounded, Devoured | Each end card shows the right title |
| 8 | Not winnable by one button | `ferry-only play cannot win`, one-button policy | No win without the buoy; no win with the shutter held open | Try it |
| 9 | Fixed step / frame-rate independence | `determinism + frame-rate independence` | 30, 60 and 144 fps renders give an identical step trace | Run `t.MaxFPS 30` and `t.MaxFPS 144` in PIE; the encounter takes the same ~90 s |
| 10 | Debug overlay | n/a | Tab shows time, beam/wheel, lit and last-bright target, gate, signal %, heading, coast, danger, predator phase, buoy cooldown and counters | Toggle it during a run |

---

## 7. Step-by-step editor tasks

### 7.1 Open and compile
1. Find the installed engine (Epic Launcher → Library, or `C:\Program Files\Epic Games\UE_5.x`).
   **Use that version; do not install another.**
2. Right-click `TheSeaHasEyes.uproject` → **Switch Unreal Engine version…** → choose it. This fills in
   `"EngineAssociation"`; commit that change.
   - Without the context menu, run:
     `"<UE>\Engine\Binaries\Win64\UnrealVersionSelector.exe" /switchversion "<repo>\TheSeaHasEyes.uproject"`
3. Generate project files: right-click → **Generate Visual Studio project files**. Or:
   `"<UE>\Engine\Build\BatchFiles\Build.bat" -projectfiles -project="<repo>\TheSeaHasEyes.uproject" -game -engine`
4. Compile headless:
   `"<UE>\Engine\Build\BatchFiles\Build.bat" TheSeaHasEyesEditor Win64 Development -Project="<repo>\TheSeaHasEyes.uproject" -WaitMutex`
5. Fix errors in this order:
   - UHT errors in `Game/*.h`;
   - `Sim/*` errors (fix in standard C++, then rerun `build.cmd -Test`);
   - `Game/*.cpp` API errors (§5);
   - warnings treated as errors.

   Recompile until clean. Record every fix in the report (§8).

### 7.2 Run the automation tests headless
```bat
"<UE>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<repo>\TheSeaHasEyes.uproject" -ExecCmds="Automation RunTests TheSeaHasEyes; Quit" -unattended -nullrhi -nosplash -log -ReportExportPath="<repo>\Saved\AutomationReport"
```
Both tests must pass.

### 7.3 Map
- Open the editor (double-click the `.uproject`).
- If `/Engine/Maps/Entry` opens and Play works, you are done.
- Otherwise:
  1. **File → New Level → Empty Level**.
  2. Save it as `Content/Maps/Encounter`.
  3. **Project Settings → Maps & Modes**: Editor Startup Map, Game Default Map and Default GameMode =
     `SeaGameMode`. Update `Config/DefaultEngine.ini` accordingly.
- Place no actors. `ASeaGameMode::StartPlay` spawns the director and the HUD/pawn. World Settings →
  GameMode Override may stay empty.

### 7.4 Input
- **First try the shipped legacy bindings.** Press Play, click the viewport, then test: mouse X / A / D
  turn the beam, Space toggles the shutter, R restarts, Tab shows the overlay, P saves to
  `Saved/Recordings/last_run.seareplay`.
- If they don't work after checking §5 item 3, port the pawn to Enhanced Input:
  - add `"EnhancedInput"` to `PublicDependencyModuleNames`;
  - create the Input Actions `IA_Turn` (Axis1D), `IA_MouseTurn` (Axis1D), `IA_Shutter`, `IA_Restart`,
    `IA_Debug` and `IA_Save`, plus `IMC_Lantern` in `Content/Input/`;
  - add the mapping context in `PossessedBy`;
  - call the same director methods: `SetTurnAxis`, `AddAimDegrees`, `RequestShutterToggle`,
    `RequestRestart`, `ToggleDebug`, `SaveRecording`;
  - remove the `DefaultInput.ini` class overrides.

### 7.5 PIE playtest
- Play in **New Editor Window** or **Standalone Game** at 1280×720 or higher.
- Walk through every acceptance row in §6 by hand.
- Use the debug overlay (Tab) to confirm the internal state matches what you see. For example:
  - the lamps' triple white flash appears exactly when `acks` increments;
  - the wake heads to the buoy when `last bright` becomes `Buoy`.
- Play at least 3 full attempts honestly as a first-time player. Note:
  - whether the beam, ferry lamps, eye and buoy are readable;
  - whether the decoy is discoverable without being told.

### 7.6 Replay proof inside Unreal
```bat
"<UE>\Engine\Binaries\Win64\UnrealEditor.exe" "<repo>\TheSeaHasEyes.uproject" -game -windowed -ResX=1280 -ResY=720 -SeaReplay=Recordings/winning_run.seareplay -SeaReplayExit -log
echo %ERRORLEVEL%
```
Find `LogSeaEncounter: Display: Replay finished: Docked, fingerprint 43c3794eac75e719, MATCHES the
recording` in the log (`Saved/Logs/TheSeaHasEyes.log`). Expect exit code 0.

### 7.7 Screenshots
In PIE, use `HighResShot 1` at:
- the start;
- the signal (lamps blinking);
- the warning (eye open, wake);
- the buoy strike;
- each of the three end cards.

Save them to `docs/img/ue_*.png` and reference them in the README.

---

## 8. What to report and commit

Update `README.md` → "Verified on this machine" / "What still needs the editor". Add a section
**"Unreal verification (date, engine version)"** listing:
- engine version and Visual Studio / MSVC version;
- every compile fix made, as file plus one-line reason;
- the automation test results (copy the summary lines exactly);
- the `-SeaReplay` log line and exit code;
- the result of each acceptance row in §6, marked **verified in PIE** / **verified by automation** /
  **not verified**;
- presentation constants you changed and why;
- anything still unverified, said plainly.

Then:
1. Run `build.cmd -Test` again; it must report `115 checks, 0 failures` or more.
2. Commit with a clear message. Do not commit `Binaries/`, `Intermediate/`, `Saved/`,
   `DerivedDataCache/`, `Build/`, `*.sln` or secrets (already in `.gitignore`).

---

## 9. Known tuning concerns (do not "fix" without evidence)

- **Difficulty is calibrated only against scripted players.** Humans may find the 5 s warning plus a
  70°/s lens too tight, or the 3 s signal too short to notice.
  - First knobs to try: `WarningSeconds`, `SignalSeconds`, `CoastSeconds`.
  - Then `DangerRisePerSecond`. At **1/8** the buoy becomes optional, which breaks the design goal;
    see the sweep in `docs/ENCOUNTER.md`.
- **The decoy must stay necessary.** After any tuning change, run `Build\SeaProbe.exe --sweep` and
  `build.cmd -Test`. The test `ferry-only play cannot win` must still pass.
- **A tuning change invalidates the recording.** Re-record with
  `Build\SeaProbe.exe --record Recordings\winning_run.seareplay`, then update the fingerprint in this
  file, the README and `docs/ENCOUNTER.md`.
- **Late signalling vs early signalling.** Both are viable. Early signalling plus coast refills costs
  more light and therefore more danger.
- **Pre-baiting.** Players may bait the predator onto the buoy before signalling, which is fine and
  intended.
- **Readability is the biggest unknown in 3D.** The lamp language, eye, wake and buoy glint carry the
  whole tutorial. If a playtester never discovers the decoy, improve *presentation* first, for example
  a brighter buoy glint when the beam passes it, before changing rules.

---

## 10. Do not

- Do not add a campaign, inventory, accounts, online services, saves beyond the replay file, other
  ships or more encounters.
- Do not install tools or engine versions, and do not buy or download assets.
- Do not put gameplay rules or numbers in the Unreal layer.
- Do not weaken or delete tests to make them pass, and do not re-record the replay to hide a regression.

# The Sea Has Eyes — first playable encounter

Windows PC · Unreal Engine 5 · C++ · single-player

> Seventeen years ago, your father was blamed for switching off the lighthouse on the night a ferry
> disappeared. Tonight that ferry requests permission to dock.

This repository contains **one encounter only**: a lantern room, one wheel, one shutter, one reflective
buoy, one ferry, three reef gates and something in the water. No campaign, inventory, accounts or
online services.

**Continuing on a machine with Unreal Engine?** Read [docs/HANDOFF.md](docs/HANDOFF.md). It covers
architecture, ranked risks, editor steps and acceptance checks. A paste-ready agent prompt is in
[docs/CODEX_PROMPT.md](docs/CODEX_PROMPT.md).

| Layer | Where | Status |
|---|---|---|
| Fixed-step simulation (all rules) | `Source/TheSeaHasEyes/Sim/` | Built and tested here (MSVC 19.52, `/W4 /WX`) |
| Tuning (every gameplay number) | `Source/TheSeaHasEyes/Sim/SeaTuning.h` | Tuned with scripted players, see [docs/ENCOUNTER.md](docs/ENCOUNTER.md) |
| Tests (16 cases, 115 checks) | `Tests/SeaTests.cpp` | All pass |
| Recorded winning input sequence | `Recordings/winning_run.seareplay` | Replays bit-for-bit from a fresh run |
| Win32 playable greybox | `Harness/SeaGreybox.cpp` | Built, replay-verified, live input smoke-tested |
| Unreal Engine 5 project + greybox | `TheSeaHasEyes.uproject`, `Source/TheSeaHasEyes/Game/` | **Written but not compiled — no Unreal Engine on this machine** |

![Warning: the eye is open and the wake runs at the lit buoy](docs/img/greybox_warning.png)

## Why there are two presentations

No Unreal Engine installation was found on the build machine (no Epic launcher manifest, registry
keys, `.uproject` association or engine folders), and nothing could be installed. Following the brief,
the portable C++ simulation was implemented and tested first. A small Win32 greybox, using the same
simulation files, makes the encounter playable today so the "give it to a friend" test can start now.
The Unreal layer is a thin presentation over the identical simulation code. It still needs to be
compiled and checked in the editor (see [What still needs the editor](#what-still-needs-the-editor)).

## Quick start (no Unreal required)

Requirements: Windows, Visual Studio 2022 or newer with **Desktop development with C++**.

```bat
build.cmd -Test          :: builds Build\SeaTests.exe, SeaProbe.exe, SeaGreybox.exe and runs the tests
Build\SeaGreybox.exe     :: play
```

`build.cmd` calls `build.ps1` with `-ExecutionPolicy Bypass`, because script execution is disabled on
many machines. Other modes: `build.cmd -Probe` prints the tuning table, and
`Build\SeaProbe.exe --sweep` runs the tuning grid.

### Controls (same in the greybox and in Unreal)

| Input | Action |
|---|---|
| Mouse (click the window to grab it, Esc to release) or **A / D** (arrows in the greybox) | Turn the wheel — the heavy lens follows at a limited speed |
| **Space** | Toggle the shutter |
| **R** | Restart |
| **Tab** (greybox also F1) | Debug overlay |
| **P** (greybox also F5) | Save the current attempt to `Recordings/last_run.seareplay` (Unreal: `Saved/Recordings/`) |

F1–F5 are not used in Unreal because development builds bind them to view modes (F1 = wireframe).

For the playtest, tell the player only: **"Get the ferry home."**

### Replays

```bat
Build\SeaGreybox.exe --replay Recordings\winning_run.seareplay              :: watch the recorded win
Build\SeaGreybox.exe --replay Recordings\winning_run.seareplay --speed 8 --exit-on-end --debug
```

With `--exit-on-end` the process exits with code 0 only if the run reproduces the recorded result and
the final state fingerprint. `--shot <sim-seconds> <file.bmp>` saves a frame.

## Unreal Engine 5 — exact editor steps

These steps match the files in this repository. They have **not** been run (see below).

1. Install Unreal Engine **5.1 or newer** (5.3+ recommended) with the Visual Studio C++ toolchain.
2. In Explorer, right-click `TheSeaHasEyes.uproject` → **Switch Unreal Engine version…** → pick your
   installed version. This fills in `EngineAssociation`, which is left blank on purpose so you reuse
   whatever version you have.
3. Right-click `TheSeaHasEyes.uproject` → **Generate Visual Studio project files**.
4. Open `TheSeaHasEyes.sln`, select **Development Editor / Win64**, and build the `TheSeaHasEyes`
   project. Alternatively, double-click the `.uproject` and answer **Yes** to rebuild the missing modules.
5. The editor opens `/Engine/Maps/Entry`, an empty engine map. `Config/DefaultEngine.ini` sets
   `SeaGameMode` as the global game mode. It spawns the encounter director (all greybox geometry and
   lights), the lantern-room pawn and the HUD in **any** level.
   - If that map is missing or you prefer your own: **File → New Level → Empty Level**, then
     **File → Save Current Level As** `Content/Maps/Encounter`. Then set it under
     **Edit → Project Settings → Maps & Modes → Editor Startup Map / Game Default Map**.
     No actors need to be placed.
6. Press **Play** (Alt+P), then click inside the viewport to capture the mouse. Shift+F1 releases it
   in PIE.
7. Run the in-editor tests: **Tools → Session Frontend → Automation**, filter `TheSeaHasEyes`, tick
   both tests, then **Start Tests**. Or headless:
   ```bat
   "<UE>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<repo>\TheSeaHasEyes.uproject" -ExecCmds="Automation RunTests TheSeaHasEyes; Quit" -unattended -nullrhi -nosplash -log
   ```
8. Prove the recorded win inside Unreal:
   ```bat
   "<UE>\Engine\Binaries\Win64\UnrealEditor.exe" "<repo>\TheSeaHasEyes.uproject" -game -windowed -ResX=1280 -ResY=720 -SeaReplay=Recordings/winning_run.seareplay -SeaReplayExit -log
   ```
   Expect the log line `Replay finished: Docked, fingerprint 43c3794eac75e719, MATCHES the recording`
   and exit code 0.
9. To tune, edit `Source/TheSeaHasEyes/Sim/SeaTuning.h` and rebuild (Live Coding: Ctrl+Alt+F11). Then
   run `build.cmd -Test` and re-record with `Build\SeaProbe.exe --record Recordings\winning_run.seareplay`.
   Any tuning change intentionally invalidates the old recording's fingerprint.

## Architecture

```
Source/TheSeaHasEyes/
  Sim/                      portable C++20/C++17, no engine or OS dependencies
    SeaTuning.h             every gameplay number (the only place to tune)
    SeaEncounter.h/.cpp     fixed-step rules: beam, shutter, captain, ferry, predator, buoy, end states
    SeaClock.h              fixed-step accumulator used by every renderer
    SeaReplay.h/.cpp        input recording/replay and fresh-run verification
    SeaPresentation.h       how state is shown: lamp language, eye openness, end cards, debug text
  Game/                     Unreal presentation only (director, pawn, HUD, game mode, automation tests)
Tests/SeaTests.cpp          standalone test suite
Tools/SeaPolicies.h         scripted players (darkness, continuous, flashing, keeper with/without buoy)
Tools/SeaProbe.cpp          tuning table, tuning sweep, recording generator
Harness/SeaGreybox.cpp      Win32 GDI greybox
Recordings/                 winning_run.seareplay (committed proof)
```

The simulation advances only in `Encounter::Step(InputFrame)` at 60 Hz. Renderers accumulate real time
in `FixedStepClock`, latch device input until the next step, and interpolate between the last two steps.
A test runs the same scripted play at 30, 60 and 144 fps and checks that the step-by-step trace is
identical.

## Verified on this machine

Toolchain: Visual Studio 18 Professional, MSVC 19.52.37029 x64. Windows; no Unreal Engine.

- `build.cmd -Test`: builds all three executables with `/W4 /WX /permissive-` and no warnings. The
  output ends with `115 checks, 0 failures` (16 cases):
  continuous light, permanent darkness, rapid flashing, short flashes keep danger, signal and coast,
  buoy diversion, buoy cooldown blocks a second diversion, buoy resurfaces, strike on empty water,
  ferry-only play cannot win, keeper wins in ~90 s, three distinct end states, determinism +
  frame-rate independence, replay round trip, recorded winning run from a fresh start,
  and loss then restart.
- **Winning input sequence**: `Recordings/winning_run.seareplay` contains 5 400 steps (90.00 s), 3
  acknowledgements, 1 warning and 1 buoy diversion. Replayed into a fresh `Encounter`, it docks with
  fingerprint `43c3794eac75e719`. It does the same after a loss and restart on the same instance, and
  as part of a single lose → restart → win recording.
- The greybox replays the recorded win, plus a devoured run and a grounded run, through its real frame
  loop at 3× and 8× speed, with and without the debug overlay. Exit code was 0 every time (result and
  fingerprint match).
- Greybox live-input smoke test: Space, R and F5 key messages posted to the window were applied and
  recorded. Space landed at step 30, i.e. 0.5 s after the restart, and the recorder was cleared on restart.
- The portable simulation also compiles with UnrealBuildTool-like flags: no exceptions
  (`_HAS_EXCEPTIONS=0`), no RTTI, C++17 and C++20, and as a single unity translation unit.
- The full test suite, including the bit-exact replay of the recorded win, also passes when compiled
  with `/fp:fast`, `/fp:fast /arch:AVX2`, `/fp:precise /arch:AVX2` and `/O1`.

Screenshots from the greybox (all produced by replays):
[signal](docs/img/greybox_signal.png) · [warning](docs/img/greybox_warning.png) ·
[debug overlay](docs/img/greybox_debug.png) · [docked](docs/img/greybox_docked.png) ·
[grounded](docs/img/greybox_grounded.png) · [devoured](docs/img/greybox_devoured.png)

## What still needs the editor

Not verified, because Unreal Engine is not installed here:

- Compiling `Source/TheSeaHasEyes/Game/*` and the `.Target.cs`/`.Build.cs` files with UnrealBuildTool.
  The code targets UE 5.1+ APIs but has never been compiled; expect possible small API fixes.
- That `/Engine/Maps/Entry` exists in your engine build (step 5 gives the fallback).
- In-engine presentation: the greybox meshes and colours, spotlight intensity and volumetric beam
  visibility, the ferry lamp and eye glow lights, and camera framing from the lantern room.
- Input feel in Unreal: mouse sensitivity (`MouseDegreesPerUnit`) and legacy key bindings under your
  engine version's input settings.
- The two Unreal automation tests and the `-SeaReplay` command-line proof (steps 7–8).
- **Human playtesting.** All difficulty and tuning evidence comes from scripted players. The
  "give it to a friend" test has not been run.

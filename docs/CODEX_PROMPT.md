# Codex prompt: The Sea Has Eyes, Unreal Engine pass

Paste everything below the line into Codex on the Windows PC that has Unreal Engine 5 installed.
Replace `<REPO_URL>` if the repository lives somewhere other than the address shown.

---

You are working on **The Sea Has Eyes**, an original single-player Windows PC lighthouse thriller in
Unreal Engine 5 / C++. The repository has one encounter:
- a portable, fixed-step C++ simulation, verified with 115 passing checks and a recorded winning input
  sequence;
- a playable Win32 greybox;
- an Unreal Engine 5 project and presentation layer that was written on a machine **without Unreal and
  has never been compiled**.

Your job is to make the Unreal layer compile, play and verify on this machine. Then document exactly
what you verified, and commit.

## Setup
1. Clone the repository and work on `main`:
   `git clone <REPO_URL> the-sea-has-eyes` (expected: `https://github.com/itaital/the-sea-has-eyes.git`)
   and `cd the-sea-has-eyes`.
2. **Read `docs/HANDOFF.md` completely before changing anything.** It has:
   - the premise and design goals;
   - the architecture and a file-by-file map;
   - the ranked list of likely Unreal compile and API risks;
   - step-by-step editor tasks;
   - the acceptance checks you must verify.

   Also skim `README.md` and `docs/ENCOUNTER.md`.

## Rules
- **Reuse the locally installed UE5 version.** Find it under `C:\Program Files\Epic Games\UE_5.*` or
  via the Epic launcher manifest. Do not install another engine, Visual Studio component, plugin or
  any tool. Do not buy or download assets; use engine basic shapes.
- **All gameplay rules and numbers stay in `Source/TheSeaHasEyes/Sim/`.**
  - `SeaTuning.h` is the only place for gameplay numbers.
  - The Unreal layer (`Source/TheSeaHasEyes/Game/`) is presentation only.
  - Fix compile problems in `Sim/` with standard C++, never with Unreal types.
- **Keep the simulation tests green.** Run `build.cmd -Test` before your first change, after any
  change touching `Sim/`, and at the end. The expected tail is `115 checks, 0 failures`.
  - Never weaken or delete tests.
  - Never re-record `Recordings/winning_run.seareplay` to hide a regression. The expected fingerprint
    is `43c3794eac75e719`.
- Stop after this encounter. No campaign, inventory, accounts, online services, extra ships or levels.
- If `build.ps1` is blocked by execution policy, use `build.cmd`.

## Tasks
1. **Baseline.** Run `build.cmd -Test` and confirm it passes. Run
   `Build\SeaGreybox.exe --replay Recordings\winning_run.seareplay --speed 8 --exit-on-end` and confirm
   exit code 0. Briefly play `Build\SeaGreybox.exe` yourself to learn the encounter: mouse or A/D turns
   the wheel, Space toggles the shutter, R restarts, Tab shows the debug overlay.
2. **Engine association and project files.** Set `EngineAssociation` to the local engine with
   `UnrealVersionSelector.exe /switchversion`, then generate project files (HANDOFF §7.1).
3. **Compile** `TheSeaHasEyesEditor Win64 Development` with `Build.bat`. Fix every error and warning
   using HANDOFF §5 as your checklist. Keep features intact: if an API changed, use its replacement
   rather than deleting the call. Rerun `build.cmd -Test` whenever `Sim/` changes.
4. **Automation tests.** Run `Automation RunTests TheSeaHasEyes` headless (HANDOFF §7.2). Both tests
   must pass.
5. **Map and input.** Make Play work with no manually placed actors (HANDOFF §7.3). Confirm that mouse,
   A/D, Space, R, Tab and P all work. If legacy bindings fail, port the pawn to Enhanced Input as
   described in HANDOFF §7.4.
6. **Presentation pass.** Adjust only presentation constants in `SeaEncounterDirector.cpp` and
   `SeaLanternPawn.cpp` (light intensities, fog, camera, exposure) until all of these are clearly
   readable from the lantern room:
   - the beam out to the reef (~650 m);
   - the ferry lamp language: blinking while reading, triple white flash on acknowledgement, dimming
     while coasting, dim red when lost;
   - the opening and red predator eye and its wake;
   - the buoy and its glint when it is the bait.
7. **PIE verification.** Verify every acceptance row in HANDOFF §6 by hand in PIE, using the Tab debug
   overlay to confirm internal state. The rows are: continuous light, permanent darkness, rapid
   flashing, buoy diversion, loss and restart, recorded winning sequence, three end states,
   not-winnable-by-one-button, frame-rate independence (`t.MaxFPS 30` / `144`) and the debug overlay.
   Play at least three honest attempts as a first-time player told only "Get the ferry home." Note
   whether the decoy is discoverable.
8. **Replay proof in Unreal.** Run the `-game -SeaReplay=Recordings/winning_run.seareplay
   -SeaReplayExit` command (HANDOFF §7.6). Capture the exact log line and the exit code.
9. **Screenshots.** Save `HighResShot` captures to `docs/img/ue_*.png`: start, signal, warning, buoy
   strike, and the three end cards.
10. **Document.** Add an "Unreal verification (date, engine version)" section to `README.md`, as
    described in HANDOFF §8. It must cover:
    - every compile fix (file + reason);
    - the exact test output lines, the replay log line and exit code;
    - each acceptance row marked *verified in PIE* / *verified by automation* / *not verified*;
    - the presentation constants you changed;
    - an honest list of anything unverified.

    Keep the README and HANDOFF consistent: update HANDOFF §2 and §5 to reflect the new state.
11. **Commit.** Run `build.cmd -Test` one last time. Commit to `main` with a descriptive message,
    without build outputs, `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`, `*.sln` or
    secrets (see `.gitignore`). Push if the remote is configured and you have access.

## Finish with a short report
Report:
- the engine version;
- the compile fixes;
- the test results (standalone and Unreal automation);
- the replay log line and exit code;
- a table of the acceptance checks and their status;
- what still is not verified;
- any tuning concerns observed while playing. Do not change tuning without evidence; if you do, follow
  HANDOFF §9.

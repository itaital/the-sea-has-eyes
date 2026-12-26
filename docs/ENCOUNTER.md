# Encounter design, tuning and evidence

All rules are in `Source/TheSeaHasEyes/Sim/SeaEncounter.cpp`. All numbers are in
`Source/TheSeaHasEyes/Sim/SeaTuning.h`. This document explains both and records the scripted-player
evidence used to pick the numbers.

## Rules (one fixed step = 1/60 s)

**Searchlight.** The wheel (mouse delta or A/D at 55°/s) sets a target bearing between −80° and +80°.
The heavy lens follows at no more than 70°/s, so swinging to the buoy costs real time. The beam is a
3.5° half-angle cone, 650 m long. A target is *lit* when the shutter is open and the target's disc
overlaps the cone. If the ferry and the buoy are both in the cone, the one nearer its centre counts.

**Shutter.** Space toggles it instantly. Closed = dark = nothing is lit.

**Ferry and reef.** The ferry follows a fixed route through three reef gaps at 8.27 m/s. It reaches
gate 1 at 21.8 s, gate 2 at 49.7 s, gate 3 at 74.6 s and the dock at 90.0 s.

**Captain.** Before each gate the captain needs the next heading:
- While the ferry is lit, the signal grows by 1/3 per second, so 3 s of sustained light completes it.
- While it is dark, the signal decays twice as fast. Flashing at 50% duty therefore never gets a
  heading across; the light must be held.
- At 100% the captain **acknowledges**. The ferry can then **coast** in darkness for 8 s; each lit
  second adds back 2 s.
- If the coast runs out, the heading is lost and must be signalled again.
- Reaching a gate without a heading = **Grounded**. After gate 3 the harbour lights guide the ferry home.

**Predator.**
- *Attention (danger).* Danger rises by 1/7 per second whenever the shutter is open, on anything,
  even empty sea. It only starts to fade after 4 s of unbroken darkness, and then very slowly
  (0.005/s). Short flashes therefore never reset it.
- *Warning.* At full danger the eye opens red and a wake appears 140 m beyond the **last bright
  target**. The last bright target is whatever the beam most recently lit, the ferry or the buoy.
  Over 5 s the wake runs at that target and follows it if the last bright target changes.
- *Strike.* When the 5 s are up, the predator strikes the last bright target.
  - **Ferry** → **Devoured**.
  - **Buoy** → the buoy is dragged under for 25 s, danger resets to 0 and the predator is sated (no
    attention gain) for 5 s.
  - **Nothing ever lit** → it strikes open water, nothing is lost, and danger stays at 0.5.

**Buoy decoy.** The flow is: close the shutter, swing to the buoy, light it, go dark, wait. Every
second spent on the decoy is a second the ferry sails blind on its coast. A buoy on cooldown cannot be
lit as a decoy.

**End states.** **Docked** (win), **Grounded**, **Devoured**. R restarts from a state identical to
a fresh run (tested).

## How state is shown (shared by both renderers, `Sim/SeaPresentation.h`)

| Captain / predator state | What the player sees |
|---|---|
| Captain reading your light | ferry lamps blink, faster as the signal builds |
| Heading acknowledged | three bright white flashes |
| Coasting on a heading | steady warm lamps that dim as coast drains and stutter below 2.5 s |
| Heading lost / never given | dim red glow |
| Attention building | the eye on the horizon opens from 30% danger, amber |
| Warning | eye wide and red; a white wake runs at the target |
| Buoy is the bait | buoy glints white |
| Buoy on cooldown | buoy gone; ripples where it was |

## Tuning evidence

`Build\SeaProbe.exe` (default tuning):

```
Route 744.3 m, gates at 21.8 / 49.7 / 74.6 s, dock at 90.0 s
permanent darkness                 Grounded  t= 21.85 gate=0 acks=0 warnings=0 diversions=0 lit=  0.0s
continuous light on ferry          Devoured  t= 12.00 gate=0 acks=1 warnings=1 diversions=0 lit= 12.0s
one button (shutter open, no wheel) Devoured  t= 12.00 gate=0 acks=1 warnings=1 diversions=0 lit= 12.0s
rapid flashing every 6 steps       Devoured  t= 18.90 gate=0 acks=0 warnings=1 diversions=0 lit=  9.5s
rapid flashing every 12 steps      Devoured  t= 18.80 gate=0 acks=0 warnings=1 diversions=0 lit=  9.4s
rapid flashing every 20 steps      Devoured  t= 18.67 gate=0 acks=0 warnings=1 diversions=0 lit=  9.3s
rapid flashing every 40 steps      Devoured  t= 18.67 gate=0 acks=0 warnings=1 diversions=0 lit=  9.3s
keeper, no buoy, lead 0s           Grounded  t= 74.62 gate=2 acks=2 warnings=1 diversions=0 lit=  8.4s
keeper, no buoy, lead 2s           Grounded  t= 74.62 gate=2 acks=2 warnings=1 diversions=0 lit=  8.4s
keeper, no buoy, lead 5s           Devoured  t= 73.98 gate=2 acks=2 warnings=1 diversions=0 lit=  8.4s
keeper, no buoy, lead 10s          Devoured  t= 44.57 gate=1 acks=1 warnings=1 diversions=0 lit=  7.5s
keeper, no buoy, lead 20s          Devoured  t= 23.08 gate=1 acks=1 warnings=1 diversions=0 lit=  7.1s
keeper+buoy react 0.02s react      Grounded  t= 74.62 gate=2 acks=2 warnings=1 diversions=1 lit=  9.1s
keeper+buoy react 0.02s bait       Docked    t= 90.00 gate=3 acks=3 warnings=1 diversions=1 lit= 10.8s
...
keeper+buoy react 0.60s react      Grounded  t= 74.62 gate=2 acks=2 warnings=1 diversions=1 lit=  8.8s
keeper+buoy react 0.60s bait       Docked    t= 90.00 gate=3 acks=3 warnings=1 diversions=1 lit= 11.1s
```

In these rows the "react" keeper starts each signal only 5 s before the gate, so it runs out of time
after a diversion. With a 10 s lead it wins at every tested reaction time: 0.02, 0.1, 0.3 and 0.5 s
(test `keeper wins in ~90 s`).

`Build\SeaProbe.exe --sweep` counts wins per policy family over three tuning values. The columns are:
danger-rise rate, coast seconds, buoy cooldown; darkness + continuous light; four flash rates; five
ferry-only keepers; then buoy keepers out of 9 (three signal leads × three reaction speeds), reacting
only versus pre-baiting the buoy. Selected rows:

```
rise  coast cool  | dark+cont flash noBuoy | react | bait
1/6    8.0  25.0 |    0       0      0    |  3/9  |  6/9
1/7    6.0  25.0 |    0       0      0    |  4/9  |  6/9
1/7    8.0  25.0 |    0       0      0    |  6/9  |  9/9    <- chosen
1/7   10.0  25.0 |    0       0      0    |  6/9  |  9/9
1/8    8.0  25.0 |    0       0      3    |  9/9  |  9/9    <- buoy becomes optional
```

Why these values:
- **Danger rise 1/7 per second.** At 1/8, three ferry-only keepers win, so the decoy stops being
  necessary. At 1/6, reactive buoy play wins only 3/9 times, which is harsh for a first-time player.
- **Coast 8 s.** It survives one 5 s diversion with a little margin. At 6 s, reactive play drops to 4/9.
- **Buoy cooldown 25 s.** Most winning runs use one diversion. The cooldown stops a player from
  feeding the predator again and again during the 25–28 s between gates. The test `buoy cooldown
  blocks second diversion` shows that a second warning inside the cooldown is fatal.
- **Signal decay ratio 2.** Any flashing duty below 67% loses ground, so rapid flashing can never
  get a heading across (test `rapid flashing`, 4–40-step periods: 0 acknowledgements).

Every winning bot run needed at least one buoy diversion and about 11–15 s of total light. No policy
that holds one button, leaves the shutter open, stays dark or flashes has won under any tested tuning.

## The recorded winning sequence

`Recordings/winning_run.seareplay` was produced by `Build\SeaProbe.exe --record
Recordings\winning_run.seareplay`. The player is a keeper with a 0.3 s reaction time who signals
about 10 s before each gate. The file lists every input change per step (mostly mouse aim deltas).
Replaying it shows:

| t (s) | event |
|---|---|
| 12.00 | captain acknowledges gate 1 |
| 21.85 | gate 1 passed |
| 39.63 | eye opens, warning on the **ferry** |
| 39.90 | captain acknowledges gate 2 (coast 8 s) |
| 40.48 | shutter closed, lens swung, buoy lit → wake **retargets to the buoy**; shutter closed again |
| 44.63 | predator strikes the buoy; danger 0; ferry had sailed blind 4.7 s (coast left 3.3 s) |
| 49.68 | gate 2 passed |
| 64.80 | captain acknowledges gate 3 |
| 69.65 | buoy resurfaces |
| 74.62 | gate 3 passed |
| 90.00 | **Docked** — fingerprint `43c3794eac75e719` |

The suite verifies it from a fresh run, after a loss and restart, and as part of one lose → restart →
win recording.

## Playtest protocol ("Get the ferry home.")

1. Run `Build\SeaGreybox.exe` (or the Unreal build), click once to grab the mouse, and say only
   *"Get the ferry home."*
2. Note whether, and when, they discover:
   - that holding light makes the lamps acknowledge;
   - that the eye responds to light;
   - the buoy decoy.
3. Note whether they press R and play again after losing. After each attempt, press P to save the run.
4. If anyone wins by holding one button, or the decoy turns out to be unnecessary, retune before adding
   another ship. Start with `DangerRisePerSecond`, `CoastSeconds` and `SignalSeconds`. Then run
   `build.cmd -Test` and `Build\SeaProbe.exe --sweep`.

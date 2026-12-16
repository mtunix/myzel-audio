# Galena: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `REFERENCES.md`
(sources), `HISTORY.md` (full status entries). Each section moved there keeps a stub
heading here.

> Plugin: **Galena** (`Glna`; name screened on the web 2026-12-04, registries by hand by the user, *Open* 1;
> hosts show "Galena Clipper") · Vendor: **Myzel Audio** · Third plugin of the **third lane** (the
> tools), after [Halite](../halite) and [Basalt](../basalt)

A clipper for making things louder. Bring the loudest peaks to 0 dBFS with **Input** (or press
**Learn** and play the loudest part), pull the **Ceiling** down and Galena shaves the peaks off at
exactly that level; leave **Auto Gain** on and it turns the result back up by the Ceiling and the
Input, so the peaks stay where they were and the music gets denser. Four **modes** choose how the corner is
turned, from a hard clip to a wide, rounded knee. A scrolling display shows exactly what is being
cut, and the oversampling is yours to set, separately for playing and for rendering.

The inspiration is the simplicity of elphnt's **CLIP** (a Max for Live device, *References*):
Ceiling, peak-matched Auto Gain, a mode menu and an activity scope. CLIP's five "creative" modes
(Tape, Tube, Valve, Diode, Transistor) are not taken: colour is Umber's job, and a clipper's
promise is its ceiling (Settled 2). The names, look, curves and DSP are our own.

- **The Ceiling is a guarantee.** Before Auto Gain and Output, no sample of the Input-scaled signal
  ever exceeds it, in any mode, at any oversampling factor, with any filter (*Signal flow*, *Gates*).
- **Four memoryless curves, nothing else.** Every mode is a static curve that reaches the
  Ceiling exactly at a finite input. No filters inside the clip, so nothing can ring past it.
- **Simple controls.** Input (with Learn), Ceiling, Mode, Auto Gain, Output, Delta and the
  oversampling settings. No Mix, no stereo modes, no factory presets.

## The lane, applied

Galena follows the tools lane as Halite set it out (`../halite/PLAN.md`, *The third lane: tools*):

- **Name** is a mineral: galena, lead sulphide. Its crystals are cubes, a waveform squared off
  at the ceiling, and the galena crystal with a cat's whisker was the first semiconductor
  diode, the part that clips in hardware (Settled 10).
- **One style, the workbench:** the Navy canvas and the lane palette (Settled 124; no colour of
  Galena's own), one view, free resizing.
- **Measured against the task:** the ceiling, aliasing, passband, clicks and latency are gated
  (*Gates*).
- **When idle:** the lane's rule is bit-identity with the latency-aligned input. Galena's
  default mode, **Soft**, starts rounding 6 dB below the Ceiling, so at the defaults a signal
  above −6 dBFS is already touched on insert (the user's choice, Settled 13). Idle for Galena
  means nothing reaches the active curve's knee after the antialiasing pre-filter (Settled 39);
  then, with oversampling Off, the output is bit-identical to the input, and with oversampling on
  it differs only by the resampling filters' passband (*Gates*, passband). The DC blocker runs in Warm only, so it never breaks
  that in the other modes (Settled 26).

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings |
| Framework | **JUCE 9**, C++20, CMake + CPM, Catch2, from the repository root (`plugins/galena`, `myzel_add_plugin()`, `TYPE Clipper`) |
| Platforms | **Linux first.** Windows and macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone (Settled 11); AU on macOS, as the shared build gives every plugin (Settled 99) |
| Use | **A loudness tool** for mixing and mastering: drum and mix buses, the master, single tracks (Settled 2) |
| DSP approach | **Memoryless curves at the oversampled rate**, antialiased per factor (Off the bare curve; 2× first-order ADAA after an 8-tap pre-filter; 4× and up second-order ADAA after a 5-tap pre-filter; Settled 30), then a sample-rate safety clip at the Ceiling (*Signal flow*) |
| Modes | **Hard, Soft, Smooth, Warm**, default Soft (Settled 3, 13) |
| Ceiling guarantee | **Sample peak** (Settled 5). True peak is 1.1 at the earliest (*Open* 2) |
| Auto Gain | **Peak-matched:** exactly −Ceiling − Input dB on the Input-scaled signal, whatever the mode, so the output's peaks land where the input's were (Settled 4, 108; 17 superseded) |
| Oversampling | **Live** and **Render** factors (Off, 2×, 4×, 8×, 16×, 32×; defaults 4× and 16×), **Filter** Linear phase (default) or Minimum phase (Settled 6) |
| Latency | Constant per Filter choice, the longest factor's, so Live and Render report the same (Settled 18) |
| Stereo | **L/R only**, each channel clipped on its own; no link, no M/S (Settled 8) |
| Channel layouts | Mono → mono, stereo → stereo; no side chain (Settled 11) |
| MIDI | None |
| Mix | **None:** it would let peaks past the Ceiling (Settled 9) |
| Input gain | **Input**, −24 … +24 dB before the clip, set by hand or by **Learn** from the raw input's peak; with Auto Gain off it is the drive (Settled 108–112; 9's "no Input" superseded) |
| Delta | **Yes**, at the same gain as the main output (Settled 9, 15) |
| Presets | The shared preset manager, A/B and undo; **no factory presets**, the list holds Default only (Settled 16) |
| UI | **One view**, the workbench, layout A of the mock canvas (*UI*, Settled 24) |

## Modes

All four are static curves on |x| normalised to the Ceiling c (x' = |x| / c), applied with the
input's sign. Each is unity below its knee start t, a quadratic knee from t to e = 2 − t, and
exactly 1 (the Ceiling) from e up (Settled 14):

  y' = x'                                    for x' ≤ t
  y' = x' − (x' − t)² / (2 (e − t))          for t < x' < e
  y' = 1                                     for x' ≥ e

The knee is C¹: slope 1 at t, slope 0 at e, value 1 at e. Its antiderivative is a cubic per
segment, so ADAA is exact and cheap.

| Mode | Knee start t | Knee end e | A peak at the Ceiling comes out at | Sound |
|---|---|---|---|---|
| **Hard** | 0 dB (t = 1) | 0 dB | the Ceiling | a plain hard clip: clean until it isn't, the most odd harmonics |
| **Soft** (default) | −6.02 dB (t = 0.5) | +3.5 dB (e = 1.5) | −1.16 dB | the corner rounded over the top 6 dB |
| **Smooth** | −12.04 dB (t = 0.25) | +4.9 dB (e = 1.75) | −1.80 dB | thickens early, the gentlest |
| **Warm** | Soft on the positive side, Smooth on the negative | | | asymmetric: even harmonics, both sides still at the Ceiling |

- **Every curve is bounded by the Ceiling**, and so is ADAA's output (an average of curve values
  over an interval at first order, over a simplex at second order), so the guarantee holds through
  the antialiasing. The pre-filters act before the curve and do not touch that bound.
- **Warm makes DC**, removed by the DC blocker before the safety clip, which runs in Warm only (*Signal flow*, Settled 19, 26).
- **Mode switch:** a 20 ms crossfade between the old and the new curve, both bounded, so the
  crossfade is too. Into or out of Warm the DC blocker's output crossfades with its input over the
  same 20 ms, and its state keeps running so it is settled when Warm returns.
- The display never draws the transfer curve: it is not of interest to the user (Settled 24).

## Controls

| Control | Range and behaviour |
|---|---|
| **Input** | −24 … +24 dB, default 0, 0.1 dB steps, linear in dB, before the clip: the signal the Ceiling clips. A small disc knob like Output, its arc bipolar from 0 dB (Settled 108) |
| **Learn** | A button, not a host parameter and not saved: press it and play the loudest part; Galena reads the raw input's sample peak (before Input, the louder channel, the most since the press) and sets Input to put it at 0 dBFS (−peak dB rounded down to 0.1 dB, so the peak lands at 0 dBFS or under it by less than a step; within ±24 dB; a peak under −60 dBFS sets nothing), one gesture and one undo step for the whole Learn, its own, recorded when it ends. Pressed again, or the editor closing, ends it (also a hand on Input, undo or redo, or anything else moving Input); nothing moves by itself afterwards, so renders match playback (Settled 108, 112, 115, 118, 119) |
| **Ceiling** (the large knob) | 0 … −24 dB, default 0, 0.1 dB steps. Also the dashed line in the scope, draggable |
| **Mode** | Hard, Soft (default), Smooth, Warm (*Modes*). A segmented well in the control bar |
| **Auto Gain** | On (default) or off. On: −Ceiling − Input dB after the clip, so Ceiling −6 at Input 0 is +6 dB of gain, at Input +10 −4 dB: the output peaks where the input did, Bypass compares at the same peak. Off: the clipped signal at the Input's gain. The read-out under the button shows the amount (Settled 108) |
| **Output** | −24 … +24 dB, default 0, after Auto Gain |
| **Delta** | Off (default) or on: what the clip removes, at the main output's gain (*Signal flow*). Not stored in presets, not undoable |
| **Live** | Off, 2×, 4× (default), 8×, 16×, 32×: the factor while playing |
| **Render** | Off, 2×, 4×, 8×, 16× (default), 32×: the factor when the host renders offline |
| **Filter** | Linear phase (default), Minimum phase: the resampling filters; changes the latency |
| **Bypass** | Latency-aligned, crossfaded |

### Parameter IDs

Frozen in M0 (until 1.0 a rename or a choice shift is allowed, noted here; CLAUDE.md):
`input`, `ceiling`, `mode`, `autoGain`, `output`, `delta`, `bypass`, in the host's order (`input`
added on 2026-12-11, before the first release, first in the order: Settled 109).

- `mode`: Hard, Soft, Smooth, Warm, in that order (Soft index 1, the default).
- `input`, `ceiling` and `output` are linear in dB with 0.1 dB steps; `autoGain` (default on),
  `delta`, `bypass` are bools.
- Every parameter has version hint 1 (`input` too: Settled 109). The state's root tag is
  `GalenaState`, a preset's `GalenaPreset`. A session or preset saved before `input` existed loads
  with Input at 0 dB.
- Host names: Input, Ceiling, Mode, Auto Gain, Output, Delta, Bypass. A read-out never shows 0.0 dB
  for a value that is not exactly 0.

**Not host parameters (state tree):** `osLive`, `osRender` (factor indices 0–5), `osFilter`
(0 = Linear, 1 = Minimum). Not automatable: a factor switch mid-playback is a crossfade, not a
modulation, and the Filter changes the latency. Saved with the session and in user presets
(Settled 28).

## Signal flow

```
in ─┬──────────────────────────── delay (latency) ─────────────────────────────────────────┬─ bypass dry
    │                                                                                       │
    └─ ↑OS ─ curve (mode, c' = Ceiling / Input; ADAA) ─ ↓OS ─ DC block ─ safety clip at c' ─ 1/Ceiling (Auto Gain) or Input ─ Output ─ Delta? ─ Bypass xfade ─ out
              └─ x − f(x) (oversampled) ─ ↓OS ─┘   (+ what the safety clip removes)
```

- **Input folds into the Ceiling** (Settled 108): clipping g·x at c is g times clipping x at c / g,
  so the curve, its antialiasing, the safety clip and Delta run on the raw input against one
  effective Ceiling **c' = c / g** (g the Input's gain), +24 … −48 dB; after the safety clip the
  gain is 1/c with Auto Gain on (−Ceiling − Input dB on the Input-scaled signal) and g with it off,
  then Output. At Input 0 dB, c' is c and the gain off is exactly 1: bit for bit the chain before
  Input (the goldens and identity tests pass unchanged). The scope's feed carries the Input-scaled
  signal and c (Settled 111).
- **The curve runs at the oversampled rate**, antialiased per factor (Settled 30;
  `src/dsp/clip/NOTES.md`, *The recommended scheme*): Off the bare curve (bit-identical at idle);
  2× first-order ADAA after the 8-tap pre-filter C8; 4× and up second-order ADAA after the 5-tap
  C5 (Basalt's). Cost, accepted: at 2× and 4× the pre-filter lifts high frequencies before the
  curve, so Hard clips them below the Ceiling, by up to 2.41 dB (2×) and 1.53 dB (4×) at 20 kHz at
  44.1 kHz, under 0.4 dB from 8×.
- **The safety clip** is a hard clip at the Ceiling at the host rate, after ↓OS and the DC
  blocker (Settled 5). The resampling filters ring past the Ceiling: measured up to +2.3 dB on
  sines and +4.5 dB on white noise with Linear, about twice that with Minimum (+4.6 / +9.0 dB);
  bounded by the decimator's L1 norm (NOTES, *Overshoot after down-sampling*). Clipping that off
  at the host rate **brings back aliasing**: Hard at +12 dB measures −20.7 dBc (Linear) and
  −17.4 dBc (Minimum) at every factor from 2×, against −80 dBc (4×) and −114 dBc (16×) before it;
  a 1 kHz sine −56 against −117 dBc. Kept as the user decided (Settled 29); aliasing is gated
  before the safety clip and reported after it. A two-pass re-clip was measured in M1 and dropped:
  6–7 dB less aliasing (Linear), 1–1.5 dB (Minimum), at twice the latency and over the CPU budget
  (Settled 41).
- **DC blocker:** first order at 5 Hz, after ↓OS and before the safety clip (Settled 19), **Warm
  only** (Settled 26): the other modes are symmetric and make no DC, and a 5 Hz high-pass would
  cost them the idle identity (−0.26 dB and 14° at 20 Hz). The high-pass tilts the flat tops of
  clipped bass, so Warm reaches up to +2.76 dB past the Ceiling on steady low-frequency material
  before the safety clip, which then hard-clips that bass (up to 0.37c removed); measured in M1, up
  to +3.45 dB and 0.49c (−6.23 dB re c) at the start of a 20 Hz sweep from silence, where the
  blocker starts from rest. Accepted, Warm being the coloured mode (Settled 37).
- **Auto Gain** is exactly −Ceiling − Input dB on the Input-scaled signal (1/c on the clipped raw
  signal), applied after the safety clip; off, the gain there is Input's g; Output after it. All
  smoothed (20 ms); Auto Gain on/off crossfades the gain between g and 1/c (Settled 67).
- **Delta** is L − y in the oversampled domain, L being the scheme's own linear part (the
  pre-filtered, ADAA-averaged input) and y the curve's output, so with nothing over the knee it is
  exactly 0. It goes through its own down-sampler (a second resampler instance with its own state,
  run down only), a second DC blocker in Warm, plus what the safety clip removed, then Auto Gain and
  Output: switching Delta compares like with like (Settled 15, 36).
- **Oversampling engines:** half-band cascades with every stage specified by Galena (Settled 32,
  121; NOTES, *The recommended oversampler*, *Linear's own stages*): Linear = Galena's own
  equiripple FIRs at the lengths of JUCE's design, first stage transition 0.045 (159 taps, −116.1
  dB), inner stages 0.25 (31 taps, −136.5 dB); Minimum = JUCE `dsp::Oversampling<float>` with its
  IIR stages added by hand, not its constructor, first stage 0.045 at −110 dB. One pre-allocated
  engine per factor and filter; a Live/Render or factor change crossfades between engines (20 ms),
  no allocation, no clicks (Umber's pattern, `../umber/src/dsp/chain/SaturatorChain.h`). Offline
  render is the host's `isNonRealtime()`.
- **Oversampled rate cap:** 32× at 48 kHz is 1.536 MHz. The factor is capped so the oversampled
  rate stays at or under 1.6 MHz (32× to 48 kHz, 16× to 96 kHz, 8× at 192 kHz); the menus show
  the factor in effect (Settled 27).
- **Ceiling automation** moves the curve's scale per sample through a 20 ms multiplicative smoother
  at the host rate, never past the value asked for, then a 1 ms average (Settled 71, 76). **Input**
  glides the same way on its own; c' is the quotient of the two, so g · c' stays the Ceiling through a
  move (Settled 110). The smoothed values are **delayed with the audio**: c' to the curve by the up-path
  and to the safety clip by the engine's delay, c and g to the gain after it (Auto Gain, Delta's gain)
  by the same delay (Settled 38).
  Unaligned, the safety clip removes 7 dB more on a sweep and Auto Gain overshoots its peak-matched
  reference by up to +2.35 dB (Linear).

## Latency

Constant per Filter choice at a given host rate (Settled 33): the longest effective factor's
delay rounded up, every engine padded to it in whole oversampled samples, so Live and Render (and
a factor change) never change what the host sees.

| Filter | 44.1 / 48 kHz | 88.2 / 96 kHz | 176.4 / 192 kHz |
|---|---|---|---|
| **Linear phase** | 94 samples (1.958 ms at 48 kHz) | 93 | 91 |
| **Minimum phase** | 7 | 7 | 7 |

Measured at all six rates by the latency gate (M1): the reported figure, Off's impulse exactly at T,
every factor's delay at 100 Hz (Linear T within 10⁻³, Minimum 6.938–7.087). The Linear cascades' own
delays are not integers (79, 86.5, 90.25, 92.125, 93.0625 host samples for 2× … 32×); the pads in oversampled samples make every engine exactly T (Linear) or within 0.087
samples at 100 Hz (Minimum). The Bypass dry path is an integer delay of T. Changing Filter reports
a new latency and fades out, switches and fades in (10 ms each way), as Halite. The header shows
the latency (2.0 ms at the defaults, 48 kHz).

## UI: the workbench

Layout **A · Scope** of the mock canvas (approved 2026-12-04, Settled 24), with the curve inset removed. Built on the workbench kit in
`common/ui/workbench/` (*Shared infrastructure*).

| Area | Contents |
|---|---|
| **Header** | as Halite: wordmark and cube in the accent, preset field with previous/next, A/B, undo, redo, Bypass, ⚙ (theme, window size, help) |
| **Display toolbar** | left: Scope and its window (1–10 s, default 3 s); right: Oversampling: Live, Render, Filter as drop-down fields, then the latency read-out (2.0 ms at the defaults; the mock's 1.3 ms was a placeholder) |
| **Scope** (most of the window) | The input scrolling right to left, mirrored about the centre line (positive peaks up, negative down), on a linear amplitude scale with dB labels (0, −6, −12). The kept signal in the two Navy tones (peak and RMS core); **what the clip removes in the accent**. The Ceiling as a dashed accent line at ±Ceiling with a value chip, draggable (either line). 0 dBFS lines in `zeroLine` |
| **Meters** (right strip) | **Clip:** the reduction in dB hanging from the top in the accent, peak-held, with its read-out. **Out:** L and R output peak and RMS, with the peak read-out |
| **Control bar** | In the signal's order: Input (small disc, bipolar) with Learn (latched button) beside it, Ceiling (large disc), Mode (segmented well: Hard, Soft, Smooth, Warm), Auto Gain (lamp button, the gain read-out under it, −Ceiling − Input dB), Output (small disc, bipolar), Delta (button, "hear what's clipped") (Settled 114, 116) |

- **Accent:** the lane's amber (Settled 124, superseding the cyan of 25 and 82; common/DESIGN.md,
  *Workbench*, *Lane palette*). Light splits it: the fill for areas, the ink for marks and accent text.
  Caution coral stays only for Bypass.
- **No status line** in layout A; help is a card beside the control after a moment's hover or focus
  (Settled 84).
- **Free resizing, reflow, window sizes, themes (Dark, Light, System), settings:** the kit's rules
  (`../../common/DESIGN.md`, *Workbench*; layout and reflow as Halite's, `../halite/src/ui/DESIGN.md`,
  *Layout*). Default size 920 × 560, minimum 760 × 420 (Settled 83, 114).
- **Keyboard and accessibility:** every control reachable by Tab in control-bar order (Input, Learn, Ceiling,
  Mode, Auto Gain, Output, Delta); the Ceiling
  line in the scope is the same parameter as the knob (one accessible control; Settled 86).
- As built: `src/ui/DESIGN.md` (tokens, layout, parts, interaction, UI state keys, rendering, the snapshot
  tool); decisions Settled 81–97.

## Presets

No factory presets (Settled 16). The shared preset manager (`common/plugin/`) with user presets,
A/B and undo; the factory list holds **Default** only. A user preset stores the parameters and the
oversampling state (Settled 28); Delta and Bypass are not stored.

## Shared infrastructure

- **`common/plugin/`:** presets, A/B, undo, session, as-is.
- **The workbench kit:** Basalt's plan moves it from `plugins/halite/src/ui/` to
  `common/ui/workbench/` (Basalt M4a). **Whichever of Basalt and Galena reaches its editor first
  does the move** (Settled 21), under Basalt's rules: a `tools/ui_diff.py halite` baseline before,
  no pixel difference after, Halite's goldens and self-test green, every plugin's `DESIGN.md` read
  first, `common/DESIGN.md` gains *Workbench*. **Done by Galena M2, step 1, 2026-12-10** (*Milestones*,
  Settled 42–52).
- **Oversampling:** JUCE's `dsp::Oversampling` with hand-specified stages for Minimum (Settled 32),
  Galena's own half-band FIRs for Linear (Settled 121), inside `plugins/galena`. No `common/dsp` change: the shared cascades measured −92.5 … −104 dB rejection
  at 1.6× the CPU at 4×.
- **From Halite and Basalt:** `DisplayFeed`'s pattern (FIFOs from the audio thread to the scope),
  the meter strip, the measure tool's structure, copied and adapted.

## Performance budget

At 48 kHz, stereo, one core, Delta off, Linear, Warm (Settled 40, tightened in M1 by Settled 68, the
automated Ceiling added by Settled 80): **Live 4× ≤ 1.3 %**, **16× ≤ 3.7 %** with the Ceiling still;
**≤ 1.5 %** and **≤ 4.0 %** with the Ceiling automated (a new target every block, the worst case: every
oversampled sample then reads its own c); 32× is reported, not gated (a render setting). M0's study code
measured 1.36 / 4.42 / 8.60 % (Linear, Warm, 4× / 16× / 32×) and 0.94 / 3.29 / 6.26 % (Minimum), which set
the first budget of 1.5 / 4.5 %; M1's product code measures 1.07–1.17 % (4×) and 2.93–3.32 % (16×) with
the Ceiling still and 1.26–1.33 % / 3.53–3.61 % with it automated, at load average 3–5 (`GalenaMeasure
perf`, `GalenaTests "[.perf]"`), and each budget is its worst figure plus about 10 %. Delta on adds its own decimator, reported, not gated (NOTES *As built (M1)*'s
product table: 1.50 % at 4×, 4.44 % at 16× in all, against 1.15 / 3.19 % with Delta off, Linear Warm). An engine crossfade (two engines, warming up or crossfading) ≤ 2× the 16×
figure, timed over the blocks that run two engines. The editor follows the workbench budget: 5 % of a
core at 200 % (Halite Settled 117). A `[.perf]` test reports every case.

## Measurement and quality gates

`GalenaMeasure` (as `BasaltMeasure`) gates through the processor at 44.1, 48 and 96 kHz, both
filters, every factor.

| Gate | Pass |
|---|---|
| **Ceiling** | No sample before Auto Gain and Output above the Ceiling on the Input-scaled signal, read on the raw input against c' = c / g (compared as the same float the DSP uses), for every mode × factor × filter × rate, on sine sweeps 20 Hz – 20 kHz at +6, +12, +24 dB over the Ceiling, square and impulse trains, full-scale noise, the corpus, with the Ceiling automated across its range, Input across its range, and both 0.125 s apart; and that c' tied to the parameters: static as the same float, automated within the steps asked for (Settled 76, 77, 113). Zero exceptions |
| **Safety clip residue** | What the safety clip removes (peak and RMS), reported per mode, factor and filter; its peak gated at the bound 20·log₁₀(Σ\|h\| − 1) re Ceiling of that factor's decimator (Linear −0.56 … +1.63 dB, Minimum +9.14 … +9.42 dB); in Warm the bound of decimator and DC blocker in series (Linear up to +6.80, Minimum up to +11.78 dB at 48 kHz) (Settled 34; NOTES, *Gates*) |
| **Aliasing** | Non-harmonic content of 1–15 kHz sines 12 dB over the Ceiling, **before the safety clip**, per mode, every rate and filter, each mode's worst plus 3 dB (Settled 35); Hard: Off −6, 2× −26, 4× −67, 8× −95, 16× −114, 32× −114 dBc (16× and 32× from the product's resampler, Settled 72, 121); the other modes in NOTES, *Aliasing*. After the safety clip: reported |
| **Passband / idle** | Nothing over the knee after the pre-filter (Settled 39), Hard, Soft or Smooth: Off is bit-identical to the latency-aligned input; with oversampling, within ±0.01 dB to 20 kHz (Linear) and the phase within the filter's spec (Minimum) |
| **Auto Gain** | Exactly −Ceiling − Input dB on the Input-scaled signal (0 dB with it off), to float precision, over both ranges in 0.1 dB steps and a grid of both; during Ceiling steps, alone or with Input steps, the output before Output stays at or under the input's 0 dBFS peak; with Auto Gain off and Input stepping over its range, at or under the Ceiling (Settled 38, 113) |
| **Delta** | Output + Delta (both at the same gain) equals the down-sampled linear part L (DC-blocked in Warm) within −100 dB (M0 measured −133.6 dB), also at Input +7.5 dB with Auto Gain off; Delta exactly 0 with nothing over the knee |
| **Clicks** | Ceiling sweeps, Input sweeps (Auto Gain off and on), mode switches, factor and Live/Render switches, Filter change, Bypass: no step above −60 dB relative to the programme (Basalt's click method, read against steady renders: Settled 69; the sweep rows check that the curve, the safety clip and the gain after it read c' alike). The Ceiling's and Input's own glides (Settled 77, 113): a gain ride under every knee by Basalt's absolute crest (−60 dB); c' reaches 99 % of a step in 15–25 ms, never turns back, and its third difference of ln c' stays within twice the 20 ms ramp bent over 1 ms. A factor crossfade's dip near 20 kHz reported |
| **Latency** | The reported figure equals the measured delay for every factor of a filter; Live and Render identical |
| **Determinism** | Golden renders of the committed excerpts per mode, at 4× and 16×; re-recorded only for an intended sound change |
| **Perf** | *Performance budget* |

**Test material:** openly licensed recordings only, as Halite and Basalt: a few committed excerpts
(drums, bass, a full mix, a vocal) for CI, the larger corpus local.

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold + research** | `plugins/galena` via `myzel_add_plugin()` with `GENERIC_EDITOR`; frozen parameters; the oversampling state; Catch2; pluginval on VST3 and LV2; root CMake, CI matrices and `CLAUDE.md` entries; plugin metadata checked in the built artefacts. **`src/dsp/clip/NOTES.md`:** the four curves and their ADAA, the oversampler choice (JUCE against `common/dsp`) with its latency per factor and filter, the safety clip's overshoot bound, the DC blocker, the aliasing study that sets the gate's limits. Survey of open-source clippers for the release text. **Name screen** in the registries by hand (*Name screening*) |
| **M1: DSP + gates** | The chain end to end to `src/dsp/clip/NOTES.md`: curves, the per-factor antialiasing, every factor and filter, engines and crossfades, Live/Render, safety clip, DC block, Auto Gain, Output, Delta, Bypass, latency, meters' feed. The two-pass re-clip study (Settled 41). `GalenaMeasure` with every gate (NOTES, *Gates*); goldens; perf; a listening kit |
| **M2: UI** | The kit move first if Basalt has not done it (*Shared infrastructure*). Then layout A on the kit: header, display toolbar with oversampling, scope with the draggable Ceiling, meter strip, control bar; reflow; both themes; the Light accent ink; `src/ui/DESIGN.md`; snapshot tool and self-test; screenshots; editor perf |
| **M3: Ship v1.0** | Manual, release notes, README, Linux tarball, `installer/plugins.tsv`, clap-validator, CI on three platforms, a DAW run, the listening pass, release (pushing and tagging left to the user) |

**Galena ships in the Myzel Audio 0.3.0 download, with Calcite** (the user, 2026-12-10). 0.3.0 is
prepared on `dev` (a0837b6) and waits for M1 to M3; M3 adds Galena with `docs/RELEASING.md`, *A plugin
released for the first time*: its line in `installer/plugins.tsv`, then `tools/release.py check` names
every list still missing it, the `## 0.3.0` changelog section's first line included.

Each milestone ends with its gates measured and a status line here. The build runs milestone by
milestone by workflow (implement → independent reviews → fix → gate) when the user starts it
(Settled 20).

Where each step stands, one line each; the full entries, with every measured number, are in HISTORY.md (*Milestones*).

- **F1 grows the help card into its manual section (#74), 2026-12-16: built, awaiting the maintainer's look at the cards.**
- **Released in Myzel Audio 0.3.0, 2026-12-14**
- **CI on Windows and macOS (#54), 2026-12-11.**
- **Final stages against the safety clip (#52), 2026-12-11**
- **Final-stage candidates for listening (#55), 2026-12-11**
- **The oversampling filter's floor (#47), 2026-12-11**
- **Input, Auto Gain and Learn, the docs and the final checks, 2026-12-11**
- **Input, Auto Gain and Learn, review fixes, 2026-12-11**
- **Input, Auto Gain and Learn, the editor, 2026-12-11**
- **Input, Auto Gain and Learn, the DSP, 2026-12-11**
- **M3 final gate passed 2026-12-11**
- **M3 reviews (docs, release) fixed 2026-12-11:**
- **M3, part 2 (Galena in the 0.3.0 release) done 2026-12-11:**
- **M3, part 1 (Galena's docs and checks) done 2026-12-11:**
- **M2 done 2026-12-11**
- **M1 done 2026-12-11**
- **M1, the gates, built 2026-12-11:**
- **M1, the chain, built 2026-12-10**
- **M2, step 1 (the kit move) done 2026-12-10:**
- **M0 done 2026-12-05:**

## Plugin metadata

- **Code:** `Glna` (unused: Crln, Mlby, Umbr, Vrdn, Hlte, Bslt, Inkc, Ochr, and Agate's); frozen
  with the name at v1.0 at the latest.
- **Host name:** "Galena Clipper" (`TYPE Clipper`, as Umber's `TYPE Saturator`, issue #13).
- **VST3:** `Fx|Dynamics`.
- **CLAP:** `audio-effect`, `limiter`, `mono`, `stereo` (to check against the CLAP headers in M0;
  `distortion` is the alternative).
- **LV2:** `lv2:LimiterPlugin`, a subclass of `lv2:DynamicsPlugin` (to check in `lv2core.ttl`
  in M0).
- **Buses:** `Input` and `Output`, mono or stereo, the same on both.
- **Version:** 0.1.0 for the first release.

### Name screening (2026-12-04, web only)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).

## References

Moved to `REFERENCES.md`.

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. **The name.** Registry search by hand (USPTO TSDR, EUIPO, DPMA, WIPO) before `Glna` freezes;
   the user's (`LEGAL.md`, *Galena*). Fallback: Pyrite, unchecked.
2. **True peak** (BS.1770 Annex 2 inter-sample peaks under the Ceiling): 1.1 at the earliest, if
   asked for. #52: if #48 takes the true-peak look-ahead limiter, it holds the BS.1770 true peak as
   measured, and #51 is left with the control and the gate; a margin would leave #51 its own stage.
3. **The oversampling state and the APVTS lock**: closed in M2 by Settled 81 (a published copy of the
   tree for the host's save, the parameters and the oversampling state from their atomics).

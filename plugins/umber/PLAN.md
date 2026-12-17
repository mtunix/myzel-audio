# Umber — Project Plan

> Plugin: **Umber** · Vendor: **Myzel Audio** · Hosts list it as "Umber Saturator" (`TYPE Saturator`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Umber".

An open-source, analog-modelled saturation plugin with five circuit-level models,
a single-screen hardware-style UI, and commercial-grade polish. Inspired by the
*category* of Decapitator-style saturators — the look, names, artwork and models
are our own.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3** (JUCE's open-source licence; our code is AGPLv3 too) |
| Framework | **JUCE 9** (9.0.5), C++20, CMake, dependencies via CPM |
| Platforms | **Linux first.** Windows/macOS kept buildable: no platform-specific APIs, CI matrix added in M5 |
| Formats | VST3, CLAP (`clap-juce-extensions`), LV2, Standalone. AU later with macOS |
| DSP approach | **Circuit-level models**: wave digital filters or the equivalent nodal DK state-space method (per model, see each `NOTES.md`), sound over CPU, with quality modes to keep performance sane |
| UI | **Fully procedural vector rendering.** No bitmaps, crisp at any scale |
| M/S stereo (#14, 2026-12-03) | A fourth Stereo choice, **M/S**, appended (index 3) so stored sessions and presets keep L/R, Mid and Side. Mid through one circuit at Drive, Side through another at Drive + **Side Drive** (`sideDrive`, −12 … +12 dB, version hint 3). Slam, Bias, Emphasis and the rest act on both. Auto compensates each path for its own drive: the tables run to the side path's top, Drive 10 + Slam + 12 dB = +68 dB, those columns measured through the side path; below −6 dB the first segment extends. UI (mock-up B2, chosen by the maintainer): in M/S the panel's centre shows MID (Drive) and SIDE (Side Drive, the offset in dB) as two equal Ø112 knobs under a DRIVE heading, crossfading 180 ms from the single Drive knob; the studio head splits into MID and SIDE; outside M/S both views are as before #14 and Side Drive is hidden. Caveats, accepted: host automation stores Stereo normalised and JUCE snaps it to the 4 choices, so a Stereo lane recorded before M/S plays one position later (Mid, 0.5, as Side; Side, 1.0, as M/S; L/R unchanged) and needs re-recording (MANUAL says so); sessions and presets store the index and are unaffected. An older build reading a v3 preset or session clamps Stereo 3 to Side and drops Side Drive. A session without `sideDrive` (or any parameter added since it was saved) loads it at its default, as presets do |
| Class A Newton cap (#22, 2026-12-08) | 32 iterations for Class A alone; the shared `DkSolver` default stays 16. At 16, rare hot samples stopped short with errors up to −23 dB peak on squares at +56 dB and −5 dB on noise at +68 dB. At 32 none stops, the render is bit-identical to an uncapped one, and the CPU cost is unchanged (0.998–1.006×). Class A's golden was re-recorded (−176 dB change). Figures in classa/NOTES.md, *Newton cap* |

## Controls

| Control | Behaviour |
|---|---|
| Drive | 0–10, tapered: −6 dB … +36 dB into the circuit |
| Model | 5 illuminated buttons |
| Slam | +20 dB extra drive, LED key |
| Tone | Tilt EQ dark ↔ bright, pivot ~800 Hz |
| Low Cut | 12 dB/oct, pre-saturation, Off–500 Hz |
| Weight | Resonant bump at the Low Cut frequency |
| High Cut | 12 dB/oct, post-saturation, 2 kHz–Off |
| Auto | Output compensation (calibrated per model, drive, Bias and Emphasis) |
| Mix | 0–100 %, latency-aligned dry path |
| Output | ±24 dB |
| Bias | Operating point of the circuit, cold ↔ hot (a real bias supply or trim in each model) |
| Emphasis | Pre-tilt into the circuit, exact inverse after it: ±6 dB per side around 1 kHz |
| Stereo | L/R, Mid only, Side only, or M/S: Mid and Side each through their own circuit (M/S inside the oversampled domain) |
| Side Drive | −12 … +12 dB offset from Drive for the Side circuit in M/S (SIDE beside MID); hidden in the other modes |
| Delta | Monitor only what the circuit adds (wet − dry); not stored in presets, not undoable |
| Meter | Needle meter: drive amount / output level |

Header bar: preset browser, bypass, A/B, undo/redo, quality mode, scale.

## Signal flow

```
in ─► ↑OS ─► M/S encode ─► Low Cut (+Weight) ─► Drive/Slam ─► Pre-emphasis ─► Model circuit (Bias)
   ─► De-emphasis ─► DC block ─► High Cut ─► Tone ─► Auto gain ─► Mix/Delta (vs dry)
   ─► M/S decode ─► ↓OS ─► Output ─► Bypass ─► out
```

- Oversampling: polyphase IIR (minimum phase, low latency) by default, linear-phase FIR optional.
- Model switch: ~20 ms crossfade between the old and new circuit (both run during the fade).
- Dry/wet mix happens *inside* the oversampled domain: dry and wet share the identical resampling
  filters, so blending never comb-filters.
- One pre-allocated engine per oversampling factor; quality changes and offline render crossfade
  between engines (no allocation, no clicks). Reported latency is constant across all factors.
- Auto gain uses per-model tables over drive × Bias × Emphasis (38 × 5 × 5, interpolated):
  drive −6 … +68 dB in 2 dB steps, generated by `tools/calibrate` (K-weighted loudness of
  -18 dBFS RMS pink noise through the real chain). L/R, Mid and Side read up to +56 dB (Drive 10
  + Slam). In M/S the side path looks up its own drive (Drive + Side Drive, −18 … +68 dB): the six
  columns above +56 dB, which only it reaches, are measured through it (Drive 10 + Slam and Side
  Drive, the noise as Side, Mid silent); below −6 dB the first segment extends (the circuits are
  linear there).
- M/S: the encode is the one Mid and Side use (M = (L+R)/2, S = (L−R)/2); at Side Drive 0 the
  result equals L/R applied to the encoded signal, up to float rounding (−128 … −137 dB). Desk
  with Slam is chaotic: float-rounding changes of its input (1–4 ulp) move its output by about
  −27 dB, and M/S against L/R differs by −28 dB at the same level (desk/NOTES.md); its test
  allows the worst of six such nudges + 6 dB and checks the level within 0.1 dB.
- What "L/R in the M/S domain" means for the user: centred material sounds as in L/R at Side
  Drive 0; panned and wide material is driven less hard (hard left reaches each circuit at half
  level, about 6 dB colder).
- All parameters smoothed. Latency is reported to the host.

## The five models (circuit-level)

Each model is a real circuit topology, solved per sample at the oversampled rate.

| # | Model | Circuit | Method |
|---|---|---|---|
| 1 | **Reel**: tape record amp + tape | Tube record amp → record EQ → magnetic hysteresis → playback EQ, head bump | Jiles–Atherton hysteresis (RK2/RK4 or NR solver), WDF EQ networks |
| 2 | **Desk**: transformer console line amp | Op-amp/discrete gain stage → input/output transformers | WDF transformer with nonlinear core (JA hysteresis or a cheaper nonlinear inductor), LF saturates first |
| 3 | **Class A**: single-ended discrete stage | Class-A BJT gain stage, output transformer | WDF with Ebers–Moll BJT at an R-type root, NR solver; bias drift from the envelope |
| 4 | **Valve**: triode preamp | 12AX7-style common-cathode stage, cathode bypass cap, coupling cap, grid-conduction bias shift | WDF + Koren triode model at R-type root, NR solver |
| 5 | **Fuzz**: overdriven pentode / two-stage clipper | Pentode power stage pushed into cutoff/saturation, or a two-transistor fuzz | WDF + nonlinear root, NR solver |

**WDF tooling:** `chowdsp_wdf` (BSD-3) for adaptors and R-type roots. Prior art worth studying:
ChowTapeModel (GPLv3, compatible with AGPLv3) for hysteresis, plus the published WDF triode and BJT papers
(Werner, Bernardini, Dunkel et al.).

### Performance strategy (sound first, within reason)

- **Quality modes:** *Eco* (2×), *Standard* (4×, default), *High* (8×), *Render* (16×, used automatically for offline bounce when enabled).
- NR solvers: warm-start from the previous sample, capped iterations, analytic Jacobians.
- Optional precomputed lookup tables for the nonlinear root solutions (bilinear interpolated); compare against the full NR solve in tests.
- SIMD: process stereo as a `float` pair (xsimd / `juce::dsp::SIMDRegister`).
- Budget: Standard mode ≤ 5 % of one core per stereo instance at 48 kHz; Eco ≤ 2 %.

## UI: procedural hardware look

All drawing is done in code, so there's no need for art skills or bitmap pipelines.

- **Consistent fake lighting:** one light source at the top-left. Every element (panel, knob, bezel, button) gets the same highlight and shadow rules.
- **Panel:** painted-metal colour with procedural noise grain (generated once per size and cached), soft vignette, engraved silkscreen labels (1 px light/dark offset), drawn screws.
- **Knobs:** layered radial gradients (skirt, cap, specular highlight), knurling as rotated line patterns, pointer line, contact shadow via `melatonin_blur`. Rendered into cached images on resize, so painting stays cheap.
- **Model buttons:** console keys with a thin amber LED bar, fading in and out over ~80 ms.
- **Meter:** drawn needle meter with a curved scale and glass reflection gradient. VU ballistics: ~300 ms integration with slight overshoot.
- **Typography:** one bundled open-licence font (e.g. Inter or a condensed DIN-like OFL font).
- **Interaction:** drag (vertical), Shift-drag for fine, double-click to reset, Alt-click for text entry, wheel, value tooltip while dragging, hover highlight.
- **Scaling:** 75–200 % with a fixed aspect ratio, persisted per user.
- **Theme tokens:** all colours and dimensions in one `Theme` struct so the whole look can be iterated quickly.

## Measured status (2026-11-10)

| At Standard (4x), 48 kHz stereo | Reel | Desk | Class A | Valve | Fuzz |
|---|---|---|---|---|---|
| CPU, % of one core | 4.9 | 3.5 | 4.5 | 2.7 | 4.4 |
| Worst alias, 7 kHz tone, Drive 5 (dBc) | -69 | -74 | -75 | -109 | -76 |
| Auto gain loudness error, Drive 0 to 10 + Slam | ±0.2 dB | ±0.6 dB | ±0.7 dB | ±0.4 dB | ±0.5 dB |

- Every model is inside the 5 % budget: the CPU pass took Desk from 5.9 to 3.5 % and Fuzz
  from 7.0 to 4.4 % (Valve 3.0 to 2.7 % through the shared tube code) with no audible change
  (see desk/ and fuzz/NOTES.md). Class A's emitter follower cuts off within ~0.3 µs, a real
  bend whose harmonics folded back at -53 dBc; it now re-solves sample periods with a
  switching event in sub-steps and plays period averages (integrate-and-dump): -75 dBc at
  Standard, -56 at 2x (was -39), for 4.2 -> 4.5 % CPU (see classa/NOTES.md, "Aliasing").
- At extreme drive the circuits produce near-square waves; aliasing then improves only
  ~6-13 dB per oversampling doubling. The 16x render mode is the remedy for bounces.

### M/S against L/R (2026-12-03)

`UmberTests "M/S against L/R performance report"`: 48 kHz stereo, 220/330 Hz tones, Drive 7,
M/S with Side Drive +6 dB; L/R and M/S interleaved, median of 5 each; machine shared with other
builds (24 threads, load average 2.6–4.0 during the runs). Two runs:

| % of one core | Reel | Desk | Class A | Valve | Fuzz |
|---|---|---|---|---|---|
| High (8x), L/R → M/S | 9.8 → 9.8 | 6.9 → 6.9 | 7.8 → 8.0 | 5.2 → 5.3 | 7.9 → 8.0 |
| Render (16x), L/R → M/S | 19.7 → 19.5 | 13.9 → 13.9 | 14.4 → 15.2 | 10.2 → 10.3 | 14.6 → 14.8 |
| M/S / L/R at 16x | 0.99 | 1.00 | 1.05–1.07 | 1.01 | 1.02 |

M/S costs what L/R costs (two circuits either way; the encode, decode and side ramps are noise).
Class A's few percent come from the hotter side: more switching events to sub-step.

Auto gain in M/S, the calibration noise as both Mid and Side (L = M + S, R = M − S), Drive 0 … 10
+ Slam × Side Drive −12 … +12, Bias/Emphasis corners at Drive 6 and Side Drive ±12, and the four
Bias/Emphasis corners at Drive 10 + Slam × Side Drive −12, 0, +6, +12 (`[autogain][ms]`, limit
±0.7 everywhere):

| worst loudness change, dB | Reel | Desk | Class A | Valve | Fuzz |
|---|---|---|---|---|---|
| grid and Drive 6 corners | 0.14 | 0.21 | 0.14 | 0.11 | 0.20 |
| Drive 10 + Slam corners | 0.23 | 0.26 | 0.20 | 0.17 | 0.32 |
| of those, Side Drive +6 and +12 (side path above +56 dB) | 0.20 | 0.21 | 0.14 | 0.17 | 0.32 |

The worst corners sit at Side Drive −12 (inside the L/R range) except Fuzz's, Bias −1, Emphasis
−1, Side Drive +12: 0.38 dB of margin, the least of any model. Above +56 dB the tables hold six
calibrated columns (58 … 68 dB) per row, measured through the side path; `UmberCalibrate
--check-side` measures 44 … 56 dB through both paths, and they agree within 0.0001 dB for every
model. Regenerating the whole file reproduces every column up to +56 dB to the digit, and L/R,
Mid and Side lookups are bit-identical to the 32-point table (`[autogain]`, and a sweep of
1.4 × 10⁸ lookups against the previous build).

## Quality gates

- Aliasing: −1 dBFS sweep to 20 kHz at 44.1 kHz with maximum drive. Alias floor below −90 dB in Standard mode.
- No clicks or zipper noise under fast automation of any parameter, including model switches.
- Sample rates 44.1–192 kHz, block sizes 1–4096 and variable, mono and stereo.
- State round-trip, bit-identical offline renders, pluginval passes at strictness 10.
- Golden-file regression tests per model, so DSP refactors can't change the sound silently.
- Solver tests: NR convergence across the full drive range, with no NaN/Inf and a bounded output even when fed 0 dBFS square waves at +68 dB of drive: Drive 10 + Slam is +56 dB, and in M/S the side path adds Side Drive's +12 dB (every model's conformance suite, `"[conformance]"`; Valve's and Fuzz's Newton budgets, Class A's solver test). Class A's Newton needs up to 28 iterations on rare hot samples, so it has its own cap of 32: no sample stops short, and the render is bit-identical to an uncapped one at 88.2, 192 and 768 kHz (classa/NOTES.md, *Newton cap*).
- Hosts: Reaper, Bitwig and Ardour on Linux.

## Voicing process (per model)

1. Build the circuit in a schematic. Verify the operating point and small-signal response against SPICE (ngspice).
2. Implement the WDF and compare against SPICE transients at several drive levels.
3. Measure with Plugin Doctor: harmonic spectrum, THD vs level, how frequency response changes with drive.
4. Listen on drums, bass, vocals and a full mix. Tune component values, never ad-hoc curves.
5. Calibrate the Auto gain table. Lock the model with a golden-file test.

## Milestones

| Phase | Deliverable |
|---|---|
| ✅ **M0: Scaffold** | CMake + CPM + JUCE 9.0.5, VST3/CLAP/LV2/Standalone building on Linux, parameter layout, generic editor, Catch2, pluginval script |
| ✅ **M1: DSP frame** | Full signal chain (filters, Weight, Tone, oversampling, DC block, Auto, Mix, latency, smoothing, model crossfade) with a placeholder static model |
| ✅ **M2: First circuit** | Valve (triode, nodal DK) end to end, validated against an independent Python reference |
| ✅ **M3: Remaining circuits** | Class A, Desk, Fuzz, Reel: all validated against independent references; Auto gain calibrated; golden files recorded |
| ✅ **M4: UI** | Procedural studio-hardware UI (matte panel, single amber accent), VU meter, 26 factory presets, A/B, undo, scaling (see `src/ui/DESIGN.md`) |
| **M5: Ship** | Performance pass (Desk/Fuzz over budget), aliasing work on Class A, docs, Linux packages (tarball and/or Flatpak/AUR), Windows/macOS CI |

- **F1 grows the Tip into its manual section (#75), 2026-12-16: built, awaiting the maintainer's look at the cards
  and the host check (REAPER, Ardour).** Every tip names its `ManualMap.tsv` entry (24 IDs: the parameters, MID as
  Drive, the VU meter, the studio meters, the kit header's keys) and ends in its Manual line; F1 or the right-click
  entry grows it into the 340 px card in Umber's Tip palette, beside the control in both views; the circuit keys'
  card draws *The circuits* with the key's row marked. Self-test: the kit's `checkTipManual` in both views at 75
  and 100 % (28 cards each, none over its control). Scenes 20–24; scene 17's tip gains its Manual line.

## Repository layout (planned)

```
CMakeLists.txt
cmake/                 CPM, helpers
src/
  plugin/              Processor, Editor, parameter layout, state
  dsp/                 chain, filters, oversampling, gain staging
  dsp/models/          valve/, classa/, desk/, fuzz/, reel/
  ui/                  Theme, Knob, LampButton, Meter, Panel, PresetBar
tests/                 Catch2: unit, solver, golden files
tools/                 measurement scripts, SPICE netlists
presets/
```

## Naming

**Umber** by **Myzel Audio**. Model names may get burn-themed aliases later.

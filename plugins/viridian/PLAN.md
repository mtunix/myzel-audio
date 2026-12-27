# Viridian: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `REFERENCES.md`
(sources), `HISTORY.md` (full status entries). Each section moved there keeps a stub
heading here.

> Plugin: **Viridian** (`Vrdn`) · Vendor: **Myzel Audio** · Sibling of [Umber](../umber),
> [Cerulean](../cerulean) and [Mulberry](../mulberry)

An open-source analogue equaliser: five EQ models, each its real network with its own amplifier
stages and transformers, behind one panel layout that every model relabels.

The capability target is the *category* of classic analogue EQs and console modules: a passive
tube program EQ, a British class-A inductor module, an American proportional-Q module, a British
console channel EQ and a clean mastering parametric. The models, names, look and presets are our
own. We don't use any hardware or company name (Pultec, Neve, API, SSL, GML, Sontec …) in the
product, presets or marketing; they appear in this plan and in the `NOTES.md` files only as
behaviour references.

**What makes it ours.** Most "vintage EQ" plugins are curve presets with a saturator after them.
Viridian models the circuit, as Umber does:

- each EQ is its **network**, solved from the schematic: the passive EQ's dip when boost and cut
  share a frequency, proportional Q, interacting controls, a shelf's bump and the inductor's
  resonance come out of the circuit, never out of a drawn curve;
- the **inductors saturate**: the coils of the inductor model's mids and high-pass give way a little when
  pushed (a few tenths of a dB at the amps' limit); its softer, fatter lows are the transformers' doing;
- every model has its **amplifier stages and transformers**, so Drive changes the colour, not the
  level (or both, with Auto Gain off);
- the curve display is the model's **exact** transfer function, not an approximation.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings (JUCE open-source licence) |
| Framework | **JUCE 9** (9.0.5), C++20, CMake + CPM, Catch2, from the repository root (`plugins/viridian`, `myzel_add_plugin()`) |
| Platforms | **Linux first.** Windows/macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone. AU later with macOS |
| Scope | **EQ + its amp stages.** Each model includes its input stage, make-up/line amp and transformers, with Drive. No dynamics in v1; the code stays open for a channel strip (*Open for a channel strip*) |
| DSP approach | **Circuit-level.** Linear networks: the exact s-domain response from nodal analysis of the schematic, mapped to digital without cramping. Nonlinear parts (inductor cores, valves, transformers, op-amp rails): WDF or nodal DK stages at 2×, from Umber's validated circuits. No captures, no convolution, no curve fitting to measurements |
| Panel | **One layout, relabelled per model** (Mulberry's Param A/B pattern): fixed band slots; each model relabels legends and detents and dims what it lacks. Switching model never moves a knob |
| Sample rate | Host rate for the linear networks; 2× (polyphase IIR, minimum phase) around the nonlinear stages only |
| Latency | Small and constant (the 2× oversampler's group delay, a few samples), reported to the host |
| Quality modes | **None.** An EQ goes on every track: one setting per model within a tight budget |
| Channel layouts | Mono → mono, stereo → stereo |
| UI | Two views over one model, from the shared kit: the **panel** (a deep viridian panel) and the **studio** view with draggable band nodes |

## Controls

Every model fills the same slots. Legends, detents and ranges follow the model (table under
*The models*); a slot the model lacks dims, like Umber's Weight LED.

| Slot | Controls | Behaviour |
|---|---|---|
| **HPF** | Freq | High-pass, Off … the model's top position |
| **Low** | Freq, Gain, Q, Shape key | The model's low band. Shape: shelf ↔ bell where the hardware has the switch |
| **Low-Mid** | Freq, Gain, Q | |
| **High-Mid** | Freq, Gain, Q | |
| **High** | Freq, Gain, Q, Shape key | The model's high band |
| **LPF** | Freq | Low-pass, the model's bottom position … Off |
| **Model** | 5 illuminated keys | ~20 ms crossfade between the two networks (both run during the fade) |
| **Alt** (key) | One model-specific switch | Console: early ↔ later curves of the same console EQ (02 ↔ 242); Inductor: Hi-Q mid; Proportional: the fixed band-pass filters in; Passive, Mastering: dimmed |
| **Drive** | −12 … +24 dB into the model's input stage | Output gets the exact inverse of the model's small-signal gain |
| **Auto Gain** (key) | On (default), off | On: Drive is taken back off after the model, so it changes colour, not level. Off: the level follows Drive (Settled 23) |
| **EQ In** (key) | | Bypasses the EQ network, keeps the amps and transformers (the hardware's EQ IN switch) |
| **Output** | ±24 dB | |
| **Stereo** | Stereo, Mid, Side | Mid or Side: only that half goes through the EQ network (M/S around the network, amps stay L/R) |
| **Curve** | Glass window | The exact response, live analyser behind it (pre and post) |

**Advanced deck:** Tolerance (L/R component spread, default **0** = matched, seeded), Noise (the model's hiss
and hum, default **0**: silence in gives silence out), Analyser (off, post, pre + post; speed).

Header bar (shared): presets, Bypass, A/B, undo/redo, PANEL | STUDIO, ⚙ (Lock Mix hidden: Viridian
has no Mix; size).

### Parameter IDs

Frozen from M0. Frequency, Gain and Q are shared **normalised** parameters per slot
(`lowFreq`, `lowGain`, `lowQ`, `lowShape`, `lmFreq` … `hpfFreq`, `lpfFreq`), mapped per model:
automation lanes stay put across models. A stepped model quantises the knob position to its
nearest detent; a model switch never moves a knob, it reinterprets it. Gain 0.5 is always flat
(Passive: boost and attenuate at 0).

The set, in host order (`src/plugin/Parameters.h`, version hint 1; `tests/ParameterTests.cpp`
holds it): `model` (5, default Inductor); `hpfFreq`, `lowFreq`, `lowGain`, `lowQ`, `lowShape`,
`lmFreq`, `lmGain`, `lmQ`, `hmFreq`, `hmGain`, `hmQ`, `highFreq`, `highGain`, `highQ`,
`highShape`, `lpfFreq` (0 … 1; shapes are switches, off = shelf); `alt`; `drive` (−12 … +24 dB);
`autoGain` (default on); `eqIn` (default on); `output` (±24 dB); `stereo` (Stereo, Mid, Side); `tolerance` and `noise`
(0 … 100 %, default 0); `bypass` (the host's bypass parameter, not in presets). No Mix. State tag
`ViridianState`, preset tag `ViridianPreset`. Later sections take their own prefix (`dyn…`) and
version hint 2.

Decided in M0 (the scaffold):

- **Detents span the whole travel.** A stepped control's positions sit at i/(n−1), so fully left
  and fully right are the first and last positions, as on a rotary switch; the knob selects the
  nearest one. A filter's Off is a position of its own at the outer end (Inductor HPF: Off + 4;
  LPF: 5 + Off). A continuous filter's Off is the outer 1 % of the travel; the range starts right
  after it.
- **Host read-outs follow the model.** The slot parameters print the current model's value
  ("110 Hz", "+4 dB", "7.5", "Bell", "Off", "Unused" on a dimmed slot) and parse typed values
  through the same mapping (nearest detent on a stepped model). Mulberry's Param A/B print a
  percentage; here the eleven slot knobs are the whole EQ, so a lane that reads "62 %" would hide
  what it does. The slot parameters read the Model and Alt parameters of their own layout. Text
  that does not parse, or a dimmed or fixed slot's read-out typed back, leaves the knob where it
  is: the position is shared, and on another model it means something.
- **Analyser mode and speed are UI state keys** (`analyserMode`, `analyserSpeed` in
  `src/ui/UiState.h`), not parameters: a view setting, like Umber's meter mode. Not automatable,
  not in presets or undo.
- **Sessions from other versions load.** A parameter missing from a saved session (a v1 session
  in a version with `dyn…`) takes its default, not the instance's current value; parameters this
  version does not know are ignored. A stored value that is not finite (a damaged session)
  restores as the default (shared `sessionState::restore`). `tests/ProcessorTests.cpp` checks
  all three.
- **Shape keys** are switches named per model: Shelf/Bell, Shelf/Peak on Proportional.
- **Bands keep no Off position.** The hardware's Off on the Inductor's low and mid frequency
  switches would duplicate Gain at its flat point; only the filters have one.
- **Passive's Bandwidth** reads 0 … 10 (sharp … broad) and has no flat point: it shapes the boost
  and adds nothing by itself.
- **Proportional's filters** are the reference's one fixed band-pass (50 Hz, 15 kHz), switched in
  by Alt: the HPF and LPF knobs stay dim on that model (dim without Alt, fixed with it).
- **Alt legends** (provisional, final with the panel in M4): HI-Q, FILTERS, TIGHT.

## Signal flow

```
in ─► Drive ─► ↑2× ─► input stage (transformer / amp, nonlinear) ─► ↓2×
   ─► M/S encode (Stereo) ─► EQ network (linear sections at host rate; nonlinear inductors at 2×)
   ─► M/S decode ─► ↑2× ─► make-up / line amp ─► output transformer ─► ↓2×
   ─► inverse small-signal gain (with Auto Gain, inverse Drive) ─► DC block ─► Output
   ─► model crossfade ─► Bypass ─► out
```

- **Linear networks.** Each model's EQ network is analysed once, symbolically (`tools/netlist`,
  Python + sympy, from a netlist of the schematic): H(s) as a function of the pot positions and
  switch states, factored into second-order sections, exported as generated C++. At runtime the
  analog poles and zeros are computed at control rate (every 32 samples, smoothed; built as 64 up
  to 72 kHz and 128 above, *Deviations* 11) and each
  section is mapped to digital with a magnitude-matched design (Vicanek's matched second-order
  filters; Orfanidis' prescribed Nyquist gain for shelves), so a 16 kHz bell is right at 44.1 kHz.
  Built in M1 as a matched frequency map, of which those are the one-biquad case: no single
  biquad reaches the gates at 44.1 kHz (*Deviations* 1).
- **Realisation for modulation:** each section runs as a TPT state-variable structure (Simper's
  SVF mixing form), so frequency sweeps and model fades never click.
- **Nonlinear inductors** (Inductor model's presence band and HPF): those sections run as a WDF with a
  nonlinear inductor (a saturating core: Umber's Desk transformer core) at 2×. At small signal
  they must equal the linear sections exactly (gate below).
- **Amp stages** are Umber's circuits, moved to `common/dsp/` with Umber's goldens bit-identical:
  the valve stage, the class-A stage, the transformer with a nonlinear core, the op-amp rail
  clip.
- **Model switch:** ~20 ms crossfade, amplitude-complementary (Settled 17: both models carry the
  same signal), both models run during the fade, each at its own settings (*Deviations* 19).
  Pre-allocated: every model exists from `prepareToPlay`.
- **Stepped controls glide**: a detent step moves the component value over ~10 ms, where the
  hardware's rotary switch clicks (built in M1: `Network`'s stepped controls, within 1 % of the
  step in 10 ms).
- **Determinism:** Tolerance and Noise use seeded PRNGs, reset in `prepareToPlay`. Offline renders
  are bit-identical.
- **Denormals:** FTZ/DAZ plus flushing in filter states, as the siblings.

### Open for a channel strip

v1 ships no dynamics, but a later version may grow into a channel strip (gate/expander,
compressor, per model where the hardware module had one). Lay the code out so that is an
addition, not a rewrite:

- **Chain as stages.** `EqChain` runs an ordered set of stages (input amp, EQ network, make-up
  amp, output transformer) over one 2× block. A dynamics stage slots in between the network and
  the make-up amp, or before the network (the console's dynamics-pre-EQ switch), without
  touching the others.
- **Side chain ready.** Stages take a context that can carry a key signal and a per-block gain
  reduction read-out; v1 leaves both empty. The bus layout gains a side-chain input only when
  dynamics arrive.
- **Parameter namespace.** EQ parameter IDs stay as frozen above; dynamics take their own prefix
  (`dyn…`) and default to off, so v1 sessions and presets load unchanged.
- **Model info per section.** `ModelInfo` describes the EQ slots per model as a section; a
  dynamics section can be added beside it, and a model without one dims it.
- **UI room.** The panel grid (M4) reserves where a dynamics strip goes; the studio view's band
  cards and meters are components that a gain-reduction meter can join.
- **Latency.** Any look-ahead would add to the reported latency; v1 keeps the latency path
  generic rather than hardcoding the oversampler's delay.

## The models

| # | Model | Behaviour reference | Network | Amp stages | Method |
|---|---|---|---|---|---|
| 1 | **Passive** | Tube program EQ (EQP-1A) + mid dip (MEQ-5) | Passive LCR, ~16 dB insertion loss | Two-stage valve make-up amp, output transformer | Linear network at host rate; valve stages from Umber's Valve |
| 2 | **Inductor** | British class-A module (1073 / 1084) | Active RC low shelf, inductor presence bell, fixed HF shelf, 18 dB/oct inductor HPF | Class-A input amp, input and output transformers | Inductor sections as nonlinear WDF at 2×; Umber's Class A and Desk |
| 3 | **Proportional** | American discrete module (550A/B, 560) | Active bands, Q rising with gain | Discrete op-amp, output transformer | Linear sections; op-amp rail clip; Desk transformer |
| 4 | **Console** | British console channel EQ (4000 E: early 02 "brown" / later 242 "black") | Four active bands, variable Q, HPF 18 dB/oct, LPF 12 dB/oct | IC op-amps, transformerless | Linear sections; op-amp rail clip. The least colour |
| 5 | **Mastering** | Clean mastering parametric (8200 / MES-432 class) | Four fully parametric bands, wide Q, shelves | Discrete transformerless amps | Linear sections; the cleanest path: Drive is headroom, not colour |

Default model: **Inductor**, flat. Each model gets a `NOTES.md` (schematic, netlist, references,
step tables, tuning decisions, measurements), as in the siblings. Exact step tables and ranges
come from the service manuals and schematics in that `NOTES.md`; the values below are the plan.

### Slot mapping

Values from the models' `NOTES.md` where a source gives them (they are authoritative); where none
does, the plan's value, marked *plan*. `src/dsp/ModelInfo.cpp` holds this table as data and
`tests/ModelInfoTests.cpp` checks it.

| Slot | Passive | Inductor | Proportional | Console (Alt: 242 curves) | Mastering |
|---|---|---|---|---|---|
| HPF | dim | Off/50/80/160/300 Hz, 18 dB/oct | fixed 50 Hz, in with Alt (band-pass); knob dim | 10.74–308.96 Hz, 12 dB/oct / 15.11–409.64 Hz, 18 dB/oct | 10–500 Hz, 12 dB/oct (*plan*) |
| Low: Freq | 20/30/60/100 Hz | 35/60/110/220 Hz | 30/40/50/100/200/300/400 Hz | 36.37–424.83 / 36.50–442.53 Hz | 15–800 Hz |
| Low: Gain | **Boost** 0–10 | ±16 dB | ±2/4/6/9/12 dB (11 detents) | ±15.2 dB / ±18 dB | ±15 dB |
| Low: Q | **Atten** 0–10 | dim | dim (proportional) | fixed bell Q 0.91 / 2.12 | 0.4–4 |
| Low: Shape | dim | dim | shelf / peak | shelf / bell | shelf / bell |
| Low-Mid | **Dip**: 0.2/0.3/0.5/0.7/1/1.5/2/3/4/5/7 kHz, Dip 0–10, Q dim | 0.36/0.7/1.6/3.2/4.8/7.2 kHz bell ±18 dB, Q dim (Hi-Q on Alt) | 75/150/180/240/500/700 Hz/1 kHz, ±2 … 12 dB | 193.98–2265.74 / 135.73–2201.33 Hz, ±15 / ±18 dB, Q 0.49–2.89 / 0.50–4.26 | 120 Hz–8 kHz, Q 0.4–4 |
| High-Mid | **High boost**: 3/4/5/8/10/12/16 kHz, Boost 0–10, Bandwidth 0–10 | dim | 0.8/1.5/3/5/8/10/12.5 kHz, ±2 … 12 dB | 619.08–7231.08 / 635.33–10304.11 Hz, ±15 / ±18 dB, Q 0.53–2.78 / 0.54–4.06 | 400 Hz–26 kHz, Q 0.4–4 |
| High: Freq | **Atten** select 5/10/20 kHz | 12 kHz fixed (dim) | 2.5/5/7/10/12.5/15/20 kHz | 1261.03–14729.29 / 1294.14–20988.88 Hz | 400 Hz–26 kHz |
| High: Gain | **Atten** 0–10 (cut only) | ±16 dB | ±2/4/6/9/12 dB (11 detents) | ±16.1 dB / ±18 dB | ±15 dB |
| High: Q / Shape | dim | dim | shape: shelf / peak | fixed bell Q 0.62 / 0.94; shape: shelf / bell | Q 0.4–4, shelf / bell |
| LPF | dim | 6/8/10/14/18 kHz/Off, 18 dB/oct | fixed 15 kHz, in with Alt (band-pass); knob dim | 3252.85 / 3188.89 Hz–22 kHz, 12 dB/oct | 2–40 kHz, 12 dB/oct (*plan*) |

Console (M1): the ranges are the circuit's own travel under its control laws, from the cards'
drawings (console `NOTES.md`, *Control laws*, *Slot mapping*); gains and Q are their values at
each band's calibration point, and the fixed bell Q differs per band.

Changes from the first plan, after the NOTES: Passive's dip has 11 positions and its high boost 7;
Inductor's mid has 6, its LPF is the longer document's 6/8/10/14/18 kHz; Proportional takes the
four-band reference's 7-step sets per band, ±2/4/6/9/12 dB gains and its one fixed band-pass
instead of stepped filters; Console's Low-Mid reaches 2.5 kHz and Alt also widens gain to ±18 dB
and Q to 4; Mastering's bands are four of the reference's five (15–800 Hz, 120 Hz–8 kHz,
400 Hz–26 kHz twice). The table is what each knob position selects; whether a network's curve
then lands on those numbers is that model's gate.

Passive gives the MEQ-5's peak sections a miss: the dip is the one people reach for, and the slots
are full. Its Gain-at-0.5 rule: the Boost/Atten/Dip knobs read 0 at the knob's start, so their
normalised mapping differs (flat = knob at 0), and the Gain-0.5 rule applies to the bipolar
models only.

### Passive (tube program EQ)

- The network is passive and interacting: boost and attenuate on the same low frequency share
  nodes, so the "trick" (boost and cut together: a bump above a dip) is the circuit's response,
  and the Low Atten shelf sits at a slightly different frequency to the boost, as in the
  hardware.
- High boost Bandwidth is the bell's series resistor; High Atten is a shelving divider.
- ~16 dB insertion loss made up by the valve amp; Drive pushes the valve stages and the output
  transformer.

### Inductor (British class-A module)

- As in the reference schematic, the low shelf is an active RC network and the inductors sit in
  the presence (mid) bell and the HPF. At level their cores saturate, the inductance drops, the
  band softens and moves (WDF, Umber's Desk core with its own parameters).
- The low shelf's resonant bump below the corner comes from the RC network; the HF shelf is
  fixed.
- Class-A gain stages and both transformers from Umber (Class A, Desk): the LF of the transformer
  saturates first.

### Proportional (American discrete module)

- Bands built around a discrete op-amp; bandwidth narrows as gain rises (proportional Q). Boost
  and cut are reciprocal (exact mirror images in dB), as the manufacturer documents: the circuit
  gives it, and the ngspice gate confirms it.
- Stepped gains and frequencies; the fixed band-pass filters switch in with Alt.
- Op-amp: high slew, hard-ish rail clip at ±16 V; output transformer (Desk core voiced lighter).

### Console (British console EQ, early and later curves)

- Alt switches between the same console's early (02, "brown") and later (242, "black") EQ, the
  pair the manufacturer documents with figures. Both cards are netlisted from the manufacturer's
  own drawings (found by Settled 9's search), so the curves are the cards': ±15 vs ±18 dB, mid Q
  up to 2.8 vs 4.3, bell Q 0.62 (HF) and 0.91 (LF) vs 0.94 and 2.12, a 12 dB/oct high-pass on the
  early card and 18 dB/oct on the later (console `NOTES.md`).
- IC op-amps, no transformers: only the rail clip colours, and only when pushed.

### Mastering (clean parametric)

- Four fully parametric bands with wide gain and Q ranges, continuous, symmetric boost/cut.
- Transformerless discrete amps with lots of headroom: at Drive 0 the THD stays below −100 dB.
- The reference model for transparency gates: its curves match the analog prototype within
  0.05 dB.

## Shared DSP building blocks

New in Viridian (`src/dsp/common/`), each unit tested:

- `MatchedSection`: analog second-order section (poles/zeros) → digital, magnitude matched,
  realised as a TPT SVF mix; exact digital response for the curve display.
- `Network`: a model's generated H(s) (from `tools/netlist`) → second-order sections, per control
  update.
- `SaturatingCoil`: an inductor's saturating core as the excess over its linear network, a presence
  coil at 2x (*Deviations* 14).
- `SwitchedNetworkStage`, `OpAmpStage`, `IronStage`: the stages the models are put together from.
- `Oversampler2x`: from Mulberry (moved to `common/dsp/`).

Moved to `common/dsp/` from Umber when Viridian first needs them, with Umber's goldens
**bit-identical** (full gate): the valve stage, the class-A stage, the Desk transformer core,
the op-amp clip.

**Done in M0 (2026-11-12):** header-only in `common/dsp/`, namespace `myzel::dsp`:

| Block | File | From |
|---|---|---|
| Valve stage | `TriodeStage.h` (`tubes::TriodeStage`, `TriodeStageComponents`) on `NodalCircuit.h`, `KorenTriode.h`, `TubeMath.h` | Umber's Valve netlist and `dsp/common/tubes/` |
| Class-A stage | `ClassACircuit.h` (`ClassAComponents`), `DkSolver.h` | Umber's Class A |
| Transformer, nonlinear core | `TransformerStage.h` (`TransformerParams`), `MagneticCore.h` (`JaMaterial`, `JaCore`) | Umber's Desk |
| Op-amp rail clip | `LineAmp.h` (`LineAmpParams`: gain, loop gain, rails, slew) | Umber's Desk |
| Oversampler | `Oversampler2x.h` | Mulberry |

- Every stage takes all its component values from the caller; Umber's voicing stays in Umber
  (`ValveModel::standardComponents()`, `ClassAModel::standardComponents()`,
  `DeskCircuit::standard()`). Viridian passes its own values, with no fork of the solvers.
- The SI-unit transformer/inductor core is `MagneticCore.h`, apart from the tape core
  (`JilesAtherton.h`, normalised units, its own solver).
- Header-only, as the rest of `common/dsp/` (`ClassACircuit.cpp` and `LineAmp.cpp` folded into
  their headers), so `MyzelDsp` stays source-free and Cerulean's build is unchanged.
- Umber's pentode (`KorenPentode.h`, Fuzz only) stays in Umber; none of the moved blocks uses
  chowdsp_wdf (Desk's WDF adaptors are written out by hand), so its fetch stays tied to Umber.
- Guards for a second user of the stages: a component struct's values default to NaN
  (`complete()` checks them, `prepare()` asserts it), so a value left out never becomes a silent
  0; `TriodeStage::prepare()` binds the tube's tables to its exponent, so a tube set field by
  field (a 12AU7's `ex = 1.3`) is solved right. Exact comparisons in the solvers go through
  `FloatCompare.h` (`isExactly`): the shared headers build without warnings.
- Verified: every golden render of Umber (5) and Mulberry (24) is byte-identical before and
  after the move, and the five Umber models are byte-identical at 88.2/192/384 kHz over
  −60 … +38 dBFS with bias sweeps (a scratch harness built against both trees); re-verified
  after the guards above.

**Done in M1 (2026-11-13): the IC op-amp stage.** `common/dsp/OpAmpClip.h` (`OpAmpLoop`,
`OpAmpClipLanes`, `OpAmpClip`; `FoldedHalfBand`, since Basalt's M3 in `Oversampler2x.h`), header-only beside `LineAmp.h`: LineAmp's loop
at an IC op-amp's loop gain, tabulated in units of the output swing (LineAmp's table, uniform in
the loop's input, resolves loop gains up to about 100); at 4x the caller's rate, on a linear-phase
path that runs only near the rails (the output the same to the bit as running it always), the
input as an interpolating cubic spline, the rails' clip and the slew limit solved exactly on each
of its segments and integrated under a cubic B-spline, the loop's knee under a triangle through
its exact antiderivatives, and near the rails the loop's smooth residue under a triangle at the
caller's rate (M1c). `OpAmpClipLanes<2>` runs two channels in one loop, each the same to the bit
as alone. `LineAmp` and `Oversampler2x` are unchanged by M1c (Umber's golden renders
byte-identical, rendered into a scratch directory and compared with the committed files; its tests
and pluginval pass); `LinearPhaseHalfBand` gained a read-only accessor for its taps in the
close-out. Console NOTES.md, *Amplifier*.

**Done in M1 (2026-11-12): the linear-network machinery.** `src/dsp/common/`, namespace
`viridian::dsp`; method, measurements and limits in `tools/netlist/README.md`:

| Block | File | Role |
|---|---|---|
| Frequency map | `FrequencyMap.h/.cpp` | a rational M (t) of degree D fitted per rate to the exact axis (minimax, at `prepare()`); maps each analog root to D digital roots, the primary first |
| Matched section | `MatchedSection.h/.cpp` | one analog section of order 1 or 2: main TPT stage (SVF with output mixing, or one-pole) from the primary roots, a direct-form correction from the others, per-sample coefficient ramps; `response()` is the realised filter's |
| Network | `Network.h`, `NetworkTypes.h` | a generated topology at control rate (a block of 64 samples up to 72 kHz, 128 above, each network designing in its own turn of the block above 72 kHz: *Deviations* 11): pots glide (two 20 ms stages in the log ratio of their segments), stepped controls glide between detents (two 1.25 ms stages in the log of the component value: within 1 % in 10 ms), only the blocks whose controls moved are re-designed, each block normalised with its scale in the output gain, the gain and every block's coefficients on one quartic B-spline through the designs (`BSpline.h`, *Deviations* 4), a block of degree > 2 is a root cascade; a fresh design at once (`reset()`) or in bounded steps (`resetStep()`); `response()` and `analogResponse()` for the curve |
| Root cascade | `RootCascade.h/.cpp` | a block of degree > 2: tracked roots, paired once, one complex stage per pair, coefficients on a quartic B-spline through the designs, roots beyond a thousand times the sample rate at infinity (*Deviations* 4); a fresh design in steps of about 40 µs; at rest two channels (or a stereo pair's two cascades) in one loop |
| Port composition | `PortComposition.h` | separately generated networks joined at one node at control rate (Thevenin source into a load), exactly (*Deviations* 5) |
| Roots | `Polynomial.h/.cpp` | projective quadratic roots, Aberth-Ehrlich with warm starts (a real one a little off the axis; converged where the coefficients' rounding allows), resumable between sweeps (`RootFinder`); the degree by a bound on the largest root against the caller's radius, or by the leading coefficient's size where it gives none |
| Netlist tool | `tools/netlist/` | ngspice netlist with pots, switches, steps (a component value on a rotary switch), pot conditions and nullors → exact H(s) (fraction-free nodal analysis) → blocks → generated header (a function per state, parts of bounded size); checked against closed forms and ngspice |

Measured (`ViridianTests_network`, `tools/netlist/validate.py`, all pass):

- **Tool:** four reference circuits (RC low-pass, RLC dip, gyrator bell, Baxandall shelf) equal
  their hand-derived closed forms exactly; all six (with an interacting LC ladder and an 18 dB/oct
  high-pass on a dual-gang pot) within 1.5e-5 dB and 6e-5 degrees of ngspice AC over their pot
  ranges (gate 0.01 dB); the generated C++ reproduces the netlists' exact H(s) to 1e-10.
- **Magnitude vs analog prototype, to 20 kHz**, 744 sections (bells, shelves, filters, 20 Hz …
  40 kHz): 0.0081 dB at 44.1 kHz, 0.0015 dB at 48, 0.00014 dB at 88.2, below 0.0001 dB at
  96 … 192 kHz. The cramping region (14 … 20 kHz at 44.1 kHz) is as good as the rest.
- **Display = audio:** `response()` equals the impulse response's DFT within 1e-7 dB.
- **Sweeps:** 3rd-difference crest within −60 dB for frequency, gain and Q sweeps across the
  whole range (bells through 30 kHz, real ↔ complex poles, shelves, filters), 44.1 … 192 kHz,
  and for the reference networks with every pot swept end to end; the Console's interacting
  blocks (degree 8 … 22) at -68.0 dB (44.1 kHz) … -106.4 dB (192 kHz) (*M1 status*).
- **Phase:** sections acting below 2 kHz within 2° to 10 kHz; not those acting near the top
  (reported, Settled 13).
- **CPU:** eight sections, 48 kHz stereo: 0.37 % at rest, 2.7 % with all eight re-designed every
  32 samples.

## References

Moved to `REFERENCES.md`.

## Performance budget

Settled 22 (2026-11-13). At 48 kHz, stereo, one core, **worst case** with controls at rest:
**≤ 3 %** Console and Mastering, **≤ 4 %** Proportional, **≤ 5 %** Passive and Inductor, at any
signal level and EQ setting up to the amps' rails at Drive 0 (Noise and Tolerance at 100 %
included). Drive pushed into the rails is an effect, gated separately: **≤ 10 %** for Console
(provisional; the other models' ceilings are set when they are measured). During a model
crossfade the sum of both. The cost while controls move is reported, not gated. A `[.perf]` test
checks it and `ViridianMeasure` fails on it (medians of seven runs, `consoleCpuCases()`; what each
limit covers is *Provisional* 10): up to the rails at Drive 0, noise peaking at -12 and at -1 dBFS
(its sparse peaks touch both amps' rails: the budget takes it, stricter than *Provisional* 10 (a)),
a sine just under the rails (1 kHz and 15 kHz at Init, 0.97 of the swing in both amps; 1 kHz with
every band at work, 0.88 / 0.96 in T8) and the boosted settings that cost most, with noise up to
T8's rails; into the rails, those settings
at Drive +24 dB with noise peaking at -12, -6 and -1 dBFS, and at Drive 0 with noise peaking at
+4 dBFS (and, boosted, at -1 dBFS); and each model crossfade. Prefer designs whose cost does not jump with level, and keep the latency small.

## Measurement and quality gates

`tools/measure` (`ViridianMeasure`) renders through the real chain and checks these; each gate is
a function in `tests/support/GateRows.h` that states its limits once, and `GateTests.cpp` runs the
same functions on its own grids (Deviations 13):

- **Curves vs schematic:** at small signal, every model × slot × detent (and a grid of continuous
  positions) matches an **ngspice** AC analysis of its netlist within **0.1 dB to 20 kHz** at 44.1,
  48, 96 and 192 kHz (Mastering 0.05 dB). Phase reported per rate, not gated (Settled 13).
- **Display = audio:** the drawn curve equals the measured response within 0.05 dB.
- **Nonlinear inductor:** at −40 dBFS equals the linear section within 0.01 dB; THD and the band's
  shift vs level reported, against an ngspice transient with a saturating core.
- **Drive compensation:** small-signal level within ±0.1 dB over the whole Drive range; without Auto Gain
  within ±0.1 dB of Drive.
- **THD vs level** at 50 Hz, 1 kHz, 10 kHz per model; Mastering below −100 dB at Drive 0.
- **Aliasing:** a tone at −1 dBFS, 44.1 kHz: below −80 dBc at every Drive (Settled 16) and every
  EQ setting (*Provisional* 4): 1, 3, 7, 11 and 15 kHz over Init, every band at work, each band
  boosted and cut, the filters at their ends and random settings, against the tone at the stage
  that clips it (*Provisional* 11); tones from 2 to 15 kHz at Init; input near Nyquist against the
  input's level.
- **Flat is flat:** every model at flat settings (EQ In on) within 0.1 dB of its amps-only response.
- **Automation:** frequency sweeps, detent steps, model changes: 3rd-difference crest ≤ −60 dB.
- **Tolerance 0:** L and R bit-identical for identical input. **Noise 0:** silence in, exact silence
  out.

Plus the family gates: no clicks or zipper noise under fast automation; block sizes 1 – 4096 and
variable; both layouts; state round-trip; bit-identical offline renders; pluginval at strictness
10; golden files per model; Reaper, Bitwig and Ardour on Linux.

## Voicing process (per model)

1. Draw the circuit as a netlist. Check operating points and the AC response in ngspice against the
   manual's published curves.
2. Generate H(s) (`tools/netlist`); compare its curves with ngspice (gate above).
3. Prototype the nonlinear stages in Python; validate against independent references, as Umber.
4. Port to C++; measure the gates; THD vs level and frequency.
5. Listen on drums, bass, vocals, guitars and a mix bus. Tune component values, never curves.
6. Lock with golden files; write the model's factory presets.

## UI: same family, a green pigment

The shared kit (`common/ui/`, `common/DESIGN.md`) as-is. New for Viridian:

- **Palette:** a deep **viridian** (blue-green) powder coat with pale silkscreen and one warm
  accent for things that are on; caution (Bypass) clearly apart from the accent. Umber brown,
  Cerulean blue, Mulberry purple, Viridian green. Final values and contrast checks (legend ≥ 7:1,
  dim legend ≥ 4.5:1) in M4, in `Theme`.
- **Curve window** in glass: the exact response (sum and per band, faint), live analyser behind,
  pure functions in `CurveModel.h`, as Cerulean's `TailModel.h`.
- Relabelling legends and per-model detent scales (Cerulean's `KnobScale`).

Built in M4; the layout, tokens and rules are in `src/ui/DESIGN.md` (base 1088 × 640).

**Studio view:** the model list with taglines, a large curve with draggable band nodes (snapping
to the model's detents), cards per band, meters IN / OUT and a drive-colour read-out.

## Presets

About 40, by source: Utility (Init per model), Drums, Bass, Vocals, Guitars, Keys & Synths,
Bus & Master. Every model at least 5.

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold** | `plugins/viridian` via `myzel_add_plugin()`, root CMake and `CLAUDE.md` table entries, generic editor, Catch2, pluginval. Frozen parameter layout and slot mapping. Literature search. Umber's amp stages moved to `common/dsp/` with Umber's goldens bit-identical |
| **M1: Frame + measurement** | Full chain, `MatchedSection`, `tools/netlist` (sympy → C++), `tools/measure` with the ngspice comparison. **Console** end to end, meeting the gates |
| **M2: Clean and active** | **Mastering** and **Proportional**; golden files |
| **M3: Iron and glass** | `NonlinearInductor`; **Inductor** and **Passive** validated against ngspice; perf pass to the budget |
| **M4: UI** | Panel, curve window with analyser, Advanced deck, studio view with nodes, ~40 presets, screenshots |
| **M5: Ship v1.0** | Manual, Linux tarball, CI on all three platforms, listening pass, first release |
| **M6: Later** | MEQ peak sections for Passive, a German broadcast passive EQ model, dynamics for a channel strip (see *Open for a channel strip*) or a compressor sibling |

Where each step stands, one line each; the full entries, with every measured number, are in HISTORY.md (*Milestones*).

- **M0 status (2026-11-12): done.**
- **M1 status (2026-11-13; M1c review rounds 1 and 2, 2026-11-14): every gate met but the CPU at its worst.**
- **M1 close-out (2026-11-12): click-free automation and real time.**
- **M1 close-out (2026-11-13): the amps, aliasing, phase reporting.**
- **M1 close-out, review round 1 (2026-11-13).**
- **M1 close-out, review round 2 (2026-11-13).**
- **M1c (2026-11-13): many knobs at once**
- **M1c (2026-11-13): antialiasing at every setting**
- **M1c (2026-11-13): the control block**
- **M1c close-out (2026-11-13): the antialiasing finished**
- **M1c, review round 1 (2026-11-14).**
- **M1c, review round 2 (2026-11-14).**
- **M2 status (2026-12-25): Mastering and Proportional built, every gate met but the CPU, not measured on a quiet machine.**
- **M3 status (2026-12-25): Inductor and Passive built, the CPU and the coil's ngspice transient open (*Open* 18, 19); Inductor's aliasing gate was met only from the review on.**
- **M4 status (2026-12-25): panel, curve window with analyser, Advanced deck, studio view, 40 presets.**
- **M5 preparation (2026-12-25): manual and release notes written, pluginval and clap-validator pass; listening and hosts are open; 0.1.0 prepared for Myzel Audio 0.5.0, not yet published.**
- **Review round (2026-12-25): five independent reviews of M2 ... M5, their findings worked in; every gate met but the CPU, which is not measured.**
- **Auto Gain (2026-12-25): a key under Drive, on by default; off, the level follows Drive.**
- **Model changes and bad samples (2026-12-26, #105, #106): a preset on another model no longer dips, one bad sample no longer freezes the displays.**

## Deviations from this plan

Moved to `DECISIONS.md` (*Deviations from this plan*), numbered as before: *Deviations N* is entry N
there. Where an entry and a section above disagree, the entry is what the code does; search it for
the area you touch (`grep -n`). New deviations are appended there.

## Repository layout

```
plugins/viridian/
  CMakeLists.txt       project() + myzel_add_plugin(Viridian …)
  src/plugin/          Processor, parameters, state
  src/dsp/             EqParams, slot mapping, ModelInfo (names, detents, ranges)
  src/dsp/common/      MatchedSection, Network, SaturatingCoil, the models' stages
  src/dsp/chain/       EqChain: drive, amps, M/S, network, compensation, crossfade
  src/dsp/models/      passive/, inductor/, proportional/, console/, mastering/ (each with NOTES.md
                       and its netlist)
  src/ui/              Theme, CurveModel, CurveDisplay, panels, DESIGN.md
  tests/               unit, curves vs ngspice, golden, perf
  tools/               netlist/ (sympy → C++), measure/, ui_snapshot/
  docs/                MANUAL.md, screenshots
```

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Provisional (to confirm)

Moved to `DECISIONS.md` (*Provisional (to confirm)*), numbered as before: decisions the code follows
until the user confirms them. New provisional decisions are appended there.

## Open

Open: 16 to 21. The resolved items keep their numbers (other sections refer to them).

1. ~~The phase gate (M1)~~: resolved by Settled 13 (M1 close-out): phase is reported per rate,
   not gated; `compare.py` prints it, console `NOTES.md` (*Measured*) records it: the bands' own
   phase with every band below fs/8 up to 57.1° at 44.1 kHz … 15.5° at 192 kHz to 10 kHz.
2. ~~Interacting blocks under sweeps (M1)~~: resolved by root cascades (*Deviations* 4): -68.0 dB
   at 44.1 kHz … -106.4 at 192 (gate -60).
3. ~~Flat is flat for Console (M1)~~: resolved by Settled 12; the circuit's own lift goes into
   MANUAL.md when it is written (M5).
4. ~~CPU while controls move (M1)~~: resolved by Settled 14: at rest 0.67 / 0.75 % (0.74 / 0.84 %
   with Noise and Tolerance at 100 %), moving 5.4 / 8.3 %, reported. Cheaper re-designs (the
   frequency map's roots in closed form, re-designing every other block while a control moves
   fast) are the step if the moving cost matters.
5. ~~Generated headers are large~~: resolved in M1 (each state a function, its parts within 32
   statements or 16 kB; *M1 status*).
6. ~~Aliasing at Drive max (M1)~~: resolved by Settled 16 (M1 close-out): read at each folded
   harmonic exactly (review round 1), -88.9 dBc at worst over Drive -12 ... +24 dB at Init (at
   +12; -91.9 at +24) and -91.5 dBc with every band at work (*Deviations* 9 and 10; M1 measured
   -24.8 dBc); a band boosted into T8 aliases more (*Provisional* 4).
7. ~~The Console's amps near full scale (M1)~~: resolved by Settled 18 (M1 close-out): THD at
   -1 dBFS and Drive 0 -81.4 dB (M1: -62.6 dB, LineAmp at loop gain 100; *Provisional* 2).
8. ~~The model crossfade swells on correlated models~~: resolved by Settled 17 (*M1 status*).
9. ~~The later card against the fax (M1)~~: resolved by Settled 20 (M1 close-out): the parts
   behind the four misses were read again on 2026-11-12 and stand; the drawing rules, and the
   misses are documented in console `NOTES.md`, *Against the published figures*.
10. ~~Switch changes and resets at the smallest callbacks~~: resolved by Settled 19 (*M1 status*).
11. ~~Output's glide (M1)~~: resolved: two one-pole stages of 10 ms in dB, as Drive; jumping
    -24 ↔ +24 dB every 50 ms measures -68.8 dB at 44.1 kHz and -89.1 dB at 96 (gate -60).
12. ~~**The CPU budget near full scale (M1 close-out, red).**~~ Resolved in M1c: Settled 22 set the
    budget (3 % worst case at rest up to the rails at Drive 0, Noise and Tolerance included; Drive
    +24 dB against a provisional 10 %), and the antialiasing at every setting measures 0.67 ... 0.94 %
    at rest, 1.97 ... 2.39 % with noise peaking at -1 dBFS and 8.13 ... 9.46 % at Drive +24 dB (48 kHz
    stereo, medians of seven), the aliases -85.5 dBc at worst over every setting the gate measures
    (*M1 status*, M1c); after M1c's close-out, the same output to the bit, 7.87 ... 9.22 % at Drive
    +24 dB. Those figures cover only noise and Drive +24 dB at -12 dBFS; the worst case is red
    (*Open* 17). As recorded: Settled 16 asks for the antialiasing
    within the model's budget (1 %); the `[.perf]` test and `ViridianMeasure` also gate noise
    peaking at -1 dBFS at Drive 0, where the amps' 8x path runs: 2.11 ... 2.62 % (1.25 ... 1.38 % at
    -6 dBFS, 1.61 ... 1.95 % at -3 dBFS; at -12 dBFS 0.65 ... 0.82 %, within). Round 1 cut it from
    2.7 ... 3.0 % (the residual's exactly-zero stretches and FIR histories skipped, folded FIRs).
    Measured in round 2, one op-amp stage-channel alone (`OpAmpClip`, 96 kHz, uniform noise): 0.15 %
    of a core at -12 dBFS (the main path: the delayed input and the loop's smooth residue, one table
    lookup), 0.26 % at -6 dBFS (the residual running, mostly on its quiet stretches), 0.50 % at
    -1 dBFS (the slewed clip's kernels at work). The Console's four stage-channels are 2.0 % of the
    2.1 ... 2.6 %; within 1 % the residual would have to cost about a seventh of what it does, and
    the main path alone already takes 0.6 % of the budget. The untried optimisations (both
    channels' FIRs in one loop, several accumulators, 4x with the cubic kernel, which halves the
    residual's rate and must be re-measured against -80 dBc) are worth perhaps a factor of two.
    The gate stays red; the trade-off is the user's: a budget near full scale (the model at rest
    stays within 1 %), a cheaper antialiasing that misses -80 dBc near full scale, or the
    optimisations above and a re-measure.
13. ~~Callbacks with every knob automated (M1 close-out)~~: resolved in review round 2: the root
    tracking's matching took its distances once instead of per round, and real warm starts begin
    off the axis (*M1 status*): 0.138 ms at 96 kHz in blocks of 32 (41.5 % of the period, gate
    three quarters; it was 0.270 ms), 0.517 ms at 48 kHz in blocks of 64 (38.7 %).
14. ~~Knobs moved together (M1 close-out)~~: resolved in M1c (*M1 status*) on the gate's seed sets
    and two held-out ones; two other held-out sets have jumps over -60 dB against the whole render's
    level, -57.1 dB at worst at 44.1 kHz and -59.3 dB at 48 kHz (the LMF boosted gliding past the
    tone, -71.8 dB against the local level; *Provisional* 9, the user's to answer). Two causes, traced
    on the cards alone: roots held in different cascade stages meet in fast glides and the
    coefficients' quadratic B-spline (C1) carried each stage's square-root corner into the audio
    (now a quartic one, C3); and the root finder dropped a finite root at 293 kHz whose leading
    coefficient fell below 1e-14 of the largest (now the degree follows the roots' size against a
    thousand times the sample rate). Every knob jumped between random settings measures -64.8 dB at
    worst (later card, 44.1 kHz, 200 pairs per base; -37.7 dB before), preset changes and A/B
    -67.9 dB. Tried in review round 2 and dropped: re-pairing at run time (states not transferable
    mid-glide, ill-conditioned across stages far apart, worse in most bases, to -36 dB). Tried in
    M1c's design step and dropped: the whole block as a lattice or direct form driven by the
    polynomial (in double precision a degree-22 design's rounded coefficients put 7 roots on or
    outside the unit circle), and a crossfade to fresh networks on a large jump (fast ramps, which
    never trigger it, clicked as much: -44.7 dB; the spline fixes jumps and ramps: -66.4 dB).
    M1c's control-block step: settings the gate had not sampled found a third meeting, the early
    card's back (both filters Off, pair 719 of `measureSeeds`), at -51.2 dB at 44.1 kHz and
    -53.4 dB at 48, its crest growing with the design rate (16 / 32 / 64 samples: -31.3 / -51.2 /
    -70.4 dB); the networks design every 64 samples up to 72 kHz now (*Deviations* 11): -70.4 /
    -73.5 dB (*M1 status*). The corners stay: roots in different stages still meet, and the
    spline smooths what that leaves. What would remove them, not built: merge two stages into one
    of fourth order while their roots approach (its coefficients symmetric functions of all four
    roots, smooth through the meeting), the states mapped between the two realisations at the
    switch by a similarity transform from both realisations' observability matrices; its
    conditioning across stages whose other roots lie far apart is the risk that dropped the
    re-pairing.
15. ~~The later LF post-amp's designator~~: resolved in M1c's close-out: `later_back.cir` names
    the 43K R48, as the drawing's change list and the early card do (console `NOTES.md`,
    *Readings and choices*); `ConsoleLaterBack.h`, its test vectors and `ConsoleLaws.h`
    regenerated, the same apart from their stamps.
16. **Other compilers.** The generated headers and `OpAmpClip` have been built with GCC only.
    Two of `OpAmpClip`'s tests compare to the bit (the residual computed only when needed against
    always, two lanes against two stages), which assumes the compiler contracts no multiply-add
    differently between them (Apple Clang contracts by default on arm64; GCC on x86-64 has no FMA
    without `-march`); the two-lane loop relies on the compiler vectorising it for its speed.
    Next step: the first CI run on Windows (MSVC) and macOS (Apple Clang).
17. **The Console's CPU at its worst (M1c review rounds 1 and 2, red).** Two gates of
    `consoleCpuCases()` fail (*M1 status*, M1c review round 2; *Provisional* 10 says what each
    covers; console `NOTES.md`, *Measured*, CPU). The 3 % budget up to the rails: a 1 kHz sine just
    under them at Drive 0 costs 3.09 ... 3.35 % and a 15 kHz one 3.93 ... 4.10 % (12 of the 34
    budget cases). The 10 % ceiling into the rails (Settled 22, the orchestrator's provisional
    figure, set from noise peaking at -12 dBFS on Init and every band at work): Drive +24 dB with a
    boost costs up to 11.25 % (the later HF bell at full boost at 100 %, -6 dBFS; 16 of the 50
    ceiling cases, the boosted settings louder than -12 dBFS and the HF bell and shelf at -12 dBFS;
    Init and every band at work pass, 9.95 % at worst). Review round 2 built the cheaper knee round
    1 named: where d_k is nearly linear over a segment its triangle runs on its values at the knots
    (*Deviations* 9), a stage near the rails costs about 28 % less (the 1 kHz sine 4.34 → 3.35 %,
    the 15 kHz one about 5.05 → 4.10 %) and Drive +24 dB 6 ... 7 % less (11.92 → 11.25 %), the aliasing
    grid at -85.1 dBc at worst (was -85.5), the golden renders within -132.8 dB of their files. What
    is left is no longer the knee: with it left out entirely a stage near the rails costs 0.91 % of
    the 1.24 % it costs now (one stereo stage at 96 kHz), the rest being the residual's machinery
    (the FIRs to and from 8x, the prefilter, the compensation FIRs, each segment's tests) and the main
    path's triangle; into the rails, the exact clip and slew and about seven mispredicted branches
    per segment on the signal's own decisions. Tried in round 1, each the same output to the bit and
    none faster beyond the runs' spread: branch-free extremes, the symmetric rails' side without its
    division, the knee table's cells in one cache line, the two-piece split unrolled,
    `-fno-trapping-math -fno-math-errno`, the two lanes' steps interleaved (7 % slower); in round 2:
    the knee's unused value left out of its lookups, the limiter's linear pieces on their own path
    (built: the same to the bit, 1 ... 3 % at Drive +24 dB), `-march=native` (no faster). The
    midpoint splits between rail crossings stay: without them the 15 kHz tone aliased at -81.4 dBc.
    What could close the rest, not built: the residual's per-segment step for both lanes on one
    SIMD path with the signal's branches as masks, a rewrite of `OpAmpClip`'s residual estimated at
    several days with no measured bound on its gain. The gates stay red; the budget and the ceiling
    are Settled 22's, so raising them is the user's and the orchestrator's call (about 4.5 % and
    11.5 % would hold what is built with a margin of 0.4 and 0.25 points).
18. **The new models' CPU (M2, M3).** Not measured on a quiet machine: on 2026-12-25 other work kept
    the load at 14 ... 29, where the Console read about three times its known figures. Scaled by that,
    Passive is near 4 % and Inductor near 3 % with noise (budget 5 %), and Inductor with a sine just
    under the rails probably over it, for *Open* 17's reason. These are estimates, not results. Next
    step: `VIRIDIAN_MODEL=<m> ViridianTests "[.models][cpu]"` at a load below 2, then each
    model's ceiling into the rails (`ModelInfo.cpuDriveCeilingPercent` is 0 until then).
19. **The saturating coil against ngspice (M3).** The gate at -40 dBFS is met; the transient with a
    saturating core that PLAN asks for as a reference was not run. The networks' ngspice references cover
    every position of every switch, each with seeded pot positions, not every combination.
20. **What needs ears and hosts (M2 ... M5).** No listening pass was done and no host was tried
    (the validators pass, HISTORY.md). The voicing choices to hear are *Provisional* 12 ... 17.
21. **`validate.py` and `compare.py` with newer tools (2026-12-25).** Two ctests fail with ngspice 45.2 and sympy
    1.14, neither for the plugin's sake: ngspice replaces the 0 ohm at a pot's end with 1e-12 ohm, and `GyratorBell` reads
    2.7 dB off there (7.5e-6 dB with 1e-6 ohm instead), the Console 1.59 dB (0.0031 dB, every rate, all 650 settings, with
    1e-6 ohm added in a scratch copy of its netlists); sympy prints `0` for `0.0` in `Hpf18.h`. Next step: a floor
    of 1e-6 ohm where the tools write the pots for ngspice and a number format of the code generator's own.

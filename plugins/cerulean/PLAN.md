# Cerulean: Project Plan

> Plugin: **Cerulean** · Vendor: **Myzel Audio** · Sibling of [Umber](../umber)

An open-source, creative reverb plugin: ten algorithms, from honest rooms and plates to huge
modulated ambient spaces, pitch-shifted halos and swells. It runs on one hardware-style screen
with the same few-knobs-and-keys feel as Umber.

The sound target is the *category* of creative pedal reverbs like the Strymon BigSky: lush,
dense, modulated, musical tails that sit behind a guitar or synth and invite you to play into them.
The algorithms, names, look and presets are our own. We don't use "Strymon" or "BigSky" in the
product, presets or marketing.

**Instrument first:** Cerulean is built to be played through, with a guitar or synth on an insert
like a pedal. It stays usable as a send reverb in a mix (Wet key), but where the two pull apart,
the player wins: zero latency is a hard rule, and Duck, Freeze and Trails are first-class.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, same as Umber (JUCE open-source licence) |
| Framework | **JUCE 9** (9.0.5), C++20, CMake, dependencies via CPM (same pins as Umber) |
| Platforms | **Linux first.** Windows/macOS kept buildable: no platform-specific APIs, CI matrix in M5. Windows/macOS builds stay unsigned for now (no code signing or notarisation) |
| Formats | VST3, CLAP (`clap-juce-extensions`), LV2, Standalone. AU later with macOS |
| DSP approach | Algorithmic reverb from published building blocks: diffusers, FDNs, a plate tank, dispersive spring, granular pitch shifting. **No convolution** (it can't modulate, freeze or bloom) |
| Sample rate | Run at the host rate. All times are in ms and converted per rate, so RT60 and modulation stay the same from 44.1 to 192 kHz. No oversampling, except inside the nonlinear stages (spring drive, tape) |
| Code reuse | **Copy** Umber's scaffold and UI kit at M0. Since 2026-11-11 both plugins live in the `myzel-audio` repository (`plugins/cerulean`, `plugins/umber`); the shared UI kit moves into a `common/` library there, one module at a time |
| Channel layouts | Stereo → stereo and mono → stereo (a mono guitar gets a wide tail). No mono → mono |
| Latency | **Zero**, always. No look-ahead, no linear-phase anything |
| MIDI | **No MIDI input in v1.0.** Freeze, algorithm and Bypass are automatable, so footswitches go through host automation / host MIDI learn. Presets are host programs (factory, then user presets), so a host-routed MIDI program change switches sounds |
| Quality modes | **None.** A reverb has almost nothing to alias, so every algorithm runs at its single best setting within the CPU budget. Over budget means fixing the algorithm, not adding a mode |
| Distribution | v1.0: **tarball** on a GitHub release (VST3/CLAP/LV2/Standalone + install script into `~/.vst3`, `~/.clap`, `~/.lv2`). Flatpak/AUR later |
| UI | Fully procedural vector rendering. Two views over one model: the **panel** (Umber's design language, deep cerulean blue with an ice-blue accent) and a flat **studio** view (workstation software: everything visible, typed values, meters, per-band tail graph). Same parameters in both |

## Controls

The front panel stays simple. Everything a player tweaks live is a knob or key; the rest goes in a
small **Advanced** drawer (BigSky-style "hidden parameters").

| Control | Behaviour |
|---|---|
| **Decay** (big knob) | RT60 of the mid band, 0.1 s – 60 s, log taper. The value is shown in seconds |
| **Freeze** (key under Decay) | Infinite hold: input *to the reverb* is cut, loop gain goes to unity, damping is bypassed, with a ~50 ms crossfade. The dry signal keeps passing, so you play over the held pad. Latching (momentary in Advanced). **Freeze Layer** (Advanced) lets the playing add onto the held pad instead; a level ceiling keeps the layers from piling up (see `ReverbChain`) |
| **Algorithm** | 10 illuminated keys (2 × 5) |
| **Pre-delay** | 0–500 ms, or a note value when Sync is on (Advanced). Turning Sync off with the editor's key sets Pre-delay to the note's length at the tempo in use (clamped to 500 ms) first, as one undo step (2026-12, issue #8); automation, presets, A/B and undo never write it. Echo Sync stays a plain toggle |
| **Size** | Scales every delay length of the algorithm (≈0.3× – 2×), independent of Decay (small room with a long tail, huge space with a short one). Moving it glides the pitch like tape; that is intended |
| **Mod** | Modulation depth of the tank (rate in Advanced). 0 = static, high = chorused and detuned |
| **Tone** | Dark ↔ Flat ↔ Bright. Moves high-frequency damping *in the loop* and a gentle wet tilt together |
| **Param A / Param B** | Two per-algorithm character knobs. The legend relabels with the algorithm (table below) |
| **Mix** | 0–100 %, pedal-style law: from 0 to 50 % the dry stays at full level while the wet rises to full; from 50 to 100 % the wet stays full and the dry fades out. Turning up the reverb never makes the instrument quieter until you go past the middle |
| **Output** | ±24 dB |
| **Duck** (key) | Wet level ducks under the dry input and blooms back when you stop playing. Defaults: −3 dB (lowered from −12 dB after beta feedback, 2026-12; the factory presets voiced with Duck on set −12 dB themselves), ~300 ms release, detector level-adaptive, so switching it on just works. Amount, threshold and release in Advanced. The panel shows the live gain reduction in a slim strip beside the key, the studio DUCK meter's value and scale (2026-12, issue #30; `src/ui/DESIGN.md`) |
| **Wet** (key) | Kill dry: 100 % wet regardless of Mix, for send/return use |
| **Tail display** | Glass window: the decay envelope drawn from the parameters (pre-delay gap, early cluster, low/high slopes), with the live wet level running across it. Flat line when frozen |

**Advanced drawer:** Low End (low-band decay multiplier 0.5×–2×), Diffusion, Mod
rate, Width (0–150 %), input Low Cut / High Cut, Duck amount / threshold / release, Sync toggles
for Pre-delay and Echo time (free ms ↔ note values incl. dotted and triplets), BPM (used only when
the host gives no tempo, e.g. Standalone), Freeze mode (latching / momentary), Freeze Layer, and **Trails**.

**Trails** is **on by default**: on Cerulean's own Bypass, on algorithm changes *and* on preset
changes, the old tail rings out instead of being cut. The host's own bypass button hard-mutes the
plugin and can't keep trails; the manual says to use Cerulean's Bypass for that.

Header bar (reused from Umber, same in both views): preset browser, Bypass, A/B, undo/redo, the
view switch (PANEL / STUDIO), and ⚙: **mix lock** (presets and A/B keep Mix and Wet; saved with the
session), **Start Wet** (On return tracks / Always / Never: a new instance starts Wet with the mix
lock on, on a CLAP return track or always; the user's setting, never applied to a restored session;
issue #12, 2026-12-11, `common/DESIGN.md`) and the window size. The panel opens its Advanced
deck from ADVANCED on its bottom edge.

### Parameter IDs

Switching algorithm keeps **every knob where it is**, like hardware: Param A/B keep their positions
and simply mean something else on the new algorithm. There is no per-algorithm memory and no
loading of defaults; per-algorithm voicing lives in presets. Param A/B are stored as two shared
normalised parameters, mapped per algorithm, so automation lanes stay put when you change algorithm. Parameter IDs are frozen from M1 on, so presets and sessions
stay compatible.

## Signal flow

```
in (mono or stereo) ─► Input Low/High Cut ─► Duck detector (dry) ─┐
   ─► Pre-delay ─► Algorithm engine (stereo in, stereo out) ─► Wet Tone tilt ─► Width ─► Duck gain ◄┘
   ─► Mix (pedal law vs dry, or Wet only) ─► Output ─► Bypass (Trails) ─► stereo out
```

- **Engines are pre-allocated** (two instances each) for all algorithms at `prepareToPlay` (a few MB in total: delay
  lines are short, decay comes from feedback). No allocation on the audio thread.
- **Mono input** is fed to both engine inputs; the engine's decorrelated outputs make it wide.
- **Algorithm or preset change:** the new engine gets the input. The old one gets silence and keeps
  ringing with its old settings until its energy is below −90 dB (Trails on), or fades out over
  30 ms (Trails off). Only engines that are active or still ringing are processed. (A preset that
  keeps the same algorithm briefly runs a second instance of that engine: two instances of each
  engine are pre-allocated.)
- **Tempo:** Pre-delay and Echo time follow the host tempo when synced, with the BPM field as
  fallback. Tempo changes glide like a Size change.
- **Freeze** crossfades loop gain and input over ~50 ms. Modulation is kept small while frozen so
  the pitch doesn't drift.
- **Determinism:** all random modulation uses seeded PRNGs, reset on `prepareToPlay`, so offline
  renders are bit-identical.
- **Denormals:** `ScopedNoDenormals`, FTZ/DAZ, plus a −300 dB dither in feedback loops, so the CPU
  doesn't spike as tails die.
- `getTailLengthSeconds()` follows Decay, the pre-delay and Echo's repeats, synced times at the last
  tempo played (and is infinite while frozen; Settled 8). Latency is 0.
- **Bad input:** a NaN or infinite input sample reads as 0 (Settled 7).
- All parameters are smoothed. Size and Pre-delay changes are slew-limited (a pitch glide, like
  hardware), not crossfaded.

## The algorithms

Working names; the sky/weather theme fits "Cerulean" (a deep sky blue). Param A / B are the two character knobs.

| # | Name | Character | Core DSP | Param A | Param B |
|---|---|---|---|---|---|
| 1 | **Room** | Small to medium rooms, early-reflection heavy, natural | Early-reflection tap cluster (stereo image-source pattern) into a short 8-line FDN | Early ↔ Late | Walls (soft ↔ hard absorption) |
| 2 | **Hall** | Big, smooth, slightly modulated concert hall | Input diffuser chain → 16-line FDN (Householder/Hadamard), per-band decay filters | Early (reflection level) | Build (instant wall ↔ swelling onset) |
| 3 | **Plate** | Bright, dense, instantly diffuse | Dattorro-style plate tank, extended with modulated allpasses | Density | Metal (the plate's bright ring) |
| 4 | **Spring** | Boingy guitar-amp tank, drips and chirp | Dispersive allpass cascades (Välimäki/Parker/Abel), 1–3 springs, a soft drive into the tank | Springs (1–3) | Drip |
| 5 | **Nimbus** | Huge, dark, endlessly diffuse ambient cloud | Long diffuser chains feeding a large modulated FDN, heavy randomised modulation | Density (sparse ↔ fog) | Distance (slower, smeared onset) |
| 6 | **Halo** | Shimmer: octave(s) rising in the tail | Granular pitch shifter *only inside* the feedback loop, with a high cut in the loop | Interval (−12, +5, +7, +12, +12/+19) | Amount (shifted ↔ unshifted loop) |
| 7 | **Rise** | Volume swell: notes fade in, no attack | Envelope-triggered swell (wet, and the dry via the engine's dry-gain hook), Hall tank | Rise time | Blend (wet only ↔ dry too) |
| 8 | **Billow** | Reverb that keeps building after the note: blooms | Feedback around a diffuser network with a slow, pumping energy envelope | Bloom length | Feedback |
| 9 | **Choir** | Vowel-like voices emerging from the tail | Formant (vowel) filter bank on the tail, morphing smoothly between vowels | Vowel (a–e–i–o–u sweep) | Voices (1–4 detuned formant voices) |
| 10 | **Echo** | Multi-head tape echo into a reverb | Tape delay (wow/flutter, light tape saturation) **in series** into a plate-like tank | Echo time (syncable) | Repeats (echo feedback) |

**v1.0 ships all ten.**

The Param A/B names were settled when the parameter set was frozen (M1): the first draft gave Hall
"Low End" and "Early level", Plate "Low damping" and Nimbus "Diffusion" and "Low End", which
duplicated the global Advanced controls. Every character control now does something only that
algorithm can do. "Early level" left the Advanced drawer for the same reason (Room and Hall own it).

Design notes for the less obvious ones:

- **Halo:** the first reflection is unshifted; each pass round the loop climbs one more interval,
  which gives the "rising" build. Shifting *before* the reverb was rejected (it sounds like a reverb
  on a harmoniser). The in-loop high cut stops the climb from turning into whistles.
- **Choir:** Vowel is the playable control and automates into "talking" tails. With Mod up, the
  vowel also drifts slowly on its own, so Choir uses the shared modulation instead of an extra knob.
- **Echo:** echo → reverb in series, so every repeat washes into the tail and gets darker and
  blurrier. Echo level is fixed; the reverb amount follows Decay.

### Shared DSP building blocks (`src/dsp/common`)

- Fractional delay line: cubic Lagrange for modulated taps, linear for static ones. Power-of-2 buffers.
- Schroeder / nested allpass diffusers, modulated variant.
- FDN core: N = 8/16, fast Hadamard or Householder mixing, processed in SIMD (`xsimd` or
  `juce::dsp::SIMDRegister`).
- Per-band decay ("absorption") filters after Jot: low shelf + high shelf per line, gains computed
  from RT60(low/mid/high) and line length, so Decay, Low End and Tone set exact RT60s.
- Modulation: per-line smoothed random walk + sine LFO, decorrelated.
- Granular pitch shifter (2–4 overlapping Hann grains), cheap enough to run in the loop.
  Evaluate Signalsmith Stretch (MIT) as a higher-quality option.
- Envelope follower (Duck, Rise, Billow).
- Early-reflection tap generator.

### Prior art to study (all compatible licences, or papers)

- J. Dattorro, *Effect Design Part 1: Reverberator and Other Filters* (JAES 1997): plate topology.
- J.-M. Jot & A. Chaigne (1991), FDN design and frequency-dependent decay; Schlecht & Habets on
  time-varying and modulated FDNs.
- V. Välimäki et al., *Fifty Years of Artificial Reverberation* (2012): overview.
- Välimäki, Parker & Abel, *Parametric Spring Reverberation Effect* (JAES 2010).
- Geraint Luff (Signalsmith), *Let's Write a Reverb* (ADC 2021): practical diffuser + FDN recipe.
- Open source: CloudSeed (MIT), Mutable Instruments Clouds/Rings reverb (MIT), Airwindows
  reverbs (MIT), Dragonfly Reverb (GPLv3). Read them to learn; don't copy their code.
- Sean Costello's Valhalla DSP blog: design notes on modulated and shimmer reverbs.

## Performance budget

At 48 kHz, stereo, one core: **≤ 3 %** for Room/Hall/Plate/Spring/Rise, **≤ 5 %** for
Nimbus/Billow/Echo, **≤ 7 %** for Halo/Choir (pitch shifting and formant banks). The budget
applies to the steady state *and* while two engines overlap during an algorithm change. A
`[.perf]` test reports it, as in Umber.

## Measurement and quality gates

There is no circuit to validate against, so every algorithm gets measured instead:
`tools/measure` renders impulse responses and computes:

- **RT60 per octave band** (Schroeder backward integration, T30). The measured mid-band RT60 must
  be within ±10 % of the Decay setting, and Low End/Tone must move the bands as specified.
- **Echo density** (Abel–Huang normalised echo density): reaches ~1 within the algorithm's target
  time (Plate fastest; Room's 32 ms follows its small volume, as mixing time does in real rooms;
  the big spaces take longest). Catches flutter and graininess.
- **Spectral flatness / modal density** of the tail: catches metallic ringing.
- **Stereo:** inter-channel correlation of the tail (wide, but mono-compatible: L+R must not
  collapse by more than 3 dB).
- **Stability:** for every algorithm × extreme parameter corner, tail energy strictly decays
  (Freeze off). With Freeze on, energy stays within ±1 dB over 60 s and never grows.
- **Sample-rate invariance:** RT60 and echo density at 44.1/48/96/192 kHz agree within 5 %.

Plus the gates carried over from Umber:

- No clicks or zipper noise under fast automation of any parameter, including algorithm changes
  and Freeze.
- Block sizes 1–4096 and variable, mono → stereo and stereo → stereo layouts, no NaN/Inf with 0 dBFS square waves.
- No CPU spike as tails decay into silence (denormal test).
- State round-trip, bit-identical offline renders, pluginval at strictness 10.
- Golden-file IR regression tests per algorithm, so refactors can't change the sound silently.
- Hosts: Reaper, Bitwig and Ardour on Linux.

## Voicing process (per algorithm)

1. Prototype the topology quickly (Python/NumPy or a scratch C++ harness), render IRs, and check
   the measurements above.
2. Port to the engine; compare against the prototype's IR.
3. Listen with clean guitar, synth pads, vocals, drums and a full mix, *playing through it*: this is
   a performance reverb, so feel matters as much as the IR. Tune delay lengths, diffusion and
   modulation, not ad-hoc EQ.
4. Lock with a golden IR and add factory presets for it.

There is no reference unit, so voicing is by ear and by the measurements above, not by matching
captures. Published demos of creative pedal reverbs are a listening guide for the *kind* of sound,
nothing more.

## UI: same family as Umber, a different sky

Reuse Umber's UI kit as-is: `Theme`, `Knob`, `LampButton`, `HeaderBar`, `HeaderButton`,
`PresetManager`/`PresetDisplay`, `AbCompare`, `ParameterUndo`, `InlineDialog`, `ValueBubble`,
`Drawing`, Inter fonts, one light source at the top-left, the 4-unit grid and the 75–200 % scaling.

New for Cerulean:

- **Palette:** a deep **cerulean** powder-coat panel with pale silkscreen and an **ice-blue** accent
  instead of amber, used only for things that are *on*, as in Umber. Clearly a sibling, but different at a
  glance. All colours live in `Theme`, so it stays cheap to adjust.
- **Tail display** replaces the VU meter, in the same glass bezel.
- **Relabelling legends** for Param A/B, crossfading with the algorithm change.
- **Advanced drawer**: slides down under the header; small knobs on a recessed strip.

```
 0 ┌──────────────────────────────────────────────────────────────────────────────────────┐
   │ CERULEAN  ‹ [CATEGORY  Preset name   ▾] ›  BYPASS │ A B A→B │ ↶ ↷ │ ADV │ PANEL STUDIO 100% │
50 ├──────────────────────────────┬────────────────────────────┬──────────────────────────┤
   │ PRE-DELAY   SIZE     MOD     │        DECAY (Ø196)        │   ┌─ tail display ─────┐ │
   │                              │                            │   │ ▏╲___               │ │
   │                              │                            │   │ ▏    ╲╲____         │ │
   │ TONE      PARAM A  PARAM B   │         [ FREEZE ]         │   └────────────────────┘ │
   │           (Low End) (Early)  │ ──────── ALGORITHM ─────── │   MIX         OUTPUT     │
   │                              │ [ROOM][HALL][PLATE][SPRNG][NIMBS]                      │
   │                              │ [HALO][RISE][BILLW][CHOIR][ECHO]  [DUCK]     [WET]    │
580└──────────────────────────────┴────────────────────────────┴──────────────────────────┘
```

Base size 1088 × 580 like Umber. The algorithm rail is 2 × 5 keys (5 × 58 + 4 × 8 = 322 px
wide, which fits the centre column). The exact grid is decided in M4 and recorded in
`src/ui/DESIGN.md`.

### Studio view

A second face for people who use Cerulean as software in a mix rather than as a pedal. It is a flat
deep-navy screen at the same base size, so switching never resizes the window. It has no
drawer: an algorithm list, a per-band tail graph with RT60 read-outs, input/wet/output and duck
meters, and every parameter as a row with its exact value (drag, or click and type
"4.2 s" / "1/8D" / "+7"). Both views share a `PanelController` (presets, A/B, parameter
meanings, value texts) and edit exactly the same parameters. The session stores its view; new
instances open in the view chosen last (`Cerulean.settings`). Details in `src/ui/DESIGN.md`.

## Presets

About 40 factory presets, voiced mainly on **guitar and synth**, with a few for vocals and drums.
They are grouped by **character**, because players browse by sound ("something shimmery"), not by
instrument: Rooms, Halls & Plates, Springs, Ambient, Shimmer, Swells & Blooms, Voices, Echoes.
Every algorithm gets at least 3. Same preset format and manager as Umber.

## Milestones

| Phase | Deliverable |
|---|---|
| ✅ **M0: Scaffold** | Copy Umber's CMake/CPM/JUCE setup, CI, pluginval script and UI kit. VST3/CLAP/LV2/Standalone build on Linux; frozen parameter layout; generic editor; Catch2 |
| ✅ **M1: Frame + measurement** | Full chain (input filters, pre-delay with tempo sync, engine slot, tone, width, duck, pedal-law mix, wet-only, freeze, trails on bypass/algorithm/preset change, smoothing, mono → stereo). `tools/measure` (IR render, RT60 per band, echo density, plots). Shared DSP blocks with unit tests. First engine: **Hall** end to end, meeting the gates |
| ✅ **M2: Classic algorithms** | Room, Plate, Spring voiced and locked with golden IRs |
| ✅ **M3: Creative algorithms** | Nimbus, Halo, Rise, Billow, Choir, Echo voiced and locked; perf pass to the budget |
| ✅ **M4: UI** | Built last so it fits the final parameter set (voicing in M1–M3 uses the generic editor and Standalone; a rough panel comes forward only if playing through the generic editor feels bad). Procedural panel in the new palette, tail display, relabelling legends, Advanced drawer, presets, A/B, undo, scaling |
| **M5: Ship v1.0** | ✅ All ten algorithms, ✅ manual, ✅ 47 factory presets, ✅ studio view (2026-11-11), ✅ screenshots, ✅ Linux tarball (`tools/package.sh`), CI written for Linux + unsigned Windows/macOS (not yet run on GitHub). ✅ renamed Cirrus → Cerulean with a deep-blue palette, ✅ mix lock, ✅ presets as host programs, ✅ Freeze Layer (2026-11-11). Left: listening pass and preset voicing by ear, first GitHub release |
| **M6: Later** | Built-in MIDI learn / MIDI-triggered Freeze and preset switching (incl. next/previous); Flatpak/AUR; AU on macOS; review the Umber/Cerulean overlap (incl. the two-view editor: `PanelController`, `EditorView`, the studio widgets; the header, dialog, mix-lock badge and frame clock now live in the shared `PluginEditor`, 2026-11-11) |

- **F1 grows the Tip into its manual section (#75), 2026-12-16: built, awaiting the maintainer's look at the cards
  and the host check (REAPER, Ardour).** Every tip names its `ManualMap.tsv` entry (39 IDs: the parameters, the
  tail display and graph, the meters, ADVANCED, the kit header's keys) and ends in its Manual line; F1 or the
  right-click entry grows it into the 340 px card in Cerulean's Tip palette, beside the control in both views
  (Settled 6 for the algorithm keys). Self-test: the kit's `checkTipManual` on the panel, the panel with the deck
  open and the studio, at 75 and 100 % (35 to 49 cards each, none over its control). Scenes 30–35.

## Measured status (2026-11-10)

At 48 kHz, Decay 3 s, default controls (`CeruleanMeasure`); every algorithm passes all quality gates.

| Algorithm | RT60 mid (3 s) | RT 4 kHz | Echo density 0.9 | Wet level | L/R correlation | CPU (one core) |
|---|---|---|---|---|---|---|
| Room | 2.87 s | 2.27 s | 31 ms | -2.9 dB | -0.01 | 1.3 % |
| Hall | 2.95 s | 2.33 s | 85 ms | -3.0 dB | 0.00 | 1.3 % |
| Plate | 2.88 s | 2.45 s | 18 ms | -3.0 dB | 0.00 | 0.9 % |
| Spring | 3.01 s | 2.57 s | 40 ms | -3.4 dB | 0.39 | 1.0 % |
| Nimbus | 2.97 s | 2.24 s | 70 ms | -3.5 dB | 0.00 | 2.3 % |
| Halo | 2.98 s | 2.52 s | 78 ms | -3.2 dB | -0.01 | 1.9 % |
| Rise | 2.93 s | 2.43 s | 74 ms | -3.5 dB | 0.00 | 2.3 % |
| Billow | 2.97 s | 2.36 s | 52 ms | -3.3 dB | 0.01 | 1.7 % |
| Choir | 2.93 s | 2.35 s | 52 ms | -2.8 dB | 0.32 | 1.9 % |
| Echo | 3.18 s* | 2.46 s | 22 ms | -3.0 dB | 0.35 | 1.2 % |

\* includes the default 50 % Repeats, a second decay of its own.

- Wet level is within 0.7 dB across all ten algorithms, and within 2.5 dB across the whole Size
  range (the chain compensates each algorithm's Size-dependent level).
- Spring, Choir and Echo are deliberately narrower (a spring tank, voices placed in the field, a
  centred main tape head); all stay mono-compatible (mono sum >= -1.8 dB).
- Every algorithm is far inside its CPU budget (3 / 5 / 7 %).

### Integration findings worth remembering

- **Float glides stall.** A float one-pole glide over thousands of samples stops short of its
  target (the step underflows the float spacing), so a "frozen" fractional delay kept losing
  treble: a frozen Hall lost 12.5 dB at 8 kHz over 30 s while the broadband freeze gate passed.
  Glides are double precision now, and the freeze gate checks octave bands.
- **First-order decay shelves read 7-10 % short** in the 1-2 kHz octaves. The shared decay filter is
  second order now (mid-band RT60 within 2 %).
- **Rise needs the player's undelayed signal**: engines get it through
  `Engine::setDetectorInput()`, so the dry swell starts with the pick whatever the pre-delay.

## Repository layout

```
CMakeLists.txt
cmake/                 CPM, helpers
src/
  plugin/              Processor, parameter layout, state, undo
  dsp/                 Engine.h, Mappings.h, AlgorithmInfo.h (what each algorithm is: names, steps,
                       time maps, Size level, extra tail)
  dsp/common/          the plugin's names for shared blocks: FDN, decay filters, early
                       reflections (common/dsp/Fdn.h, ReverbBlocks.h, EarlyReflections.h, moved
                       for Inkcap's Room, bit-identical) and the generic blocks (delay lines,
                       diffusers, modulation, the grain voice), all in common/dsp/
  dsp/chain/           ReverbChain: pre-delay, duck, tone, width, mix, freeze, engine switching
  dsp/algorithms/      room/, hall/, plate/, spring/, nimbus/, halo/, rise/, billow/, choir/, echo/
                       (each with a NOTES.md: topology, references, tuning decisions)
  ui/                  Theme, Knob, LampButton, TailDisplay, AdvancedDrawer, Header, Presets
tests/                 Catch2: unit, stability, RT60/echo-density, golden IRs, perf
tools/                 measure/ (IR analysis), ui_snapshot/, prototypes/ (Python); pluginval and
                       packaging scripts are in the repository's top-level tools/
presets/
docs/                  MANUAL.md, screenshots
```

## Settled (2026-11-10)

1. **Name:** "Cerulean" (renamed from the working name "Cirrus" on 2026-11-11, with the deep-blue
   palette to match; plugin code `Crln`). Vendor "Myzel Audio" since 2026-11-11: IDs
   `com.myzelaudio.cerulean`, LV2 `urn:myzelaudio:cerulean`, manufacturer code `Myzl`. A trademark/name-clash check is
   still to do before a public release. Hosts list it as "Cerulean Reverb" (`TYPE Reverb`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Cerulean".
2. **Shared code:** copied from Umber at M0. Both plugins now share one repository
   (`myzel-audio`, 2026-11-11); the overlap moves into its `common/` library.
3. **Reference unit:** none. Voicing is by ear plus the measurements.
4. **Windows/macOS signing:** out of scope for now. CI produces unsigned builds only.
5. **Design review:** use case, layouts, MIDI, algorithm-switch behaviour, Freeze, Mix law, Size,
   Trails, Duck, tempo sync, quality modes, Halo/Choir/Echo design, palette, presets, milestone
   order and packaging were settled in a grilling session; the answers are written into the
   sections above.
6. **The algorithm keys and Param A/B link *The algorithms*** (issue #75 of #65, 2026-12-16; chosen while
   building it, **awaiting the maintainer's review**): their grown Tip shows that section, whose five-column table
   the card draws as one line to the full manual (`docs/MANUALS.md`, the table rule), with *Shaping the space*
   under See also for Param A/B. Alternative: the table split into two of three columns (what it is and good for;
   Param A and B), so the card could draw it and mark the key's row; left for the maintainer, as it rewrites the
   manual's best-known table.
7. **A bad sample never outlives itself** (issue #91, 2026-12-25; **to confirm**). NaN and infinity at the input read
   as 0 before anything sees them, as in Umber. Umber's clamp of finite input to +60 dBFS is left out: finite input
   stays bit-identical. A finite sample near the float limit can still overflow the input filters (3.4e38, every
   algorithm) or an engine (1e30, Halo); the filters with the pre-delay, or the engine, are then reset, where they
   stayed NaN for good. A huge sample that overflows nothing still rings out at its own level. Alternative: Umber's
   clamp, which would also stop that.
8. **The reported tail** (issue #95, 2026-12-25; **to confirm**): pre-delay + 1.5 × Decay + 2 s, plus Billow's 6 s. The
   factor is 1.1 × Low End where that is more (2×: 2.2), as the low band then rings longest: Plate at Decay 10 s
   needs 21.6 s. On Echo the repeats' own trail to −60 dB (`EchoEngine::trailSeconds`, `algorithms/echo/NOTES.md`)
   takes the Decay term's place where it is longer, instead of a fixed 6 s on top. Two algorithms ring longer than
   their Decay (issue #103, 2026-12-26; **to confirm**; measured over Decay, both characters, Low End and Size):
   Nimbus' allpasses ring up to 5.5 s at Density and Distance 100 % whatever the Decay, so its Decay term is at
   least 5 s; Halo's climb feeds the tail to up to 2.1 × Decay (3.5 × with Low End at 2×), so its term is doubled.
   That is generous at a low Amount or Interval. Alternative: a rule that follows Halo's Amount, Interval and Decay.
9. **The session a host saves is `SessionSnapshot`'s copy**, never the live tree, as a host may ask on any thread
   (issue #84, 2026-12-25; `common/DESIGN.md`, *Presets, A/B, session*).
10. **What a control shows reads back as itself** (issue #103, 2026-12-26; **to confirm**; `CeruleanTests "[text]"`).
    Every text now has a parser that knows its unit, a decimal comma and a printed minus (Duck Amount and Duck Release had
    none). Unit and precision follow the number as printed ("10 ms", never "10.0 ms"). Just above Off, Input Low Cut
    shows "20.3 Hz", as "20 Hz" is Off. What rounds to 0 dB has no sign. Which comma
    is a decimal: `common/plugin/TypedNumber.h`. Text that says nothing leaves every
    parameter where it is, and a choice takes its names in any case (issue #107).

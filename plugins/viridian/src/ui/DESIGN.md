# Viridian UI design

Everything on screen is drawn in code (`src/ui`). No bitmap art is used. The only bundled asset is
the Inter typeface (SIL OFL 1.1, `common/ui/assets/fonts/OFL.txt`). The kit's own rules (knobs, keys,
tips, the grown Tip, the two-view editor, caching) are `common/DESIGN.md`; this file has what is Viridian's.

![Viridian](../../docs/screenshots/02-inductor.png)

## Identity: a green pigment

A piece of studio outboard in deep viridian (blue-green) powder coat: calm, legible, nothing
decorative. Umber is brown, Cerulean blue, Mulberry purple, Viridian green.

- **Ground:** matte viridian with a fine grain and a soft top-left falloff.
- **Silkscreen:** pale Inter SemiBold caps; secondary text a dim green-white.
- **Knobs:** graphite grips with cool aluminium caps and an off-white pointer.
- **Accent:** one amber, the old panel lamp, only for things that are *on* or that carry the sound: key
  LEDs, the selected model, the summed curve, working nodes, focus rings.
- **Caution:** vermilion, only for Bypass (and clipped peaks). It never means "on".
- **The curve window** is the one dark glass on the panel. Its curve is amber; everything behind it
  (bands, spectrum, grid) is green, so the sum always reads first.

The look is original: no colour scheme, artwork, layout or knob design of an existing product, and no
hardware or company name anywhere in the interface.

## Tokens

All in `Theme.h` / `Theme.cpp`; the studio view's layout in `StudioTheme.h`.

- `Palette` (kit), `Extras` (curve window glass, deck), `CurveColours` (glass and card variants).
- Contrast on the panel, lightest ground: legend 8.4 : 1 (at least 7), dim legend 5.9 : 1 (at least 4.5). The
  self-test checks both (*Colours*).
- `metrics`: base size **1088 × 640**, deck legends 11 px and values 11.5 px. The panel is 60 taller than Umber's: three
  rows of knobs with printed scales do not fit under a curve window in 580 (DECISIONS.md,
  *Provisional* 18). Both views have this size.
- `layout`: every control's place, below.

## Panel layout (base 1088 × 640)

```
  0 ┌───────────────────────────────────────────────────────────────────────────────────────┐
    │ VIRIDIAN v  ‹ [CATEGORY › Preset name SAVE ▾] ›  BYPASS │ A B A→B │ ↶ ↷ │ PANEL|STUDIO ⚙ │
 50 ├────────────────────────────────────────────────────────────────┬──────────────────────┤
 66 │ ┌ curve window 780 × 180 ────────────────────────────────────┐ │ [ PASSIVE          ] │
    │ │ MODEL · ALT                              pointer read-out   │ │ [ INDUCTOR         ] │
    │ │                                                            │ │ [ PROPORTIONAL     ] │
    │ │                                                            │ │ [ CONSOLE          ] │
246 │ └────────────────────────────────────────────────────────────┘ │ [ MASTERING        ] │
266 │ HIGH-PASS │ LOW [BELL] │ LOW-MID │ HIGH-MID │ HIGH [BELL] │ LOW-PASS │                  │
326 │  freq ◯   │  freq ◯    │ freq ◯  │  freq ◯  │  freq ◯     │  freq ◯  │  DRIVE Ø104 y 352│
436 │           │  gain ◯    │ gain ◯  │  gain ◯  │  gain ◯     │          │ [AUTO GAIN] y 473│
491 │ [EQ IN]   │            │         │          │             │  [ALT]   │                  │
546 │           │  Q ◯       │ Q ◯     │  Q ◯     │  Q ◯        │          │ STEREO ◯ OUTPUT ◯│
622 │ ─────────────────────── ▭ ADVANCED ▾ ─────────────────────────────────────────────────  │
640 └────────────────────────────────────────────────────────────────┴──────────────────────┘
      six columns of 130, x 20 … 800                                  x 834 … 1060
```

- A column is a slot, left to right in frequency; grooves part the columns. Rows are Freq, Gain, Q at
  y 326, 436, 546, 110 apart: a scale's top mark clears the legend of the row above it.
- The shape key sits beside LOW and HIGH, the pair centred on its column. EQ IN and Alt stand
  under the two filters, half way between the Gain and the Q row.
- **AUTO GAIN** is a compact key under Drive's legend, clear of the scales of Stereo and Output.
- The five model keys are together as tall as the curve window, on whole pixels.
- **ADVANCED** opens a 120-high deck under the panel: Tolerance and Noise (CIRCUIT), the analyser's mode
  and its speed. Opening it makes the window taller; the state is saved with the session.

## One panel, five models

`SlotFace` turns `ModelInfo` into what a control says on the model in use: legend, printed scale,
detents, tip. `MainPanel` and `StudioPanel` ask it whenever the model or Alt changes.

- **Changing the model never moves a knob.** The scales crossfade under the knobs (`KnobScale`), the
  pointers stay.
- **Unused controls dim** (34 % on the panel) and take no input (their tip and its manual entry stay), but keep their
  place and their position. A slot the model lacks altogether dims its title too.
  A *fixed* control prints its value as its legend (`12 kHz`, `Q 0.91`) with its knob dimmed.
- **Stepped controls** print one mark per detent up to seven positions, every other one beyond; the knob
  snaps, the wheel moves one position a notch.
- **Continuous frequencies** print 1-2-5 marks; **Off** has the first or last 12 % of a filter's travel.
- Bipolar gains catch at 0. Passive's dials run 0 … 10 and reset to 0, not to the middle.
- The shape key says BELL, on Proportional PEAK. Alt's key says what it does on the model: HI-Q, FILTERS,
  TIGHT; on Passive and Mastering it reads ALT, dimmed.
- The panel fades between faces; the studio relabels at once.

## The curve window

`CurveModel` owns one real `EqModel` per model, prepared as the chain prepares it, and asks it for the
response of its networks at 321 points from 10 Hz to 30 kHz (up to Nyquist). The line is what the
audio runs, not a drawing of it: the gates hold the two within 0.05 dB (measured 0.011).

- **Sum** amber, with a glow on the glass. **Bands** faint green behind it, each the response with that
  slot alone. On Passive they interact, so their sum is not the line.
- **Scale:** ±18 dB; it widens to ±30 and ±48 when the sum needs it, up or down, and holds still while a node is
  dragged (it follows on release). Only a filter's slope may run off the bottom.
- **Label:** the model, its Alt when on, and MID or SIDE when the curve works on one of them.
- With Tolerance up the channels differ; the line is the left one's.
- **Cost:** the sum at once (0.1 … 0.6 ms), one slot curve per frame after that. The first
  curve of a model builds it: 2 … 11 ms, and 37 ms for the first in the process (measured 2026-12-25 on a busy
  machine), once the frequency map of the sample rate is fitted; that fit is shared by every network in the process
  (`FrequencyMap::prepare`). Before it was shared, the first curve stalled the editor for 0.1 … 0.9 s.
- **BYPASSED** (vermilion) or **EQ OUT** stands at the top of the window, clear of the nodes, when the curve is not heard;
  the curve fades to 35 % and the nodes with it.
- **Analyser** (`SpectrumAnalyser`): a Hann FFT of the last 8192 samples (16384 above 50 kHz) of
  `AnalyserFeed`, on the curve's points; 0 dB at the top, 84 dB down to the floor, tilted by 4.5 dB per octave
  about 1 kHz. Post is an area, pre a line. It falls when the transport stops. The audio
  thread writes the feed only while an editor is open: a pair's mean, or half its difference while Stereo is on Side,
  so what only the sides carry shows only there. A sample that is no signal counts as silence there, in the meters and
  in Drive's caption (`plugin/Measured.h`, DECISIONS.md, *Deviations* 20).
- On the **panel** the window is for looking: pointing at it reads frequency and gain. The nodes are the
  studio's, so a stray drag on the panel cannot change the sound (DECISIONS.md, *Provisional* 18).

### Nodes (studio)

| Gesture | Does |
|---|---|
| Drag | sideways the frequency, up and down the gain; lands on a stepped model's detents; 0 dB catches |
| Shift-drag | an eighth of the way, no catch |
| Wheel | Q (Passive: Atten on Low, Bandwidth on High-Mid); Shift for fine |
| Double-click | everything that keeps the slot at work back to flat (Passive's Low: Boost and Atten), a filter to Off |
| Dragging HP or LP past its last frequency (by 15 %, beyond the window's edge too) | Off; it waits at the window's edge |
| Right-click, F1 | the manual, as everywhere; moves nothing |

The first pointer down owns the drag (common/DESIGN.md, *One pointer at a time*); a second finger does nothing.
Pressing Shift in mid-drag, or letting go, moves nothing: a gain on 0 dB stays there, and a filter past its last
frequency, not yet Off, moves as soon as the pointer turns back.

One drag is one undo step. A parameter's host gesture opens when the edit first moves it, so one the edit leaves alone
is never touched (a host in touch or latch mode would write over it). A model or Alt change ends the drag: its positions
are the old model's. A working band's node is filled, a flat
one's hollow. The node under the pointer lights its band and outlines its card. On a dial (Passive) the node sits on
the band's own curve, since the gain is the network's; up is always more of what is heard: for Dip and Atten
dragging down turns them up.

## Studio view

![The studio view](../../docs/screenshots/20-studio.png)

- **MODEL:** the five models with their taglines (`ModelRow`, name over tagline: the kit's `SelectorRow` prints
  both on one line, too narrow for PROPORTIONAL), Alt, EQ IN and what the EQ works on.
- **CURVE:** the window with nodes; the analyser's mode and speed as chips.
- **Six cards**, one per slot, the same three rows as the panel's.
- **LEVEL:** input and output meters, Drive with the level in the circuit under it ("about +3 dBu in the circuit":
  the held block RMS as a sine's peak, 0 dBFS = +18 dBu, plus Drive), its AUTO GAIN
  switch, Output, Tolerance, Noise.

## Texts, tips and the manual

Tips are `Texts.h` (common controls) and `SlotFace` (slot controls, models, Alt), one per control for both
views. Every one names its entry in `ManualMap.tsv`; the self-test fails on one the map lacks.
User-facing text says what a control does to the sound, in plain words, and names no hardware.

## Animation, caching, state

- Lamps fade in 80 ms, scales crossfade on a relabel; nothing else moves by itself but the spectrum and the meters.
- Cached per physical scale: the panel, knob bodies, key faces, the curve window's bezel, screen (grid) and glass.
  The curves and the spectrum are drawn per frame, only when they moved. `animateFrame` 0.55 ms.
- UI state keys (`UiState.h`, never rename from 1.0): the shared ones (`common/plugin/UiState.h`) and `advancedOpen`,
  `analyserMode` (0 off, 1 post, 2 pre + post; absent = post), `analyserSpeed` (0 slow, 1 medium, 2 fast; absent =
  medium). The analyser is a view setting: in no preset, not undoable.

## Presets

`FactoryPresets.cpp`: 40 in seven categories (Utility, Drums, Bass, Vocals, Guitars, Keys & Synths, Bus & Master),
written in the model's own units and turned into knob positions; `ViridianTests "[presets]"` checks that each names
values its model has. They store the sound only, not Bypass or the analyser.

## Files

| File | Role |
|---|---|
| `Theme`, `StudioTheme.h` | palettes, panel finish, both layouts |
| `SlotFace` | what a slot control says on a model: legend, scale, tip |
| `KnobScale` | a knob's printed scale, crossfading |
| `CurveModel`, `CurveDisplay` | the responses; the window with its nodes |
| `SpectrumAnalyser`, `plugin/AnalyserFeed.h` | the spectra; the samples from the audio thread |
| `MainPanel`, `AdvancedDrawer` | the panel, its deck |
| `StudioPanel`, `ModelRow` | the studio view, its model list |
| `PanelController` | meanings, curve and analyser for both views |
| `Header`, `ViridianEditor` | the kit's header with Viridian's texts; the editor |
| `Texts.h`, `ManualMap.tsv` | tips; each control's manual section |
| `FactoryPresets` | presets and their format |

## Snapshot tool

`docs/screenshots/` keeps only the scenes the docs show; `tools/release.py screenshots viridian`
re-renders them through oxipng (`docs/RELEASING.md`, *The screenshots*).

```
cmake --build build-dev --target ViridianUiSnapshot
xvfb-run -a build-dev/plugins/viridian/tools/ViridianUiSnapshot_artefacts/Release/ViridianUiSnapshot <scratch dir>
… ViridianUiSnapshot <scratch dir> --selftest
VIRIDIAN_SCENE=studio … ViridianUiSnapshot <scratch dir>      # only the scenes with that in their name
```

The self-test covers: contrast, knobs (drag, reset, detents), relabelling by model and Alt, printed scales,
the curve window (read-out, scale), the analyser with a tone played through the plugin, the deck, the studio view
(nodes, off past the edge, wheel, undo, a second finger, Shift in mid-drag, the view gone in mid-drag), presets, and the kit's checks (lamp keys, tips, manual links, focus order).
Paint times here come from a software renderer on a busy machine (warm repaint 82 ms at 1x, 382 ms at 2x on
2026-12-25) and are not comparable with Umber's; measure on a quiet one before drawing conclusions.

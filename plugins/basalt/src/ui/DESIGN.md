# Basalt UI design: the workbench on one ruler

Basalt's editor on the tools lane's workbench kit (`common/ui/workbench/`, common/DESIGN.md, *Workbench*). The
parts and the main view are PLAN.md's (*UI: the workbench*, Settled 8); the arrangement below is Settled 88 (M4,
confirmed on 2026-12-25).

## Identity

**One dB ruler.** Histogram, timeline, curve and meters stand side by side, equally tall, on one scale from 0 to
−60 dBFS. A level sits at the same height in all four, and a dB of reduction is as long as a dB of level. So
Threshold is a single line: across the histogram, through the timeline, into its point on the curve. It can be
dragged in the first two as a line and in the third as a point.

- **Canvas and palette:** the workbench's Navy and the lane palette, Dark and Light. No colour of Basalt's own
  (Settled 83).
- **Amber is what Basalt takes:** the reduction, the threshold, the part of the histogram above it, the GR meter.
- **The second accent is what it adds:** Upward's lift, its curve, Floor.
- **Caution coral only for Bypass,** as every workbench plugin.

Rejected: Halite's square display over a separate meter scale (the reduction then reads on a second scale, and
the eye converts); the curve as an inset on the timeline (too small to drag at the minimum size); the histogram
as a horizontal strip (its threshold would run the other way from the timeline's).

## Tokens

The kit's alone (`brand()` in `Theme.cpp` gives only the name and version). Three strengths are Basalt's:

| Constant | Value | Why |
|---|---|---|
| `peakAlpha` | 0.5 | on a dB scale a level fills most of the plot, so only its RMS core takes the full tone |
| `reductionAlpha` | 0.45 | the reduction's fill lies over the waveform, which stays readable through it |
| `bypassedAlpha` | 0.4 | what Basalt would take, not taking it now |

Contrast: every pairing is the lane palette's, checked by the kit (`checkContrast`). The type is the kit's.

## Layout

Computed from the window's real size (`BasaltEditor::computeLayout`).

| Area | Size |
|---|---|
| Header | 44 px (40 compact) |
| Levels | 148 px, from the header to the bars; hidden by the toolbar's sidebar button |
| Meters | 114 px at the right, the same height |
| Toolbar | 34 px (32 compact) between them; the levels and the meters carry their titles in the same row |
| Curve or Key EQ | square while there is room, at most two fifths of what is left, at least 290 px |
| Timeline | the rest, 1 px of `line` before the curve |
| Advanced row | under the display when More is open; 34 px a row (30 compact), wraps on a narrow window |
| Control bar | 162 px (134 compact), two rows |
| Status line | 28 px (26 compact) |

- **Default 1240 × 700, minimum 960 × 520,** maximum 3840 × 2400, no fixed aspect. ⚙ › Window size: Small
  1000 × 560, Medium the default, Large 1600 × 900.
- **Compact below 600 px tall.** The discs are the compact ones (60 / 46 px) there and below 1130 px wide.
- **The plots** keep 10 px over 0 dBFS (a level above it runs into the margin) and 20 px under −60 for the axis.
  Grid lines every 6 dB where they keep 24 px apart, else every 12.

## Parts

| Part | File | Contents |
|---|---|---|
| Header | kit `Header` | cube and name, preset field, A/B, undo, redo, latency (its menu switches Normal and Live), Bypass, ⚙ |
| Toolbar | `DisplayToolbar` | the levels' toggle, the legend, zoom (2, 4, 6, 8, 10 s), freeze; over the curve, Curve or Key EQ |
| Levels | `LevelPanel` | how often each level occurred |
| Timeline | `TimelineView` | input, output, reduction over time |
| Curve | `CurveView` | the model's curve now, its handles, the dot |
| Key EQ | `KeyEqView` | the key's spectrum, the filters' response, three handles, five fields |
| Meters | `MeterStrip` | In, GR, Out |
| Control bar | `ControlBar` | the controls below |
| Advanced row | `AdvancedRow` | Look-ahead, Stereo, Stereo link, Key, Output |
| Status line | kit `StatusLine` | the help of what is under the pointer; right, Model · Stereo · look-ahead · Character |

**Timeline.** Right to left. The input's peak in `signal` at half strength around its RMS at full; the output's
peak as a line in `text`; the reduction hanging from 0 dB in the accent, a lift standing on the bottom in the
second accent. While the key is not simply the input (side chain, or a key filter) its peak runs along as a thin
line in the first categorical colour. Each pixel column covers at least 20 ms, so a bass reads as a level. What
was played under Bypass keeps its reduction at 40 %, and stays so afterwards.

**Curve.** Input across, output up, from the plug-in's own model (`staticReduction`), so a capped ratio, Vari-mu's
rising one and the threshold that moves with Ratio in VCA and FET are drawn as they are. Between the curve and
the 1:1 diagonal the accent at 18 %. The dot is the level now (10 ms) and what the model makes of it, 30 times a
second, with a trail of 24. It leaves the curve while the ballistics are still moving: that is what it is for.

**Levels.** One bar per dB, the last 30 s, counted ten times a second; a bar is in the accent where the
model's settled change is over 0.1 dB (`BasaltController::settledChange`), not simply past the line: a knee, and VCA's
and FET's moving threshold, start elsewhere. After a Learn it holds the 8 s that were learned, with the reduction at
each level as a line (24 dB across). The caption carries Learn's state: *learning*, *no audio yet*, then *learned*,
*too quiet* or *out of reach* until the next edit or a click.

**Key EQ.** Takes the curve's place, so the timeline stays in view. The spectrum before the filters (171 ms windows at 48 kHz, a sixth
of an octave a point, 15 times a second), the filters' response in dB over ±24, a handle each for HPF, LPF and
bell, and all five values as fields under it. Dragging a handle plays the key until it is let go, then Listen
returns to what it was.

**Meters.** In and Out: the peak bar falling 20 dB in 1.5 s, RMS (300 ms) over it, the hold as a 2 px line, one
bar for a mono bus. GR hangs from 0 dB; for Upward the lift stands on the bottom. The holds in figures below; a
click resets one. 30 Hz at most, figures 10 Hz.

**Control bar.** Row one is what the sound is made by: Model with VCA's detector, at the right Character with
Drive, Pre / Post and Link. Row two is the compressor in the order the signal meets it: Learn and Target,
Threshold (large), Ratio, Knee, Attack, Release with Auto, Range, Floor, Gain with Auto, Mix with its padlock;
at the right Listen and More.

- **A control the model does not read stays and stays editable, drawn quieter** (Floor outside Upward, the
  detector outside VCA, Auto Release in FET and VCA RMS, Drive with Character off). Nothing moves when the model
  changes, and a value set in advance is kept.
- **The padlock** (`LockButton`) beside Mix is the preset manager's mix lock: presets and A/B leave Mix alone.
- Learn fills from left to right while it listens and reads *Listening*; a press then cancels it. With no audio coming
  in for half a second the status line says so once.
- Auto Gain's figure stands under its button while it is on, worked out from the curve, so it is right with no audio.
- Gain's arc grows from 0 dB at the top.

## Interaction

The kit's rules (common/DESIGN.md, *Workbench*, *Controls*): one gesture and one undo step per drag or burst of
wheel or key steps. Basalt's own:

- **On the display** (`DisplayDrag`) nothing happens for the first 3 px; then a drag is one gesture on one
  parameter. Shift moves a fifth as far, from where the value is when it
  goes down or up; in the Key EQ from where the handle stands, so past its range's end it moves as soon as the pointer
  turns back. The first pointer down owns the drag (`PressOwner`); a second finger does nothing, its double tap neither (Key EQ too). A double-click on a line or a handle resets it. The line grabs within
  5 px, a handle within 9 (Key EQ 10).
- **Curve handles:** Threshold and Floor sideways, Ratio up and down at the curve's far end, the knee's two ends
  sideways and symmetrically about `DynamicsModel::bendDb`, where the curve bends (not Threshold in VCA and FET). Ratio is solved on the model's own curve (`ratioFor`), so the handle stays under the
  pointer whatever Knee, Range or a cap do; where they end the change, the Ratio that is there stays. Where more
  Ratio can mean less reduction (FET), no output level names one Ratio, so the handle moves Ratio's own travel, 200 px for
  all of it, down for more. VCA near 0 dBFS is steep (Threshold −6: 4:1 to ∞ within 4 px); Shift or the knob
  is the way there. A Floor under
  −60 dBFS waits at the left edge.
- **A right button** opens menus and resets nothing.
- **Key EQ handles:** HPF and LPF sideways, the bell both ways, the wheel over it turns its Q.
- **Gestures never nest.** A drag on a display, the Key EQ's wheel and Learn's button first close the controls' open
  bursts of steps (`BasaltController::endBursts`). Learn's result waits while any control is held.
- **Freeze** keeps a copy of the history, so the picture outlasts the 41 s the live one holds.
- **Listen and Bypass** are host gestures but no undo steps, as their parameters are.
- **F1** grows the status line's help into the kit's manual card (`ManualMap.tsv`: every control and display).

## UI state keys

In the session's `UI` child, next to the shared preset and A/B keys. Frozen from 1.0.

| Key | Type | Default | Meaning |
|---|---|---|---|
| `timelineZoom` | float, seconds | 6 | the timeline's window, 2 … 10 |
| `levelsShown` | bool | true | the level histogram |
| `keyEqShown` | bool | false | Key EQ in the curve's place |
| `advancedOpen` | bool | false | the Advanced row |

Freeze is not stored. Theme and window size are the user's, never the session's (`UserSettings`).

## Accessibility

Tab order: header, toolbar, Key EQ's fields while shown, Advanced row while open, control bar (row one, then row
two). Timeline and curve are pictures (`AccessibilityRole::image`) and no Tab stops: every handle on them is a
parameter a knob or field offers too. Every focusable control has a title and its help sentence.

## Rendering

- **The timeline** is an opaque ring image drawn column by column with the kit's `raster::`; a scroll draws only
  its new columns. Records map to columns in integer arithmetic (`ColumnMap`), so a scrolled image equals a full
  redraw pixel for pixel (the self-test). Labels, chips and dashes are cached.
- **The curve, its line and handles** are one cached image; a frame asks only for the dot's and trail's area.
- **Key EQ** caches its grid and the response's outline and repaints from the highest point that moved down. One
  complex FFT serves both channels.
- **`DisplayModel`** is the editor's one reader of the feed (`src/dsp/feed/NOTES.md`), updated first in each
  frame. Allocated when the editor opens, nothing per frame.
- **With no audio, or with silence playing, nothing repaints** once the window has scrolled clear.
- **Cost** at 200 % on a virtual display (budget 5 % of a core, Halite Settled 117): 3.5 % with the curve, 4.6 %
  with Key EQ (2026-12-25; 5.1 % before the spectrum went from 20 to 15 updates a second).

## Snapshot tool and self-test

`tools/ui_snapshot` (`BasaltUiSnapshot`) renders scenes through the real processor fed a synthetic programme
(`Programme.h`): the default at 100, 150 and 200 %, the minimum size, Upward, Key EQ, Bypass, Learned and the
Advanced row, each in both themes; every model, Learn listening, no levels, mono, a quiet input, large, wide and
low, two menus, the manual card, keyboard focus. Then the timing. Learn's solve, spread over ticks by wall time in the
editor, finishes within one frame here, so a scene comes out the same on every run.

`--selftest` checks contrast; the layout at nine sizes; that every field shows its longest value; focus order,
titles and help; the threshold line at one height in histogram, timeline and curve; the dot against the curve for
every model; Key EQ's response against the filters themselves; a scrolled timeline against a full redraw;
partial repaints against full ones; meters and holds; every control's gesture and undo step; Shift in mid-drag and past the range's end, a second finger, its double tap, a press whose release got lost; the padlock; Auto Gain's figure; Learn
from press to undo, cancelled and waiting; themes, a restored session, the manual card; no repaints when idle; the editor opened and
closed between blocks.

```sh
cmake --build build-dev --target BasaltUiSnapshot
T=build-dev/plugins/basalt/tools/BasaltUiSnapshot_artefacts/Release/BasaltUiSnapshot
xvfb-run -a -s "-screen 0 4000x2600x24" $T <scratch dir> --selftest
xvfb-run -a -s "-screen 0 4000x2600x24" $T <scratch dir>              # every scene; BASALT_SCENES=04 only those
BASALT_TIMING_ONLY=1 xvfb-run -a -s "-screen 0 4000x2600x24" $T <scratch dir>
```

`docs/screenshots/` keeps only the scenes the docs show: `tools/release.py screenshots basalt`.

## Files

| File | Role |
|---|---|
| `BasaltEditor` | the editor on the kit's `EditorShell` and `PresetMenus`: layout, frame clock, what Learn's outcome says |
| `BasaltController` | the kit's `Controller` with Basalt's help and steps, the modes, the latency, the UI state |
| `DisplayModel` | the one reader of the feed: history, histogram, meters' ballistics, the dot |
| `DisplayScales.h` | `Ruler` and `ColumnMap`, apart from any component |
| `DisplayParts` | `DisplayDrag`, `ThresholdLine`, the ruler's labels |
| `TimelineView`, `CurveView`, `KeyEqView`, `LevelPanel`, `MeterStrip`, `DisplayToolbar`, `ControlBar` | the parts |
| `Help`, `ManualMap.tsv`, `UiState.h`, `Theme` | help texts, links into the manual, the frozen keys, the three strengths |

# Galena UI design: the workbench, layout A "Scope"

Galena's editor on the tools lane's workbench kit (`common/ui/workbench/`, common/DESIGN.md, *Workbench*). The
look and the layout come from the mock canvas (https://claude.ai/artifact/FU7CPzLpj9EHN3TykZeqyu, layout A
"Scope", approved 2026-12-04, PLAN.md Settled 24) with the curve inset removed: the kit's header, a toolbar over
the scope and the meters, the control bar. No status line: help comes as a card beside the control (Settled 84),
and F1 grows it into the control's manual section (Settled 125 and 126).
The decisions behind this page are PLAN.md, Settled 81–98, and for Input, Learn and Auto Gain's read-out 114–116 and 118–120.

## Identity

- **Canvas and palette:** the workbench's Navy and the lane palette, Dark and Light (common/DESIGN.md, *Tokens*,
  *Lane palette*). Galena brings no colour of its own (Settled 124; the lead-blue cyan of Settled 25 is gone).
- **One accent, the lane's amber.** In Dark it is fill and ink at once. In Light the fill reads too faint on the
  paper for a mark, so it splits: the fill for areas (the removed part, the chip), the dark ink for every mark and
  accent text, and the removed part carries an ink edge.
- **Caution coral only for Bypass**, as every workbench plugin.
- The scope is the window: what the clip takes is the one thing in colour on it.

## Tokens

The kit's tokens alone (`brand()` in `Theme.cpp` gives only the name and version). Where Galena puts the lane's
accent:

| Token | Dark | Light | Used for |
|---|---|---|---|
| accentFill | #f0b44c | #f2b44a | the removed part in the scope, the Ceiling's chip, the cube |
| accentText | #f0b44c | #8f5600 | the Ceiling's dashed lines, knob arcs, the Clip bar and read-out, the Auto Gain lamp, Learn and Delta on, the Ceiling's read-out, focus rings |
| removedEdge | transparent | #8f5600 | the removed part's outer pixel (Light) |
| selectedTint | #2a2418 | #fdf3e1 | Learn and Delta latched on |

Where the Navy tokens go: `background` the window and the toolbar, `surface` the header and the control bar,
`canvas` the scope, `panel` the meters' strip, `track` the meters' tracks and the Mode well, `raised` the knobs'
discs, the fields, the Auto Gain pill and the help card, `line` borders, `lineSoft` the scope's −6, −12 dB grid,
`zeroLine` the scope's centre and 0 dBFS lines, `signal` the kept signal's peak, `signalCore` its RMS core,
`meterPeak` and `meterRms` Out's bars, `secondary` titles, labels, captions, the latency and the scope's dB
labels, Auto Gain's read-out while it is off and the Clip read-out in Bypass, `caution` Bypass engaged.

### Contrast

Every pairing Galena draws is one of the lane palette's, which the kit lists (`theme::contrastPairs`) and the
self-test checks in both themes (`checkContrast`, common/DESIGN.md, *Lane palette*): text at 4.5:1 or more (`text`
and `secondary` on every ground, the accent's ink as text on the surface, the panel and the tint, the chip's
`onAccent` on the fill, caution on its tint), marks at 3:1 or more (the focus ring, the knob arcs, the dashed lines
on the canvas, the lamp on its pill, the Clip bar and its hold line on their track, the signal on the canvas, the
RMS bar on its track, the removed part on the canvas: Dark's fill itself, Light's ink edge). Galena has none of
its own. Closest pairs: as the self-test prints them (*Snapshot tool*).

## Type

The kit's: Inter for words, JetBrains Mono for figures (`type::`). Part titles are tracked capitals (10 px
Medium, "SCOPE", "OVERSAMPLING", "CLIP", "OUT"); the fields' labels 10.5 px in `secondary`, their values mono
11 px in `text`; the scope's dB labels mono 9.5 px; the chip mono Medium 11 px; the meters' read-outs mono 11.

## Layout

Computed from the window's real size (`GalenaEditor::computeLayout`), as Halite's.

| Area | Size |
|---|---|
| Header | 44 px (40 compact) |
| Content | 10 px under the header (6 compact), 12 px at the sides, 12 px over the control bar (8 compact) |
| Toolbar | 28 px, then 8 px |
| Scope | the rest, beside the meters with 8 px between; 804 × 322 at the default size |
| Meters | 84 px wide, the scope's height |
| Control bar | 136 px (112 compact), the window's width |

- **Default 920 × 560** (the mock), **minimum 760 × 420** (the six cells of the control bar at full size
  need 744 px; Settled 114; the scope keeps 644 × 218 there), maximum 3840 × 2400, no fixed aspect.
- **Compact below 480 px tall:** the header 40 px, the bar 112 px, the discs 60 / 46 px (the kit's compact
  sizes), the Mode well compact.
- **The toolbar** lays out from both ends: on the left "SCOPE" and the window; on the right the latency, as
  wide as its longest reading ("0.15 ms"), then Filter, Render and Live fields, each as wide as its label and its
  widest value, so neither a new value nor a new latency moves a field; then "OVERSAMPLING", which gives way
  first when the row is short.
- **The control bar** spreads its six cells across the window: the mock's 40 px at each end on a wide window
  (12 at the least), what is left split evenly between the cells (8 px at the least). Every control centres
  on one line, the Ceiling disc's centre; captions and the Auto Gain read-out sit 5–6 px under their control.
  The first cell holds the Input disc and Learn 2 px to its right.
- **Window sizes** in ⚙ › Window size: S 800 × 488, M 920 × 560, L 1150 × 700, XL 1380 × 840 (the default
  × 0.87, 1, 1.25, 1.5).

## Parts

| Part | File | Contents |
|---|---|---|
| Header | kit `Header` | cube and name, preset field (Default and user presets), A/B, undo, redo, Bypass, ⚙ (Theme, Window size, Help…). No latency: the toolbar has it |
| Toolbar | `DisplayToolbar` | "SCOPE" and the window (1, 2, 3, 5, 10 s); "OVERSAMPLING", Live, Render and Filter as labelled drop-down fields (`FieldButton`), the latency |
| Scope | `ScopeView` | the input scrolling right to left, mirrored, the kept signal, what the clip removes, the Ceiling's lines and chip |
| Meters | `MeterStrip` | Clip and Out with their read-outs |
| Control bar | `ControlBar` | Input and Learn, Ceiling, Mode, Auto Gain (`LampButton`) and its read-out, Output, Delta and its caption |
| Help card | `HelpCard` | a control's name and sentence |

**Toolbar fields.** Each shows the factor **in effect** at the session's rate, after the cap (Settled 27): Live
32× reads "16×" at 96 kHz. The menus tick the choice the session keeps and note a choice above the cap with what
runs ("32×  (16× at 96 kHz)"). The Filter field reads "Linear" or "Minimum"; its menu says "Linear phase
(2.0 ms)", "Minimum phase (0.15 ms)" at the rate. The latency read-out is what the host is told,
`1000 · T / rate` ms, one decimal, two under 1 ms (2.0 ms at the defaults at 48 kHz, 0.97 at 96 kHz).

**The scope.** The signal after Input (the feed stores it times Input's gain, and the Ceiling c: src/dsp/feed/NOTES.md),
so turning Input up pushes it towards the Ceiling's lines and the dB labels are dBFS of that signal. Linear
amplitude about the centre line: 0 dBFS 10 px inside the top and bottom edges (less on a
low scope), the input's positive extremes up, its negative extremes down; a stereo bus draws the louder
channel each way (the larger positive, the lower negative). Grid lines at −6 and −12 dB both ways in
`lineSoft`, −18 and −24 too where their labels keep 13 px apart; the labels at the right edge on a backing of
the canvas (the newest signal runs under them); the centre and 0 dBFS lines in `zeroLine`. Each pixel column
shows the records of its own stretch of time, or the 40 ms up to its end where that is longer (Settled 85):
one period of 25 Hz, so a bass down to there reads as an envelope, not as a comb of single half-waves (each
half of the scope draws one sign's extremes, so a window shorter than the period misses some of them); the
window reaches back, so an attack is drawn where it happened and a decay holds each period's peak, a step per
period on a wide window. In each column:

- the kept signal (after the safety clip, before Auto Gain and Output) as its peak in `signal` around its RMS
  over the column's records in `signalCore`;
- **what the clip removes**, from the kept peak out to the input's, in the accent fill (90 %), only where the
  input passed the knee (`t · c`) of the mode it was clipped in: the resampler reshaping a peak under the knee
  is no cut. Light outlines it in the ink, joined to the column before so a steep flank stays outlined;
- input over 0 dBFS runs into the margin and stops at the edge, Input turned up as drive included (Settled
  120): the scale stays put so the Ceiling's lines and the grid do not move as Input turns, and the Clip meter
  reads how deep the clip goes.

**The Ceiling** is two dashed accent lines (6 on, 4 off, 1.5 px) at ±Ceiling, from the parameter (not the
delayed curve), with a value chip in the accent fill near the right end of the upper line ("−3.0 dB"), kept
inside the scope. In **Bypass** the removed part is drawn at 40 %: what Galena would take, not taking now. Delta
changes nothing in the scope (it shows the clip, whatever is heard). **The history keeps how it was clipped**
(Settled 96): each record carries whether its input passed the knee of the mode then and whether Bypass was
on, so a Mode switch or Bypass changes the scope from that moment on and leaves the past as it was. Input does
the same by construction: each record carries the gain it was read with.

**Meters.** The strip is a `panel` card with rounded corners, "CLIP" and "OUT" at the top.

- **Clip** (14 px track): the reduction hanging from the top over 24 dB in the accent's ink: per frame the most
  any column took off (the feed's `clipDb`, counted only where the input passed the knee, as the scope's removed
  part), released at 30 dB/s; the most since the last reset as a 2 px line in the full ink (4.68:1 on Light's
  track, a mark's 3:1 met); its read-out, the hold, under it in the ink ("−6.8"; "0.0" in `secondary` when
  nothing was clipped). In Bypass the bar and the line dim to 40 % and the read-out turns `secondary`, as the
  scope's removed part: what Galena would take, not taking now.
- **Out** (two 8 px tracks, one 12 px bar for a mono bus): 0 … −48 dBFS, the peak bar in `meterPeak` falling
  20 dB in 1.5 s, the RMS bar (300 ms) in `meterRms` over it, the hold as a 2 px line in `text`; the read-out
  the higher channel's hold ("0.0", "+4.5", "−∞").
- A click on a meter resets its hold. The bars repaint at 30 Hz at most and only when a bar moved half a pixel;
  the figures change at most ten times a second.

**Control bar.**

- **Input**: the kit's small disc (56 px), **bipolar** like Output (its arc from 0 dB at the top), the read-out
  with its unit and sign ("+4.5 dB"), "Input" under it.
- **Learn**: the kit's `ToolButton` with the word, 24 px tall, beside the Input disc, latched while it listens
  (`selectedTint` fill, the ink's border and word, as Delta). Its rules: *Learn*, below.
- **Ceiling**: the kit's large disc (76 px), its arc from the start, the read-out short and in the ink.
- **Mode**: the kit's segmented well (Hard, Soft, Smooth, Warm) with "Mode" under it. The segments take their
  text's width (the kit's rule), not the mock's 72 px each.
- **Auto Gain** (`LampButton`): a raised pill 32 px tall with an 8 px lamp, the accent's ink when on and
  `zeroLine` when off, and its name. Under it the gain for the current Input and Ceiling, exactly
  −Ceiling − Input dB in 0.1 dB with its sign ("+6.0 dB", "−4.0 dB", "0.0 dB"), in `text` while on and
  `secondary` while off (readable, 4.5:1 or more: it says what switching on would do; the dark lamp says it is
  off; Settled 90, 116).
- **Output**: the kit's small disc (56 px), **bipolar**: its arc grows from 0 dB at the top either way
  (`RingKnob::setArcOrigin`, Settled 89).
- **Delta**: the kit's `ToolButton` latched: `selectedTint` fill and the ink's border and word while on; "hear
  what's clipped" under it.
- **The knobs' focus ring** is open at the bottom like their track (Settled 98; the kit's own since Halite's
  issue #46): a 1.5 px `focus` arc over the track's 270°, midway between the track and the disc, ending above the
  read-out on both rails. A full circle crossed the read-out and its figure; an arc outside the track left the
  knob's box at the top and was cut off at 12 o'clock.

**The help card** (Settled 84). After the pointer or the keyboard focus has rested on a control for 0.6 s, a
raised card (radius 8, 1 px `line`) shows its name (SemiBold 11) and its sentence (`secondary`, 10.5), at most
300 px wide, centred on the control: above a control in the bar, below one elsewhere; over the scope and the
meters it follows the pointer. Leaving the control, a press, a menu or a dialog takes it away; moving inside the
scope from the picture to a line changes the words without a new wait. It never takes the mouse and is hidden from
assistive tech (every control carries the same sentence as its description).

Where the manual has the control's entry (`ManualMap.tsv`: every control, the scope, the meters, the toolbar and
the header), the card ends in a line, **Manual ›** in `secondary` (10.5) and the F1 keycap, 20 px under the
sentence: not a link (the card takes no mouse), it says what F1 does. **F1** grows the help in place into the kit's
manual card (common/DESIGN.md, *Workbench*, *The manual card*: 460 px, the control's name, its value, its
sentence, the section or its *Controls* row, *See also*, Full manual ↗), and the small card stands aside while it
is open. F1 again opens the section online. While it is open, the pointer resting on another control for the small card's 0.6 s moves the card there, or closes it where that help has no entry (common/DESIGN.md, *Workbench*, *The manual card*). The same card opens from a control's right-click menu (**<Name> in the
manual**) and from the keyboard. Mode links its *Controls* row, with *The four modes* under See also: that
section's table has five columns, which the card shows as a line to the full manual (Settled 126). The scope
and the meters are displays: where nothing beside them holds a card with its section (the minimum size), the card
covers them, off the pointer's spot or, from the keyboard, their top edge. The toolbar's
fields tag the factor in effect, as they show it.

## Controls and interaction rules

The kit's (common/DESIGN.md, *Workbench*, *Controls*): every edit a host gesture, a drag or a burst of wheel
steps or arrow keys one gesture and one undo step, focus rings for the keyboard only. Galena's own:

- **Input, Ceiling and Output step half a dB** a notch or arrow key, Shift 0.1 dB (a fifth of it, the parameters' step).
- **The Ceiling's lines**: either line, or the chip, grabs within 5 px (the pointer turns to the up-down
  cursor); the drag begins after 3 px and is one gesture and one undo step on the Ceiling parameter. The line
  follows the pointer: the height maps to the dB whose amplitude lies there, mirrored for the lower line, clamped
  to 0 … −24 dB. Shift moves a fifth as far. Pressing it or letting go in mid-drag moves nothing: the drag goes on from
  where the line is (`grabOffset` measured anew), so after a fine drag, or past the range's end, the line moves with
  the pointer at the distance it has by then. One pointer at a time: a second finger does nothing until the first lets go. A double-click on a line or the chip
  resets the Ceiling. A press anywhere else on the scope does nothing.
- **Mode, Auto Gain** are undo steps; **Delta and Bypass** are host gestures but no undo steps (as their
  parameters: PLAN.md, *Parameter IDs*).
- **Learn** (`GalenaController::startLearn`, `tickLearn`, `stopLearn`; Settled 115, 119): a press resets the
  processor's learn peak and opens one host gesture on Input; each frame the frame clock reads `learnPeak()` and,
  where `params::inputForPeak` gives a value 0.1 dB or more from Input's, writes it inside that gesture. The
  undo recorder records a gesture when it ends, so the whole Learn becomes one undo step when it stops:
  `stopLearn` opens a new transaction first whenever Learn wrote, so it is a step of its own after any edit made
  while it listened (another control edited meanwhile leaves Learn listening); a Learn that sets nothing leaves
  no step. A second press ends it; so does the editor closing, a hand on the Input knob (its binding ends Learn
  before its own gesture, and Learn's button ends the knob's open burst of wheel or arrow steps before its own:
  the two never nest), undo and redo (the editor's keys and the header's buttons end Learn before they act, so
  an undo takes back what Learn set), and anything else moving Input (a preset, A/B, the host): Learn compares
  Input with what it last wrote. Bypass changes nothing: the peak is the raw input's. Undo and redo, from the keys or the
  header, run `GalenaController::undo` and `redo` (the kit's `Controller` hooks), which end Learn first. While a
  Learn listens with Input moved from where it started, the header offers Undo, an empty history or not, and greys
  Redo, which would find nothing after Learn's step (`canUndo`, `canRedo`; issue #49); a Learn back at its start
  holds no step, so neither changes. Both follow the frame clock's header update, which repaints only on a change.
- **Oversampling** choices are the session's state (Settled 28), one undo step each, with presets and A/B.
- **The scope's window** is UI state: no undo step.
- **Menus** open under their field. Ctrl/Cmd+Z undoes, Ctrl/Cmd+Shift+Z or Ctrl/Cmd+Y redoes; F1 grows the help
  into the manual card, F1 again opens its section online; Escape closes the manual card, then a dialog, then the
  help card. ⚙ › Help's dialog has **Manual ↗** (the manual's top online).

## Settings (the user's, never the session's)

The kit's `UserSettings` in Galena's settings file: the theme (Dark, Light, System; System follows the
desktop's dark mode where JUCE can read it, otherwise Light) and the window size, saved 600 ms after a resize
settles. A theme chosen in one window restyles every open Galena editor. All of it, with ⚙, the keys, the
preset and A/B menus and following a restored session, is the kit's (`EditorShell`, `PresetMenus`;
common/DESIGN.md, *Workbench*, Editor shell).

## UI state keys

In the session's `UI` child (`GalenaProcessor::getUiState()`), next to the shared preset and A/B keys. Frozen
from 1.0: never rename them or change their type.

| Key | Type | Default | Meaning |
|---|---|---|---|
| `scopeWindow` | float, seconds | 3 | the scope's window, 1 … 10; the menu offers 1, 2, 3, 5, 10; anything else that is not a number reads as 3, out of range clamps |

## Accessibility and focus

- **Tab order:** the header (preset field, its arrows, A/B, undo, redo, Bypass, ⚙), the toolbar (the window,
  Live, Render, Filter), the control bar in the signal's order: Input, Learn, Ceiling, Mode, Auto Gain, Output,
  Delta.
- **The scope is a picture** (`AccessibilityRole::image`) and no Tab stop: its lines are the Ceiling knob's
  parameter, which the knob alone offers (PLAN.md, *UI*).
- Every focusable control has a title and its help sentence as its description; Learn, Auto Gain and Delta are
  checkable buttons with their state; the fields' titles carry their value ("Live: 4×").
- The meters are titled and described, and answer a click only.

## Rendering

- **The scope** draws column by column into an opaque image at the window's physical scale (`opaque::make`,
  the kit's `raster::` spans): a ring where column `c` lives at `c mod width`, so a scroll draws only the new
  columns and a frame blits the ring in two pieces. Records map to columns in integer arithmetic (`ColumnMap`),
  so a column holds the same records however it was reached: a scrolled image equals a full redraw pixel for
  pixel (the self-test). It redraws whole only on a new size, scale, window, theme or a restart of the history
  (a new rate, a gap); a Mode or Bypass change draws the new columns only (Settled 96). The dB labels and the
  chip are cached images (`ChipCache`), the dashes too (`DashCache`); the rounded corners are four small masks
  in `background`. The paint path keeps the grid's rows and the levels in fixed arrays; the
  ring's two pieces are clipped images of the one ring (two small objects a frame, the kit's `opaque::draw`).
- **`ScopeModel`** is the editor's one reader of the feed (src/dsp/feed/NOTES.md), updated first in each frame:
  it mirrors the newest columns (2^14 records, more than 10 s and the envelope's margin at every rate) with the
  channels combined, each record marked with the knee it passed and Bypass as they were when it was read, and
  runs the meters' ballistics. Allocated when the editor opens; nothing per frame. A new feed epoch (a new rate;
  a new block size keeps counting) or a reader that fell behind what the feed holds restarts the history.
- **The meters** draw their panel, tracks and titles once into a cached opaque image, the bars and read-outs over
  it.
- **The frame clock** is the window's vertical blank (`VBlankAttachment`); every part compares what it would show
  with what it showed (or last asked to show) before it asks for a repaint. With no audio the editor repaints
  nothing; with silence coming (a host's stopped transport) neither, once the window has scrolled clear: the
  scope does not scroll a picture of silence over silence (`ScopeModel::lastAudible`, anything over −90 dBFS,
  under a tenth of a physical pixel on the tallest scope at 200 %; Settled 97).
- **Cost** at 200 % (the budget is Halite's: under 5 % of a core): measured by `GalenaUiSnapshot` (*Snapshot
  tool*), PLAN.md's M2 status line has the figures.

## Snapshot tool and self-test

`tools/ui_snapshot` (`GalenaUiSnapshot`): renders scenes through the real processor fed a synthetic mix bus
(`Programme.h`: kick, snare, hats and a bass line at 120 bpm, the drums peaking about +3 … +6 dBFS, so the
defaults clip; deterministic), four seconds before the editor opens, then a second of audio and frames together.
Scenes: the default in both themes (also at 75, 150 and 200 %), the minimum size, a low Ceiling, Delta, Bypass
(each in both themes), Hard, Smooth and Warm, Auto Gain off, a quiet programme (nothing clipped), mono, narrow,
wide and XL, the help card in both themes, the Live, Filter and ⚙ menus, 32× at 96 kHz (the field reads 16×, the
menu says why), Minimum phase, keyboard focus, Learn listening on a quiet programme under a −6 dB Ceiling (pressed as
the editor opens: the scope shows the quiet bus, then the bus brought up into the Ceiling), Input as drive with Auto
Gain off (Light), the grown manual card (`23-manual-*`: Auto Gain's section and Ceiling's row, Dark and Light, at
the default and the minimum size). A menu is drawn by the look's own menu drawing under its field (a
pop-up window does not stay open on a headless display without a window manager). The scenes are deterministic,
two runs the same bytes: the real pointer is parked in the screen's far corner, off the window, and vblank does
not drive the frame clock (`GalenaEditor::stopVBlankClock`), the scene's own frames do; the help-card scenes fail
(`scenes: FAIL`) when no card shows. Then the timing: 600 frames with the programme playing, each part that asked
for a repaint painted into an image at 2x, in this thread's CPU time; then 600 idle frames with no audio and 600
with silence playing, counting repaints; then full repaints cold and warm at 1x and 2x.

`--selftest` checks: contrast, both themes, and the lane palette's values; the layout at eight sizes from the minimum
760 × 420 to 3840 × 2400, 760 × 900 among them for the bar at full size in the narrowest window (the parts tile without overlap and inside the window, the scope at least 400 × 150, the toolbar's
and the bar's contents inside and apart, the compact breakpoint, the mock's sizes at the default, the chip inside
the scope at any Ceiling); Tab reaching every control in order, the scope no stop and a picture, titles,
descriptions, the toggles' state, the knobs' focus rings clear of their read-outs and labels (focused and
unfocused paint the same from the read-out down, at 1x and 2x, on both rails), every help text one sentence, the header's help; the help card (its delay,
place, hover and focus, leaving, its Manual › F1 line, standing aside for the grown card), ⚙ › Help's Manual ↗; the
kit's manual card checks (`checkManualCard`: every control mapped, F1 by pointer and focus, closing, the press
reaching the knob, the right-click item, placement at 760 × 420 and 920 × 560, contrast); the toolbar (the defaults' read-outs, the latency against the host's, a Live
choice one undo step, the Filter and the latency following, the window as UI state, not undoable, bad values);
the cap at 96, 192 and 44.1 kHz (the field against the factor the chain runs, the menu's note and tick); the
Ceiling's lines (on the 0 dBFS lines at 0 dB, a drag of either line to a dB's height setting it in one gesture
and one undo step, Shift, pressed and let go in mid-drag too, a second finger, double-click, a drag away from them, the chip, the one Ceiling in knob, lines and
chip); the scope's drawing (scrolling without a full redraw and equal to one, removed pixels with a hot programme
and none with a quiet one, Clip at 0 then, Bypass dimming what comes after it and not what came before, Bypass's
dimmed removed part, Smooth to Hard leaving Smooth's cuts, a steady 30 Hz sine's top edge flat within 1 px at
1 s and 3 s, the window's span, the 40 ms envelope ending at its column, Input turned up redrawing nothing of the past
and then pushing a quiet programme into the Ceiling);
the meters (Clip's reading and minus sign, Out's hold and RMS, a click resetting one hold, mono's one bar); Auto
Gain's read-out (−Ceiling − Input dB with its sign, against `params::autoGainDb` over both ranges); Input and Learn
(Input's arrow keys and drag each one gesture and one undo step; Learn on a sine peaking at exactly −10 dBFS setting
+10.0 dB, latched, one gesture from press to press, nothing moving afterwards, one undo step; a quiet groove: Input
following the louder hits, still one undo step; in Bypass; silence setting nothing and leaving no step; the Input
knob, or Input set from elsewhere, ending Learn; a Mode change leaving it listening, then two undo steps, Learn's
Input first; an arrow key on Input then Learn at once as two gestures, never nested ("BEBE"), and two undo steps;
Ctrl/Cmd+Z while Learn listens ending it and undoing its Input, not the edit before it, redo setting it again; the
header's Undo and Redo the same, Undo offered while a Learn that moved Input listens over an empty history (Redo
greyed then), neither changed by a Learn back at its start; the editor closing ending its gesture; `inputForPeak`'s
floor, clamp and rounding down); the
controls (Mode, Delta latching as a gesture and no undo step, Auto Gain an undo step, Space and Return on Delta and
Auto Gain once per press, a held key's repeats and a release a menu took, arrow keys, Ctrl/Cmd+Z);
a restored session bringing the window, the preset menu, the theme (the scope redrawn once), the window sizes;
no repaint in two seconds of frames with no audio, nor with silence playing, and the scope moving again when
audio returns; the editor opened and closed between blocks, reading on each time (a new block size between), and closed on the
desktop with a knob in keyboard focus; a
new rate with the editor open restarting the history at that rate.

```sh
cmake --build build-dev --target GalenaUiSnapshot
xvfb-run -a build-dev/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <scratch dir> --selftest
xvfb-run -a build-dev/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <scratch dir>
GALENA_TIMING_ONLY=1 xvfb-run -a build-dev/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <scratch dir>
```

`docs/screenshots/` keeps only the scenes the docs and the website show; `tools/release.py screenshots galena`
re-renders them through oxipng (`docs/RELEASING.md`, *The screenshots*).

## Files

| File | Role |
|---|---|
| `GalenaEditor` | the editor on the kit's `EditorShell` and `PresetMenus`: layout, reflow, frame clock, the help card (`helpShown`, `helpHidden`; the shell is the `HelpHost` and owns the manual card), Escape's order |
| `GalenaController` | the kit's `Controller` with Galena's help and steps, the oversampling state and the factor in effect, the latency, Auto Gain's figure, Learn, the UI state |
| `Theme` | `brand()` (name, version), Bypass's strength for the removed part |
| `UiState.h` | the frozen UI state keys |
| `Help` | every control's name and sentence |
| `ManualMap.tsv` | each control's link into `docs/MANUAL.md`, embedded with it (`docs/MANUALS.md`; `common/DESIGN.md`, *Manual*): every help ID (`helpIds`, the kit header's) |
| `ScopeModel` | the editor's one reader of the feed: the history mirror, the meters |
| `ScopeView` | the scope, `ColumnMap`, `ScopeGeometry` |
| `DisplayToolbar` (with `FieldButton`), `MeterStrip`, `ControlBar` (with `LampButton` and `InputBinding`, the Input knob's binding that ends Learn first), `HelpCard` | the parts |

From the workbench kit: `Widgets`, `Bindings`, `Header`, `Dialog`, `WorkbenchLook`, `UserSettings`, `DrawCache`
(with `opaque`), `Raster.h`, the fonts.

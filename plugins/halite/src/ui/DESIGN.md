# Halite UI design: the workbench

Halite is the first plugin of the tools lane, and its face is the lane's **workbench**: a flat,
software-style display that is the whole window, freely resizable, in a dark and a light theme
(how it is used: `../../docs/MANUAL.md`). Everything is drawn in code. Read `common/DESIGN.md` first,
its *Workbench* above all: Halite's editor is built on the lane's **workbench kit**
(`common/ui/workbench`: the Navy tokens, type and fonts, widgets, bindings, header, status line, dialog,
settings, the interaction and rendering rules), which was built here and moved to `common/` for Galena
on 2026-12-10, pixel for pixel. This file records what is Halite's own: where it puts the lane palette, its layout, parts,
displays, help texts and UI state. Halite also uses the shared `EditorController` (presets, A/B, undo,
parameter access, under the kit's `Controller`) and the snapshot tool's helpers (`common/testing`).

The layout and hierarchy follow mock board **E · Combined** (1200 × 720); the style is **Navy** (PLAN.md,
*UI restyle: Navy*: board S3 · Ink and the two final boards, one per theme), not pixel for pixel. M4 was
built in parts: the editor frame (header, toolbar, the parts' areas and reflow, control bar, Advanced row,
status line, kit, themes), the display (Timeline, Cloud, spectrum, meters,
*Display* below), the events sidebar with Learn, the presets and the settings (*Events sidebar*), and a
last pass of polish, performance and these docs (*Rendering*, *Performance*).

![Halite, dark](../../docs/screenshots/01-default-dark.png)

## Identity

- **Canvas and palette:** the workbench's Navy and the lane palette (common/DESIGN.md, *Workbench*, Tokens and
  *Lane palette*): navy ink in Dark, a cool paper in Light. Halite's amber and Harsh were chosen here and became
  the whole lane's palette, defined in the kit (*Settled* 172); Halite brings no colour of its own.
- **Ess is the lane's accent**, amber: the Ess band's cut and handles, the threshold, event tags, the Learn
  button, focus. **Harsh is the lane's second accent**, the same accent deeper: burnt orange.
  A line, an arc, a handle or a read-out uses the ink (`accentText`, `secondText`); an area uses the
  *fill*. In Dark they are one amber; in Light the fill (#f2b44a) reads 1.7:1 on the paper, so an area of it
  carries navy text or an ink edge (`removedEdge`: the removed part, the hanging cut), and every mark is the dark
  amber ink #8f5600 (N7). The few fills left bare are areas read by eye, never marks (*Contrast*).
- **The waveform in two tones:** the peak in `signal`, its RMS core in `signalCore` (brighter in Dark, darker
  in Light).
- **Caution** and **flat**: the kit's; besides the dialog's card, only the overlay sidebar's edge has a shadow.
  Band pills, event tags and value chips are fully round (PLAN.md, *UI restyle: Navy*, *Shapes and controls*).

## Tokens

`Theme.h`: Halite draws with the kit's tokens alone (common/DESIGN.md, *Workbench*, Tokens and *Lane palette*);
`brand()` in `Theme.cpp` gives only the name and version. Drawing code takes every colour from `theme::current()`.
Where Halite puts the lane palette:

| Token | Dark | Light | Used for |
|---|---|---|---|
| accentFill / accentText | #f0b44c / #f0b44c | #f2b44a / #8f5600 | the accent, the Ess band: areas (removed part, cut, chips, tags, Learn) / ink (lines, arcs, handles, dots, accent text) |
| secondFill / secondText | #c06a2e / #de8240 | #d9783c / #7a3212 | the second accent, the Harsh band: burnt orange |
| removedEdge | transparent | #8f5600 | the Ess removed part's outer pixel and the hanging cut's lower outline (Timeline), the Removed legend swatch's rim, the header cube's outline |
| selectedTint | #2a2418 | #fdf3e1 | an amber wash: a selected band pill, the marked event row, freeze held |
| focus | #f0b44c | #8f5600 | keyboard focus rings (the accent's ink) |

Where Halite puts the Navy tokens beyond the kit's table: `surface` also the Advanced row; `canvas` the spectrum,
the status line and the ring around a spectrum handle; `panel` the meters and the events sidebar; `secondary`
also the Harsh switch's knob off; `faint` also the "S" of a dimmed solo that is off; `signal` the waveform's
peak, the histogram's bars under the threshold and an ess left alone in the Cloud; `signalFill` and
`signalLine` the spectrum's input fill and output line.

### Contrast

The self-test computes the WCAG ratio of every text and read-out pairing the editor draws: the lane palette's
pairs, which the kit lists and every workbench self-test checks (`theme::contrastPairs`, `checkContrast`), and
Halite's own six (`theme::ownContrastPairs`: a solo's letter dimmed or hovered on its well, text on the dimmed
Harsh chip, the histogram's bars on the panel, Follow's sign lit, a changed place in the overview): 88 pairs in Dark and 89 in Light, text and values at 4.5:1 or
more, focus rings, the accent's lines and the display's lines and bars at 3:1 or more. Closest: Dark, the histogram's bars under the threshold on the
panel 3.17:1, the waveform on the background 3.29:1 and text on the Harsh fill (chips) 4.77:1; Light, the
waveform on the canvas 3.14:1, the RMS bar on its track 3.81:1, the accent's ink on a track 4.94:1 and
caution on its tint 5.01:1. The RMS core against the peak is printed, not gated (1.95:1 Dark, 1.97:1 Light):
the core is a tone inside the peak, not a mark on its own. `faint` makes no claim: only inactive things use it (a
disabled button, a dimmed value arc, the Spectral segment in Live, which the mode summary explains, and the "S" of a
dimmed solo that is off, whose name the status line gives); a dimmed
control that can still be edited keeps its label in `secondary`; the Harsh threshold chip, dimmed while Harsh is off,
takes `text` (6.4:1 in Dark, where `onAccent` read 2.45:1; *Settled* 161). The accent's fill in Light (#f2b44a) reads
1.7:1 on the background and 1.6:1 on the canvas, so no mark relies on it: lines, arcs, handles, dots, the Harsh switch
and text use `accentText` / `secondText`, and the Ess removed part and the hanging cut carry a `removedEdge` (*Display*,
Parts). Areas left as bare fill are judged on the PNGs, not gated (PLAN.md, *UI restyle: Navy*, Risks): the Learn
histogram's bars over the threshold, the spectrum's band tints, the selected ess's band, the Cloud's wash, and
Harsh's removed part (2.6:1 at its 90 %, *Settled* 155).

## Type

The kit's (common/DESIGN.md, *Workbench*, Type): Inter and JetBrains Mono, bundled with the kit
(`common/ui/workbench/assets/fonts`, SIL OFL 1.1, `ATTRIBUTION.md`), sizes in `type::`.

## Layout

Base size 1200 × 720 (mock E), computed in code from the real window size (`HaliteEditor::computeLayout`,
no scaled image). Top to bottom:

| Area | Height | Notes |
|---|---|---|
| header | 44 (40 compact) | wordmark · preset field centred · A/B, undo, redo, latency, Bypass, ⚙ |
| display | the rest | toolbar 32 (30) over main view and spectrum; the meters (48 px) at its right; the events sidebar (260 px) beside it |
| Advanced row | 44 for one row, +36 per extra row (38 / +32 compact) | only while open (`advancedOpen`) |
| control bar | 128 one row, 152 wrapped (100 / 130 compact) | |
| status line | 28 (26) | |

Inside the display: spectrum = 45 % of what the main view and spectrum share, held between 120 and
320 px; the main view keeps the rest and never less than 72 px with the Advanced row closed. With the
row open in a window too low for both, the spectrum gives way down to 72 px and the main view to 48 px
(the self-test holds these at every size and state). At 1200 × 720: main view 268, spectrum 220, as the
mock. In Blocks the shares differ (*Blocks*, Layout).

### Grid and spacing

Sizes sit on a 2 px rhythm, the rails' heights on 4 (44, 32, 128, 28; rows of 24; the sidebar 260, the
meters 48). Edges: the header 14 px, the toolbar 12, the control bar 16 (12 in its medium and wrapped
arrangements), the sidebar and the status line 14. Gaps: header buttons 6 px apart, 26 px tall (the preset
field 28); the control bar's groups 18 px apart (12 in medium and wrapped), divided by hairlines. Knob
discs' centres share one line across the bar, so the large Threshold's read-out and label sit lower than the others'. A small
knob's column is the ring and 14 px, or its label and 4 px where that is wider (Vowel Guard on the compact rail: 64 px for 60);
the self-test checks that every knob's label fits under it. Inside the
display, plots keep their axes outside the data: the spectrum's levels in a 40 px left margin, frequencies in
21 px under it, the Timeline's time axis in 18 px under the plot.

### Breakpoints and reflow

| Width or height | What happens |
|---|---|
| width < 1000 | the events sidebar no longer docks; the toolbar's toggle opens it as an **overlay** over the display's right side (below the toolbar). The overlay is a passing look, not stored; `eventsShown` comes back as it was when the window grows to 1000 again |
| width < the control bar's wide arrangement (1042 px at regular height) | the bar's **medium** arrangement: Shape and Detection labels above their wells, gaps 12 instead of 18, the Learn column 112 |
| width < the medium arrangement (896 px) | the bar **wraps** into two rows: the band group (pills, knobs, fields) above; Shape, Detection, Learn, Listen, More (as a word) below |
| width < about 1050 | the Advanced row's six items flow into a second row |
| width < 900 | the header drops the version number |
| height < 600 | **compact** rails: knobs 60 / 46 px instead of 76 / 56 (read-out line 14 instead of 16), header 40, toolbar 30, status 26 |

The control bar's breakpoints come from its content (`ControlBar::widthFor`), so a font or label change
moves them with it (the band pills are as wide as Harsh's dot, name, switch and solo need: 116 px); the bar wraps at
896 px, not at a fixed 900. The toolbar's legend gives way before anything
else when the toolbar is narrow.

### Window sizes

Free resizing from **720 × 420** to 3840 × 2400, no fixed aspect (a corner resizer for hosts that do not
resize). ⚙ › Window size: **S** 960 × 576, **M** 1200 × 720 (the default), **L** 1440 × 864, **XL**
1680 × 1008, ticked when the window is exactly that size. The last size, chosen or dragged, is the user's
(the kit's `UserSettings`, saved 0.6 s after resizing settles) and opens every new editor; it is never in the
session.

## Parts

- **Header** (the kit's `Header`; its parts and order are common/DESIGN.md, *Workbench*): "Halite" and its
  version, and the latency read-out Halite gives it (`HaliteController::latencyText`: `10.7 ms` or `Live`;
  a click opens the latency choice). Clicking the preset name opens the preset menu (categories as
  sections, the current one ticked; Save for a changed user preset, Save as…, Rename…, Delete…). A
  right-click on A/B offers *Copy A to B*, or *B to A* with B active, and the status line confirms it; the
  slots are UI state as in the family's header, so a copy is no undo step.
- **Display toolbar** (`DisplayToolbar`): the mode Auto | Blocks (*Blocks* below has what changes there), Timeline | Cloud tabs (`displayView`), the legend (Output,
  Removed, Sibilance, Harsh; in Cloud its sentence, with the before and after marks drawn as the plot's dots), zoom (`6 s ▾`: 2, 4, 6, 8, 10 s; Cloud 10, 20,
  30, 45, 60 s), freeze (not stored: every editor opens live; held, it takes the accent, a `selectedTint`
  fill with an `accentText` border, and shows a play mark, since the plain "on" fill is 1.1:1 on Light's
  toolbar), the sidebar toggle at the right end, lit while the sidebar shows (its state is the sidebar itself).
- **Main view, spectrum, meters** (`MainView`, `SpectrumView`, `MeterStrip`): *Display* below.
- **Events sidebar** (`DisplayParts`): totals, the event list and the Learn histogram (*Events sidebar*
  below).
- **Control bar** (`ControlBar`): the band pills (Ess; Harsh with its switch, `harshOn`; each with its solo), the selected
  band's controls, Shape and Detection, Learn and Listen, More. Ess: Threshold (the large disc knob),
  Range, Vowel Guard (`focus`), Detect Low / High as fields. Harsh: Threshold, Range, Speed, Freq / Width. The pills' tint
  and the band's controls follow `selectedBand`.
- **Advanced row** (`AdvancedRow`): Ess speed, Look-ahead, Stereo, Key, Key HPF, Output, flowing left to
  right; in Blocks its own three before them (*Blocks*, Layout).
- **Status line** (the kit's `StatusLine`): on the left the name and sentence of the control under the
  pointer or in focus, else a short message for 3 s (what Learn set, a preset saved); on the right
  `HaliteController::modeSummary` in mono: Detection · Shape · Stereo · `look-ahead
  5 ms` (`Live, no look-ahead` in Live; `Split (Spectral needs Normal latency)` when Live runs Split for a
  chosen Spectral; `· side-chain key` with an external key). The help texts are in `Help.cpp`: what the control does to
  the sound, then which way to turn it or what each choice suits, and how to act on it (PLAN.md 166). A help
  with a manual entry (`ManualMap.tsv`: every control, the display's parts and both spectrum bands) ends in
  **Manual ›** and the F1 keycap, the keycap alone where the sentence needs the room; a click grows it into the
  manual card, as F1 does (common/DESIGN.md, *Workbench*, *The manual card*; DECISIONS.md, Settled 173 and
  174). The help of a control the pointer left lingers 0.8 s, and stays while the pointer is on the
  line, so the link can be reached across the control bar's padding; leaving the line clears it.
- **Dialog** (the kit's `Dialog`): save, rename, delete, replace, help (with **Manual ↗**, the manual's top online).

## Controls and interaction rules

The kit's controls and rules (common/DESIGN.md, *Workbench*, Controls and interaction rules): the disc knob
(*Settled* 150–151), the typed field, the segmented well, the tool button (*Settled* 152), the menu button,
the filled button and the switch. Halite's ink: the selected band's (`accentText` for Ess, `secondText` for
Harsh) on its knobs, switch and solo; the large knob's read-out in it. Halite's uses: a faint segment is
Spectral in Live; the latched tool button is freeze; Listen's menu button is accented when it is not Output;
the filled button is Learn, "Listening" over its progress (`onAccent` reads 3.09:1 over the fill at 45 % in
Dark, so the part still to come takes `text`). Two controls are Halite's own:

| Control | Looks | Mouse | Keyboard |
|---|---|---|---|
| **Band pill** (`BandPill`) | fully round, `raised`, a hollow dot in the band's ink; selected: `selectedTint`, a 1 px border, SemiBold text and a filled dot in the band's ink (*Settled* 153); from the left: dot, name, Harsh's switch, the solo in the pill's round end. Two sizes: the bar's (30 px, 12 px edge, 7 px dot, name at 11.5) and the spectrum's chip (22 px, 8 px edge, 6 px dot, name at 10.5) | click selects the band | Space / Return |
| **Solo** (`SoloButton`, the "S" in each band pill and chip) | a 16 px disc centred in the pill's round end (a 22 × 22 px hit area): off, a `track` well with a `line` rim (`zeroLine` under the pointer) and "S" in `secondary` (`text` under the pointer), SemiBold 10; lit, the band's ink with the "S" in `surface`. Dimmed while its band is off (Harsh's), a step quieter: off, a `lineSoft` rim and "S" in `faint` (`line` and `secondary` under the pointer); lit, the well with a rim and "S" in the band's ink | click sets Listen to the band's trigger, or back to Output when it already is; it lights whenever Listen is that trigger (the menu, automation); it never selects the band | Space / Return; an accessible toggle (press and toggle click it) |

Both are in the kit's `Widgets` with the rest; their look is written here, where they are used.

- **Steps** (`HaliteController::step`): thresholds 0.5 dB, Range 0.5 dB (Harsh 0.25), Vowel Guard 1 %, Detect and Harsh
  Freq a twelfth of an octave, Harsh Width 0.05 oct, Look-ahead 0.1 ms, Output 0.1 dB, the rest a
  fortieth of the travel.
- **Gestures and undo:** the kit's. A part closed mid-drag (the editor shut with the button held) ends the
  drag's gesture, or the host and the undo recorder would hold the parameter as touched for good. Bypass and
  Listen (its menu and the solos) are host gestures but no undo steps (monitoring, not sound).
- **Threshold follows Detection:** the band's Threshold edits `threshold` / `harshThreshold` in Voice and
  `thresholdAbs` / `harshThresholdAbs` in Allround (the value in dBFS); a gesture stays on the parameter it
  began on.
- **Speed is one control** for two parameters (the kit's `SpeedBinding`: `speedAuto` and `release`, or
  Harsh's), Auto by default, typed `auto` or a time (`40 ms`). Ess speed is a field in the Advanced row,
  Harsh speed a knob (mock E).
- **Dimmed, still editable:** Vowel Guard in Allround (it is Voice's), the Harsh band's controls and its solo while
  Harsh is off, Look-ahead in Live, Spectral's segment in Live. A dimmed solo sits a step quieter, as Spectral's segment
  in Live: off, its rim in `lineSoft` and its "S" in `faint` (`line` and `secondary` under the pointer); lit, it goes
  hollow, rim and "S" in the band's ink.
- **Shortcuts** (anywhere in the editor): Ctrl / Cmd + Z undo, + Shift (or Ctrl + Y) redo, F1 grows the help
  under the pointer (else in focus) into the manual card, F1 again opens its section online; Escape closes the
  manual card, then a dialog or the overlay sidebar. A control's right-click menu offers **<Name> in the manual**
  too. While it is open, the pointer resting on another control for 0.9 s moves the card there, or closes it where that help has no entry (common/DESIGN.md, *Workbench*, *The manual card*). Shape's card shows *The three shapes* with the current shape's row marked; a control without a section of
  its own (Range, the thresholds, Detect Low and High) its *Controls* row.
- **Learn:** a click starts an 8 s capture (`LearnControl::start`), again restarts it. When it ends the
  status line says what was set for 3 s and the histogram shows the capture marked *Learned* (or *too few
  esses*) until the next edit or a click on it. The processor opens Learn's undo transaction
  (`LearnControl::beforeApplying`), so Learn is one undo step with or without an editor.

## Settings (the user's, never the session's)

The kit's `UserSettings` (common/DESIGN.md, *Workbench*): `userApplicationDataDirectory/Myzel
Audio/Halite/Halite.settings`, keys `theme` (`dark`, `light`, `system`) and `windowWidth`, `windowHeight`.
A theme change in one editor restyles every open Halite editor (the kit's `EditorShell`). ⚙ › Theme › System follows
`juce::Desktop::isDarkModeActive()` (macOS, Windows, and Linux desktops that publish it through XSettings) and
its change notifications. Frozen keys: never rename them.

## UI state keys

In `HaliteProcessor::getUiState()` beside the shared ones (preset name, A/B); `UiState.h`. Saved with
the session, never undoable, **frozen** since M4: never rename a key or change its
type or values.

| Key | Type | Default | Meaning |
|---|---|---|---|
| `displayView` | string | `"timeline"` | `"timeline"` or `"cloud"` |
| `selectedBand` | string | `"ess"` | `"ess"` or `"harsh"` |
| `eventsShown` | bool | true | the sidebar's stored choice (docked from 1000 px) |
| `advancedOpen` | bool | false | the Advanced row |
| `timelineZoom` | float s | 6 | 2 … 10 |
| `cloudZoom` | float s | 30 | 10 … 60 |
| `blocksZoom` | float s | 6 | 0.5 …, 0: the whole song (Fit) |
| `blocksFollow` | bool | true | Blocks' Follow |

`blocksZoom` and `blocksFollow` came with Blocks (2026-12-26). Auto | Blocks and Blocks' shape are session settings of
`ScanControl`, not UI state.

A session restored while the editor is open re-lays it out at once (`sessionRestored`, from the kit's
`EditorShell::followSession`); restored off the message thread (JUCE's LV2 wrapper calls `setStateInformation`
from its `retrieve`), the editor follows on the message thread, so no component or display-model code runs on
the host's thread.

## Accessibility and focus

Every control is in the accessibility tree with a title naming its band where two would read alike
("Ess threshold", "Harsh threshold", "Shape: Spectral", "A/B: B", "Harsh on", "Ess solo") and its help sentence as the
description. Knobs and fields are sliders with a value interface (their read-out, settable by text); the solos are
toggle buttons, checked while lit.
Tab order runs header (left to right), toolbar, the spectrum's chips (Ess's, then Harsh's, each with its switch and
solo; titled "Spectrum: Ess band", "Spectrum: Ess solo", "Spectrum: Harsh on" apart from the pills), events sidebar (totals, list, histogram), Advanced row, control
bar (left to right, by explicit order: the default would run top to bottom across the bar's columns; each pill's
switch and solo follow it).
Focus rings are the kit's (keyboard focus only; a knob's open at the bottom like its track, clear of its read-out,
Settled 170). Every focusable control carries its help as its accessible
description; a segment carries its group's. The event list is
an accessible list whose value reads the marked row ("1:12.34, peak −9.8 dB, cut 7.2 dB"); the histogram
reads as text and its press dismisses a Learn result; the totals are a button, so a screen reader says they act, whose
value reads them (saying "since the reset" after one) and whose press resets the sidebar.

## Rendering

The frame clock (`VBlankAttachment`) calls `animateFrame`: the display model reads the feed, then each
part compares what it shows with what it last drew and repaints only on a change, and only the area that
changed where it can tell (*Display*, Rendering); nothing repaints the whole window per frame. Every
`update()` the frame clock calls compares before it repaints (the kit's rule, common/DESIGN.md, *Workbench*,
Rendering: the polish pass found the segments and the Harsh switch repainting every frame, 5.3 % of a core
with no audio at all, now 1.5–1.6 %, of which JUCE's own window and clock are 0.9 %). A full repaint of the editor (the snapshot tool,
1200 × 720, Release, Linux, software renderer) takes about 1.8 ms warm at 1×, 3.0 ms at 2× (after the M4 review). The display's
own rules are in *Display*, Rendering; what it all costs is in *Performance*.

## Display

The parts that show the feed (`src/dsp/feed/NOTES.md`, *Using it*), all reading one
`DisplayModel` that the editor updates first in each frame.

### The display model (`DisplayModel`)

The editor's one reader of the display feed, shared by the Timeline, the Cloud, the spectrum, the meters
and the events sidebar. Allocated when the editor opens (about 4 MB) and when the sample rate changes;
nothing per frame.

- **History mirror:** 131072 records (83 s or more at any rate), filled from the feed's history every
  frame. An editor opens on the last minute the feed holds. A new rate (the feed's epoch) restarts it; a
  gap (a freeze longer than the feed holds) restarts it where the feed is.
- **Events:** the event ring read every frame, placed in the history (`recordOf`), kept for 60 s (at most
  512); each settles its peak record (where its cut was deepest) once its records are in.
- **The mark** (`select`, `reveal`) is a span of records (`Span`): an ess from its start to its hangover's
  end, caught or left alone, whichever view or row marked it; each view marks what overlaps it. `reveal`
  freezes the display and scrolls back to a span outside the current view's zoom window, centred where the
  mirror allows, at its deepest cut (or highest S when nothing was cut).
- **Rows and totals** (`rows`, `totals`): the events sidebar's, rebuilt when the events or the candidates
  change (*Events sidebar*).
- **Transport:** the feed's transport log mirrored (`timeOf`), so a candidate's time is stamped as an event's.
- **Ess candidates** (the Cloud's dots): Learn's own rule (`dsp::EssCandidates`; `src/dsp/detector/NOTES.md`, *M3: Learn*) run on
  the history's S, so a dot is an ess whether it was cut or not: a run of S over −24 dB (Allround: B over
  −60 dBFS, split at 6 dB falls) at least 25 ms long, ended 20 ms after; its peak S and the deepest Ess cut
  during it. Cleared when Detection changes (S changes scale).
- **Cut:** each frame's deepest record, released at 30 dB/s: the Cut meter, the band titles and Split's and
  Wide's curves read it.
- **Meters:** `LevelMeters` every frame; In and Out are the louder channel; the peak falls 20 dB in 1.5 s;
  the hold is the largest peak since a click reset it (also for the cut).
- **Spectrum:** `SpectrumAnalyser` at 30 fps (160 points, 24 an octave, four to each sixth-octave band);
  in Spectral the snapshot is read and acknowledged each update, its target put on the spectrum's scale.
  An update that brings nothing new (a stopped host) asks for no repaint.
- **Freeze** (the toolbar's button; not stored) stops the history, the events and the spectrum; the meters
  run on. Unfreezing catches up from the feed.

### Scales (`DisplayScales`, tested in `tests/DisplayTests.cpp`)

- **Sibilance axis:** the threshold parameter's whole range, Voice −36 … +24 dB over the voice, Allround
  −60 … 0 dBFS, shared by the Timeline's S line, the Cloud and both threshold lines, so a line can be
  dragged anywhere its parameter goes and sits at the same height in both views. The Harsh threshold's
  range lies inside it. Grid every 6 dB with labels every 12 (12 / 24 under 120 px, 24 under 60).
- **Columns:** records onto physical pixel columns in integer arithmetic (`ColumnMap`): a column holds the
  same records however it was reached, which is what lets a scrolled image equal a full redraw. A column
  narrower than a record (a short zoom on a wide window) shows the record under its centre.
- **Timeline:** the plot from 8 px under the top to 18 px over the bottom; the Ess cut hangs from the top,
  Range's whole 24 dB in 40 % of the plot; the Harsh cut rises from the bottom, its 12 dB in 16 %; the
  waveform is the sample peak, linear, 0 dBFS at half the plot's height either side of the centre; the S
  axis from 12 % under the top to 4 % over the bottom.
- **Spectrum:** 40 px in from the left, 30 from the right, 21 px of axis below; levels 0 dB at the top to
  −96 dB at the bottom (labels −24, −48, −72 in the left margin from 110 px of plot); the cut's 0 dB line 17 %
  down (20 … 34 px), Range's 24 dB over 80 % of what is under it.
- **Hit-testing on the spectrum:** the band chips first (child components, so they take the pointer before
  anything under them), then Ess's handles within 9 px, then edge lines within 4 px along their whole
  height (the selected band's before the other's), then the regions (where two overlap, the band whose
  centre is nearer, the selected one on a tie); Harsh only while it is on.

### Parts

- **Timeline** (`TimelineView`, the default view): per column, the Ess cut hanging from the top (accentFill
  85 %; in Light its lower outline 1 px of `removedEdge` where it is that deep, joined to the column before: *Settled*
  158), the output's peak in `signal` around its RMS core in `signalCore` (the column's largest record RMS,
  `outputRms`; none where the peak's half-height is under 4 px, where the two tones would merge), the input's
  peak behind them (the removed part shows around the output) in the
  colour of the band that took more in that column, accentFill 90 % or secondFill 90 % (a
  vowel only Harsh cut must not read as the Ess band's work; the legend's Harsh swatch is the same fill). The Ess
  removed part takes a 1 px `removedEdge` where it is at least that thick, joined to the column before inside a run
  so a steep flank stays outlined (Light only, where the fill reads 1.7:1; Dark's edge is transparent; Harsh's
  burnt orange, 2.6:1 at its 90 %, reads as a broad saturated area with its cut under it: *Settled* 155). Then the
  Harsh cut rising from the bottom (secondFill 60 %), S as a 1.3 px line (`text` 85 %) through one value a
  column, the column's loudest record, joined to the column before (a span of every record's S drew solid
  mounds where S jitters hop to hop). The line fades out over the axis' bottom 12 dB (in Voice, under
  Learn's −24 dB ess floor), and where S rises from or falls under the floor it runs down into the fade
  rather than ending in a bare stroke; S under the axis is not drawn, so the line shows only what a
  threshold can reach. Over it: the top line, a light
  band over the selected event, the threshold lines, a tag on every ess with its cut (a round chip: accentFill, onAccent,
  mono Medium 10), the time axis (seconds before now; frozen, how far the picture lies behind live). A tag that would
  overlap the one before it or a chip is left out; a plot under 56 px shows the cut alone. Clicking a tag
  selects its event; clicking elsewhere clears it.
- **Threshold lines** (`ThresholdLines`, Timeline and Cloud): dashed 6 / 4 in the band's ink, the selected band's
  1.2 px with a round value chip at the right (the band's fill, onAccent, mono Medium 11), the other's 1 px at half strength, Harsh's
  at half again while Harsh is off. The Timeline shows Harsh's line while Harsh is on or selected; the Cloud shows the Ess line alone, since its dots are esses. Drag a line (the gesture starts
  after 3 px; Shift a fifth; pressing it or letting go in mid-drag moves nothing, the drag goes on from where the
  line is; one pointer at a time, a second finger does nothing until the first lets go), double-click the line or its chip to type; grabbing a line selects its band;
  the edit goes to the threshold Detection picks. Hover: the status line explains it.
- **Cloud** (`CloudView`): each ess candidate of the zoom window at its peak S; one cut by 0.5 dB or more
  (the event rule's start level) has a hollow dot at its S (accentText 60 %), a 2 px stem (accentText 45 %) and a
  filled dot where Halite left it, S less the cut (accentText: a mark, so the ink, N7); one left alone is a small dot in `signal` (*Settled* 159). A
  wash over the Ess threshold (accentFill 8 % → 2 %) shows what would be cut now: the dots keep what happened
  when they were cut. Clicking a dot marks its ess, caught or left alone.
- **Spectrum** (`SpectrumView`): the static layer (grid, the bands' tints and edges, axes) cached; a tint is the
  band's fill at 11 % selected, 5 % not (Harsh 16 / 6 %), 1.3 times that in Light (*Settled* 160); per
  update the input fill (`signalFill`), the output line (`signalLine`, 1.1 px), in Spectral the target over
  the Ess band (`text` 70 %, dashed: a reference, not a signal), the 0 dB line, Harsh's curve (secondText,
  2 px) and Ess's (accentText, 2 px, over a 20 % accentFill area), Ess's handles (5 px discs in its ink
  inside a 2 px ring of `canvas` that parts them from the band's tint and the curve; filled while Ess is selected,
  hollow otherwise, 1.5 px larger under the pointer or while dragged) and the band titles with the cut they take
  now. Ess: a handle on each edge (Detect Low and High; the lower handle edits whichever is lower). Harsh:
  no handle (its region drags Freq, *Settled* 169); an edge drags Width around the centre. Dragging inside a band's region moves
  the band whole (issue #44, *Settled* 169): Ess's two edges by one ratio, its width in octaves kept, in one undo
  step; Harsh's Freq, Width kept; the band stops whole where an edge meets its range's end, and its handles light
  while it moves (Ess's). Grabbing a handle or dragging a region selects its band; a click inside a band (under 3 px)
  selects it. Shift moves a fifth as far; when it goes down or up the drag goes on from where the band or handle stands, so
  past the range's end it moves as soon as the pointer turns back. A second finger does nothing until the first lets go.
  Hover: the sideways cursor over handles, edges and regions, and status-line help. **Band chips** (issue #43, *Settled* 168):
  a chip-size `BandPill` per band (22 px tall: 8 px edge, a 6 px dot, the name at 10.5, Harsh's switch, the solo
  whole in the round end), centred under its band 4 px above the axis and moving with it; where two would come
  closer than 6 px they sit side by side, each pushed half the overlap, and both stay 4 px inside the plot. They
  are the pills again: a click selects the band, the switch is `harshOn` (one undo step), the solo is Listen's (no
  undo step), lit and dimmed as the pills' are. Harsh's chip stays where its band would be while Harsh is off,
  the only way to turn it on from the spectrum. They stay in every spectrum height.
- **Meters** (`MeterStrip`, 48 px): In at x 4 and Out at 16 (8 px tracks), Cut at 31 (13 px: Ess and Harsh
  6 px each). In and Out over 0 … −60 dBFS: the peak bar (`meterPeak`), the RMS bar (`meterRms`) over it,
  the hold as a 2 px line (`text`). Cut hangs from the top over Range's 24 dB (accentText, secondText), its hold
  a line at 70 %. Under the labels the Ess cut now, updated ten times a second. Repainted at most 30 times
  a second; a click on a meter resets its hold.

### Rendering

- **Opaque images** (the kit's `opaque`, `DrawCache.h`): the large cached images (the Timeline's ring and axis, the
  Cloud's image and axes, the spectrum's static layer, the meters') are opaque ARGB at whole display scales and
  drawn with the source blend mode, a row copy into JUCE's ARGB window image (a quarter of the cycles of an RGB
  image converted pixel by pixel); at a fractional scale they are RGB and blended, since a part's edge pixels
  are partly its neighbour's. Only the part inside the clip is drawn (*Performance*). The copy happens only in
  JUCE's software renderer (Linux, and Windows where JUCE falls back to it): Direct2D, Windows' default, turns
  the source mode into `D2D1_COMPOSITE_MODE_SOURCE_COPY`, which clears the rest of the clip to transparent, so
  the second piece of the Timeline's ring would wipe out the first; CoreGraphics was never tried. Other
  renderers blend the opaque image, which gives the same pixels.
- **Timeline:** an opaque ring image of the plot at the display's physical scale, background and grid
  included. Column c lives at c mod width, so scrolling moves no pixels; each column is whole in itself
  (ground, grid, data: the waveform's peak above and below its core, then the core, so only the core's two edge
pixels blend twice), drawn straight into the pixels (the kit's `Raster.h`, for RGB and opaque ARGB), so a scroll draws
  the new columns and the few under the static grid lines, and the ring is blitted in two pieces. A frame that
  only scrolled repaints the plot alone (the data, the tags and the selection lie in it; the time axis stays).
  The self-test checks that a scrolled image equals a full redraw pixel for pixel, and that a Timeline repainted
  only where it asked equals a whole repaint.
- **Cloud:** an opaque image of the plot and an 8 px pad, its backdrop (background, wash, dB grid) baked
  in; scrolling shifts it, fills the new strip's backdrop and draws the new dots, and repaints the plot with 9 px
  around it (the selection's ring reaches 8.75 px from a dot's centre). A threshold change redraws it (the wash
  moves).
- **Spectrum:** a new frame repaints the rows its curves moved in, before and after, across the width (a ribbon
  reaches 9 px past its points), and the titles' row when a title changed; anything else (a band, the
  selection, the size, the theme, a hover, a rebuilt static layer) repaints the whole view. What a frame moves is
  its trace (the curves' points, the titles), taken in the frame clock with the cut the titles show, so it
  changes nowhere else. One band of rows measured cheaper than strips of 8 to 80 points (0.41 ms a repaint at
  200 % against 0.44–0.70): the renderer's cost follows the clip's bounds and its rectangles. The self-test checks
  that a spectrum repainted only where it asked equals a whole repaint.
- **Cached text and lines:** chips and tags (`ChipCache`), the dashed lines (`DashCache`), the time axes
  and the Cloud's labels are images, blitted on whole physical pixels: anything else takes the software
  renderer's resampling path, several times slower; text is the costliest thing a frame draws. An opaque
  chip (a tag, a threshold chip) is drawn as opaque pieces copied and its corners blended: three pieces and four
  corners, or for a round chip (corner = height / 2, the tags and threshold chips) the middle and its two ends whole;
  blending every pixel of an ARGB chip took a tenth of a Timeline repaint.
- **Meter bars** are a rectangle with short rounded ends, not one tall rounded rectangle: a tall path
  costs the renderer an edge table over its whole height (two thirds of the strip's repaint).
- **Low spectra:** the band titles start past the edge handles when the 0 dB line rises to their row, and
  under 64 px of plot the titles and the caption give way (the band chips stay); the caption is drawn over the input fill, which
  rises into its row in a low spectrum.
- **Measured:** *Performance* below.

## Events sidebar

The sidebar (`EventsSidebar` in `DisplayParts`, 260 px, docked from 1000 px or an overlay) reads the display model and Learn. Its three parts are opaque components that repaint alone.

| Part | Height | Shows |
|---|---|---|
| **Totals** (`EventTotals`) | 60; 78 with Harsh on | esses caught in the last 60 s or since a reset (the events), their average cut and the largest (in `accentText`), mono 17 over captions; an em dash with nothing to average. While Harsh is on, a Harsh line under them (*Harsh line* below). A click resets the sidebar (*Reset* below) |
| list header | 25 | TIME, PEAK, CUT in tracked capitals (axis size) |
| **Event list** (`EventList`) | the rest | rows of 24 px, newest at the bottom |
| **Learn histogram** (`LearnHistogram`) | 104 (down to 56) | header, 24 bars, the threshold, axis labels |

The list keeps three rows where it can; the histogram gives way down to 56 px and drops its axis labels
under 80 px (the minimum window's overlay is 194 px tall: totals, header, two rows, a 56 px histogram).

- **Rows** (`DisplayModel::rows`): every ess of the last 60 s, at most 256: the events (time as the chain
  stamped it) and the ess candidates by Learn's rule that no event overlaps (time from the feed's transport
  log, stamped the same way). Time `m:ss.cc` in `text` while the host played, else `~m:ss.cc` in `secondary`;
  peak S (`+9.4` over the voice, or dBFS in Allround) in `text`; the cut `−3.4` in `accentText`, or an em dash in
  `secondary` for an ess left alone. Mono 10.5, columns as the header, a `lineSoft` rule under each. The marked
  row (the one the mark overlaps) on `selectedTint`, a hovered one on `hover`. Empty: "No esses in the last
  minute" ("No esses since the reset" after one). More rows than fit: a 3 px bar in `line` at the right edge shows where the view lies.
- **Interaction:** a click marks the row's ess in the views and, if it lies outside the zoom window, freezes
  and scrolls the display back to it (`DisplayModel::reveal`); a click below the rows clears the mark. The
  wheel scrolls (a row a notch at least); scrolled back, arriving rows leave the rows in view where they are,
  and the wheel down returns to the newest. Keys: Up and Down (from nothing: the newest), Page Up and Down,
  Home and End move the mark and reveal it, Return reveals it, Escape clears it. The status line explains the
  list under the pointer or in focus.
- **Learn histogram:** Learn's live histogram (the last 60 s of candidates, the audio thread's), or its
  capture while it listens and after; 24 bars over Voice −24 … +24 dB or Allround −60 … 0 dBFS (the capture's
  Detection), a bar whose centre lies over the threshold in `accentFill`, the rest in `signal`, scaled to the
  tallest bar but to five esses at least; the threshold now as a 2 px `accentText` line, held at the edge when
  it lies beyond the axis; labels at both ends and the middle in mono 8. Header: LEARN in `secondary` and
  "median +8.5 dB" (an em dash with no esses); listening, LISTENING in `accentText`, "4 s left · 5 esses" and a
  2 px `accentText` progress line along the baseline; LEARNED in `accentText` with the capture's median; *too few
  esses* with "Only 2 esses in 8 s" (or "No esses in 8 s") and "Threshold stays" (", Harsh threshold set"
  when it moved) over the bars, in the status line's words too ("No esses in 8 s: Threshold stays"). The
  threshold line is knocked out of the bars by a pixel of `panel` on each side: in Dark the line and the
  accent's fill are one colour, and a bar at the threshold would swallow it. A finished capture stays until the next edit (`LearnControl`: a gesture on a
  sound parameter, a preset, an undo) or a click, Return or Space on it; under the pointer it shows a frame.
  Frozen, the live histogram holds. After a reset the live histogram counts the display's own ess candidates
  (Learn's rule on the same S, `DisplayModel::esses`) that begin after the mark, until the mark is older than the
  minute and Learn's live histogram is the same thing again; its empty message reads "No esses since the reset".
- **Harsh line** (`DisplayModel::harshTotals`): while Harsh is on, an 18 px row under the ess totals, "HARSH" in
  tracked caps 10 in `secondText`, then under avg and max the Harsh band's average cut over the records it cut more
  than 0.5 dB and its largest cut, mono 11 in `secondText` (em dashes in `secondary` while it has cut no more than
  that). Same window as the ess totals (the last 60 s of the display's history, or since a reset inside it), read
  from the history's records (`harshDb`) at the data rate; with Harsh off the row goes and the totals are 60 px again,
  at once. At the minimum size the overlay's list then keeps one row instead of two. Its accessible text follows the
  ess totals' ("; Harsh: average cut 2.9 dB, largest 4.0 dB", "; Harsh: no cut").
- **Reset** (`DisplayModel::resetSidebar`): a click on the totals (a right-click does nothing), or Return or Space
  with them in focus (they are first in the sidebar's Tab order), and the host's transport going from stopped to
  playing, clear the totals, the list and the live histogram; they fill again from new esses. It is a mark, not a
  deletion: from a record on (`sidebarSince`) the rows, the totals and the histogram count only the esses that begin
  there, so the Timeline's tags, the Cloud's dots, the display's minute of history, a freeze and Learn (its capture,
  its result, the Learned histogram) are untouched, and a mark older than the minute changes nothing. A click marks
  the feed's newest record, past every ess already listed or still open; frozen, the sidebar empties at once and the
  display stays frozen. The transport start is read from the feed's transport log (`dsp::TransportStarts`: an entry
  that plays after the transport stood still for 0.2 s or more of the feed's clock, so a loop, a locate while
  playing, playing on or a host dropping "playing" for a block or two never resets; nor the first entry of a rate,
  which has nothing before it), and marks the record where it started; the Standalone has no transport and never
  resets. A host that stops calling the plugin while stopped, with no block that says so, logs no stop, so its next
  start resets nothing (feed NOTES, *Clocks*). Under the pointer the totals show a 1 px `line` frame, as a finished
  Learn histogram does, and the status line explains the click, action first, so it shows whole at the minimum
  width. UI state only: no parameter, no undo step, not in the session. A click's reset ends with the editor (a new
  one opens on the last minute); a transport start does not: the log keeps it, so an editor opened within the minute
  after it counts from it.
- **Repainting:** the data (rows, totals, the histogram) is read four times a second, the mark every frame;
  each part repaints only when what it shows changed. A list row is an opaque image cached by its values,
  so a new row moves the others by a copy and no text is drawn again.

## Blocks

Halite's second way of working (PLAN.md, *Blocks*; the model is `ScanControl`, the rule for a cut `dsp::blocks::cutDb`).
**Auto | Blocks** leads the toolbar; everything of Auto is untouched while Auto is on.

### Layout

| Part | In Blocks |
|---|---|
| toolbar | the mode, the legend (Output, Removed, Sibilance, Off), zoom (Fit, 2, 4, 6, 10, 30, 60 s), **Follow** in Freeze's place, the sidebar toggle; the Timeline and Cloud tabs give way |
| main view | `BlocksView`; the spectrum under it takes 34 % (at least 84 px) instead of 45 % (120): the song is what the hands are on. At 1200 × 720 it has 322 px, the spectrum 166 |
| sidebar | `BlocksSidebar` in the events sidebar's bounds, docked or overlay alike |
| Advanced row | **Fade**, **Curve** (Smooth, Linear) and **Burst Guard** first (`BlockOptionBinding`: the song's, no parameters; a fine step is the smallest there is, 1 or 5 ms). Never more than two rows: where all nine would need a third, Ess speed and Look-ahead give way (the blocks do not use them; Harsh does use the look-ahead, which Auto still sets) and Key, Key HPF come before Stereo |
| control bar | Scan in Learn's bounds; Shape shows and sets the scan's shape. Wrapped, *Scanning 10:12* needs 110 px, which it takes from Listen (down to 110) |
| status line | the mode summary starts with *Blocks* |

Inside `BlocksView` (`scales::BlocksGeometry`): the overview strip on top (11 % of the height, 16 to 32 px; none under
84 px), then the Timeline's own geometry, so the waveform, the cut (24 dB in 40 % of the plot), S and the threshold sit
where a user of the Timeline looks for them, then the time axis, song positions in `m:ss` (tenths while a step is
under a second).

### What is drawn

Colour says who did it: **amber** is what Halite takes out, **`text`** what the user changed, `signal` what is there and
left alone, `caution` what no longer fits.

| Thing | Drawn as |
|---|---|
| waveform | the Timeline's (`WavePainter`): the removed part between the scanned peak and what the cut leaves. The song's columns are 5 ms peaks: with several to a pixel each gets its own cut and the pixel the largest of both, so a cut ess beside a louder vowel does not colour the vowel; with several pixels to a column, straight lines between their middles. The core is the peaks' average over 40 ms |
| a cutting block | its cut hangs from the top in its true fades (`dsp::blocks::fadesOf`, `shareOf`: the player's own rule), closed by a 2 px `accentText` edge: the thing to grab. Never thinner than 2 px |
| trimmed | beside the cut's chip (`−8.0`) a second one in `raised` with the trim (`−2.0`), and a `text` line where the cut would be without it |
| off | hollow, the outline of the cut it would take, in `secondary`, with an *off* chip |
| under the threshold | a 3 px `signal` mark at the top, no chip |
| hovered, selected | a tint over the whole height (8 and 15 % of the accent), a rounded grip on the lower edge; selected also its edges and a `text` ring on the chip |
| S, threshold | as in the Timeline, in the scan's unit. S may poke over the line briefly without a cut: the level counts, not the tip; S only while a second has 40 px or more: with less, an ess's S is a spike of a pixel or two |
| not scanned | hatched, moving with the song, *Not scanned: Auto works here* where it fits (not while a scan runs); scanned in the other Detection: the same over its waveform, *Other Detection: Auto works here* |
| older settings | a dashed `caution` line over the axis and in the overview, *Other settings: scan again* where it fits, no wash, since the blocks work on. All of the song when a setting moved since the last scan, else what `Song::outdated` holds (`BlocksModel::olderPlaces`) |
| changed place | a 10 % `caution` wash, a bar over the axis, *Audio changed: scan again* where it fits |
| playhead | `text`, 1 px; `accentText`, 2 px, while scanning |

**Chips** never overlap each other. Placed in this order, one that does not fit is left out: the primary selected
block's, the hovered one's, the selected (up to eight), the touched, the cutting. When blocks lie closer than 30 px on average only
the first three remain, so with the whole song in view they are ticks; in a plot under 90 px only those and the touched
ones; under 56 px only the primary's and the hovered one's.

**The overview** shows the song's peaks, every block as a tick as deep as its cut (cutting, touched, off, quiet, in the
colours above), changed places at its foot, and the window: framed, the rest dimmed.

**Empty** the view is one sentence (*Press Scan, then play the song: every ess becomes a block you can drag up or
down*), without the threshold line. Turned on while the song plays and nothing is scanned, Blocks starts to scan at once. When Scan has waited
through 4 s of audio (over −60 dBFS) and the host has never given a song position, the sentence becomes `BlocksView::noPosition`; over a scanned song it is the 3 s caution pill.

### Under the hand

One pointer at a time (`PressOwner`), one gesture one undo step (`ScanControl::beginEdit` … `endEdit`), Escape takes
a drag back, an editor closed mid-drag keeps it. What a press takes hold of, in this order: the overview, the threshold's
chip, an edge (5 px outside, up to 5 px inside; only for a block of 10 px or more), a cut's lower edge (±5 px), the threshold line, a block's
body anywhere in its height (narrower ones reach 5 px to either side, the nearest wins), else an empty place. The pointer's
shape says which.

- **Trim:** pixels over the cut's own scale (at least 2.5 px a dB in low views), in tenths, Shift a fifth as far. A
  drag stops where the last selected block has lost its cut or reached 24 dB, so the way back is felt at
  once. A block that is off comes back on, from the outline it showed. Several move by the same amount.
- **Edges:** `ScanControl::setEdges` holds them at the neighbours and at the shortest block (15 ms).
- **Click** selects, Ctrl / Cmd toggles, Shift takes all in between, an empty place lets go; a drag from there selects what it
  crosses (with Shift or Ctrl, added). **Double-click** resets a block; beside the blocks it draws one on the ess around the
  pointer (S within 12 dB of its peak there), else 80 ms.
- **Keys:** as in PLAN.md, and a digit, + or − opens the trim's typed entry; Home and End go to the first and the last. Held or
  repeated Up and Down within 0.4 s are one undo step; Undo in the middle of them takes the whole back.
- **Zoom** 0.5 s to the whole song, at the pointer; zoomed out past the song it becomes Fit. The window stops half a view past the
  song's ends. **Follow** turns the page when the playhead leaves it (the new one starts 5 % before it) and lets go when
  the user scrolls it out of view while it plays; it does not turn under a drag.
- While dragging, the status line reads the value (*Trim −5.5 dB on 3 blocks; the one you hold cuts 13.5 dB*).

### Scan

`ScanButton`: *Scan* filled while nothing is scanned, bordered after; *Play the song* and *Scanning 1:12* (with a dot) in the
accent's ink on `selectedTint`, a click stops; *Scan again* in `caution`. When a scan ends the status line says *42 esses
found, 3 changes kept* for 3 s; changes lost because the recording there is another one also show as a caution pill in
the view, since the status line has no colour.

### The blocks sidebar

Totals (blocks that cut, their average, how many trimmed or off), the list (TIME, LEVEL, CUT, TRIM; 24 px rows; the
selection is the view's, a chosen block comes into view with it; while a scan runs and nothing is selected it follows the newest block), and
*ALL LEVELS*: the levels of all blocks (`levelOf`, what S holds for Burst Guard's time, so never called a peak) on Learn's axis against the threshold, with how much of the song is scanned. A block last
scanned in the other Detection has no level in this one: an em dash, and no bar. The parts read again when
the model's or the selection's generation moves, so they cost nothing while the song plays.

### Drawing and cost

The plot and the overview are opaque images, drawn anew when the window, the size, the theme or the model's generation
changes; blocks' tints, edges, chips, threshold and playhead are painted over them. An edit or a moved threshold draws only
the pixel columns it changed (`drawPlot (sameView)`; the self-test holds this equal to a whole redraw). A frame in which only
the playhead moved repaints two strips 7 px wide.

Measured at 200 % with the snapshot tool on 2026-12-26, on a busy machine (load 8 to 12), so not a reading against the budget of 5 %:
playing 3.6 to 6.7 % of a core at 60 fps, half of what the Timeline took in the same run (7.9 to 13.5 %); while a block is dragged 16 to 17 %, for as
long as the hand moves. Most of that is reading the columns, the overview and painting the whole view.
Again on 2026-12-27 with one other core busy (load 4): playing 7.2 %, the Timeline 9.1 % (4.1–4.5 % when it was gated), a drag 17.8 %.
A reading on a quiet machine is open.

## Performance

The editor's budget at 200 % on Linux is **5 % of a core at the full clock** (M4b; it replaced a first budget of 3 %,
which the image timing met only by leaving out the window's ARGB format and its clears). The snapshot tool measures it two ways, both with the real
processor playing the synthetic programme and both in the measuring thread's CPU time (other processes' load
does not count, though their cache and memory traffic does). The machine is an i9-12900K, a hybrid CPU: time on
performance cores (CPUs 0–15), and only there are cycles counted (Linux opens a cycle counter on one core type).

### Where the time went (M4b)

Profiled in the real window (callgrind over the message loop; per-part cycle counters; Xvfb 2560 × 1600 at 200 %):

- **The clock.** A load of a few percent runs at whatever clock the governor picks: on this machine
  (`powersave`, `balance_performance`) the message thread ran at 0.85–0.94 GHz, where the image timing runs flat
  out at 4.8–4.9 GHz. The same work therefore reads about five times the CPU time in the window. This, not a
  slower drawing path, was most of the gap between the image timing's 2.7 % and the window's 31 %.
- **The blit.** JUCE's Linux peer paints into an ARGB shared-memory image whenever the X server has a 32-bit
  pixel format (any current one), clears each dirty rectangle first, and the software renderer copies an RGB
  image into it pixel by pixel (`ImageFill<PixelARGB, PixelRGB>`): 66 % of the message thread's instructions,
  2.14 M cycles for the Timeline's 1784 × 536 plot against 0.37 M for an RGB-to-RGB copy and 0.49 M for an opaque
  ARGB image copied with `BlendMode::source` (hot caches; 1.0 M with the plot cold, as it is in a frame). The
  clears were 3 %. The shared memory itself is not slow: a second blit in the same paint costs the same.
- **The parts, before (Timeline view, 200 %, per paint, at the governor's 0.94 GHz):** Timeline 2.84 ms
  (its blit 2.28), spectrum 3.34 ms at 25 a second, meters 0.45 ms, the frame clock 0.24 ms at Xvfb's 100 Hz:
  of 31.6 %, the Timeline 14.2, the spectrum 8.5, the meters 1.2, the clock 2.4, and 5.4 for the window's clears,
  its shared-memory puts and the message loop.
- **The spectrum** built its paths' edge tables over its whole height every frame, and every part repainted all
  of itself.

### What changed

- **Opaque ARGB images, copied** (the kit's `opaque`, `DrawCache.h`): the Timeline's ring and axis, the Cloud's image and
  axes, the spectrum's static layer and the meters' are opaque ARGB at whole scales and drawn with the source
  blend mode, a row copy, in JUCE's software renderer (*Display*, Rendering). At a fractional scale a part's edge
  pixels are partly its neighbour's and a copy would leave them half transparent, so there they stay RGB and are
  blended as before. Only the part of an image inside
  the clip is drawn: the renderer otherwise builds an edge table over the whole image and cuts the clip's
  complement out of it row by row.
- **Each part asks for the area that changed:** the Timeline and the Cloud their plot (the Cloud's with the pad)
  when they only scrolled, the whole view on any other change; the spectrum the rows its curves moved in, before
  and after, across the width, and the titles' row when a title changed (*Display*, Rendering).
- **Not changed:** the rates. The main view follows the display's frame clock, the spectrum and the meters stay at
  30 fps.

The look is unchanged to the eye, not to the pixel: at 1× a translucent fill (the Cloud's wash, the removed
part, the spectrum's fills) rounds differently on an ARGB pixel than on an RGB one, so the display area of every
screenshot differs from M4's by 1–3 levels in 255 (7,500–106,000 pixels in each of the 11); the same sources
built with RGB images reproduce M4's screenshots byte for byte (M5 review). `docs/screenshots` is rendered by the
current build, in the Navy style (M4c). The self-test repaints the Timeline, the Cloud and the spectrum only where they asked, frame after
frame, at 200 % and at 150 % with the part on a half pixel (the RGB path, its clipped pieces resampled), and
finds each equal to a whole repaint; in the real window the spectrum and the main view after ten seconds of such
repaints equal a whole repaint pixel for pixel (Xvfb, 200 %, screen grabs, checked once).

### Measured after

- **Into images, as the window paints** (`timeDisplay`): 1200 × 720 at 200 %, the frame clock at 60 fps, each part
  painted where it asked into an ARGB image, each asked rectangle cleared first, in CPU time at the clock the loop
  runs flat out at (printed; 4.84–4.85 GHz). Four runs, pinned to a performance core, with another program loading
  the machine (load 2.6–2.7): Timeline **4.26–4.53 %**, Cloud **4.09–4.48 %**. Per repaint: the Timeline 0.36–0.37
  ms (its plot), the Cloud 0.39–0.44, the spectrum 0.39–0.43 (0.90 painted whole), the meters 0.14–0.16; the frame
  clock 0.08 ms. This model is stricter than M4's (RGB images painted whole, nothing cleared: 2.73–2.80 %), which
  left out the window's format and its clears.
- **In a real window** (`timeWindow`): as before, plus the message thread's cycles in user space,
  its clock, and the share of a core those cycles are at the full clock the tool measures flat out. Before and
  after under the same load (2.5–2.9), two of the after runs alternating with the before runs, pinned to two
  performance cores:

  | Case | before (2 runs) | after (3 runs) |
  |---|---|---|
  | Timeline at 200 % | 11.9–12.5 % | 9.0–9.7 % |
  | Cloud at 200 % | 12.3–13.7 % | 8.9–9.9 % |
  | Timeline at 100 % | 5.5–5.8 % | 4.3–4.8 % |

  On a quiet machine the governor's clock falls under 1 GHz and the figures grow: 31.1 % before (Timeline at 200 %;
  the M4 review's nine runs 31.4–32.7 %), about 20 % after (19.6 % Timeline, 20.1 % Cloud, one run of an
  intermediate build of this pass with timing probes in it, at 0.86–0.90 GHz, about 170 M cycles a second); the
  final build was not measured on a quiet machine. The cycles do not settle
  it either: under load the same frames took 380 M cycles a second at 4.2 GHz, against about 170 M at 0.9 GHz
  quiet, since memory stalls cost more cycles at a higher clock and the other program shared the memory. So the
  window's figure stays reported, not gated: it tells what a user's meter shows on this desktop, not what the
  editor costs. Its cycles, as a share of a core at the full clock, read **over the budget** under load: the M5
  review's pinned runs (load 2.1–2.7) 5.2–6.1 % for the Timeline and 5.4–5.6 % for the Cloud at 200 %, against
  3.9–4.1 % in the image timing of the same runs; one later run (load 2.3–2.4) 5.32 % and 5.29 %, 2.24 % at
  100 %. The window adds what the model leaves out (the X put, the message loop) and its frames take more cycles
  under load; the tool prints that share as a guide beside the budget, not against it.
- **M4c (Navy, step 3):** the two-tone waveform, the removed part's edge and the round chips, timed against the sources
  before them, runs alternating, pinned to two performance cores, under load 3.1–4.7: Timeline 5.05–5.22 % (before
  5.05–5.51), Cloud 5.09–5.23 % (before 5.04–5.24); per repaint the Timeline 0.42–0.44 ms, the Cloud 0.51–0.53. No
  cost the load does not hide; both sources read over the budget at that load, as step 1's tokens did at load 2
  (5.0–5.35 %), so the budget wants a quieter machine to re-measure.
- **Why not 3 %:** at 200 % the scrolling Timeline changes all of its 0.86 M plot pixels every frame, and JUCE's
  Linux window cannot scroll: a clear and a copy of them is about 1.6 M cycles, 2 % of a 4.9 GHz core at 60 fps,
  before anything is drawn. Measured instead: the Timeline at 30 fps, 4.69 → 3.72 % in the image timing (an
  intermediate build), and a scroll in steps of 5 px at the default 6 s zoom (15 px at 2 s), against the
  smoothness the display exists for; not taken. A GPU renderer (`OpenGLContext`) for the display: not built (a
  changing ring image is a full texture upload each frame, and Xvfb's software GL cannot measure it).
- **Not measured:** a real desktop's window (a 60 Hz clock where Xvfb's falls back to 100 Hz and paints the main
  view 50 times a second, so about a fifth more there; a compositor), a 120 or 144 Hz display (the main view would
  repaint at that rate, about 2–2.4 times the 60 Hz cost), Windows and macOS (Direct2D and CoreGraphics, where the
  opaque images are blended, not copied; neither looked at), HiDPI on a real screen.

## Snapshot tool and self-test

`tools/ui_snapshot` (`HaliteUiSnapshot`): renders scenes through the real processor fed a synthetic
programme (`Programme.h`: harmonic vowels with a gliding pitch and scattered harmonic phases (in phase they
sum to a sawtooth, far peakier than a recorded vowel, which hatched the waveform where a column is shorter
than its period), some with a strong upper-mid formant, esses
of graded strength centred in the sibilance band, /ʃ/-like esses lower, pauses; 31 s before the editor
opens, then a second of audio and frames together), both themes, minimum, S, M, XL and tall sizes, both
bands, both views (the Cloud with Harsh selected), Spectral with its target, a frozen scroll-back to a
selected event, the Advanced row, the sidebar docked, collapsed and as an overlay (also at the minimum
size), Live with Allround, Bypass with Listen, each band soloed (Ess with Harsh off, Harsh on and selected), Harsh inside the
Ess band (the spectrum's chips side by side), the
sidebar 3 s after a reset with the pointer on the totals, the dialogs, typed entry and hover help, a knob in keyboard focus (the large Threshold; a small one on the
compact rails), the host playing from 0:42 (song positions in the list), Learn listening, learned and with too few esses, the
grown manual card (`34-manual-*`: Shape's section with Split marked and Range's row, Dark and Light, at the default
and the minimum size), Blocks (`40-` to `55-blocks-*`, on the programme scanned as a song by `ScannedSong.h`: the default zoom with a
trimmed block selected, one off and some under the threshold; three selected in mid-drag; four minutes in one view; 2 s;
scanning; empty; the minimum size, with the overlay; armed; a scan that no longer holds; one in the other Detection's
unit; other audio at a scanned place; Split with Harsh; the wrapped bar while scanning; no song position from the host; scanned
again in part with other settings);
first, apart from the
editor, the help card's manual section on the 460 px card (`manual-*`: *The three shapes* with Split marked, Dark with @2x and Light;
scrolled at 240 px with Spectral marked, under both fades; Wide marked at 240 px, scrolled into view by the
view itself; the Threshold row; a sample of the whole subset in both themes; common/DESIGN.md, *Manual*,
*The section view*); then the timing in
*Performance* (`HALITE_TIMING_ONLY=1` runs the timing alone, `HALITE_TIMING_ONLY=window` the real window's
alone, `HALITE_SCENES=<text>` renders only the scenes with that text in their name and times nothing; the window timing runs only on a screen of 2560 × 1600 or more, the documented setup, and is skipped on
any other, so a plain `xvfb-run -a` never prints a window figure; it prints the message thread's cycles, its
clock and the share of a core at the full clock, which need performance cores on a hybrid CPU). `--selftest` checks: the window
(default size, limits, no aspect, sizes in ⚙, the size a user setting and not in the session); contrast
in both themes (the lane palette's pairs and Halite's own); the layout at 15 sizes × Advanced × sidebar × band × overlay (the
parts tile the window without overlap, the spectrum and main-view minimums, the breakpoints, every
control inside its part with none overlapping, the preset field clear of its neighbours); every one of
the 25 parameters attached, each value control moving its parameters by its drag in one gesture and one
undo step; segments, pills, the switch, Bypass and Listen (not undoable); the solos (each to its trigger and back, one
lit at a time, lit by the menu and by automation, Harsh's dimmed while Harsh is off, Return, Space and the accessible press,
named and in Tab order after their pill); the spectrum's chips (following the selection, Harsh's switch and dimmed
solo; their solo, switch and click driving Listen, `harshOn` (one undo step) and the band with the bar following;
apart and inside the plot for four close band placements; in Tab order after the toolbar); every knob's label and every pill's contents fitting; every knob's focus ring clear of its read-out and label
(focused and unfocused paint the same from the read-out down, at 1x and 2x, on both rails); the editor closed on
the desktop with a knob in keyboard focus (it drops the focus first: a part handing it on would report help to a
status line already gone); wheel, Shift, double-click,
typed entry, arrow keys, Delete, Home, Speed's Auto, Delete inside an arrow burst (Up, Delete, Up: the
default and one step); the focus order and accessible names and values; the
six older UI state keys by name (Blocks' two in its own part), through a session in a new instance and restored into an open one, also from
another thread (the editor follows on the message thread); the theme as a user setting; presets (save,
replace, step, rename, delete), A/B and its right-click copy, undo and redo; the display (the model
mirroring the history, its esses and events; the Timeline scrolling without a full redraw and equal to one;
the Timeline, the Cloud and the spectrum repainted only where they asked, frame after frame at 200 % and at
150 % (the part on a half pixel), each equal to a whole repaint pixel for pixel, the Timeline in both themes (Light's
removed edge joins the column before); freeze and unfreeze; revealing an older event; the threshold lines
dragged in one gesture and one undo step, holding still in both views when Shift goes down or up in mid-drag and under a second finger,
typed, in Allround and for Harsh, grabbing a line selecting its band; the zoom; the Cloud's dots added without
a redraw; the spectrum at 30 fps, its handle dragging Detect Low and an edge Harsh Width in one gesture, a
drag inside each band's region moving it whole (Ess's width kept, one undo step, Shift a fifth and holding still as it goes down or up, stopping whole
at the range's ends, selecting the band), Shift pressed or let go with the pointer past the range's end (every handle, edge and region
moving as it turns back), a second finger there, a click selecting a band, an editor closed mid-drag ending the gesture (a later edit still one undo step); the meters and their holds); the events sidebar (the rows against the events and
candidates, song positions and their spacing, the totals, a click, Home, End, Up and Escape on the list,
reveal, the wheel and arriving rows, help; the live histogram against Learn's; Learn listening, learned, one
undo step, dismissed by a click, by the next edit, too few esses (the status line in the histogram's words),
Return; the reset: a click with the hover frame and help (whole at the minimum width), a right-click not, Return while
frozen, Space, the accessible press, rows, totals and histogram counted from the mark, the history, its events, a
freeze, Learn's capture and result, the session and the undo history unchanged, a transport start resetting, a locate
while playing and a block's dropout not; the Harsh line: none with Harsh off, the totals growing by it with Harsh on,
its figures against the window's records computed apart, its accessible text, emptied by a reset and filling again;
collapsed and overlay); the help
texts one sentence each, each whole in the status line at the default size (the display's hints included), and every
focusable control described; the factory presets (the categories, the
count, one loaded from the menu leaving Listen, Bypass and the latency, one undo step); the status line (its
Manual › F1 and the card it grows), ⚙ › Help's Manual ↗, Learn, Live; the kit's manual card checks
(`checkManualCard`: every control mapped, F1 by pointer and focus, closing, the press reaching the knob, the
right-click item, placement at 720 × 420 and 1200 × 720, contrast); the manual's section view (every section of the embedded manual on the 460 px card within 432 px,
Split's row found and marked in *The three shapes*, drawn whole, the Threshold row as a definition list after its
"(Voice)" line, every text and the focus ring at their contrast in Dark and Light); and Blocks (`BlocksSelfTest.cpp`,
`HALITE_SELFTEST_ONLY=blocks` alone): Auto and back with a shape each and nothing of Auto moved; every face of Scan on the
real processor under a transport, a host without a song position, older settings marked, what the status line says after a scan,
changes kept and lost; trims (exact, one undo step back
and forth, Shift, Escape, both ends, several at once, a second finger, a block that is off, the editor closed in
mid-drag), edges, the threshold line; clicks, marquee, keys and their bursts, double-clicks, the menu, typed
trims, the list and the view selecting each other, accessible values; the wheel, zoom, Fit, the overview, Follow;
cuts drawn at their depth, chips apart at every zoom, an edit drawn as a whole redraw would, a playing frame
repainting two strips, nothing repainted while nothing moves; the layout at every size; the session.

```sh
cmake --build build-dev --target HaliteUiSnapshot
xvfb-run -a build-dev/plugins/halite/tools/HaliteUiSnapshot_artefacts/Release/HaliteUiSnapshot <scratch dir> --selftest
xvfb-run -a build-dev/plugins/halite/tools/HaliteUiSnapshot_artefacts/Release/HaliteUiSnapshot <scratch dir>
HALITE_TIMING_ONLY=1 xvfb-run -a -s "-screen 0 2560x1600x24" build-dev/plugins/halite/tools/HaliteUiSnapshot_artefacts/Release/HaliteUiSnapshot <scratch dir>
```

To time on performance cores only, put `taskset -c 2,4` between `xvfb-run …` and the tool (on the i9-12900K
the performance cores are CPUs 0–15, the efficiency cores 16–23).

`docs/screenshots/` keeps only the scenes the docs and the website show; `tools/release.py screenshots halite`
re-renders them through oxipng (`docs/RELEASING.md`, *The screenshots*).

## Files

| File | Role |
|---|---|
| `HaliteEditor` | the editor on the kit's `EditorShell` and `PresetMenus` (statusLine reports): layout, reflow, frame clock, ⚙'s Latency section, the zoom menu, Escape's order, the help (`helpShown`, `helpHidden`; the shell is the `HelpHost` and owns the manual card) |
| `HaliteController` | the kit's `Controller` with Halite's help texts and steps, modes, solos, latency, mode summary, UI state |
| `Theme` | `brand()` (name, version), the contrast pairs of Halite's own beyond the lane palette's, the dimmed Harsh chip's strength |
| `UiState.h` | the frozen UI state keys |
| `Help` | every control's name and sentence |
| `ManualMap.tsv` | each control's link into `docs/MANUAL.md`, embedded with it (`docs/MANUALS.md`; `common/DESIGN.md`, *Manual*): every help ID `Help.cpp` and the spectrum report |
| `DisplayToolbar`, `ControlBar` (and `AdvancedRow`) | the parts |
| `DisplayModel` | the display's one reader of the feed: history mirror, events, ess candidates, cut, meters, spectrum, freeze |
| `DisplayScales` | the display's mappings and hit-testing, apart from any component (`tests/DisplayTests.cpp`) |
| `MainView` (`TimelineView.cpp`, `CloudView.cpp`) | the main view: Timeline, Cloud, their threshold lines; in Blocks it shows `BlocksView` |
| `WaveColumns` | the two-tone waveform with the removed part, the cut and S, one physical column at a time: the Timeline's and the block view's |
| `BlocksModel` | what Blocks' parts share: the scanned song with its cuts now, the window on it, Follow, the selection, the edits |
| `BlocksView` | the block view: overview, waveform, blocks, chips, threshold, playhead, the hand on them |
| `BlocksSidebar` | `BlocksTotals`, `BlockList`, `LevelsHistogram` |
| `SidebarParts.h` | what both sidebars draw alike: caps, peak bars and their axis, accessible text values |
| `SpectrumView`, `MeterStrip` | the spectrum, the meters |
| `DisplayParts` | the events sidebar: `EventTotals`, `EventList`, `LearnHistogram` |

From the workbench kit (`common/ui/workbench`, common/DESIGN.md, *Workbench*): `Widgets`, `Bindings`, `Header`,
`StatusLine`, `Dialog`, `WorkbenchLook`, `UserSettings`, `DrawCache` (with `opaque`), `Raster.h`, the fonts.

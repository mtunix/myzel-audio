# Agate UI design: the workbench, direction A

Agate's editor on the tools lane's workbench kit (`common/ui/workbench/`, common/DESIGN.md, *Workbench*). The
look and the layout come from the mocks in `../../docs/mocks/` (direction A, PLAN.md, *UI: the workbench*,
Settled 6) in the lane palette (Settled 33): the kit's header, a display toolbar over one display whose tabs are
the four views, the sidebar beside it, the keyboard strip under the Map, the control bar, the Advanced row and the
status line. The mocks are a reference for layout, hierarchy and tokens, not for exact pixels.

This page is M4's: the shell, the parts every view shares, the editor model, the five views (Quick, Map, Wave, Mod,
the sidebar), how they work together (*Integration*) and the snapshot tool. Decisions taken while building it are
marked *(provisional)* with the alternative not taken; PLAN.md's *Settled* gets them once confirmed.

## Identity

- **Canvas and palette:** the workbench's Navy and the lane palette, Dark and Light (common/DESIGN.md, *Tokens*,
  *Lane palette*). Agate brings no colour of its own; `brand()` is the name and version only.
- **The lane's amber is what acts:** the selection, markers, handles, held keys, knob arcs, focus. The second
  accent (burnt orange) marks key switches. The mocks' lavender (`ACC`) and muted group tints (`GT`) are not used.
- **Groups and their zones** take the categorical set "Stepped" in its order (`theme::groupTint`, the group's
  `tint`), always with the group's name or number beside the colour (Settled 33).
- **No caution colour anywhere:** an instrument has no Bypass (the host's is the bypass), and coral stays Bypass's
  (the lane's rule). A missing sample is told by a mark and words in secondary, never by colour: a hatched box
  with a dashed edge on the Map, a small crossed box before the name in the zone list and the Wave inspector.

## Tokens

The kit's tokens alone. Where Agate puts them:

| Token | Used for |
|---|---|
| accentFill | knob arcs and the selected segment in Dark, held black keys, the scope chip's swatch at Instrument |
| accentText | held white keys, knob arcs and the selected segment's ink in Light, focus rings |
| secondFill | key-switch keys (black and white) |
| secondText | the latched key switch's outline |
| category(n) | a group's swatch (the scope chip, and every view that draws a group) |
| trackActive | the white keys (`theme::whiteKey`) |
| canvas (Dark), signalCore (Light) | the black keys (`theme::blackKey`) |
| background | the window, the toolbar, the keyboard's gutter under a view's axis is `canvas` |
| surface | the header, the control bar, the Advanced row |
| canvas | the display's views (the placeholders draw their name on it) |
| panel | the keyboard strip's ground under its keys |
| line | borders, the line between the display and the right column, section rules |
| secondary | section titles ("EDIT AT", "PITCH", …), labels, captions, octave names, the playable-range bar, the status line's summary |
| faint | the breadcrumb's empty step ("No zone") |
| signalFill, signalLine | the envelope picture's area and line |

### Contrast

The self-test checks the kit's pairs in both themes (`checkContrast`) and Agate's own (`SelfTest.cpp`): section
titles on the control bar at 4.5:1; at 3:1 a held key against the white and against the black keys, a key switch
and the latched switch's outline on a white key, the octave names on a white key (small mono figures, read as
marks). The black keys against the white keys
reach 1.3:1 at least: the keys' shapes carry the difference, as on a real keyboard. Light's accent fill is too pale
on the white keys, so a held white key takes the accent's ink (`theme::heldKey`).

## Type

The kit's: Inter for words, JetBrains Mono for figures (`type::`). Section titles tracked capitals 10 px Medium
in `secondary`; the knobs' read-outs mono 11 px, their captions 10.5 px; the breadcrumb mono (the scope's names are
file-like); the status line's help sans, its summary mono; the octave names in the kit's axis type (mono).

## Layout

Computed from the window's real size (`AgateEditor::computeLayout`), top to bottom:

| Area | Size at 1200 × 720 (the mocks) | Compact (under 640 tall) |
|---|---|---|
| Header | 44 | 40 |
| Display toolbar | 32, 12 px in from the sides | 30 |
| Display | the rest: 488 at the default | |
| Advanced row | 40 when open (More), between the display and the control bar | 40 |
| Control bar | 128 | 112 |
| Status line | 28 | 26 |

- **The display** holds the view on the left and the right column on the right: the sidebar (Groups at the
  user's width, 280 by default, 240 … 480; Browser 360) or the view's own panel (`View::ownPanel`), never more
  than half the display, with a 1 px line between. The sidebar toggle hides the column; the view then takes the
  width. The keyboard strip (44) sits under views that ask for it (`View::keyboardKeys`), starting at the view's
  `keyboardInset` (the Map's velocity axis, 40), so keys and the view's columns share their x.
- **Default 1200 × 720**, **minimum 960 × 600** *(provisional; rejected: the mocks' 1200 × 720 as the minimum,
  too large for a laptop's host window)*: 960 wide, the control bar keeps every section with the Amp envelope's
  read-outs alone in two rows (no picture) and one macro (snapshots `map-05-minimum`, `relink-05-minimum-light`);
  the display keeps a 480 × 300 view. Maximum 3840 × 2400, no fixed aspect.
- **Compact below 640 tall** *(provisional)*: header 40, toolbar 30, status 26, control bar 112 with 40 / 48 px
  discs, gaps 10.
- **The control bar** lays out from the left: Edit at (its well's width), Pitch (two knobs), Filter (the filter
  selector and type over three knobs, Cutoff larger), Amp envelope (a picture over four read-outs, 320 wide; where
  that does not fit, the read-outs alone in two rows), Macros (as many as fit, up to eight), and More at the right
  end, reserved first so it never leaves the window. Gaps 14 (10 compact), sides 16.
- **The Advanced row** lays out Level, Pan, Voices, Mode, Quality, Preload, Output, MPE with 18 px gaps; narrower,
  12; narrower still, 6 and the segments without their labels.
- **The header** is the kit's, its Bypass hidden; the read-out (`23 / 64 · 412 MB`) takes Bypass's place and
  grows to its widest text.
- **Window sizes** in ⚙ › Window size: S 1000 × 600, M 1200 × 720, L 1440 × 864, XL 1680 × 1008.

## Parts

| Part | File | Contents |
|---|---|---|
| Header | kit `Header` | cube and name, the instrument field (the preset menu: Save as, Rename, Delete, then Agate's *Embed samples in the session*), A/B, undo, redo, the voices and memory read-out (`voices` help), ⚙ (Theme, Window size, Help…). No Bypass |
| Display toolbar | `DisplayToolbar` | the view tabs (Quick · Map · Wave · Mod); the breadcrumb Instrument › group › zone, each step a button that sets Edit at; the view's zoom (`View::zoomText`, `zoomMenu`; hidden where the view has none); Snap (dimmed where the view does not use it); the sidebar toggle |
| Quick | `views/quick/QuickView` | the one-sound page (PLAN.md, *Two depths*; *Quick* below) |
| Map | `views/map/MapView` | the zones over keys and velocities, lit while they play; edge, move and copy drags, Stack and Spread; the file drops' five targets (*Map* below); zoom C0 – B6 in a new session, an opened instrument's own zoom (All keys when it has none) (`mapKeyLo`, `mapKeyHi`, `mapVelocityZoom`); the keyboard strip under it with a 40 px axis inset |
| Wave | `views/wave/WaveView` | the shown zone's waveform, markers, playheads, loop seam and Auto-loop candidates; its inspector in the right column (*Wave*) |
| Mod | `views/mod/ModView` | the matrix as rows, *Add slot*; its own panel with the three envelopes and four LFOs (*Mod* below) |
| Sidebar | `views/sidebar/SidebarView` | Groups (groups, rules, zones) and Browser (`sidebarMode`): *Sidebar* |
| Keyboard strip | `KeyboardStrip` | whole octaves over the view's keys; keys held now (MIDI, CLAP, the strip itself) in the accent; key switches in the second accent, the latched one outlined; the instrument's playable range as a bar over the keys; octave names on the C keys (middle C is C3, as Logic and Cubase *(provisional; rejected: C4)*); white keys `trackActive`, black keys a step darker *(provisional: the mocks' look in the lane's tokens)* |
| Control bar | `ControlBar` | Edit at (Instrument · Group · Zone) over the scope chip (swatch, name, one line on what the scope edits); Pitch (Tune or Fine, Glide); Filter (1 · 2, type and slope menu, Cutoff, Res, Drive); Amp envelope (picture, A D S R); Macros; More |
| Advanced row | `AdvancedRow` | Level and Pan at the scope; Voices; Mode (Poly, Mono, Legato); Quality (Draft, Standard, High); Preload; Output; MPE |
| Status line | kit `StatusLine` | the help of the control under the pointer or in focus; on the right the view's summary, else quality, underruns, missing samples (a click on the summary while it counts missing samples opens Relink) |
| Relink dialog | `RelinkDialog` | the missing samples' search (*Relink* below) |
| Help card | through the shell | F1 grows the help into the kit's manual card on its section or row of `docs/MANUAL.md` (the map: `src/ui/ManualMap.tsv`, every help ID in it, `AgateTests "[manual]"`); ⚙ › Help… as in the kit |

**Edit at.** The control bar and the Advanced row's Level and Pan edit the scope:

| Control | Instrument | Group (the focus group) | Zone (the focus zone) |
|---|---|---|---|
| Pitch | Tune (parameter, semitones) | dimmed: a group has no pitch offset *(provisional; rejected: a new group pitch offset in the format)* | Fine (the zone's cents) |
| Glide | parameter | dimmed | dimmed |
| Cutoff, Res | the selected filter's parameters | the group's offsets (semitones, resonance) | the zone's offsets |
| Drive | the instrument's voice drive | the group's offset | the zone's offset |
| A, D, S, R | Amp envelope parameters | the group's ENV 1 offsets | the zone's ENV 1 offsets |
| Macros | parameters, named from the instrument | the same at every scope *(provisional; rejected: hiding them outside Instrument)* | the same |
| Level, Pan | Volume, Pan parameters | the group's level and pan | the zone's |

A parameter edit is the host's gesture and the history's step; an instrument edit is one `EditorModel::edit`, or a
drag as one gesture (`beginGesture` … `endGesture`), one step either way. A dimmed control still shows its help.

**Views: the stub sections.** Each view's builder replaces its stub with the view's own design (what it shows, its
interactions, its scenes and checks) in this section, and adds its parts to *Files*.

### Quick

One sound in one group (PLAN.md, *Two depths*), board 04. The view reads the instrument as Quick with
`build::quickView`; anything else (several groups, several sounds in one) shows a message and *Show the Map ›*, and
the modes dim. Every edit goes through the M2 operations (`src/plugin/OPERATIONS.md`) or the build functions in
`dsp/build/Quick.h` inside `EditorModel::edit` or a gesture: one undo step each, a drag one gesture.

**Layout**, top to bottom inside the display (16 px sides): the mode row (30 px: Classic · One Shot · Slice ·
Record, the sound's name and "· 6.00 s · 44.1 kHz · 16 slices" in mono, the Flex pill on the right); the wave
(tags row 22 px, canvas, ruler 16 px) taking what is left, never under 96 px; the mode's settings row (labels over
controls, 42 px a row, flowing onto more rows when narrow) with Drag MIDI and *Open as instrument ›* at the right
of its last row; the two LFOs in one row, or two when narrow, dropped before the wave goes under 96 px; in Slice
the caption "Slices 1–16 play from C1; the bar above the keys marks them." The keyboard strip sits under the view
(`keyboardInset` 16): the slices' keys widened to three octaves in Slice, two octaves either side of the root in
Classic and One Shot, none without a sound *(provisional; rejected: the strip in Slice only)*.

**The modes** are a segmented control over `InstrumentBuilder::setQuickMode`: a switch keeps what it leaves in the
stash and brings it back on the way in (`switchMode`), so Slice → Classic → Slice gives the same slices. A
switch that needs slicing runs as the builder's job; its progress shows on the mode row.

- **Classic**: Root, Fine, Loop (Off · Forward · Reverse · Alternate; turned on with none set it loops the sound's
  second half), Crossfade (`setClassic`). The wave shows Start, End, the loop (an accent wash, the crossfade a
  stronger one) with their tags; all four markers drag.
- **One Shot**: Root, Fine, Fade in, Fade out (seconds), Direction (`setOneShot`). The fades draw as ramps with
  square handles at the canvas's top, grabbed there so the region's edges stay reachable under them.
- **Slice**: Slice by (Transients, Beats, Equal divisions, Manual) with its own control beside it (Sensitivity as a
  slider, Every 1/4 … 1/32, Slices 2 … 64), Start key, Keys (Chromatic · White · Black), Playback (Gate · To end),
  Fade in, Fade out, Drag MIDI. Slice by and its control run `InstrumentBuilder::slice`; Sensitivity commits once
  when the hand lets go or a burst of steps ends (`DeferredBinding`), one job and one step. Keys, Start key,
  Playback and the fades are `applySliceSettings` in one edit; a setting that would push a slice past key 127 is
  refused and the status line says why.
- **Record**: Record (Stop while a take runs), Start (Now · Threshold), Threshold, Longest take, the input meter
  (dB from −60, the threshold marked; `Recorder::takePeak` each frame, a 24 dB/s fall) and its state ("Waiting for
  −40 dB", "Recording 3.2 s", "The Record input is off: …"). The take lands in Classic (`InstrumentBuilder::record`).

**Hand edits on the slices.** Drag a marker (after 3 px; Snap puts it on the sixteenth grid of the sound's tempo
from its first slice), double-click the wave to add one, Alt-click a marker, its right-click menu or Delete on the
selected slice to remove one. Each rebuilds the set with `makeSlices` from the new markers, the slices' own zones
as templates (an added marker copies the slice it splits, a removed one drops the right-hand slice), sets the
method to Manual, and is one step; a drag is one gesture. A click selects a slice (the sidebar's and the
breadcrumb's focus zone) and plays it while held; Return plays the selection for 300 ms; Left and Right walk the
slices. Every edit starts from `now()`: the host's newest instrument (`EditorModel::catchUp`), with the wave
brought up to it, so a second edit before the next frame counts the markers the first left. The view keeps the key a press started: the note ends on that key, at the release or as soon as the root,
the slice or the sound under it changes or the view goes away. Tags over the canvas give each slice its number and key ("6 F1"), the selected one on the accent fill;
where a slice is too narrow the tag shrinks to the number, then goes.

**The Flex pill** (the selected-tint wash when Flex is on): the switch, ✓ Follow tempo, the tempos
("95.0 BPM from its name → 120.0"; where the sound's tempo comes from goes first when the row is short, then the
tempos), Speed ½× 1× 2×. In Slice it is `setSliceFlex` over every slice, otherwise the sound's zone's
`flex`. The host's tempo is `AgateProcessor::getHostTempo`; with none it reads "no host tempo". The status line's
summary reads "Flex · 95 → 120 BPM · …" while Flex follows a host tempo, and the reason when Flex is on but the
sound's sample rate is outside what it works at (`flex::fileRateRefusal`).

**The LFOs.** Each shows shape, rate (Hz; editing it turns sync off), target (Off, Pitch, Cutoff, Level, Pan; "·
wheel" when the slot has the mod wheel as Via) and amount in the target's unit (± 24 st, ± 96 st, ± 24 dB,
± 100 %). Quick edits the first matrix slot whose source is that LFO, adding one when a target is chosen and
there is none (a full matrix is refused) *(provisional; rejected: a Quick-only LFO panel replacing the sidebar)*.
The rest of the voice (Pitch, Filter, Amp envelope) is the control bar's, as in every view.

**Drag MIDI** writes `InstrumentBuilder::dragMidi`'s file (type 0, 960 PPQ, one note per slice) when a drag
starts and hands it to `performExternalDragDropOfFiles`; a click says to drag it.

**Open as instrument ›** shows the Map on the same sound with the group selected: the view and the selection only,
no step *(provisional; rejected: `InstrumentBuilder::openAsInstrument`, whose step changes only the document's
`ui.view`, which Save overwrites from the session keys, so it would undo nothing visible)*.

**A drop on Quick** takes the first audio file: with a sound already there, "Clear the sound" (the zones, both
stashes, the unused samples) then the drop (`DropTarget::optimized` in Classic and One Shot, `slice` in Slice, the
host's tempo), two steps.

**The waveform** is the view's own small peak cache (`QuickPeaks`): a reader thread reads the sound through
`stream::makeFileReaderSource` in 64k-frame chunks into min, max and RMS per bucket (at least 16 frames, at most
2^18 buckets), keyed on the sample, file, container entry and fingerprint; the message thread never reads audio.
Peaks in `signal`, the RMS core in `signalCore`, drawn to the sound's own peak at most 24 dB up *(provisional;
rejected: drawn at its level, where a quiet break reads as a line)*. The zoom (`quickZoom`: Whole, ½, ¼, ⅛,
centred on the selected slice or the loop; the wheel scrolls) reads in bars or beats where the sound has a tempo,
else seconds. The ruler counts bar.beat from the first slice, or seconds.

**Without a sound**: "Drop a sound here, or choose Record to capture one." and no settings; in Record "Press Record
to capture the input; the take lands in Classic."

**Help IDs** (`QuickHelp.cpp`, table `quick`): `quickMode`, `quickWave`, `quickSliceBy`, `quickSensitivity`,
`quickBeat`, `quickDivisions`, `quickStartKey`, `quickKeys`, `quickPlayback`, `quickSliceFadeIn`,
`quickSliceFadeOut`, `quickRoot`, `quickFine`, `quickLoop`, `quickCrossfade`, `quickFadeIn`, `quickFadeOut`,
`quickDirection`, `quickRecord`, `quickRecordStart`, `quickThreshold`, `quickMaxLength`, `quickInput`, `quickFlex`,
`quickFollowTempo`, `quickSpeed`, `quickDragMidi`, `quickOpenInstrument`, `quickLfoShape`, `quickLfoRate`,
`quickLfoTarget`, `quickLfoAmount`.

**Tab order**: the modes, the Flex pill, the wave, then the rows as laid out, the actions, the LFOs.

**Scenes** (`tools/ui_snapshot/views/quick/QuickScenes.cpp`, the corpus's drum break with its onset list's hits
200 ms apart as 16 slices, Flex following a 120 BPM host): `quick-01-slice` (board 04; both themes, also 2x),
`-02-sidebar`, `-03-classic-loop` (both themes), `-04-oneshot`, `-05-record` (both themes), `-06-empty`,
`-07-not-quick`, `-08-minimum`, `-09-large-light`, `-10-zoom` (¼), `-11-help`, `-12-focus`, `-13-slice-by-menu`.
**Checks**: every mode switch there and back gives the sound as it was, each switch one undo step (Slice ↔
Classic, Slice ↔ One Shot, Classic ↔ One Shot, Classic ↔ Record, Classic ↔ Slice); add, move, delete a marker
(through the view and through mouse events on the wave: double-click, drag, Alt-click) and Keys each one step that
one undo takes back; a start key past 127 refused; Drag MIDI's file parses with one note per slice; the strip
covers the slices' keys; the picture read off the message thread; every control titled with a one-sentence help,
inside the view; Tab order; both themes draw; Open as instrument no step; a three-group instrument is not Quick;
Record's controls; a loop-start drag, Flex off and Speed each one step; a warm repaint draws the wave from its
cache; the frame's cost; a sound held in the wave leaves nothing sounding after Ctrl+Z of its root, a new root, moved
or newly cut slices, the sound removed or replaced, another instrument, or another view; Flex on a 400 Hz file says why;
edits with no frame in between (two deletes by index and by the Delete key, down to one slice and none, an add and
Keys after a delete, a delete after an undo) each start from what the last one left.

### Map

Every zone over keys and velocities, boards 01, 06 and 08. Keys run across, the strip's own: `MapGeometry` takes
`KeyboardStrip::Geometry` over the view's width less the 40 px velocity axis, a white key's column clipped by its
black neighbours, so each column lies over its key (a self-test check). Velocity runs up, 127 at the top;
`mapVelocityZoom` (1, 2, 4, 8) shows the loudest part, the wheel with Alt zooms it and the wheel alone scrolls it.
The zoom menu: All keys, Fit the zones, C0 – B6, C1 – B6, C1 – B4, C2 – B5, Velocity ×1 to ×8; Cmd and the wheel zoom
the keys by an octave around the pointer, Shift and the wheel scroll them.

- **A zone** is a rectangle in its group's tint (the categorical set, `theme::groupTint`): a wash (16 % in Dark,
  34 % in Light) with the tint's ink as its edge, the root key as a tick at its foot in text.
- **Group numbers** on chips (the tint's fill, the number in `onAccent`, 3:1 or better in both themes, a self-test
  check): at a corner of a zone's visible part that no zone above covers and no other chip takes, at most one
  chip of a group within 160 px of another, so a row of a group's zones is named every few zones, not on each.
  A group whose zones are all covered still gets one chip on its largest visible part (`MapView::placeLabels`,
  run at each layout; every group with area on screen has a chip, a self-test check) *(provisional; rejected: a
  number on every zone, which filled the Map with chips; a legend, which needs the eye to travel)*.
- **A missing sample** (its location not found): the zone is hatched in secondary with a dashed edge, the hover
  line starts "Missing ·" ("Changed ·" for a file found but changed) and the help says it is silent and that a
  right-click relinks *(provisional; rejected: coral, Bypass's alone)*.
- **Empty**: with no zone the plot says "Drop samples or a folder here, or send files from the Browser." in
  secondary. Narrow zones lie over wide ones (drawn in order of area),
  so a layer under a wide zone still shows and a click takes the smallest zone under the pointer. The hover names
  the zone in the status line: its name, then group, number, root, keys and velocities.
- **Lit** while a voice plays it: a stronger wash of its tint (30 % in Dark, 52 % in Light, `MapView::litAlpha`)
  and a 2 px edge in the tint's ink; the chips are drawn again over it. A lit wide zone (an ensemble's whole
  keyboard) so stays a wash the layers above it show through *(provisional; rejected: a solid fill, which flooded
  the Map whenever a wide zone played)*. The frame reads the telemetry's voices (their zone handles) and repaints only the zones
  whose state changed *(provisional: on or off; rejected: brightness following the voice's level, which repaints
  every playing zone every frame)*.
- **Selection** in the accent: a 1.5 px outline on each selected zone; the focus zone's four edges carry handles
  (the lane's discs) and its chip (root and fine tune, keys, velocities, name). A click selects, Shift or Cmd adds
  or removes (the clicked zone the focus), a drag on an empty spot draws a band that selects what it touches, a
  click there clears the zones. The scope follows the selection (`EditorModel`).
- **Drags**, each one gesture and one undo step named for the history: an edge (keys or velocities, every selected
  zone by the same amount, each clamped: "Change zone keys", "Change zone velocities"); inside a zone, a move (the
  root moves with the keys, Shift keeps one axis: "Move zones"); with Alt, copies of the selected zones into their
  own groups, the copies selected ("Copy zones"). A drag starts after 3 px. With Snap a velocity edge snaps to
  another zone's edge within 6 px, else to the grid of 8 (1, 9 … 121 below, 8, 16 … 120 and 127 above); keys are
  whole always *(provisional; rejected: snapping keys to octaves)*.
- **Keys** (the view in focus, by Tab: a click does not take focus, the kit's rule): the arrows move the selected
  zones a key or a velocity step (8 with Snap, 1 without), Shift the upper edges instead; a burst of presses is one
  step ("Nudge zones", 400 ms). Page Up and Down move the focus zone, Cmd+A selects every zone, Return or a
  double-click plays the focus zone's root, Escape cancels a running drop or clears the selection.
- **The menu** (right-click): Stack the zones (the focus zone's keys, velocity 1 – 127 in equal layers, softest
  the lowest-lying), Spread the zones (distinct roots: each zone to the midpoints between its neighbours' roots
  over their joint keys; one root: a key each from the lowest, the root moving with it; velocity 1 – 127), Select
  the group's zones, Fit the zones, All keys; with samples missing, *Relink n missing samples…* last (*Relink*).
  Each edit is one `EditorModel::edit` *(provisional: these rules; rejected: asking for a key count)*.

**Drops** (board 06). Files dragged from the file manager (`FileDragAndDropTarget`) or from the Browser's list (an
internal drag whose description is the absolute paths: an array, or one per line) show the overlay: a veil over
the map, "Drop N files" ("1 folder", "3 items" for files and folders together) and the files' common pattern (`felt_mf_*.flac`) with where they go (a new group; the empty
instrument), and the five targets as cards (Chromatic, Optimized, Velocity stack, Slice, Zone per note) with their
icon, a line and what they will make ("12 keys", "1 key, 12 layers"). Slice and Zone per note take one file: for
many files, or a folder, they are dimmed and refuse. The card under the pointer is hot (the accent's tint and edge,
"release to map", its help in the status line); a pill with the same count follows the pointer (dropped onto the card's foot where it would hide the hot card's
caption). Under the cards, the
analysis's order as read-only pills, *Root key from File header › File name › Analysis* and *Layers by File header ›
File name › Loudness* (`analysis::Options`' defaults; `DropSettings` does not carry them yet), on two rows when
narrow, and the note that the originals are never changed. Releasing over a card runs
`InstrumentBuilder::drop` with that target and its default keys (Chromatic from C1, a stack on C3) *(provisional;
rejected: the key under the pointer, hidden by the cards)*; elsewhere it drops nothing and says so in a flash
*(provisional; rejected: Optimized by default)*. One instrument file alone shows "Open <name>" with no cards and
opens on release, no undo step, as the M2 operation does. A running drop shows a strip at the map's top right (the group chips placed where it is not; its
name, a bar in the accent, Cancel); when it ends the new group (or the filled empty one) is selected. A drop is one
undo step; a cancelled one none. The overlay reads no file (no header, no duration): nothing on the message thread.

The edits are functions on an `Instrument` (`MapEdits`: resize, move, copy, stack, spread, the grid), the geometry
its own (`MapGeometry`), the overlay and the progress strip `DropOverlay` and `DropProgress`. The help table is
`map`: the view, a zone, each target, Cancel.

### Wave

The shown zone's audio and every marker on it, board 03. The zone is the focus zone (the sidebar's, the Map's,
the breadcrumb's); with none it is the last one shown (`waveZone`), else the view says "No zone is selected: choose
one on the Map or in the sidebar's zone list." Every edit is the shown zone's alone, one `EditorModel::edit` or a
drag as one gesture, named for the history ("Move loop end"); the actions are the M2 operations
(`src/plugin/OPERATIONS.md`) through `EditorModel::follow` *(provisional; rejected: the inspector editing every
selected zone, which the sidebar's rows already do)*.

**Layout**, inside the display (16 px sides): the chips row (26 px), the waveform, the time axis (20 px; its end labels kept 8 px
from the view's edges, off the window's edge and the column's rule); under them,
146 px high with 12 px either side, the loop seam close-up and the Auto-loop candidates (at most 420 px, half the
width), 16 px apart. The panes go before the waveform drops under 150 px. The inspector is the view's own panel in
the right column (`View::ownPanel`, 260 to 340 px; the editor places it).

**The waveform** comes from the view's peak cache (`WavePeaks`, one per process): a low-priority worker reads the
sample through `stream::makeFileReaderSource` (plain files, zip and SF2 entries) into min, max and RMS of the mono
mix in bins of 32 frames (wider past 2^18 bins) with four coarser levels, and each bin's first zero crossing. The
result is written as a peak file (`<user cache>/Peaks/<xxh64>-<size>-<entry>.agpk`, keyed on the fingerprint and the
container entry; trimmed to 48 MB past 64 MB) and read from there next time; the message thread never reads audio,
a peak file or an excerpt (the self-test counts). Peaks in `signal`, RMS in `signalCore`, drawn to the file's peak
at most 24 dB up, as Quick draws *(provisional; rejected: at its level, where a soft layer reads as a line)*. Under
a bin's width the frames themselves draw (an excerpt, read by the same worker), under a frame a pixel as a line
through them. The picture is cached (`ImageCache`, keyed on size, scale, theme, the reading, the excerpt and the
range); markers and playheads draw over it.

**Markers**, all in the accent (the lane's rule: what acts is amber): Start and End as lines with outlined chips
("Start 0.050 s", "End 2.834 s"; outside the region a wash of the background), the loop as a light accent wash with
its start and end on filled chips ("Loop 1.000 s", "2.700 s"), the crossfade as a stronger wash before the loop end
with its chip ("× 300 ms") and a square handle at the foot, the fades as raised-cosine ramps with square handles at
the top, the anchor as a triangle at the foot. Chips keep their markers' order and push apart where they meet. The
Auto-loop candidates show as faint ticks at the top and foot, a previewed one as a dashed pair.

- **Drag** any of them (after 3 px; one gesture, one step): Start, End, Loop start and Loop end snap to the nearest
  zero crossing (within 8 px or 1 ms) while Snap is on (`snap`, the toolbar's and the inspector's switch); Shift
  moves a fifth as far, Alt skips the snap *(provisional; rejected: the mock's Shift-drag moving the whole loop, as
  the task names Shift for fine)*. Dragging the Loop chip moves the whole loop. The rules keep the zone playable: at
  least 16 frames in the region and in the loop, the loop inside the region, the crossfade no longer than the loop
  or the room before it (the engine's limit), the fades inside the region, End at the file's end stored as "to the
  end".
- **Keys** (the waveform takes focus by Tab, not by a click): Up and Down choose the marker, Left and Right move it
  to the next zero crossing (within 50 ms) with Snap on, else a pixel; with Shift a frame. A burst is one step (it
  ends 400 ms after the last key). + and − zoom, Home shows the whole file.
- **Zoom and scroll**: Ctrl or Cmd with the wheel zooms at the pointer, the wheel scrolls, a drag on empty canvas
  pans, a double-click toggles the whole file and the zone; the toolbar's zoom reads "0.7 – 3.0 s" with Whole file,
  The zone, The loop, Zoom in, Zoom out. The range is `waveStart`, `waveEnd` (0, 0 the whole file).

**Playheads.** Every voice on the shown zone (`EditorModel::telemetry`, by the zone's handle) as a dashed line in
`text` at 60 %, at the frame clock; a moving one repaints its own strips, never the picture.

**The loop seam** (left pane): ±12 ms round the loop end (`signalCore`) over the same round the loop start (dashed
accent), the crossfade shaded before the seam, and "seam error −25 dB": 10·log10(1 − r), r the normalised
correlation of the two sides over ±10 ms, the measure Auto-loop ranks by (`dsp/analysis/NOTES.md`, *Auto-loop*)
*(provisional; rejected: the mock's "seam step", which needs the loop body read again)*. Without a loop: "The zone
does not loop: choose a loop mode, or a candidate."

**Auto-loop candidates** (right pane): the zone's ranked candidates, best first, "2.505 – 2.612 s", their seam
error, the chosen one marked. They are the M2 job's own (`analysis::Client` on the shared service, with the request
the Auto-loop operation makes), asked 0.25 s after a zone is shown and kept per file, fingerprint and region
*(provisional; rejected: a loop-result cache in the analysis service, outside the view's files)*; samples inside a
pack or a SoundFont have them too (Settled 115). A click or Return loops the zone on a row ("Choose loop
candidate": forward, correlated crossfade, play to end kept); Up and Down preview one on the waveform.

**The inspector** (board 03's right column): the zone's name with its file's rate and depth; Root and Tune; Keys and
Velocity (low to high; note names or numbers); Level and Pan; Output (the group's, Main, Out 2 … 9) and One shot;
Loop (Off · Forward · Alternate · Reverse, dimmed under One shot), Crossfade (ms) and its shape (Equal gain, Equal
power, Correlated); Play to end on release; Snap to zero crossings (the toolbar's `snap`; the row that goes first
when short of height); Flex with Rhythmic · Tonal; Follow tempo with Speed ½× 1× 2× (dimmed while Flex is off);
then Auto-loop (the next candidate, "Next loop" while the zone sits on one, its progress on the button), Crop… (to
the audible part, `analyseZones` crop; to a new file, `cropToNewFile`), Normalise and Find root (`analyseZones` root
key). The actions are off without the sample's audio (Auto-loop and Crop… then wear `DisabledCover`: the kit's
filled and menu buttons have no disabled look); a missing or changed sample says so under the title with the
missing mark, in text colour (never caution), with *Relink…* at the note's right; Flex switched on for a file whose
sample rate it does not work at says so in the same place, without the mark (Quick says it in the status line); the plot's own note ("The sample
is missing: Relink searches your folders for it.") has a *Relink…* button under it (`waveRelink`). Fields drag as
one gesture and take typed values.

**Help IDs** (`WaveHelp.cpp`, table `wave`): `waveDisplay`, `waveStart`, `waveEnd`, `waveFadeIn`, `waveFadeOut`,
`waveLoopStart`, `waveLoopEnd`, `waveCrossfadeHandle`, `waveLoopChip`, `waveAnchor`, `waveSeam`, `waveCandidates`,
`waveRoot`, `waveTune`, `waveKeyLo`, `waveKeyHi`, `waveVelLo`, `waveVelHi`, `waveLevel`, `wavePan`, `waveOutput`,
`waveOneShot`, `waveLoopMode`, `waveCrossfade`, `waveCrossfadeShape`, `wavePlayToEnd`, `waveSnap`, `waveFlex`,
`waveFlexType`, `waveFollowTempo`, `waveSpeed`, `waveAutoLoop`, `waveCrop`, `waveNormalise`, `waveFindRoot`. A marker
under the pointer or in focus shows its own help.

**Tab order**: the waveform, the candidates, then the inspector top to bottom.

**Scenes** (`tools/ui_snapshot/views/wave/WaveScenes.cpp`, the trumpet's soft zone unless named): `wave-01-loop`
(board 03; both themes, Dark also at 2x; a playhead in the line's C#4), `-02-loop-zoom`, `-03-close-zoom` (14 ms
round the loop end, the frames as a line; Light), `-04-candidate` (the first chosen, the third previewed),
`-05-one-shot` (the upright), `-06-minimum`, `-07-no-zone`, `-08-missing` (Light), `-09-fades-flex` (fades, anchor,
Flex on; Light), `-10-focus` (the Loop chip in focus), `-11-menu-crop`, `-12-help-loop-end` (Light), `-13-flex-rate` (Flex on for a
file whose header says 400 Hz: the inspector's note). **Checks**: the
peaks (the trumpet's 132,300 frames land; the first read decodes and writes the peak file; asked again with the
memory dropped, the worker reads the peak file and not the audio, the same levels; every stored crossing a sign
change; nothing on the message thread); each marker dragged through mouse events one step named for the history,
the right way, on a crossing where it snaps, undone by one undo; Shift a fifth as far; three Right presses three
crossings as one step; markers driven past every bound leaving the zone playable; playheads inside the region while
the phrase plays, repainting strips and never the picture; idle frames rendering nothing; the candidates (they land,
a row is one step, Auto-loop on candidate 2 takes 3, a click on a row, the seam close-up measuring the chosen loop);
the inspector (in the right column, Root typed as E3, Loop Alternate, the Flex switch, the focus zone followed and
edited alone, every row in at the default size, 31 stops named); contrast of the playhead, the seam's line, the
missing note and a marker over the region's outside in both themes; a theme change renders again; the frame's cost.

### Mod

The matrix's slots and the three envelopes and four LFOs they use (engine NOTES, *Envelopes*, *LFOs*, *Mod matrix*),
board 05. Every slot edit is one `EditorModel::edit` named for the history ("Set modulation target", "Add
modulation slot"); a drag on an amount, a knob or an envelope handle is one gesture, one step. ENV 1's attack, decay,
sustain and release are the host's Amp envelope parameters: dragging them is a host gesture (decay with sustain one
transaction), never an instrument edit; ENV 1's delay, hold, curves and velocity are instrument data.

**Layout.** The display: a 26 px column header (Source · Target · Amount · Via), then a row per slot (34 px and a
`lineSoft` rule) in a scrolling list, then the dashed *+ Add slot* button; with no slot a line says what to do. The
columns: the bypass dot (22), the source's picture (34) and name, the target, the amount, Via with its amount,
the menu (26); source, target and amount share what is left (21, 25 and 25 %, clamped), Via takes the rest so the
menu sits at the right end. The scroll bar takes its room from the rows when it shows. The right column is the
view's own panel (`View::ownPanel`, shown when the sidebar toggle is on, at the editor's width for it): tabs Env 1–3
and LFO 1–4, the modulator's name with what it is and how many slots use it, its picture (the rest of the height),
a row of knobs, two columns of fields.

**A row.** The dot: filled amber on, hollow faint bypassed; a bypassed row's cells at 45 % *(provisional)*.
The source: its picture (an envelope's shape, an LFO's real shape, random steps, else the source's curve; a faint
line with none), its name (a macro with its name, "Macro 1 · Brightness"; a CC with its number), INV when
inverted. The target: "→ name", and a swatch in the group's tint with its name when the slot applies to one group
*(provisional; rejected: a scope column, no room in the mock's widths)*. The amount: a bar from the middle,
filled in amber, a tick at zero, the read-out in mono in the target's unit; drag, wheel, arrows or type it; travel
is square-law over ± the target's limit so small amounts have room *(provisional; rejected: linear)*. Via: its
name and INV; with one, the amount at Via's minimum as "from +7.2 st" (a field of its own) and a mark on the bar.
Click the source, target or Via for its menu, ⋯ or a right-click anywhere on the row for the slot's: on/off,
invert source, source curve (linear, slow start, fast start, step; imported breakpoints show as Custom), invert
and remove Via, Applies to (all voices or a group), duplicate, clear. A click anywhere selects the row (`modSlot`,
the selected row in `selectedTint`); a slot whose source, Via or target is an envelope or an LFO shows that one in
the panel. Changing the target keeps the amount's share of the limit *(provisional)*; No target zeroes it.

**Units** (engine NOTES, *Targets*): pitch in cents under a semitone, else semitones ("+8 ct", "+2.00 st");
cutoff semitones; sample select in velocity steps ("+12 vel"); sample start, resonance, drive, blend, LFO depth,
sustain and Level in %; loop position in loops; Volume in dB; octave targets (loop length, the envelope times, LFO
rates, Glide, Flex speed) as the factor they multiply by,
"×2.00" *(provisional; rejected: octaves)*; pan as the Pan parameter reads, "L 50", "C", "R 50". Typing takes
the same forms, plus ct, oct and %.

**Envelopes.** The picture (cached, `ImageCache`, keyed on size, scale, theme and the values): each segment's
time on a log scale from 5 ms, the whole fitted to the width up to 3× and frozen while a handle moves; sustain a
fixed stretch to "key up"; the curve law of the engine NOTES per segment; the level at velocity 64 dashed under it
(by the envelope's velocity amount and, for ENV 1, the instrument's velocity curve; not drawn for a custom curve),
labelled "vel 64" on the held part, under the dashed sustain where there is room, else over the envelope's.
Handles (amber rings) for delay, attack, hold, decay (with sustain vertically) and release; a dot on each curved
segment bends it (up for faster); hold's handle hides at 0 (use its knob). Shift drags finely; a double-click
resets; a right-click offers *Add modulation to Env n stage*. Knobs: Delay, Attack, Hold, Decay, Sustain, Release
(ENV 1's A D S R the parameters); fields: Velocity (%), the three curves ("Linear", "Fast 40 %", "Slow 20 %"), and
on ENV 1 the instrument's velocity curve (Square, Linear, SoundFont concave). The value goes first: a curve's box
keeps room for "Fast 100 %", and the labels shorten to Attack, Decay, Release when the column is narrow (the
minimum size). The envelopes and LFOs are
instrument-wide here; Edit at's group and zone offsets stay the control bar's *(provisional; rejected: scoped
bindings in the panel)*.

**LFOs.** The picture: from the note-on, the delay, the fade, then at least two cycles and no less time than delay
and fade took, dashed markers at the delay's and fade's ends (their captions in an 18 px strip over the curve, the
rate's in one under it, so neither sits on the curve); a synced rate is drawn at 120 BPM and says so
*(provisional: the host's tempo is not in the telemetry)*; the random shapes draw a fixed sequence. Right-click
offers *Add modulation to LFO n rate or depth*. Knobs: Rate (free 0.01–100 Hz on a log scale, or a note value from
8 bars to 1/64 with dotted and triplet), Delay, Fade, Phase (dimmed when the start is random or the LFO global);
Shape menu; Rate Free · Sync; Runs Per voice · Global; Start Phase · Random.

***Add modulation*** from another part: `ui::modTargetFor (controlId)` names a control's target,
`ui::addModulationItem (menu, model, target, id)` adds "Add modulation to <target>" (greyed when the matrix is
full) and `ui::addModulation (model, target)` adds the slot (one step, "Add modulation"), opens the Mod view and
selects it (`views/mod/ModMenus.h`). Every kit control's right-click menu ends with the item through the editor's
`HelpHost::addMenuItems`: the control bar, the Advanced row, the Wave inspector's Tune, Level and Pan (Pitch,
Volume, Pan), and the panel's envelope and LFO controls through `modTargetFor (id, control)`, which reads the page
the control sits on (Env n's delay, attack, hold, decay, sustain, release; LFO n's rate).

**Toolbar.** The zoom reads "9 of 24 slots" and lists the slots to jump to, and *Add slot*; Snap is dimmed. The
status line's summary: "Matrix · 9 of 24 slots · 1 bypassed".

**Focus.** The rows in matrix order, each left to right (dot, source, target, amount, Via, its amount, menu),
then *Add slot*; the panel: tabs, the page's knobs, its fields.


### Sidebar

Boards 01 (Groups) and 07 (Browser). The editor sets the width from `sidebarMode`: Groups at `sidebarWidth`
(280, 240 … 480; a 5 px grip on the sidebar's left edge drags it, a double-click resets it), the Browser at 360.
The top row (34 px) holds the mode (Segmented, Groups · Browser) and the mode's add button: `+` adds a group after
the focus group, `+ Place` adds the folder shown to the places (with no folder shown, a folder chooser).

**Groups** (`GroupsPanel`), top to bottom:

- **The groups**, a list (`RowList`, rows 24 px, header 20) up to 34 % of the height (with no groups, 68 px for the
  hint, which wraps to three lines at 240 px at most): number in the group's categorical ink beside its 10 px swatch,
  name (semibold when selected; secondary when muted or silenced by another's solo), keys and velocities the zones
  cover (Vel only from 300 px wide), M and S (a 16 px box; on: the accent fill with the letter in `onAccent`). A dot
  in `accentText` marks a group with a voice sounding (the telemetry's voices, read once a frame). Click selects,
  Shift a run, Ctrl adds or removes; the keys move the cursor (Shift extends), Delete removes, Ctrl+D duplicates, F2,
  Return or a double-click renames (a kit dialog), Ctrl+A selects all; right-click opens Add group, Duplicate,
  Rename…, Delete, Mute, Solo.
- **The rules** of the focus group under a title (the group's name, or "3 groups"), with `+ Rule` (Key switch…,
  Controller range…, Choke, Round robin chain of the selected groups). Rows (22 px, label in secondary, value in
  mono): Trigger (note on, release, first note, legato), Key switch, CC n (one row each, up to four), Round robin,
  Choke, Voice limit, Output, Crossfade (curve and what moves it); key switch, controller ranges and choke show
  only when set. A click opens the row's menu; typed values (keys, a controller's range, a voice limit) go
  through a kit dialog that names what it wants. The rows scroll in a viewport beyond 36 % of the height.
- **The zones** of the selected groups (the focus group's without a selection), in the rest: name (the sample's
  where the zone has none; for a missing sample the missing mark before it and "(missing)" after it, both in
  secondary), root, keys,
  velocities (from 290 px wide); with several groups shown each row starts with its group's number in its ink.
  Click, Shift, Ctrl and the keys as above; Delete removes, Return or a double-click plays the zone's root for
  0.6 s; right-click: Delete, and with samples missing *Relink n missing samples…*. A changed sample's zone reads
  "(changed)" in place of "(missing)".

The sort (a click on a header; again reverses) is the list's view only, never the data's order, which decides the
groups' numbers *(provisional; rejected: reordering the groups, a sort persisted as a UI state key)*.

**Edits.** Every edit is one `EditorModel::edit`, one undo step named for the history; a rule's edit applies to
every selected group (absolute: they all get the value chosen). A vertical drag on a Keys, Vel or Root cell moves
every selected zone, or every zone of the selected groups, by the same steps (6 px a step, up raises), clamped so
none leaves 0 … 127 (velocities 1 … 127), as one gesture *(provisional; rejected: setting every range to the one
dragged)*. Keys moves the range and the root together. Add names "Group n" and takes the next tint; Duplicate
appends " copy" with new IDs (`pasteGroup`) after the original; Delete leaves the selection on the next group.
A round robin chain numbers the selected groups 1 … n in list order under a new chain name.

**Browser** (`BrowserPanel`) on M3's back end (`EditorModel::browser()`, made the first time the sidebar shows the
Browser; the panel is its one listener and takes its callbacks once a frame): search (28 px; 200 ms after the last
key, every place; empty goes back to the folder), *Places* (favourites with a star and their path elided at the
start, the factory folder, Recent; the selected place in `selectedTint`; right-click removes a favourite; up to
four rows, two below 420 px), the path (the up button, the place's name and the folders under it in secondary,
the folder shown in text; Backspace or Left goes up), the files (`RowList`, rows 22 px, mono 11: a dot in the
signal colour for a file the instrument plays, the play glyph on the one previewing, name, type tag, root,
length; only the rows on screen ask for their info lines, `setVisibleRows`), the preview strip (play or stop,
the file, Level −60 … 0 dB, Auto-preview, Host tempo, Last key; the file is its waveform, board 07, once the peak
cache has its levels, else its name), the info line (length, rate, bits, channels,
root with its source, tempo with its source; an instrument's name, presets, groups and zones; a second line only
when the text needs it), and two buttons: *Add to <focus group>* and *Send n files to <target> ▾*.

- A click selects and plays the file (PLAN.md, Browser); the keys move the cursor, and play it only with
  Auto-preview (the back end's `select`). Shift and Ctrl extend.
- Return or a double-click: a folder opens, an instrument loads (a menu first when the file holds several; a
  kit dialog first when the open instrument has unsaved changes), audio goes into the focus group.
- *Add to*: one file through `addToGroup`, several as one drop into the group (`builder().drop` with
  `intoGroup`): one undo step either way.
- *Send to*: a click sends to the last target, the caret (its right 26 px) or a right-click on the files opens
  the five; Slice and Zone per note take one audio file. The button carries the operation's progress. The kit's
  filled and menu buttons draw no disabled state; while disabled a `DisabledCover` lies over them (the panel, an
  outline in `line`, the label in `faint`; `ui/DisabledCover.h`, also on Wave's Auto-loop and Crop…)
  *(provisional; rejected: a kit change for one plugin's need, which the lane's three other plugins would have to
  be proven unchanged against; the 45 % alpha it replaces, which read as merely pale)*.
- Dragging a row (or the selection) out of the list is an OS file drag (`performExternalDragDropOfFiles`): the
  map's file drop takes it as a drop from the file manager, and so do the host and the desktop.
- Level moves the preview voice while dragged and writes the settings file once, at the end; the switches each
  write it once (`Browser::setSettings`).

Recent lists the recent instruments, then files, from the places file; it has no info lines until a file is
selected *(provisional: the back end lists folders and searches, not a list of files)*.

- **The preview strip's waveform** is the previewing file's, else the one audio file selected: Wave's peak cache
  (`WavePeaks`, the same worker, memory and peak files) reads it off the message thread; until its levels land the
  strip shows the name, and a frame repaints the strip once when they do. Min and max in `signal`, RMS in
  `signalCore`, scaled to the file's peak, on a `lineSoft` centre line; cached (`ImageCache`, keyed on the file,
  size, scale, theme and the levels) *(provisional; rejected: a playhead over it, which waits for the preview
  voice's position in the telemetry; the name beside a narrower wave, too short for either at 360 px)*.
- **The list's empty text** says why it is empty: no folder ("Add a folder with + Place, or search your
  places."), the factory folder without its sounds, a folder gone, a folder still listing or with no audio file or
  instrument, a search still running or matching nothing, an empty Recent.
- **The lists scroll in whole rows** (`RowList`): the rows' area is a whole number of rows when they overflow (the
  sliver left at the foot is the panel), the wheel and the thumb move by rows, so no row is ever cut at the
  header or the foot. Mod's matrix does the same (`ModView::RowViewport`).

### Relink

PLAN.md, *Missing samples*; `src/formats/NOTES.md`, *Relink*. Wherever a missing sample shows, a way to relink: the
status line's count (a click on it, the pointing hand over it), the Map's and the zone list's menus, Wave's plot
and inspector. Each opens `RelinkDialog`, a component over the editor in the kit dialog's look (the veil, a card
480 wide, the title, the message, then the folders and the buttons) *(provisional; rejected: the kit's `Dialog`,
which has no rows, progress or second button, and growing it in common/ for one plugin; chained kit dialogs, which
lose the search's progress)*.

- **Choose**: the message counts the missing and changed samples and says how Agate looks (every folder inside,
  by name and by content). The folders: those searched last (`relink::loadMemory`), the session's folder and the
  Browser's places, none inside another, at most four; each with *Remove*; *Add folder…* opens a folder chooser.
  The primary button is *Search* (*Choose folder…* with no folder).
- **Searching**: `InstrumentBuilder::relink` with a shared `relink::Progress` (files listed, then checked of the
  samples to check); the primary button becomes *Stop* with the progress drawn in it; the message says the
  phase. Escape, Stop, Close or a click beside the card stops it: nothing changes, no undo step.
- **Done**: what was found (and how many under another name), still missing, and the changed files: one row each
  (the sample, "changed · <folder>", *Use*), taken only on *Use* as its own undo step ("Use changed sample"). The
  search itself is one undo step ("Relink samples") for every zone. The folders are remembered for the next
  search. The primary button is *Search again*. Paths show the home folder as "~".

**Help IDs** (table `relink`): `relinkSearch`, `relinkAddFolder`, `relinkRemoveFolder`, `relinkUse`,
`relinkClose`; Wave's `waveRelink`.

**Settled 56 and 57 in the kit's dialog.** A host's save that left samples out (embedding on, a sample missing,
changed or unreadable) opens the kit's dialog once per report, naming up to four samples, with *Relink…* while
samples are missing; the status line says it too (`EditorModel::onWarning`). The instrument menu ends with *Embed
samples in the session* (a tick; one undo step), the instrument's `embedSamplesInSession`, which had no control.
The first A/B switch with embedding on opens the dialog once per editor: the slot not heard keeps its samples'
paths. Neither opens over a dialog already open *(provisional; rejected: the help card, which shows only under the
pointer; the status line alone, which a save from the host's menu never shows to anyone looking)*.

## The editor model

`EditorModel` is what the parts and views share, on the message thread, ticked first in every frame:

- **The instrument** as the host last posted it (`instrument()`, `instrumentRevision()`), re-read when the host's
  revision, the history or a load changes, and in between by `catchUp()`, for an edit that counts what it shows; `isLoading()` while a document is posted and not applied (edits are
  refused then, with "Loading" in the status line).
- **The selection and the scope:** `selectedGroups`, `selectedZones` (the focus first), `focusGroup`, `focusZone`,
  `scope`; set through `selectGroups`, `selectZones`, `setScope`. Validated against the instrument on every
  change; a zone's focus sets its group's. Session UI state, never an undo step.
- **Telemetry** (`telemetry()`): voices, polyphony, memory, underruns, the held keys, the latched key switch and
  every playing voice's zone, position and level, read once per frame from the engine's atomics.
- **Edits:** `edit (name, mutate)` one undo step, always from the processor's newest data
  (`getInstrumentData`, never the frame-old copy: two edits in one frame both stand); `beginGesture`,
  `gestureEdit`, `endGesture` for drags (the latest edit posted once per frame, one step at the end); undo and
  redo end an open gesture first. **An operation that commits during a drag** (an analysis landing, a drop)
  ends the drag first: the builder calls `beforeCommit` (`EditTarget::aboutToCommit`) just before it reads the
  current instrument, the model records the drag's step, the operation's step follows on top of it, and the drag
  goes on as a dead gesture (`inGesture()` true, its moves ignored) until the release; the status line says "the
  drag ends here" *(provisional; rejected: holding the commit until the release, which keeps a worker's result
  waiting on the pointer; dropping the drag's step)*.
- **Lifetime:** the model's closures (`follow`) hold a weak token, never `this`: an operation that ends after the
  editor closed touches nothing. The model counts the keys it holds (`editorHolds`) and lets every one go when it
  goes, and stops the Browser's preview; the strip lets its key go when it loses focus, hides or goes.
- **Operations** (src/plugin/OPERATIONS.md): `builder()`, `browser()`, `follow (op)` (progress, then its error or
  notes in the status line).
- **UI state:** `uiValue`, `setUiValue`, `view`, `setView`; `sessionRestored()` when the host brings a session.
- **Notifications:** `Listener::modelChanged (bits)`, once per frame at most, coalesced (`instrumentChanged`,
  `selectionChanged`, `scopeChanged`, `uiStateChanged`, `loadChanged`); a view hears `allChanged` when shown again.

**One history** *(provisional; rejected: two histories, the parameters' and the instrument's, merged by time)*:
the processor owns one `juce::UndoManager` (`AgateProcessor::getUndoManager`); the parameter recorder, the
instrument builder's edits and the editor's all step it, so Ctrl/Cmd+Z takes back the last edit of either kind.
UI state is never in it. Opening an instrument (a file, a preset, a session) clears it.

## Integration

How the parts and the views meet in the editor *(provisional throughout, with each rejected alternative named)*:

- **One selection.** The Map, the Wave view, the sidebar's lists and the control bar's chip all read and set the
  model's selection and scope (*The editor model*): a zone clicked in any of them is the focus in all of them in
  the next frame (an integration check, both ways).
- **Add modulation** on every control's right-click: the kit asks the editor for its own menu items after its own
  (`HelpHost::addMenuItems`, common/DESIGN.md), and the editor offers *Add modulation to <target>* for any control
  whose help ID has a matrix target (`modTargetFor`; the control bar's cutoff and resonance follow the Filter 1/2
  choice). At Group or Zone scope the slot is scoped to the focus group, *… in <group>* (a slot cannot target one
  zone; rejected: always instrument-wide). The item adds one slot as one undo step and opens Mod on it, greyed at
  24 slots; a macro offers none (a macro is a source).
- **The Browser drags onto the Map.** A drag out of the Browser's files starts inside the editor
  (`DragAndDropContainer`, the description a list of absolute paths, `FileDrag`), so the Map and Quick take it as
  they take a drop from the desktop: the same overlay, cards and operations. Past the window it becomes the
  system's file drag (`shouldDropFilesWhenDraggedExternally`), for the host or a file manager (rejected: the
  system's drag only, which Linux hosts' windows do not hand back to the plugin reliably).
- **One sound opens in Quick.** A drop or an operation that fills an empty instrument with one sound (one group,
  one sample: `build::quickView`) shows Quick; undo and redo never switch the view (rejected: staying in the view
  the drop happened in). A file opened from disk that is not an `.agate` (SFZ, a sample) and holds one sound opens
  in Quick; an `.agate` opens in its own saved view (*UI state keys*). *Open as instrument ›* shows the Map on
  the same sound (*Quick*).
- **The toolbar's zoom** takes its help from the view (`View::zoomHelpId`): the Map's and Wave's range, Mod's slot
  list.
- **The status line** shows the Browser's preview ("Previewing <file> · <level> …") while one plays, over the
  view's own summary; the view's comes back when it stops.
- **The keyboard strip** follows the view: the editor lays out again when the shown view's keys change (Quick
  shows none until it holds one sound, then the sound's keys).

## Help texts

Every control has a name and one sentence, in a table (`Help.h`): the foundation's (`Help.cpp`, owner `editor`) and
one per view, registered from the view's own folder by a static object:

```cpp
static const HelpTable mapHelp { "map", { { "mapZone", "Zone", "Drag an edge to change its keys or velocities." } } };
```

A control finds its text with `helpFor (id)` (and the kit's `Control::setHelp`); the controller looks an ID up in
every table, then in the kit's. IDs are a parameter's ID or the control's own name, prefixed with the view's name
for a view's controls (`mapZone`, `waveLoopStart`). The self-test fails on an ID two tables give, and on a text
that is not one sentence.

## Controls and interaction rules

The kit's (common/DESIGN.md, *Workbench*, *Controls*): every parameter edit a host gesture and one undo step, a
drag or a burst of wheel steps or arrow keys one gesture, focus rings for the keyboard only. Agate's own:

- **Instrument edits** are one undo step each, named for the history ("Set group cutoff offset"); a drag on one is
  one step from press to release.
- **Steps** a notch or arrow key: Tune 5 cents (Shift a cent), Volume half a dB, Pan 1, macros 1 %. **A step
  always moves the read-out:** an instrument value's `stepFrom` doubles the travel until the text changes
  (`visibleStep`; up to the end of the range), so a skewed range near its foot (a crossfade, an envelope time,
  Glide) never sticks; a parameter's step (`AgateController::step`) grows the same way, from where the value is,
  in either direction. Shift is a fifth of that: an instrument value still shows every step, a parameter's
  read-out may not (its binding is the kit's) *(provisional; rejected: a kit `Controller::stepFrom` hook, a kit
  change for a fine step)*. Read-outs of whole numbers round (`signedText` with no decimals), never print a float's
  tail.
- **Typed values take the unit shown:** a bare number typed into a field that shows ms is ms, into one that shows
  s is seconds (`withShownUnit`); a typed unit stands ("2 s" in an ms field is 2000 ms).
- **One pointer at a time** (common/DESIGN.md) on the strip, the Map, an envelope, both waves, Sensitivity and the
  lists: a second finger does nothing until the first lets go. On an envelope and the Wave view's markers Shift pressed
  in mid-drag, or let go, moves nothing; the drag goes on from where the handle stands.
- **The keyboard strip plays:** a click plays the key under it, louder the lower on the key; a drag plays the
  keys it crosses; Left and Right move the focus key, Space or Return plays it. Velocity runs 15 % at the key's top
  to 100 % at its foot. The notes go to the engine through a lock-free queue into the next block
  (`AgateProcessor::playEditorNote`), channel 1. A note-on is refused when the queue is full (the key does not
  light); a note-off never is: past a full queue it waits in a 128-bit set the next block reads, so no key is
  left sounding. A press whose release got lost ends its note at the next frame, a slice held in Quick too. One
  finger plays at a time; one key per finger is open (DECISIONS.md, 108).
- **The breadcrumb** sets Edit at: Instrument, the focus group's name (Group), the focus zone's (Zone, faint
  "No zone" when none).
- **The view tabs, the sidebar, Snap, the zooms, Advanced (More)** are UI state: no undo step.
- **Menus** open under their button. Ctrl/Cmd+Z undoes, Ctrl/Cmd+Shift+Z or Ctrl/Cmd+Y redoes; Escape closes a
  dialog.

## Settings (the user's, never the session's)

The kit's `UserSettings` in Agate's settings file: the theme and the window size. **Preload** (Advanced row) is a
user setting too *(provisional; rejected: a session parameter)*: the stream's preload per sample, 8192 … 262144
frames, 32768 by default, kept in the Agate settings file (`preloadFrames`) under an inter-process lock, because
it sizes memory on this machine, not the sound. It applies at once; the file is written on the builder's I/O
thread (`Browser::writeSettingsFile`, an in-process mutex and the inter-process lock), never on the message
thread.

## UI state keys

In the session's `UI` child (`Presets::getUiState()`), next to the shared preset and A/B keys (`UiState.h`).
The session's keys are the editor's truth while it runs. Those marked *document* are also the instrument's `ui`
object (src/formats/NOTES.md): stamped into the file at Save (`uistate::storeInto`) and read when a file opens
(`uistate::readFrom`) *(provisional; rejected: the document's `ui` as the live truth, which a session restore
would then overwrite with a stale file's)*. Frozen from 1.0. A file the editor opens (the preset field, the
Browser's *Open*, a drop of an instrument file) brings its `ui` too: `Presets` keeps each read file's view
(`uistate::openingUi`, Quick for a one-sound import) until the document swap and applies it then, as the host's
file source does.

| Key | Type | Default | Kept in | Meaning |
|---|---|---|---|---|
| `displayView` | string | `map` | document | the tab: quick, map, wave, mod |
| `scope` | string | `instrument` | document | Edit at: instrument, group, zone |
| `selectedGroups` | string | empty | document | group IDs, space-separated, the focus first |
| `selectedZones` | string | empty | document | zone IDs, the same |
| `sidebarMode` | string | `groups` | document | groups, browser |
| `sidebarOpen` | bool | true | document | the right column shown |
| `sidebarWidth` | int px | 280 | session | Groups' width, 240 … 480 |
| `mapKeyLo`, `mapKeyHi` | int | 24, 107 (C0 – B6); an opened instrument brings its own (0, 127 when it has none) | document | the Map's keys |
| `mapVelocityZoom` | float | 1 | document | 1 … 8 |
| `waveZone` | string | empty | document | the zone the Wave view shows |
| `waveStart`, `waveEnd` | int64 frames | 0, 0 | document | the visible range; 0 the whole zone |
| `modSlot` | string | empty | document | the matrix slot in focus |
| `quickZoom` | string | empty | session | the Quick view's own |
| `snap` | bool | true | session | the toolbar's Snap |
| `advancedOpen` | bool | false | session | the Advanced row shown |

A view adds its keys here (and in `UiState.h` through the foundation's owner), never under another view's name.

## Accessibility and focus

Built with `KEYBOARD_FOCUS` on *(provisional; rejected: mouse-only until M5)*.

- **Tab order:** the header (preset field, arrows, A/B, undo, redo, ⚙), the toolbar (tabs, breadcrumb, zoom,
  Snap, sidebar), the view (a focus container: its children's order is its own), the right column (the sidebar,
  or the panel a view puts there, Wave's inspector or Mod's pages, at the same place), the keyboard strip, the
  Advanced row, the control bar (explicit orders 1 to 7; a part with none would sort last). The integration
  checks walk it on Quick, the Map, the Map with the Browser, Wave and Mod with Advanced open: the parts in this
  order, every shown part with a stop, every stop named and on screen.
- Every focusable control has a title and its help sentence as its description, and reports its help to the
  status line when it takes the focus, kit control or not (the Browser's Search field; Mod's matrix viewport takes
  no focus, its rows do: a review check); the scope's controls carry their
  scope in their title ("Edit at: Instrument"); toggles report their state.
- The keyboard strip is focusable and plays from the keys (above).

## Rendering

- **The frame clock** is the window's vertical blank (`VBlankAttachment`); each part compares what it would show
  with what it showed before asking for a repaint. With nothing playing the editor repaints nothing.
- **Layout only when something moved:** a UI state change (a zoom, a scroll, Snap) runs the editor's
  `relayout (false)`, which lays out and repaints the window only when the shown view, the right column's panel or
  the computed layout changed; otherwise the view repaints what it shows and nothing else does (a review check: six
  zoom steps, no layout; a resize or a view change always lays out).
- **The keyboard strip** draws its keys and octave names once into a cached image (`ImageCache`, at the window's
  scale), redrawn on a new size, scale, theme, key range, playable range or switch set; held keys and the latched
  switch draw over it. On keys narrower than 18 px (the Browser open at 960 wide) a C's name starts at its key and
  runs on under the black keys' tips, so the octaves stay named down to 26 px an octave.
- **The control bar** draws its section titles and rules in `paint`, the envelope picture its path from A, D, S and
  R; both repaint only when their scope's values change (the bar's update is keyed on the scope, the instrument's
  revision, the selection and the filter).
- **Help texts** are tables (`Help.h`), one per part, registered by static objects; the controller looks every ID
  up in every table.
- **Cost** at 200 % (the lane's budget: under 5 % of a core), `AgateUiSnapshot`'s timing, 2026-12-19, load
  average 2.0: the frame clock 0.025 ms a frame with the phrase playing, the parts that asked painted at 2x
  0.005 ms a frame (the keyboard 40 times in 600 frames, 0.032 ms each; the read-out 48 times, 0.034 ms): 0.18 %
  of a core. Idle: 0.021 ms a frame, no repaint, no key-image render in 600 frames. Full repaints: cold 3.5 ms at
  1x, 6.2 ms at 2x; warm 1.8 ms and 2.8 ms. The views add their own figures here.
- **The sidebar's lists** (`RowList`) draw their header and the rows on screen into one cached image (`ImageCache`,
  keyed on size, scale, theme, the owner's content stamp, scroll, hover, cursor and focus, sort and row count);
  the owner bumps the stamp when its data changes (an edit, a selection, a playing dot, a batch of the listing,
  an info line read), so an idle frame draws no row (a self-test check). The rules are child rows that repaint
  alone. The self-test's 10,000-file folder, M5 (2026-12-19; the listing's order keys, sorted batches and the
  drain's 1 ms budget, `src/formats/NOTES.md`, *Browser back end*), 12 runs at load average 0.30 to 1.67,
  governor powersave: listed whole in 36 to 65 ms over 69 to 78 frames, the worst frame 8.69 to 13.11 ms
  against the 20 ms rule, 2.78 to 3.16 ms on average. The worst frame is the first or second after the folder
  opens, the window's repaint of the new list (5.1 to 9.9 ms), not the drain. M4's run had listed it in 661 ms
  over 265 frames with a worst frame of 18.2 ms (17 to 27 ms in later runs), the merges' name compares growing
  with the list.
- **Quick** caches its wave's picture (`ImageCache`, keyed on size, scale, theme, the reading and the visible
  span); markers, tags, washes and playheads draw over it each paint. The self-test's figures, 2026-12-19 (the
  M4 fix step), load average 0.55: the view's frame 0.0001 ms with slices playing; a full repaint of the view cold
  2.68 ms, warm 2.51 ms at 1x; cold 5.56 ms, warm 3.38 ms at 2x.
- **Mod** caches the envelope and LFO pictures (`ImageCache`, keyed on size, scale, theme and the values); the
  handles draw over the envelope each paint. Each frame the rows and the shown page compare their values and repaint
  only what changed; the hidden pages do nothing. The self-test's figures, 2026-12-19, load average 1.66: the
  view's frame 0.005 ms with the phrase playing; a full repaint of the view and its panel cold 2.98 ms, warm
  2.30 ms at 1x; cold 4.20 ms, warm 3.58 ms at 2x.
- **Wave** caches its waveform's picture (`ImageCache`, keyed on size, scale, theme, the reading, the excerpt and
  the range); markers, chips, washes and playheads draw over it, a moving playhead repainting only its 5 px strips.
  The panes and the inspector compare a signature before repainting. The self-test's figures, 2026-12-19 (the M4
  fix step), load average 0.59: the view's frame 0.043 ms with the phrase playing (0.25 % of a core at 60 fps;
  316 strip repaints in 600 frames); a warm full repaint of the editor on the Wave view 4.05 ms at 1x, 8.26 ms at
  2x; the waveform alone 0.44 ms at 1x.
- **Map** caches its base (`ImageCache`, keyed on size, scale, theme, the instrument's revision, the keys and the
  velocity span): the key columns, the grid, the axis and every zone unlit. Lit zones, the selection, its handles
  and chip, the band and the focus ring draw over it; a change of lit zones repaints those zones' rectangles alone
  and renders no base (self-test checks). The self-test's figures, 2026-12-19, load average 0.72: on board 01's
  layers with a note every half second, the view's frame 0.0002 ms and its lit repaints 0.027 ms a frame at 2x (41
  in 600 frames); a full repaint of the view cold 2.74 ms, warm 0.14 ms at 1x; cold 6.24 ms, warm 0.31 ms at 2x.

- **The whole editor** at 200 % (`AgateUiSnapshot`'s timing, `timeViews`), 2026-12-19, load average 0.49 to 0.57,
  pinned to one core: on each tab with the phrase playing and 60 keys held (63.6 voices on average, 63 at least,
  of 64), 600 frames each of the frame clock and the window's repaint of what the parts asked
  (`performAnyPendingRepaintsNow`, the software renderer and the X blit), in the thread's CPU time:

  | Tab | Frame clock | Repaints | Of a core at 60 fps | Paints in 600 frames | Of the window a frame |
  |---|---|---|---|---|---|
  | Map | 0.033 ms | 0.058 ms | 0.55 % | 19 | 1.30 % |
  | Wave | 0.066 ms | 0.122 ms | 1.13 % | 160 | 1.02 % |
  | Mod | 0.038 ms | 0.003 ms | 0.24 % | 11 | 0.01 % |
  | Quick (the test instrument: its message) | 0.036 ms | 0.010 ms | 0.27 % | 16 | 0.06 % |
  | Map with the Browser | 0.035 ms | 0.051 ms | 0.52 % | 19 | 1.14 % |

  The M4 fix step's run (load average 0.83 to 1.07, the same conditions): Map 0.66 %, Wave 0.60 % (0.066 ms +
  0.033 ms, 162 paints), Mod 0.26 %, Quick 0.24 %, the Map with the Browser 0.60 %; after the audio stopped Wave
  painted once in 600 frames, every other tab none. Traced in M5: no part of Wave asked for it (none of its repaint
  calls ran in the 600 frames); it was the playheads' last repaint from the 30 frames that let the voices end,
  left pending when the X server's blit completion took longer than the one present after them, so the probe
  counted it in the idle run (4 of 12 runs at load average 5 to 7). The timing now presents until ten presents in a
  row paint nothing before it counts: 0 paints in 6 of 6 runs.

  The lane's budget is under 5 %. With the audio stopped after it, and with nothing playing and the audio running,
  no part painted in 600 frames on any tab (a probe over the whole window counts every paint); the idle frame
  clock read 0.04 to 0.23 ms a frame there, falling to 0.03 to 0.06 ms when the core was kept busy before each
  frame (a one-off run), so most of the idle figure is the core waking from idle, not the editor's work.

## Snapshot tool and self-test

`tools/ui_snapshot` (`AgateUiSnapshot`) renders scenes through the real processor with a test instrument from the
corpus (`Programme.cpp`: VSCO excerpts in three groups, Ensemble, Trumpet with a soft and a loud zone, Upright;
two named macros) playing a deterministic phrase (`phrase`, 12.6 s), 2.2 s before each scene's own seconds. The
pointer is parked off the window and vblank does not drive the frame clock; the scene's frames do.

**One pointer** (`tools/ui_snapshot/OnePointer.h`): `checkOnePointer` runs a second finger, its double tap and lost
releases over a display's handle, counting undo steps; each view's checks end with it, the strip's stand in
`checkKeyboard`.

**Registration.** A view adds scenes and checks from its own files under `tools/ui_snapshot/views/<view>/`, never
by editing a shared file: a static `SceneRegistration` returns its scenes, a static `CheckRegistration` its
self-test checks (`Registry.h`). The CMake globs the folder recursively. Scene names start with the view's name.
A scene's `named` saves its instrument as a user instrument of that name before it renders (in the tool's own
HOME), so the header shows a name and no unsaved dot: the README's shots (`map-01-default-dark` and `-light`,
`quick-01-slice-dark`, `wave-01-loop-dark`, `mod-01-matrix-dark`, `sidebar-05-browser-dark`) and the manual's
(those and `editor-04-advanced-light`, `map-06-drop-many-dark`, `manual-02-card-row-dark`), copied to
`docs/screenshots/` by `tools/release.py screenshots agate`. The manual card's scenes (`manual-01` to `manual-03`,
`views/manual/ManualScenes.cpp`) show a section card and a row card in both themes at the default and the minimum
size, and a Wave inspector row.

**Foundation scenes** (`editor-*`): the default in both themes (also at 2x), the minimum size, Zone scope, the
Advanced row (both themes), compact (1000 × 620), wide (1920 × 760), XL (Light), each tab, the browser width, the
sidebar closed, Group scope, the help in the status line, keyboard focus (Light), the ⚙, filter type and
instrument menus, idle (nothing playing).

`--selftest` checks: contrast in both themes (the kit's pairs and Agate's); the shell (`checkShell`: ⚙, window
sizes, theme, undo through a parameter); the layout (the mocks' heights at the default, the sidebar at 280, 360
and closed, the keyboard strip at the display's foot from the view's inset, the Advanced row; eight sizes from the
minimum to 3840 × 2400 with Advanced on and off, the parts tiling inside the window without overlap, the control
bar's and the Advanced row's contents inside and apart, the compact breakpoint); help (no ID in two tables, every
text one sentence, the scoped titles at three scopes, the status line's help and summary, the header's read-out);
the kit's manual-card check (`checkManualCard`, from `views/manual/`: every kit control's help mapped and its card
opening, F1 by pointer and by focus, placement at 960 × 600 and 1200 × 720, the card's contrast); undo (parameter and instrument edits interleaved in one history, a drag as one step, UI state not
in it, an opened instrument leaving no step); scopes (each control's binding at each scope); the keyboard (a click
playing C3 through the processor and letting it go, black keys in the upper part, no key-image render in idle
frames, no strip under Quick); UI state (Save stamps the document's keys, a session restores
them); focus (Tab order, titles); then every registered view check.

**Integration scenes**, each in its view's file: every view at XL (1680 × 1008) in both themes and at the minimum
size in the theme its own scenes leave out (`quick-20/21`, `map-20/21`, `wave-20/21`, `mod-20/21`; the sidebar's
Groups and Browser at XL in both themes, Groups at the minimum in Light and the Browser in Dark, `sidebar-20/21`),
and the control bar's cutoff menu at Group scope with *Add modulation … in Trumpet* (`editor-18`). **Integration
checks** (`IntegrationChecks.cpp`, run after every view's checks so the Wave view's peak cache is cold for its
own): *Add modulation* through the real right-click menus (cutoff, the Attack field, Advanced's Level; none on a
macro; Filter 2's target; the group's scope; the slot, the view and one step; undo); the shared selection both
ways (a Map click shows in the sidebar, the chip and Wave; a sidebar row moves Wave, the chip and the Map); the
Browser's drag (the editor's drag container, the description, the Map's interest, the system drag past the
window, the drag image); Tab order (above); the Browser's preview in the status line; one sound opening in Quick
(a one-file fill, its keys, Quick's own drop target, redo keeping the view, an SFZ import, an `.agate` reopened in
its saved view).

**Review checks** (`views/review/ReviewChecks.cpp`, run last with the integration's, each holding one of the M4
reviews' findings): the strip's velocity (lower is louder), focus lost mid-press letting the key go, a full queue
refusing an on and still delivering every off; an operation committing during a drag (the drag's step, then the
operation's, the drag's later moves dropped, two undos taking both back) and two edits in one frame both standing;
six zoom steps laying nothing out; whole read-outs rounding, a bare number taking the shown unit, 25 typed into
Wave's Crossfade giving 25 ms; *Add modulation* on Wave's Tune, Level and Pan and on every envelope and rate
control of the Mod panel's seven pages; every focus stop beyond the kit's controls reporting help (Map, Wave, Mod,
the Browser); Up, Shift+Up and a wheel notch over every shown value control at Instrument, Group and Zone scope
on the Map, on Wave and on Mod, each moving the read-out (Shift on a parameter excepted, *Controls*) and one undo
step at most each; the Wave's peak memory bounded (48 MB, the newest kept); Preload applying at once with its
write off the message thread; a live resize from 720 down to the minimum keeping every part inside; Velocity
stack, Slice and Zone per note dropped on the Map (one group, one step, one undo; Chromatic and Optimized are the
Map's own check); the group chips at 3:1 in both themes and on every group, a missing sample marked, the empty
Map; and an editor closed with a strip key held and a drop running (the key let go, the drop ending with nothing
touching the closed model). Quick's own checks add a drop that fails over a sound giving the old sound back.
`AGATE_CHECKS_ONLY=<owner>` runs one owner's checks alone (the edit loop).

**Sidebar scenes** (`sidebar-*`, `views/sidebar/SidebarScenes.cpp`, on board 01's groups: three velocity layers
and a muted release group, rules on Sustain mf): Groups in both themes (Dark also at 2x), three groups selected in
one round robin chain, wide (480 px, Light), the minimum size, the Browser on the corpus in both themes (three
files selected, one previewing), a search, the Browser at the minimum size (Light), the Browser with no places,
the add-rule, crossfade, group and Send-to menus, the rename dialog, keyboard focus on a zone (Light), the test
instrument. **Sidebar checks:** the widths (280 for Groups, 360 for the Browser); each group edit one undo step
that one undo takes back (add, duplicate, delete, mute, solo, rename through the dialog, each rule menu, two
groups at once, a five-step drag on two groups' keys, zone root and velocity drags, deleting zones); the keys
(Down, Shift+Up); every sidebar stop named; idle frames drawing no list rows; its colours over selected and
hovered rows in both themes; the Browser (a Shift-click run, the Send button's count, the info line, Down, Add to
as one step, Send to Velocity stack as one step, the last target kept); a folder of 10,000 files listing whole,
with the worst frame of the window's pending repaint, message loop, frame clock and sidebar paint under 20 ms
(judged at load average 2 or less; the three slowest frames printed in parts).

**Relink scenes** (`relink-*`, `views/relink/RelinkScenes.cpp`, on the test instrument saved on a disk that is
gone: the trumpets and the upright point at `/media/Old Disk/…`, with their fingerprints; `~/Library/Trumpets`
holds the soft trumpet under another name and another file under the loud one's name): the dialog choosing
(Dark), found with a changed file offered (Light, also at the minimum size), the status line's count, Wave on a
missing zone with both Relink buttons, the Browser's preview waveform, the save warning (Settled 56) and the A/B
note (Settled 57) in the kit's dialog, the instrument menu with *Embed samples in the session*. **Relink checks:**
the count on the status line opens it and the line's help does not; Escape closes it; the menus' item names the
count; Wave's plot and inspector buttons show and open it; a search finds the renamed file by content, offers the
changed one and leaves two missing, as one undo step ("Relink samples"), and remembers the folder; *Use* takes
the changed file as its own step; two undos take both back; Stop changes nothing; every button titled with help.
The preview strip's waveform follows the one audio file selected and its levels are read off the message thread.
Embedding is one undo step; a save that leaves samples out opens the kit's dialog with *Relink…*, once per report;
the first A/B switch with embedding on opens the note, the second does not.

**Mod scenes** (`mod-*`, `views/mod/ModScenes.cpp`, on board 05's nine slots: velocity, key, ENV 2 with Velocity
as Via, LFO 1 to pitch with the mod wheel, a bypassed random, a curved aftertouch, a macro on the Trumpet group,
an inverted release velocity): the matrix in both themes (Dark also at 2x; Dark saved as the user instrument
"Ensemble" for the README), the Env 1 page with its help, LFO 1, a
synced global sample-and-hold LFO 2 (Light), 24 slots scrolled to the last, the empty matrix (Light), the minimum
size, wide, the panel closed (Light), the source, target and slot menus, Via's help, keyboard focus on an amount
(Light), a decay handle mid-drag, Env 3 with every stage (Light). **Mod checks** (`views/mod/ModChecks.cpp`):
every target's amount in its unit and typed back; the board's read-outs, the Via amount only with a Via, a
bypassed row dimmed, the toolbar's count and summary; a title and help on every shown control of the seven pages;
a row's Tab order; each slot edit one undo step (bypass, source, invert, curve, target, Via, invert Via, scope, a
typed amount, a six-step amount drag, the Via amount, duplicate, add, clear) and undoing them all giving the board
back; selecting no step, and a slot with LFO 1 showing LFO 1; envelope drags (Env 2's attack, decay with sustain,
a curve, a double-click reset, Shift fine; Env 1's decay setting Amp Decay and Sustain in one step and leaving the
instrument's Env 1 alone, its attack); no envelope render in idle frames; *Add modulation* (the controls' targets,
the item's name, the slot added, the view opened on it, one step; greyed and refused at 24); the cost; in both
themes the selected row's tint, the amount's accent fill, the handles' accent, the panel colour.

**Map scenes** (`map-*`, `views/map/MapScenes.cpp`, on board 01's layers: three velocity groups of 20 zones and a
release group): the default at Instrument scope in both themes, saved as the user instrument "Felt Layers" (the
README's shot; Dark also at 2x), the test instrument with a zone selected, four zones
selected, zoomed to C1 – B4 at velocity ×2 (Light), the minimum size, the drop overlay for 12 files (Dark over
Optimized, Light over the dimmed Slice), for one file over Slice, for three files at the minimum size, an
instrument file, a right edge mid-drag, the hover in the status line, keyboard focus (Light), a running drop's
strip (not byte-stable: its bar is the machine's), the zoom menu. **Map checks:** the columns over the strip's keys,
tiling from the axis to the right edge, `keyAt` and `velocityAt` finding each; a box per zone; an edge drag shown
as it goes and one step that one undo takes back; the top edge snapping to the grid and to the next zone's edge; a
move one step with its root; a click no edit; Alt-drag copying into the group, the copy selected; Spread and Stack
(the Ensemble to 0 – 52, 53 – 63, 64 – 127; three equal layers); arrow bursts one step each, Page Down, Escape;
idle frames repainting nothing; a played key lighting its zone (the zones lit every frame are the zones the
telemetry has voices on), repainting that zone's rectangle alone, going dark the same way, no base render; drop
targets (each card its target, Slice and Zone per note none for many files or a folder, every one for one file,
an instrument file opening, outside no target, the cards inside the view and apart); an internal drag's paths;
the files' pattern; a real Chromatic drop of three corpus files (C1 up, one step, its group selected, the strip
gone, undone); Cancel on a running Optimized drop (no zones, no step); the hover's help; in both themes the group
number on its wash and on a lit zone, a zone's edge on the canvas, the outline and handles, the overlay's words on
the veil over a lit zone, the hot card's words; a band selecting what it touches, a click clearing, Shift-click
adding; the cost.

```sh
cmake --build build-dev --target AgateUiSnapshot
xvfb-run -a -s "-screen 0 4000x2600x24" build-dev/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir> --selftest
xvfb-run -a -s "-screen 0 4000x2600x24" build-dev/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir> [--only <prefix>]
AGATE_TIMING_ONLY=1 xvfb-run -a -s "-screen 0 4000x2600x24" build-dev/plugins/agate/tools/AgateUiSnapshot_artefacts/Release/AgateUiSnapshot <scratch dir>
```

The large virtual screen keeps the XL and 2x scenes on it.

## Files

| File | Role |
|---|---|
| `AgateEditor` | the editor on the kit's `EditorShell` and `PresetMenus`: layout, the views and the right column, frame clock, help, focus order |
| `AgateController` | the kit's `Controller`: help by ID, steps, the status line's summary, undo and redo over the one history, the voices read-out |
| `EditorModel` | what the parts and views share (*The editor model*) |
| `View.h`, `views/ViewFactory.cpp` | the view interface and the one place that makes each view |
| `InstrumentBinding` | a `ValueBinding` on instrument data at a scope (`ScopedBinding`), as one undo step or one gesture; `signedText`, `visibleStep`, `withShownUnit` |
| `DisabledCover` | the disabled look over a kit filled or menu button |
| `Theme` | `brand()`, the keys' colours, a group's tint |
| `UiState.h` | the UI state keys, and what Save and open carry |
| `Help` | the help tables; the foundation's is `editor` |
| `ImageCache.h` | a cached image at the window's scale |
| `DisplayToolbar`, `KeyboardStrip`, `ControlBar` (with `ScopeChip`, `EnvelopeGraph`), `AdvancedRow` | the parts |
| `views/<view>/` | each view's own folder (its builder's) |
| `views/quick/QuickView`, `QuickWave`, `QuickPeaks`, `QuickParts`, `QuickHelp.cpp` | Quick: the view and its rows; the wave with its markers; the peak reader; its bindings, slider, meter, drag-out and check buttons; its help table |
| `views/sidebar/SidebarView` | the right column: the mode, the add button, the width grip; owns Groups and (made on first show) the Browser |
| `views/sidebar/GroupsPanel`, `GroupsEdits` | Groups: the lists, the rules and their menus; the edits as functions on an `Instrument` (add, duplicate, delete, rename, relative shifts, round robin chains, note names) |
| `views/sidebar/BrowserPanel` | Browser: places, search, path, files, preview strip with its waveform, info line, Add to, Send to |
| `RelinkDialog` | the relink dialog: folders, the search's progress and Stop, the outcome and the changed files' *Use*; the `relink` help table |
| `views/sidebar/SidebarList` (`RowList`), `SidebarParts` | the virtual list both modes draw with (cached rows, header sort, cell drags, keys); rule rows, the preview button, labelled switches, glyphs and tags |
| `views/sidebar/SidebarHelp.cpp` | the `sidebar` help table |
| `views/wave/WaveView` | Wave: the shown zone, the visible range, its edits, the candidates' job, the operations, the layout |
| `views/wave/WavePlot`, `WaveMarkers.h` | the waveform with its markers, chips, playheads and axis, drags and keys; the markers' rules, names and number texts |
| `views/wave/WavePeaks` | the peak cache: the worker, the levels and crossings, excerpts, the peak files |
| `views/wave/WavePanes`, `WaveInspector`, `WaveHelp.cpp` | the loop seam and the candidates; the zone inspector; the `wave` help table |
| `views/mod/ModView`, `ModPanel` | Mod: the header, the rows' list, *Add slot*, the zoom's slot list; the right column's tabs and pages |
| `views/mod/ModRow`, `ModSlots` | a slot's row (its buttons, the amount bar, the Via amount, its menus); the slot edits, the amount and voice-data bindings, the menus' host |
| `views/mod/EnvelopeEditor`, `LfoEditor` | the envelope picture with its handles and its page; the LFO picture, its rate binding and its page |
| `views/mod/ModText`, `ModMenus`, `ModHelp.cpp` | names, units, parsing and the source and target menus; *Add modulation* for the other parts; the `mod` help table |
| `views/map/MapView` | Map: the zones, their drags, keys, menu and lighting; the file and internal drops; the `map` help table |
| `views/map/MapGeometry` | keys and velocities to the view's pixels, on the strip's geometry |
| `views/map/MapEdits` | the Map's edits as functions on an `Instrument`: resize, move, copy, stack, spread, the velocity grid |
| `FileDrag` | the Browser's internal drag: its description (absolute paths), reading one back, the drag image |
| `../../tools/ui_snapshot/IntegrationChecks.cpp`, `views/review/ReviewChecks.cpp` | the integration checks and the review checks (*Snapshot tool and self-test*) |
| `views/map/DropOverlay` | the drop's veil, cards, order pills and pointer pill (`DropOverlay`); a running drop's strip with Cancel (`DropProgress`) |

From the workbench kit: `EditorShell`, `Header`, `StatusLine`, `PresetMenus`, `Widgets`, `Bindings`, `Controller`,
`DrawCache`, `UserSettings`, the fonts.

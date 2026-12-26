# Mulberry UI design

Everything on screen is drawn in code (`src/ui`), with the family's shared kit in `common/ui`
(knobs, keys, header, two-view editor, studio controls, meters). The only bundled asset is the
Inter typeface. Read `common/DESIGN.md` first: this file only records what is Mulberry's own.

![Mulberry](../../docs/screenshots/02-loop-three-heads.png)

## Identity: same family, a darker fruit

Mulberry is Umber's and Cerulean's sibling: one hardware screen, three columns, a hero knob in
the centre, a glass window top right, the same knobs, keys, header rail, type and lighting.

- **Ground:** deep mulberry powder coat (`panelTop` #4e1a37 → `panelBottom` #41152e) with the
  family grain and top-left falloff.
- **Silkscreen:** pale rose-white caps (`legend` #f7eef3), secondary legends `legendDim` #d6b9c9.
- **Accent:** one **leaf green** (`accent` #a6e07a), only for things that are *on*: key LEDs, the
  A/B slot, the ADVANCED LED, the unsaved dot, focus, the echo spikes and the Pattern steps.
- **Caution:** **amber** (`caution` #f0b45a), only for Bypass (the lit key and the BYPASSED stamp).
  The Feedback RUN zone is **not** caution: it is engraved and hatched in `runHatch` (the
  legend ink), so self-oscillation reads as a range of the control, not as an alarm.
- **Echo map:** smoked glass over a near-black plum screen, the darkest window on the panel.
  Left-output spikes are a pale leaf (`spike`), right-output a pale mauve (`spikeRight`).

### Contrast

Against the panel (both gradient ends): `legend` 12.1–13.5:1, `legendDim` 7.6–8.5:1, `focus`
10.1–11.3:1, `accent` 8.9–9.9:1, `caution` 7.5–8.3:1. Screen text on the echo map 12.2:1.
Studio text 14.8:1, dim studio text 7.5:1. Duck's strip, lit (`extras().reduction`, #b6e690):
9.6–10.7:1 against the panel, 12.7:1 against its own lens (`lensOff`).

## Tokens

`Theme.h` / `Theme.cpp`: `Palette` (the shared panel tokens), `Extras` (bezel, screen, grid, beat
grid, spike colours, live fill, step fill and edge, `runHatch`, drawer values, Duck's strip
`reduction`), `StudioPalette`
and `StudioExtras` (`lineLeft`, `lineRight`, `step`). Drawing code uses these only; no colour
literals except neutral black/white shading alphas.

## Layout grid (base 1088 × 580)

Three columns separated by vertical grooves at x 468 and 792 (y 80–512).

| Area | Contents |
|---|---|
| Left, x 20–456 | 4 × 2 knobs of Ø64, columns at 66 / 178 / 290 / 402, rows at y 188 and 400. Top row: the loop (Feedback, Drive, Wobble, Diffuse). Bottom row: its colour (Low Cut, High Cut, Param A, Param B). CLEAR (64 × 26) under Feedback at (34, 258), in its own well (5 around it). A horizontal groove at y 296 between the rows |
| Centre, x 476–784 | Time, Ø160 hero at (630, 170); SYNC / TAP / HOLD keys (72 × 32, gap 12) at y 306 in one well; the eight machine keys from y 384 under a MACHINE legend, 4 over 4, 67 × 44 (gap 8, rows 292 px wide): Clean, Rack, Bucket, Delta over Oil Can, Drum, Loop, Reel |
| Right, x 800–1068 | The echo map (808, 76, 256 × 156); Mode and Ⓜ knobs (Ø64) at (874, 296) and (998, 296); Mix and Output at y 418; DUCK and WET keys (58 × 48, Cerulean's keys) at y 496 under them, their wells 16 below the legends' centre (Cerulean's gap) and ending at y 552, 28 above the deck, beside the ADVANCED tab |

DUCK and WET place lamp and label as Cerulean's 58 × 48 keys do (its `DESIGN.md`): the lamp
centred 17.5 below the key's top, the label 33 (`look.keyLedY`, `keyLabelY`, for 48 px keys
only: `keyLookHeight`), lamp and caps centred as a group with 7.5 between them, the lamp on whole
pixels at 100 % and 200 %. The other keys (SYNC / TAP / HOLD 32 high, the machine keys 44, the
deck's TRAILS 28) keep the kit's height-following layout.

**Duck's reduction strip** (`ReductionStrip`, `layout::duckStrip()`), as Cerulean's (its
`DESIGN.md`): a 4 × 40 LED window set into the panel right of DUCK's well, 15 from the key's
face (7 clear of the well), centred on the key (x 918–922, y 500–540). It lights from the top
down with the ducker's live gain reduction, on the studio DUCK meter's scale (0–24 dB, the
window's full length) and from the same value (`MeterValues::duckGain`,
`StudioMeters::reductionDbForGain`; the ducker's own attack and release are the ballistics), in
`extras().reduction`: the echo map's live-level ink (`liveLine` at full alpha, leaf #b6e690), a
level as the live trace is, and never amber, which is Bypass's (a bypassed Mulberry keeps
ducking, so the two show together).
Empty when nothing is ducked; with Duck off dimmed to 40 % and unlit, as the studio greys its
meter out. The lamp keeps showing only on/off. It takes no mouse, focus or tooltip, and is clear
of the padlock's hit area, the MIX and OUTPUT legends, WET and both wells at every scale.

**The 4 × 2 grid (PLAN.md "Open" 1), decided:** kept. Diffuse stays on the panel, since it is a
sound control people ride. At the first draft's 100 px column pitch the end labels of
neighbours met ("WORNOFF"); the left column grew to 112 px pitch by narrowing the centre
(machine keys 96 → 92 px; the bottom row 67 px since the Drum, every key since Delta) and the hero to Ø160, and end labels
were kept short (Oil Can's Brushes reads 1 … 5, Oil NEW … OLD, Delta's Adapt SYL … INST).

**Eight machine keys, 4 × 2 at one width** (Delta, issue #34, 2026-12-09): the electronic
machines in the top row, the mechanical ones (moving media) below, in `machineOrder`
(`MachineInfo.h`, each with its `kind`; its `static_assert` keeps four of each kind, and
`layout::machineTopRowKeys` is 4); each key stays indexed by its Machine value. Every key is
67 px, as the bottom row was with the Drum (3 over 4, the top row 92 px), so the block keeps its
292 px and the well is unchanged; no empty slot, no extra legends or wells (the owner's decision
on the issue). OIL CAN and BUCKET, the longest legends, fit at 67 px at 75, 100 and 200 %.

**CLEAR under Feedback** (issue #32, decided 2026-12-09 from rendered mocks): Clear is what you
reach for when Feedback has run away, so its key sits right under the knob, centred on its
column, between the FEEDBACK legend and the groove (its well y 253–289, 7 px above the groove).
It is 26 px high, the only key that short, to fit that band. Mocked and
not taken: a fourth key in the Time well after HOLD (built first; far from Feedback), a key above
Feedback in the empty strip under the header (alone in a band nothing else uses), a wide bar
above Feedback and Drive (spans a control Clear has nothing to do with). In the studio the CLEAR
chip sits in the LOOP card's title (48 × 18, `titleChip`), over the FEEDBACK row, as Duck's switch
sits in its card.

### Advanced deck

A 132 px lower section under the panel; the window grows by it, nothing is covered. One row of
fifteen Ø36 knobs (cells 66 px, groups 10 px apart: 15 × 66 + 6 × 10 = 1050 of the 1088 base
width, centred) in labelled groups, each value printed underneath:

TIME: Groove, Feel · STEREO: Width, X-Feed, Step Pan · MOTION: Rate, Shape · MACHINE: Noise,
Circuit, Trails (key) · DUCK: Amount, Threshold, Release · TEMPO: BPM · HOLD: Mode.

Titles and values are drawn centred in their cell widened by a group gap (76 px), so THRESHOLD
(67.5 px) and Feel's longest values ("Drag +30.0 ms", 70.3 px) reach into the space beside them
instead of being cut; the self-test keeps every title and value whole and 4 px or more from its
neighbour's at every knob's ends, middle and steps (THRESHOLD is the closest, 7.5 px from AMOUNT
and RELEASE).

X-Feed dims outside Dual, Step Pan outside Pattern, BPM while the host gives the tempo, Circuit
while Drive is 0 (it does nothing there; it stays editable). **Circuit** is a four-position switch
(By machine, Desk, Class A, Valve). Its value is the circuit in use, not the choice: a chosen
circuit at full brightness, or on By machine the machine's (`drive::circuitInUse`, Desk on Reel,
Valve on Oil Can), in the dimmed value style. `PanelController` gives the text (`circuitText`)
and both dims (`circuitByMachine`, `circuitIdle`; all three together as `circuitShown`) to both
views; the deck reads `circuitShown` each frame while open, so a machine or Drive change by
any route (key, automation, preset, A/B, undo) shows at once. The knob's own text (its hover
read-out, typed entry, screen readers) stays the parameter's, "By machine".

## Controls and interaction rules

The family's rules (`common/DESIGN.md`): vertical drag, Shift fine, double-click default,
Alt/Ctrl-click to type, a right-click for a menu with Type a value... and the control's manual entry (a key's
right-click only the entry, pressing nothing), F1 for the Tip's manual section, wheel, arrows; every edit one host
gesture and one undo step.
Mulberry's additions:

- **Controls that change meaning** re-bind or re-style and crossfade their printed scale
  (`KnobScale`, sized per knob):
  - Param A / B relabel per machine (GLIDE / REVERSE, BITS / RATE, CHIP / COMPANDER, MEMORY /
    ADAPT, BRUSHES / OIL, HEADS / SWELL, HEADS / WEAR, SPEED / BIAS; legends and steps from
    `MachineInfo`, scale marks, read-outs and tips from `MachineFace.h`) and keep their values when
    the machine changes, except from the editor's machine keys (below). Stepped A's (Bits 9, Chip
    4, Memory 4, Drum's Heads 15, Loop's Heads 7, Speed 3) step one position per wheel notch or
    arrow; dragging stays continuous. Drum's Heads prints 1, 4 and ALL (head 1, the last single
    head, all four); Delta's Memory all four sizes (64K … 512K), its read-out without a unit
    ("128k": "128k bits" does not fit beside MEMORY in a studio row). Reel's Bias has a centre
    detent. Clean's Reverse is continuous, without one: it prints OFF and FULL, as Compander and
    Swell do, and reads Off, nn % or Reverse. Delta's Adapt prints SYL and INST and reads
    Syllabic, nn % or Instant (the ends snap at 0.5 % and 99.5 %, where the DSP runs one step
    generator alone).
  - **Double-click and Delete** return A and B to the starting point of the machine in use
    (`MachineInfo::defaultA` / `defaultB`, the values its key sets), not to the parameter's
    default (50 %, which on Clean is half reversed), in both views. The views give the kit's
    controls a reset value (`setResetValue`, `PanelController::startingValueNow`) that reads the
    machine at the gesture, so a machine set by automation, a preset, A/B or undo counts at once.
    It is one host gesture and one undo step, as any reset; the studio's tick under A's and B's
    bars marks it. Every other control resets to its parameter's default.
  - Time is ms (log scale, 1 ms – 4 s) or, with SYNC, the 21-position note switch whose
    read-out names the note and its length ("1/8D  375 ms", "· folded" when folded under 4 s).
    SYNC off from its key (panel or studio, `PanelController::setSynced`) first sets Time, and
    Dual's right time, to that length (folded, clamped to 1 ms – 4 s) at the tempo in use, and
    Feel to the ms its fraction of a 1/64 note gave (clamped to ±30 ms), so the echo stays put;
    one undo step. The keys are not `ButtonParameterAttachment`s for that reason. Sync from
    automation, presets, A/B or undo never writes the times or Feel.
  - Ⓜ (right of Mode) is Width in Single and Ping-Pong, Right time (ms or note) in Dual, Steps in
    Pattern. Each meaning is its own parameter and automation lane (PLAN.md Deviations 1).
  - With Loop or Drum in Pattern mode, Heads dims: the pattern replaces the heads.
- **Feedback** prints 0, 50 and RUN at its end; 100–120 % is an engraved, hatched band on the
  scale.
- **Drive** prints 0, 5 and 10 (0 and 10 major), its read-out one decimal without a unit; the
  studio's DRIVE slider fills from the left (not bipolar): 0 is clean, the default.
- **TAP** is a UI action, not a parameter: two or more taps set Time in ms (the mean of the
  last four intervals) and turn SYNC off; a 2 s pause starts over. The key flashes on each tap.
- **HOLD** latches, or with Hold Mode Momentary is held while pressed (the shared LampButton
  momentary mode). Hold is a performance switch: not undoable, not in presets.
- **CLEAR** empties the echoes (PLAN.md, Controls). The key is momentary: Clear is on while the
  mouse holds it (one gesture, `PanelController::pressClear`), and the press clears once, at its
  start. Space, Return and a screen reader click it: a press and release at once
  (`clearEchoes`), which clears all the same, since the processor counts rising edges. The bar
  lights while Clear is on, from the key or from automation (a footswitch), and flashes 0.12 s
  after a keyboard click, as TAP's does. Not undoable, not in presets or A/B. The studio's chip
  is the same key, lit while Clear is on.
- **Machine keys** (and the studio's machine list: click, Up/Down) are a radio group. Choosing
  another machine (`PanelController::setMachine`, both views) sets it, then Param A and B to
  that machine's defaults (`MachineInfo::defaultA` / `defaultB`), one gesture each and one undo
  step, as SYNC off does; the keys are not attachments that write the parameter. The machine in
  use does nothing (no gesture, no undo step). Automation, a preset, A/B or a host program set
  the machine alone and leave A and B as stored; undo and redo replay the key's step as a whole
  (PLAN.md, Controls and Parameter IDs).
- **Tooltips** are tips in sections (`common/DESIGN.md`, Tooltips): one per control for both views
  (`Texts.h`), titled with the control's name. The panel adds its gestures: Time's drag (Drag, Shift
  for fine, double-click resets), where a knob catches (Wobble, Output, Feel, Rate) with its
  double-click, "Fine-tune under Advanced" on DUCK, "Choose the circuit under Advanced" on Drive and
  "Momentary mode under Advanced" on a latching HOLD ("Latch mode" on a momentary one); the studio
  typing a time on Time. A machine key's (and the studio row's) is titled with the machine and
  tagged with its kind, Electronic machine (a chip icon) or Mechanical machine (a reel,
  `MachineInfo::kind`): the tag replaces the sentence every key repeated. It says what this machine
  sounds like, and what a Time change does where its kind leaves that open, with the kind's meaning
  as context (`machineTip`, its sentence `MachineFace::tip`). Feedback's RUN zone is its context; Mode lists the four modes as
  choices (Cross-feed under Advanced with Dual), Hold Mode its two. The toggle keys and switches
  (SYNC, HOLD, DUCK, WET, TRAILS, Bypass, the padlock) carry an On/Off tag that follows the key.
  Deck and card controls whose name alone is ambiguous carry their group as the tag (Rate and Shape:
  Wobble; Amount, Threshold, Release: Duck; Hold's Mode). Tips follow their meaning whatever changed
  it (key, automation, preset, undo), set where the views relabel (`updateMeanings`): Param A/B's
  are titled with the machine's control and tagged with the machine (`characterTip`), Ⓜ's with its
  mode's meaning (`modeAmountTip`: Width; Right time tagged Dual mode, Steps tagged Pattern mode,
  the same tips as the studio's Right and Steps), and Time's with the mode (`timeTip`: tagged Dual
  mode as the left echo, Pattern mode as the pattern length). Circuit's lists its four choices, By
  machine naming the machine's circuit ("now: Valve", `circuitTip`), so it is set again with the
  machine. The studio's mode rows (`modeTip`) use the studio's names (Right, the Stereo and Time
  cards), and its Drive points to Circuit on the Time card (`driveStudio`).
- **The manual in the Tip** (#75; `common/DESIGN.md`, *Tooltips*, *The grown Tip*): every tip names its
  control's entry in `ManualMap.tsv` (the parameter's ID; Ⓜ's the one it edits in its mode, `width`, `timeRight`
  or `steps`; `echoMap`, `meters`, `advanced`, `tap`; the kit header's `ab`, `save`, `view`, `preset`; Bypass, ⚙
  and the padlock `bypass`, `settings`, `mixLock`) and ends in its Manual line. The loop's and the colour's knobs,
  A and B and the deck's link their row of the *Controls* tables (the line says Controls); Time, SYNC, TAP and HOLD
  *Time (centre)*; Mode, its rows and Ⓜ *Mode and output (right)*, whose three-column Mode table the card draws
  with the row's mode marked; the machine keys and rows *The machines*, whose six-column table the card shows as
  one line to the full manual. F1 grows the tip under the pointer or in focus into the card, 340 px, right of the
  control or left of it. While it is open, the pointer resting 0.9 s on another control moves the card there, or closes it where that control has no entry (common/DESIGN.md, *Tooltips*, *The grown Tip*). On macOS, and in any host that keeps F1, F1 may never arrive (the plugin does not ask the host for keys): the right-click entry is the way in.
- **Host check (REAPER, Ardour): pending.** F1, F1 again, Escape, the right-click entry and a click on another
  control, in both views, with the deck open and at 75 %: the result goes here once the maintainer reports it.
- **Key roles** (`common/DESIGN.md`): the machine keys, TAP and CLEAR (actions; CLEAR is bound
  to a parameter, but a press does something once rather than switching a state) are select keys
  with the LED bar; SYNC, HOLD (also momentary), DUCK, WET and the deck's TRAILS are toggle keys, a
  round leaf-green lamp in the bar's place.
- **Pattern steps** are edited in the echo map: drag a step's bar up or down (one gesture per
  drag), double-click resets it to 100 %. The studio's echo graph drags them too. One pointer at a
  time (common/DESIGN.md), and a view gone in mid-drag ends the gesture.
- **The padlock after MIX** (both views, the editor's `LockBadge`): the mix lock (Mix and Wet),
  dim while off, lit while on; a click, Space or Return toggles it, as the ⚙ entry does. It comes
  right after Mix in the focus order; its 24 × 24 hit area hangs from just above the MIX legend
  towards DUCK on the panel, and is the empty stretch of Mix's name line in the studio
  (`common/DESIGN.md`).

## Echo map

`EchoMap` draws, from the parameters alone (`EchoModel.h`, pure), the repeats of a click through
the tap plan: two lanes (left output above, right below), level in dB (−48 to 0) per spike, a
beat grid when synced (bars brighter, labels every beat or every bar) or round milliseconds when
free. The span shows the first few repeats (4.4 × the longest time, 2.2 × in Pattern), a whole
number of beats when synced. The loop gain per pass is Feedback × the machine's nominal loss at
1 kHz (`MachineInfo::passDb`): the picture is a guide, the measured responses are in the NOTES.

**Clean's Reverse** (B; `EchoShape::reverse`, 0 on every other machine) splits each repeat as
the machine does, at equal power: the forward share is the spike, at level × cos(Bπ/2); the
reversed share is a swell, a wedge rising from the floor at the spike's time t to level ×
sin(Bπ/2) at t + W, where W is the read's window (its fraction of its line's Time, 1 ms … 6.43 s,
`machines/clean/NOTES.md`): a note on the beat comes back backwards, its attack one window after
the forward echo's. The ramp is straight on the dB scale (an exponential swell, a decaying note
played backwards), filled in the lane's spike colour fading in towards the attack (4 % → 40 %),
with its slope and attack edge stroked; a window past the span runs off the edge at its own
slope. The feedback stays forward, so each repeat's time and total power are B 0's. At B 0 nothing
changes (the same events, the same pixels); at B 1 only the swells remain. The studio's graph
draws the same swells in its line colours (`drawReversedSwell`).

The header line names the machine, the time(s) and "· folded"; on the right "FB nn %", with
"RUN" above 100 %. Behind the spikes, the live wet level scrolls (history 16 s at 60 Hz), as
Cerulean's tail display. Stamps: HOLD (accent), BYPASSED (caution; spikes dim to 28 %).

Layers: bezel, screen (grid and labels), echoes and glass are cached (`drawing::CachedLayer`);
only the live fill is drawn per frame, and the map repaints only when the newest column moves a
pixel.

## Two views

The panel (`MainPanel`) and the studio view (`StudioPanel`) share `PanelController` (presets,
A/B, meanings, value texts, the echo shape, Tap, and the machine and SYNC actions). Same
parameters in both.

### Studio view (base 1088 × 580)

| Area | Contents |
|---|---|
| Machine card (12, 62, 184 × 228) | the eight machines with taglines, numbered and ordered as on the panel, rows at a 24 px pitch (keyboard: Up/Down) |
| Mode card (12, 302, 184 × 266) | the four modes; TRAILS switch; HOLD LATCH / PRESS |
| Echo card (208, 62, 640 × 228) | Time and Right as headline values (typed: "375 ms", "0.25 s", "1/8D"); SYNC, TAP chips; HOLD block; the echo graph, flat, with draggable Pattern steps |
| Five cards (208…, 302, 118 × 266) | LOOP (CLEAR in the title): Feedback, Drive, Wobble, Rate, Shape · MACHINE: A, B, Diffuse, Low Cut, High Cut · STEREO: Width, Cross-feed, Pan (Step Pan), Steps · TIME: Groove, Feel, Noise, Circuit (four steps), Tempo · DUCK (switch in the title): Amount, Thresh, Release |
| Output card (860, 62, 216 × 506) | IN / WET / OUT meters and DUCK reduction (the panel's Duck strip shows the same value on the same scale); Mix, Output, WET ONLY |

Synced times show the note with its length under the bar. Controls that do nothing in the
current mode dim (Right outside Dual, Cross-feed outside Dual, Step Pan and Steps outside Pattern,
Duck controls with Duck off, Tempo with host tempo, Circuit at Drive 0, checked every frame).

Circuit prints the deck's text (`circuitShown`, the circuit in use) and dims as the deck does:
the whole row at Drive 0, the value alone on By machine (`StudioSlider::setValueDimmed`), both
set every frame from the controller's `circuitIdle` and `circuitByMachine`. Screen readers get
"Valve (by machine)" on By machine. Typed entry takes a choice's name in any case, spaces
optional ("valve", "classa", "by machine", "machine"), and refuses anything else; on By machine
the printed circuit committed unchanged (the field opens on it) keeps By machine.

**The machine list at 24 px** (Delta, 2026-12-09): eight rows at the Drum's 28 px pitch need
256 px under the title, 28 more than the card has (30 + 2 + 7 × 28 filled it exactly). The rows
went to a 24 px pitch (18 / 48 at 75 / 200 %), rows 22 high, which keeps the
studio grid: the card stays level with the Echo card and the Mode card with the five parameter
cards. The alternative, the Machine card 28 px taller and the Mode card 28 px shorter (it has
about 40 px to spare under Hold), keeps the rows but moves the left column off the grid; not
taken, open for the owner.

Step Pan is labelled PAN in the studio: STEP PAN does not fit beside its longest value
(Alternate) in a card's 102 px row, and the label would be cut short. Its tooltip names it in full.

## Rendering and caching

Panel artwork (grain, grooves, wells, the static knob scales, the RUN hatch) is one cached
layer per physical scale. Knob scales that change meaning are their own cached layers
(`KnobScale`, two during a crossfade). Duck's reduction strip reads `duckGain` each frame while
Duck is on and repaints its own 8 × 44 bounds only when the lit length moves by a device pixel
or Duck switches; with Duck off, or nothing ducked, a frame repaints nothing. Repaint timings
(`MulberryUiSnapshot <dir>` prints them after the scenes; 2026-12, the same before and after the
strip): a warm full repaint of the panel about 3.9 ms at 1x and 12 ms at 2x, of the studio view
about 2.5 ms and 4.7 ms; the strip about 0.01 ms. `animateFrame` about 0.002 ms; the strip adds
nothing measurable to it, with the reduction moving every frame or not.

## UI state keys

Shared keys (`common/plugin/UiState.h`: scale, view, preset name, A/B, mix lock) plus `advancedOpen`
(`UiState.h`). Frozen. Not UI state, the user's in `Mulberry.settings`
(`common/plugin/SettingsFile.h`): `defaultView` and `startWet` (⚙ › Start Wet: On return tracks,
Always, Never; whether a new instance starts Wet with the mix lock on, `common/DESIGN.md`, *Start Wet*).

## Snapshot tool

`docs/screenshots/` keeps only the scenes the docs and the website show; `tools/release.py screenshots mulberry`
re-renders them through oxipng (`docs/RELEASING.md`, *The screenshots*).

`MulberryUiSnapshot <dir>` renders the scenes into `<dir>` (panel 01–19, 31 and 32,
studio 20–30 and 33; 11 is Clean's Reverse at 75 %, spikes and swells, 15 Clean forward on a free
time; 16 and 29 are the Drum with Swell, 32 Delta on 64k at 1/2, 33 Delta on 128k at Syllabic
(the longest A and B read-outs in the studio's row), 17 and 18 Duck's strip at 9 dB of reduction, at 100 %
with @2x and at 75 %; 07 and 09 show Circuit dimmed at Drive 0, 19 Oil Can at Drive 5 on By
machine (Valve, the value dimmed), 28 the studio's Circuit on By machine (Desk, the value
dimmed), 30 on Class A, 31 a deck knob's value bubble, X-Feed hovered in Dual, with @2x), and first the help
card's manual section in the Tip's palette on its 340 px bubble, at most 348 px tall (`manual-01` *Time (centre)*
with @2x, `manual-03` *The loop* scrolling with Feedback marked, `manual-02` the same at its end (no fade), `manual-04` *The
machines* with its table as the full manual's line, `manual-05` a sample of the whole subset, `manual-06` Feedback's
row with its range; common/DESIGN.md,
*Manual*, *The section view*), and the grown Tip (F1) in 40–45: 40 Feedback's row with @2x, 41 Time's (its gesture row) in
Dual at 75 %, 42 the deck's Circuit row, 43 the studio's Single row with the Mode table's row marked, with @2x, 44
the studio's B at 75 %, 45 a sheet of tips with their Manual line; `--selftest` runs the
interaction checks (`tools/ui_snapshot/SelfTest.cpp`: knobs,
detent, machine keys and legends (every key 67 px, Delta in the top row, its Memory a 4-step
switch reading its size; every studio row inside the Machine card), machine changes that set A and B (every pair, both views,
undo, the machine in use, automation, presets, A/B), double-click and Delete on A and B back to
the machine's starting point (every machine, both views, after automation, a preset and undo;
one gesture and one undo step each; Delete on a stepped studio A not snapped), the echo map's
reversed shares (Clean Off, 50 % at equal power, full over one Time; other machines never; the
studio graph following), Sync binding, the Ⓜ knob per mode, tips
that follow machine and mode (titles, kind and mode tags, and the plain text, by key, automation
and preset, in both views), every tooltip in sections but the preset arrows, undo and redo (both
views, the deck included), Tap, Hold latch and momentary (HOLD's tip following Hold Mode in both
views), Clear (both views: on while pressed and one press, off on release, a keyboard click
clears and leaves it off, the bar's flash, automation lighting it, no undo step; the key centred
under Feedback, its label clear of the bar inside the 26 px key, its hit area clear of
Feedback's, its well between the legend and the groove; the studio chip in the LOOP title, over
Feedback), Pattern step drags (a second finger and a view gone in mid-drag too), the deck, the DUCK and WET keys' size and lamp placement, Duck's
reduction strip (as Cerulean's: it follows a set `duckGain` in drawn pixels at 75, 100 and 200 %,
repaints only on a pixel's move, paints nothing over idle frames on screen, follows a 75 → 200 %
change, dims with Duck off, keeps clear of the padlock, legends, WET and
wells), Bypass,
undo, presets and A/B, scale, typed character
values, the studio view, Circuit: the deck's value per machine on By machine and with each
circuit, its value dim, the dim at Drive 0 and back above it (automation and Drive's knob), its
tip's "(now: …)" following the machine by key, undo, automation, preset and A/B, the studio's row,
value and tip agreeing with the deck's, its value dim as drawn (the name stays lit), its accessible
value, typed names, refusals and the unchanged commit on By machine, Drive's pointers, and every
deck title and value whole and apart at 66 px), the shared editor checks and the manual's section view (every
section of the embedded manual within 348 px on the Tip, scrolling only when taller, *The loop* scrolling under its
fade with Feedback's row marked, Feedback's row keeping its range as Range, the machines' table one line whose
Return calls the caller; the shared checks add the view's contrast on Mulberry's Tip palette, and the grown Tip,
`checkTipManual`: the panel, the panel with the deck open and the studio, at 75 and 100 %). `--tips` renders the tooltip sheet
(`tooltips.png`, `tooltips@2x.png`): a machine key of each kind, Time in Dual with the panel's
drag, Output, Duck on, Feedback, Drive with its pointer to Circuit, Hold, the studio's Time,
Param A, Mode and Hold Mode's choices, Circuit's on Oil Can, Bypass, the header's Save, two plain
strings, a tag alone, a title with a state, a title too long for its tag, and the kit's good-for
and choices patterns.

## Files

| File | Contents |
|---|---|
| `Theme.{h,cpp}`, `StudioTheme.h` | palette, extras, panel and studio layout |
| `EchoModel.h` | the echo shape and events (pure) |
| `EchoMap.{h,cpp}` | the panel's echo map and Pattern editor |
| `KnobScale.{h,cpp}` | printed scales that crossfade with a control's meaning |
| `PanelController.{h,cpp}` | the model shared by both views: meanings, texts, Tap, the machine and SYNC actions |
| `Texts.h` | tips, one per control for both views, and the gestures each view adds (`panelDrag`, `catchesAt`, `studioTyping`) |
| `ManualMap.tsv` | each control's link into `docs/MANUAL.md`, embedded with it (`docs/MANUALS.md`; `common/DESIGN.md`, *Manual*): every ID a tip names |
| `MainPanel.{h,cpp}` | the panel view |
| `AdvancedDrawer.{h,cpp}` | the Advanced deck and its tab |
| `StudioPanel.{h,cpp}` | the studio view and its echo graph |
| `MulberryEditor.{h,cpp}`, `Header.{h,cpp}` | the editor and its header configuration |
| `FactoryPresets.{h,cpp}` | the 52 factory presets |
| `UiState.h` | Mulberry's UI state keys |

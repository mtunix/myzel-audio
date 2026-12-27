# Calcite UI design: two small workbench windows

Calcite's two editors, Switch's and Tap's, on the tools lane's workbench kit (`common/ui/workbench/`,
common/DESIGN.md, *Workbench*). The look and the layout come from the mock canvas
(https://claude.ai/artifact/KGah3cqdptMfiRztRvFpRE): Switch's layout B, two
panels, with layout A's Match block and its figure (PLAN.md, Agreed 19; its accent B, pale amber, gave way to the
lane palette, *Settled* 51). The reference slots (#63)
come from a second canvas (https://claude.ai/artifact/BGi2T8itYrD6ka4EYmTeKK), its layout B: each slot's
match figure and Trim under its panel (*Settled* 48).

| File | Role |
|---|---|
| `common/CalciteUi` | `brand()` for both plugins, the `MiniHeader`, the `KitHost` the kit's controller needs, the lamp, part titles in capitals |
| `switch/SwitchController` | the kit's `Controller` with Switch's help texts, Trim's step and the status line's right side |
| `ManualMap.tsv` | each control's (both editors') link into `docs/MANUAL.md`, embedded with it (`docs/MANUALS.md`; `common/DESIGN.md`, *Manual*): every help ID Switch reports; Tap reports none |
| `switch/SwitchParts` | `ListenPanel` (Mix's and each slot's, a slot's with its `SlotMenuButton`), `PlacementButton`, `LinkStatusLine` |
| `switch/SwitchEditor` | the editor on the kit's `EditorShell` (theme, window size under `switch` and the slots' extra width, ⚙, Escape, the manual card): layout, frame clock, menus, the arrow keys, the status line's help (`helpShown`, `helpHidden`) |
| `tap/TapEditor` | the editor: name field, lamp, send meter |
| `../../tools/ui_snapshot/` | `CalciteUiSnapshot`: both editors to PNG, and the self-test |

## Identity

- **Canvas and palette:** the workbench's Navy and the lane palette, Dark and Light (common/DESIGN.md, *Tokens*,
  *Lane palette*); Calcite brings no colour of its own (*Settled* 51).
- **One accent, the lane's amber.** Areas take the fill, marks the ink; in Light the fill reads too faint on the
  paper for a mark, so the cube carries an ink edge and every mark is the dark ink.
- **One brand for both plugins** (`common/CalciteUi.cpp`): the name Calcite, one settings file, one theme.
  `CalciteTests` and the snapshot tool link both plugins, so `brand()` is defined once, in a source both
  targets list (the plugin's `CMakeLists.txt`). A theme chosen in a window restyles the open windows of
  the same plugin at once (the kit's `EditorShell`); Tap and Switch are two binaries with a copy of the theme each,
  so the other plugin's windows read it from the settings file within a second (`EditorShell::followThemeFile`).
  Neither keeps an undo history, so Ctrl/Cmd+Z stays the host's.

## Tokens

The kit's tokens alone (`brand()` gives only the name and version). Where Calcite puts the lane's accent:

| Token | Dark | Light | Used for |
|---|---|---|---|
| accentFill | #f0b44c | #f2b44a | the header's cube |
| accentText | #f0b44c | #8f5600 | the lit panel's edge and title, the lamp lit, Match on, focus rings |
| removedEdge | transparent | #8f5600 | the cube's outline |
| selectedTint | #2a2418 | #fdf3e1 | the lit panel |

Where the Navy tokens go: `background` the window, `surface` the header, `raised` the unlit panel, the
Placement's drop-down and the Trims' boxes, `canvas` the status line, `lineSoft` the status line's top rule, `line`
the unlit panel's edge and the boxes' borders, `secondary` titles, units, notes and the unlit lamp,
`caution` Bypass engaged, `track`, `meterPeak` and `meterRms` the send meter.

### Contrast

Every pairing the editors draw is one of the lane palette's, which the kit lists (`theme::contrastPairs`) and
the self-test checks in both themes (`checkContrast`, common/DESIGN.md, *Lane palette*): text at 4.5:1 or more
(text and `secondary` on every ground the editors draw, the lit panel's title in the ink on its tint, caution
on the header), marks at 3:1 or more (the lit panel's edge, the lamp, Match's switch, the meter's RMS bar on
its track). Calcite has none of its own. The cube's fill is an area, not a mark, and makes no claim.

## Type

The kit's: Inter for words, JetBrains Mono for figures (`type::`). The header's name is 13 px SemiBold
(the kit's wordmark is 14, for a 44 px header); part titles are the kit's tracked capitals (10 px),
the panels' titles 12 px SemiBold tracked; the loudness figures mono, 26 to 48 px with the panel; the
match figure 17 (`type::total`).

## Layout

Computed from the window's real size (`SwitchEditor::computeLayout`, `TapEditor::resized`), no scaled
image.

### Switch

Default and minimum **420 × 240** with three slots, free resizing to 1260 × 720, no fixed aspect. ⚙ ›
Window size: **S** 420 × 240, **M** 560 × 320, **L** 700 × 400. Those sizes, the limits and the stored size
are the window for three slots: a Tap in a slot past the third shows that slot and widens the window by
one panel and its 8 px gap, at the panel width the base size gives (101 px at 420, 136 at 560); emptied, it
goes again (the kit's `extraWidth`, *Settled* 50). Up to sixteen slots. Top to bottom:

| Area | Height | Notes |
|---|---|---|
| header | 36 | cube, Calcite, Switch · Bypass, ⚙ (`MiniHeader`) |
| panels | the rest (96 at the minimum) | Mix and the shown slots side by side, of one width (the spare pixels to the last), 8 px apart, 12 px from the window's sides, 8 below the header |
| controls | 74 | columns under the panels, 46 px tall and centred: under Mix MATCH and its switch, then TRIM; under each slot its match figure, then its Trim |
| status line | 26 | Placement's button at its right end, 20 px tall, 12 px from the edge |

- **Panels** (`ListenPanel`): title top left (a slot's caret at the top right), the figure in the middle,
  "LUFS" beside it where the panel has the room, a note at the bottom (Mix: "your master"; a slot: its
  lamp and its Tap's name, "No Tap" or "Tap gone"), text 10 px in, padded 8 above and below. The figure
  grows with the panel's height (27 % of it) from 20 to 48 px, and never wider than the panel holds for
  "−99.9".
- **Controls:** each slot's column starts at its panel's text (10 px in): the match figure on an 18 px
  line, Trim's 22 px box 24 px below its top. The figures' size fits "−24.0 dB" across the column, 12 to
  17 px. Match's switch sits 4 px after its title.

### Tap

Default and minimum **320 × 140**, free resizing to 960 × 420. ⚙ › Window size: **S** 320 × 140, **M**
400 × 176, **L** 480 × 210.

| Area | Height | Notes |
|---|---|---|
| header | 32 | cube, Calcite, Tap · ⚙ |
| name row | 26 | "Name" in 34 px, the field after 10 px; 10 px under the header |
| lamp row | 13 | 9 px under the name |
| send meter | 2 bars, 4 px apart, then a 10 px scale | at the bottom, 10 px up; each bar 6 px, growing with the window to 14 |

Margins 12 px either side. A taller window gives its space to the meter's bars and the gap above them.

## Parts

### Switch

- **Listen, the panels** (`ListenPanel`): Mix and REF 1 … REF n, the one being heard lit, `selectedTint`
  with a 1.5 px edge and its title in the ink; the others `raised` with a `line` edge (`zeroLine` under the
  pointer, `hover` pressed). Each shows its loudness (BS.1770, the last 30 s of playback, PLAN.md
  *Loudness match*); none measured yet: an em dash in `secondary`. A slot's note carries its link lamp
  (lit while linked).
- **A slot's menu** (`SlotMenuButton`, the caret at the panel's top right, 20 × 18, boxed under the
  pointer): "Ref k plays", the live Taps in segment order, its own ticked, then "No Tap" (ticked when the
  slot is empty). Two of one name read "Reference", "Reference (2)"; a Tap in another process says so
  ("- another process"), one another slot holds says which ("(in Ref 2)"). Choosing one stores its link
  ID in the session (`referenceId<k>`), takes it out of any other slot, and pairs at once (`refreshLink`).
  The list is read four times a second and again when the menu opens; each item keeps the link ID it
  showed, so a list that changes while the menu is open never chooses another Tap.
- **Match:** the title and the kit's `Switch` under Mix; under each slot its figure, the difference the
  match applies (mix − reference, −24 … +6 dB, smoothed, dsp/NOTES.md). Match on: the figures in `text`;
  off: still shown, in `secondary` (Agreed 19: the difference is always visible). No figure, an em dash,
  until the mix and this Tap have been measured once: also for a new Tap in the slot and for an empty slot
  (`matchDb` is NaN; *Settled* 54).
- **Trim:** one per slot, the kit's `ValueField` without a label of its own (TRIM is under Mix); 0.1 dB a
  step.
- **Status line** (`LinkStatusLine`): the help of the control under the pointer or in focus, or a message
  for 3 s; otherwise the lamp and the state of the slot `reference` names: **Linked** to "name" · **No signal** "name" sends
  nothing · **Tap late** Switch on a track? Choose Any track → (or, with Any track on: it runs too far
  behind Switch) · **No Tap** put Calcite Tap last on the reference track (or: choose one in Ref k's menu) ·
  **Rate mismatch** · **Rendering** mix passed, whatever Listen says · **Unavailable** the system refused
  the shared memory. Right side: "LUFS, last 30 s", left of Placement's button; it yields when the left
  side needs the room. Help takes the whole line: Placement's button steps aside while another control's
  help shows, and stays for its own, which is short enough to fit beside it. A help with a manual entry ends in
  **Manual ›** and the F1 keycap, or the keycap alone where the sentence needs the room (every help fits beside the
  keycap at 420 px); a click grows it into the kit's manual card, as F1 does (common/DESIGN.md, *Workbench*, *The
  manual card*; Settled 52 and 53). The help of a control the pointer left lingers 0.8 s, and stays while
  the pointer is on the line, except in Placement's slot (but on the link): there it goes at once and the button
  comes back.
- **The manual card** (Switch): F1 on a control, or its right-click menu's **<Name> in the manual**, grows its help
  into the card (which follows the pointer resting 0.9 s on another control, or closes where that help has no entry;
  common/DESIGN.md, *Workbench*, *The manual card*), 460 px or the window less 32 px wide, at most 60 % of the window tall (144 px at 420 × 240, where
  the section scrolls). Match shows *Loudness match*, a Trim or Listen its *Controls* row, the panels *Calcite
  Switch*, Placement *Switch on another track*. A panel is a button and is never covered: its card is compact (the
  name, its state, See also where it fits, Full manual ↗) in the room under it, at 420 × 240 and 700 × 400 alike.
- **Placement** (`PlacementButton`, PLAN.md *Placement*, Agreed 22): a small drop-down at the status line's
  right end that always says where Switch is set to sit, "Master bus" in `secondary` or "Any track +20 ms"
  in `text` (the exception, and it costs latency), a caret, the drop-down's box. Its menu, under "Where
  Switch sits": "Master bus, no latency" and "Any track, +20 ms latency", the current one ticked. Its width
  follows its text. Session state (`anyTrack`), read every frame, so a restored session shows at once.
  Tap late points at it.

### Tap

- **Name:** a text field (the stock `TextEditor` in the kit's look), at most 64 characters. Return,
  leaving the field or closing the window stores what was typed; empty falls back to "Reference"; Escape
  leaves it as it was. Only typing is stored, so a field left untouched never writes over a name the host
  restored, which shows in the field unless something is being typed.
- **Lamp:** **Linked** a Switch reads it · **Waiting** no Switch has read it in the last second ·
  **Unavailable** the system refused the shared memory.
- **Send meter:** L and R, the peak (`meterPeak`) behind the RMS (`meterRms`), −48 … 0 dBFS. The peak
  jumps up and falls 26 dB/s; the RMS is smoothed over 300 ms; both stop at 0 dBFS. A mono Tap shows its
  one channel on both. `TapProcessor::takeSendLevels` hands the peak since the last frame and the last
  block's mean square (atomics; the audio thread keeps the largest peak by compare-and-swap; the mean
  square stays until the next block, so a frame between blocks reads the same).

### Header (`MiniHeader`)

The kit's `Header` is laid out for Halite's 720 px and up, with a preset field Calcite has no use for
(no presets, PLAN.md *Decisions*). Both editors draw a header of their own: the kit's cube at its size,
"Calcite" SemiBold and the role in `secondary`; on the right ⚙ (24 × 24) and, on Switch, Bypass (the
kit's `ToolButton` in caution when engaged), 6 px apart and 10 px from the edge.

## Controls and interaction rules

The kit's (common/DESIGN.md, *Controls and interaction rules*), and:

- **A click on a panel listens to it**; on the lit one it changes nothing. A slot's click sets `reference`
  and `listen`, host parameters both, each change a host gesture.
- **Left and Right step** through Mix and the shown slots holding a Tap while the editor has keyboard
  focus (and no dialog is open); Right from Mix is Ref 1; a held arrow steps once (`keyStateChanged`
  clears it) (PLAN.md Settled 49). A click on a
  panel gives the editor keyboard focus (the panel itself takes none, the kit's rule), so the arrows work
  after it. With a button in focus too: buttons leave the arrows to the editor; Trim in focus keeps them
  for its steps. **Space is the host's transport:** the editor never takes it; a button in Tab focus
  clicks on it, as the kit's do (PLAN.md Settled 40). Both plugins ask the host for keyboard focus
  (`KEYBOARD_FOCUS` in `myzel_add_plugin`): without it JUCE's macOS wrappers would refuse the editor
  keys, the arrows and typing in Trim and Tap's name alike. A global key is the host's job: map the
  `listen` parameter.
- **Undo:** there is none to offer (no presets, a handful of controls): `KitHost` gives the kit's
  controller an empty undo history and preset list, and no undo keys are bound.
- **⚙:** Theme (Dark, Light, System), Window size, and on Switch Help (the kit's dialog, with **Manual ↗**: the
  manual's top online; Tap's window is too small for one). Tap has no manual card either (no room): its ⚙ ends in
  **Manual ↗**, which opens *Calcite Tap* online, and F1 is left to the host. The kit's gear, six teeth since
  2026-12-10: the earlier rays round a ring read as a sun, a theme switch. Help's text ends with a sentence pointing
  at Placement.

## Settings (the user's, never the session's)

The kit's `userSettings`, in `Myzel Audio/Calcite/Calcite.settings`: `theme`, shared by both plugins;
`switchWindowWidth`, `switchWindowHeight`, `tapWindowWidth`, `tapWindowHeight`, saved 0.6 s after
resizing settles. Neither editor keeps any UI state in the session (no `UiState.h`); Placement is the
processor's state, not the editor's.

## Accessibility and focus

Every control carries its help as its accessible description and reports hover and focus to the editor
(`HelpHost`), which shows it in the status line; Tap has no status line, so its help is only the
accessible description. The panels are buttons titled "Listen: Mix" and "Listen: Reference", toggled
on while lit ("Listen: Ref 2" for a slot); a slot's caret is "Ref 2: choose its Tap", its Trim "Trim, Ref 2".
Match's switch is toggleable too. Focus rings in the accent's ink show for keyboard focus only.

## Rendering

Both editors run the kit's frame clock (`VBlankAttachment` → `animateFrame`) and repaint only what
changed: the panels, Placement's button and the status line compare before they repaint; the editor repaints
the match figures' row, Tap its lamp row and its meter. Measured by the snapshot tool on this
machine (Release): a full repaint warm 0.56 ms (1×) / 0.78 ms (2×) for Switch with three slots, 0.19 /
0.25 ms for Tap; Switch's `animateFrame` 0.011 ms (every slot's state and status each frame). Well inside the workbench budget (Halite Settled 117).

## Snapshot tool and self-test

`CalciteUiSnapshot` (`tools/ui_snapshot/`) runs both processors in one process on a segment of its own
(`/calcite-ui-<pid>`, never the user's), with noise on both sides and Match on (`Bench.h`; `playSwitchFirst` plays a
timeline with Switch before its Tap, as two plain tracks; `fillSlots` three Taps, "Master A" … "Master C",
or four), and renders 19 Switch and 5 Tap scenes: Mix and Ref 2 in both themes, No Tap, Match off, No
signal, Bypass, the three window sizes and a wide one, help under the pointer, the help dialog, typed
entry, Tap late, Any track, four slots at S and M, the grown manual card (`17-switch-manual-*`: Match's section and
Trim's row, Dark and Light, at 420 × 240 and 700 × 400; `18-switch-manual-panel-dark`, a panel's); Tap linked, waiting, renamed, larger. `--selftest`
(120 checks):

- **Windows:** default and minimum sizes, free aspect, S/M/L, sizes kept per editor and never in the session.
- **Layout:** 169 Switch sizes from minimum to maximum with three slots (every part inside the margins, no
  overlaps, equal panels, each slot's column under its panel, the widest figures fit), 81 Tap sizes.
- **Interaction:** panels and the arrow keys set Listen and the slot (one gesture each, a held arrow once,
  stepping over an empty slot, Switch's buttons leaving the arrows to it, Space left to the host), Match's
  switch off in a new Switch, both ways and from the host, a slot's Trim typed, stepped and reset alone,
  Bypass, the toggles accessibility reads, every help sentence fits the status line at 420 px beside the manual's
  keycap; the status line's Manual › growing the card, ⚙ › Help's Manual ↗.
- **The manual card:** the kit's `checkManualCard` on Switch (every control mapped, F1 by pointer and focus,
  closing, the press reaching Trim, the right-click item, placement at 700 × 400 and 420 × 240, contrast).
- **Reference and status:** No Tap, No signal, Linked, the match figure applied and not, two Taps of one
  name in two slots, moving one, an emptied slot staying empty, renaming, Rendering, help taking the status line and giving it back; Placement
  named and ticked, inside the status line at every size, chosen both ways (the latency, the button, the
  session), a change from outside reaching it, the settings menu without it, stepping aside for other
  help and staying for its own; Tap late with Switch run first and its line fitting beside Placement at
  420 px, Linked in the same order with Any track.
- **Slots:** three in 420 px, a fourth Tap widening the window by one panel (the minimum too), ⚙'s M size
  and the stored size leaving it out, the window narrowing when it is emptied, sixteen of one width,
  the arrows reaching Ref 16.
- **Tap:** the name field (Return, empty, Escape, a restored name left alone, a typed name kept when the
  window closes), Waiting and Linked, the meter's peak and RMS at −6 dBFS and the peak's fall; no manual card
  (F1 the host's, no menu item), ⚙ › Manual ↗ opening *Calcite Tap*.
- **Theme and contrast:** a theme from either menu; one chosen by the other plugin (written to the
  settings file only) reaching an open window within a second; the lane palette's contrast pairs in both themes.
- **Lifetime:** both editors opened and closed again and again between blocks; Switch closed on the desktop with
  Trim in keyboard focus (the editor drops the focus first, so no part reports help to a status line already gone).

Real key presses in a host's window are covered on Linux (`checkHostKeys`); elsewhere the self-test calls `keyPressed`
and the field's handlers directly. Not covered: threads (one thread throughout).

```sh
cmake --build build-dev --target CalciteUiSnapshot
xvfb-run -a build-dev/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir> --selftest
xvfb-run -a build-dev/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir>
```

`docs/screenshots/` keeps only the scenes the docs and the website show (Switch on Reference at 2× in both
themes is the website's); `tools/release.py screenshots calcite` re-renders them through oxipng
(`docs/RELEASING.md`, *The screenshots*).

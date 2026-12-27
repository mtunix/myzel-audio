# Shared code (`common/`)

Everything the plugins share: the UI kit, the two-view editor, presets and A/B, session state,
DSP blocks, the manual's reader and the test helpers. A plugin keeps only what is its own: DSP, parameters,
layout, colours, its displays (Umber's VU meter, Cerulean's tail display, Mulberry's echo map)
and its texts.

Includes read `common/<area>/<File>.h`. Namespaces: `myzel::ui`, `myzel::plugin`, `myzel::dsp`, `myzel::manual`,
`myzel::testing`, and `myzel::workbench` for the tools lane's kit (*Workbench*). Each plugin's
`ui/Theme.h` imports `myzel::ui` (a workbench plugin's imports `myzel::workbench`), so plugin UI code
uses the kit unqualified.

## Build

All targets are source-only (CMake `INTERFACE` libraries): each plugin compiles them with its
own JUCE configuration, exactly like its own sources, so JUCE is never linked twice. A test or
tool executable takes the JUCE modules' compiled code from one static library per configuration
instead (`myzel_prebuilt_juce`, `cmake/MyzelJuce.cmake`): the modules' sources are skipped in a
target that links it, so there too JUCE is linked once.

| Target | Contents |
|---|---|
| `MyzelDsp` | `dsp/`: header-only DSP blocks (below) |
| `MyzelPlugin` | `plugin/`: undo, presets, A/B, UI state keys, session state, the settings file, Start Wet; links `clap_juce_extensions` for Start Wet's CLAP query, in every format |
| `MyzelUiAssets` | Inter, and JetBrains Mono Regular (SIL OFL 1.1, `ui/assets/fonts/OFL.txt`): the one copy of the mono face every kit draws with (the family's manual card, the workbench, Inkcap's display), so no binary carries it twice |
| `MyzelUi` | `ui/`: theme, widgets, header, two-view editor, studio controls, the manual's section view; links `MyzelManual` |
| `MyzelWorkbenchAssets` | Inter and JetBrains Mono Medium for the workbench (SIL OFL 1.1, `ui/workbench/assets/fonts/ATTRIBUTION.md`); its Regular is `MyzelUiAssets`' |
| `MyzelWorkbench` | `ui/workbench/`: the tools lane's kit (*Workbench*), on `MyzelUi`; linked by a workbench plugin's own CMake |
| `MyzelGates` | `testing/Gates.cpp`, `testing/Signals.cpp`: the gate kit (*Tests and tools*): the measurement tools' gate rows, the click metric and the golden check, JUCE-free; linked by each `<Name>Measure` and each test executable that uses it |
| `MyzelStandalone` | `standalone/`: the Standalone app, linked into each `<Name>_Standalone` only |
| `MyzelManual` | `manual/`: the plugin's manual by anchor, a section as the help card's blocks, the controls' map, the online link, JUCE-free (*Manual*); with each plugin folder's `<Project>Manual` (its embedded manual), linked by every `<Name>Shared`; `MyzelManualKeep` (`manual/Keep.cpp`), an object linked into each format's binary so it keeps the manual |

`cmake/MyzelPlugin.cmake` defines `myzel_add_plugin()`, which turns a `plugins/<name>/`
folder into `<Name>JuceConfig`, `<Name>Dsp`, `<Name>Shared` and the plugin (VST3, LV2, CLAP,
Standalone) with the vendor IDs from the root `CMakeLists.txt`, and adds its `tools/` and
`tests/`. A plugin's `CMakeLists.txt` is its `project()` plus one call. Its `TYPE` (Reverb, Delay, …) goes
into JUCE's `PLUGIN_NAME` only, so hosts list "Cerulean Reverb" while `PRODUCT_NAME` stays
"Cerulean": bundle and file names, plugin codes, CLAP IDs, LV2 URIs, bundle IDs, the JACK and
ALSA MIDI client names and the Standalone's settings file (`MyzelStandalone`, JUCE's app with
`MYZEL_PRODUCT_NAME` for the file and the full name for the window) keep the short name. Code that
needs the plugin's name for a path or a tag spells the short name out (`PresetFormat::pluginName`,
`getName()`) and never reads `JucePlugin_Name`. `GENERIC_EDITOR` builds a
plugin on JUCE's generic editor without `MyzelUi`, for a scaffold that has no `ui/Theme.cpp` yet
(no plugin at present). `KEYBOARD_FOCUS` lets the editor take keys from the host (JUCE's
`EDITOR_WANTS_KEYBOARD_FOCUS`; without it the macOS wrappers refuse them): Calcite's, for a text field
and a key bound in the editor; every other plugin leaves it off.

## DSP blocks

Header-only, no JUCE, namespace `myzel::dsp` (`analytic::` and `tubes::` group two families).
A block moves here from a plugin when a second plugin needs it; a move never changes a
sibling's sound (its golden files stay bit-identical).

| File | Contents | Used by |
|---|---|---|
| `Filters` | double TPT filters: SVF, one-pole, DC blocker, tilt, emphasis shelf | Umber, Mulberry, Inkcap (Glitch's Chew) |
| `Blocks` | float blocks: delay line (linear, cubic Lagrange), Schroeder allpass and allpass chain, one-pole and SVF, LFOs (sine, smooth random), smoothers and glides, envelope follower, PRNG | Cerulean, Mulberry, Inkcap (Room) |
| `ReverbBlocks` | three-band decay filter (Jot, second-order shelves, exactly transparent at gain 1), per-pass band gains from RT60, orthonormal Hadamard / Householder mixing | Cerulean; Inkcap (Room) |
| `EarlyReflections` | a seeded stereo early-reflection cluster: sparse multi-tap per channel, cross taps, gliding with Size | Cerulean (Hall); Inkcap (Room: Closet, Room, Hall) |
| `Fdn` | N-line feedback delay network with per-line decay filters, gliding lengths, freeze; its own LFOs or the caller's modulation per line (for a song-position-locked tank) | Cerulean (Hall, Rise, Choir, Halo, Echo, Billow); Inkcap (Room, Hall: 8 lines) |
| `DispersionCascade` | a stretched first-order allpass cascade, four lanes at once (a spring's chirp) | Cerulean (Spring); Inkcap (Room's Spring) |
| `GrainVoice` | one voice of the granular pitch shifter (WSOLA-aligned grains, power-normalised) | Cerulean (Halo) |
| `Interpolators` | 12-tap Kaiser-windowed sinc for fractional reads (every fraction the same DC gain, never above unity), a ring buffer with a mirrored guard so every window is contiguous; `readPair` reads two rings written in lockstep at one delay, one kernel for both, each value bit-identical to `read()` | Mulberry (every machine's reads); Inkcap (`CaptureBuffer`: Glitch, Warble) |
| `JilesAtherton` | the Jiles–Atherton tape core, RK4 in field space (validated in Umber's `models/reel/NOTES.md`) | Umber (Reel); Mulberry (Loop, Reel) uses its equations, parameters and Langevin function with its own 8x solver (`TapeCore`) |
| `TapeCore` | the same Jiles–Atherton equations solved fast: tabulated Langevin, RK2 sub-steps of at most 0.2 in field; a field that is not finite leaves its state alone | Mulberry (Loop, Reel at 8x); Inkcap (Crush's Tape and Cassette at 2x) |
| `TapeLosses` | a playback head's gap, spacing and thickness losses (Bertram) and contour bump as fitted low-order filters, matched (Vicanek) direct-form sections, the closed forms | Mulberry (Loop, Reel); Inkcap (Crush's head: its prototypes in TPT form, so Damage can move them) |
| `ClockedDomain` | Holters–Parker's clocked domain: modal filters, a device sampling the input filter's exact output at its own clock instants, its held staircase into the output filter; `setClockPhase` ties the clock to a timeline | Mulberry (Bucket, Rack); Inkcap (Bits) |
| `AnalyticFilters` | linear sections with exact responses: TPT one-pole and SVF, bilinear shelf with an exact inverse | Umber (Reel), Mulberry (Loop, Reel) |
| `Oversampler2x` | per-sample 2x polyphase IIR half-band pair (minimum phase, never gains), 4x/8x cascades, linear-phase half-band FIR and its folded form for whole blocks (`FoldedHalfBand`) | Mulberry (Loop, Reel, Clean); Viridian (the chain's 2x pair, `OpAmpClip`'s FIRs); Inkcap (Crush); Basalt (Character) |
| `NodalCircuit` | nodal DK solver for a netlist with any nonlinear device (`tubes::`): MNA to discrete state space, Newton on the device ports, adjustable bias supply, compile-time sparsity | Umber (Valve, Fuzz) |
| `TubeMath`, `KorenTriode` | tube currents from shared Hermite tables; Koren's triode with a smooth grid diode (`tubes::`) | Umber (Valve, Fuzz) |
| `TriodeStage` | a common-cathode triode gain stage on `NodalCircuit`, component values from the caller (`tubes::`; validated in Umber's `models/valve/NOTES.md`) | Umber (Valve); Inkcap (Crush's Valve) |
| `DkSolver` | nodal DK solver with built-in Ebers–Moll junction and saturating-core ports, state hand-over between rates, Newton cap per instance (default 16; Umber's Class A sets 32) | Umber (Class A) |
| `ClassACircuit` | single-ended class-A transistor stage into a saturating output transformer, switching-event sub-steps, component values from the caller (validated in Umber's `models/classa/NOTES.md`) | Umber (Class A) |
| `MagneticCore` | the Jiles–Atherton core of transformers and inductors, SI units, Langevin table (not the tape core above: different units and solver) | Umber (Desk); Viridian (`SaturatingCoil`: Inductor) |
| `TransformerStage` | an audio transformer as a WDF with the nonlinear core at its root (validated in Umber's `models/desk/NOTES.md`) | Umber (Desk); Viridian (`IronStage`: Passive, Inductor, Proportional) |
| `LineAmp` | op-amp line stage: soft rail clip in the loop (exact, tabulated), slew limit, input offset | Umber (Desk) |
| `OpAmpClip` | an IC op-amp stage: LineAmp's loop at the chip's loop gain (exact, tabulated in units of the swing); at 4x the caller's rate, on a linear-phase path that runs only near the rails (the output the same to the bit), the input as an interpolating cubic spline, the rails' clip and the slew limit solved exactly on each segment and integrated under a cubic B-spline, the loop's knee under a triangle, the loop's smooth residue under a triangle near the rails (antiderivative antialiasing); `OpAmpClipLanes<2>` runs two channels in one loop, each the same to the bit as alone | Viridian (Console) |
| `Loudness` | ITU-R BS.1770-4 K-weighted mean-square loudness at 48 kHz, offline only (calibration tools and tests) | Umber (Auto gain tables), Mulberry (Drive make-up tables) |
| `RecordRing` | a ring of display records from the audio thread: one writer that never waits, any number of readers, each with its own cursor; the writer announces a record before writing it and a reader drops from the front what it reached during the copy; a record of floats stored as atomic floats, allocated once; capacity and margin per plugin | Halite (`HopHistory`, the Timeline's history: 2¹⁷, margin 4096), Galena (`ColumnRing`, the scope's columns: 2¹⁵, margin 2048) |
| `Fades` | `Crossfade`, a raised-cosine weight between 0 and 1 that can turn round mid-way (`remaining()` samples until it lands), and `GainSmoother`, two one-poles in series that land on the target exactly | Halite, Basalt, Galena (their chains' lane, latency, Listen, Bypass and gain fades) |
| `FloatCompare` | `isExactly`: an exact comparison where one is meant (a value that did not move, an exact nominal point), without `-Wfloat-equal` | the solvers above |

`RecordRing`'s tests are in Halite's suite (`HaliteTests_reduction "[ring]"`: a record field for field, a
slow reader, restart, and a reader on another thread against the writer at both plugins' sizes); each
plugin's feed tests test its feed.

The circuit stages take every component value from the caller (`ClassAComponents`,
`TriodeStageComponents`, `TransformerParams`, `LineAmpParams`): a plugin keeps its own voicing
(Umber's in its models' `standard…()` functions) and never forks the solver. The first two have
no values of their own: a field left out is NaN, `complete()` says whether all are set, and
`prepare()` asserts it.

## Shared memory between plugins

`common/link/SharedMemory` (`MyzelLink`, no JUCE, namespace `myzel::link`): maps a named, zero-filled segment that the
instances of a plugin share across processes, reserves pages before a slot is used (a full `/dev/shm` fails there and
not on an audio thread), and says whether the process that claimed a slot is still alive. The layout, the slots and
their rules are the plugin's own. Used by Calcite (`plugins/calcite/src/dsp/NOTES.md`) and Spinel
(`plugins/spinel/src/dsp/link/NOTES.md`).

## Theme: one kit, each plugin's colours

`ui/Theme.h` declares what the kit draws with; each plugin **defines** it in its `ui/Theme.cpp`
(one plugin per binary, so there is exactly one definition):

- `Theme::palette()`: the kit colours (`Palette`). One accent (`accentCore/accent/accentDeep`),
  reserved for things that are on. Caution (`caution`, `cautionDeep`) only for Bypass; it never
  means "on" and must differ from the accent (Cerulean: amber on ice blue; Umber: signal red on amber).
- `Theme::look()`: the panel finish (`PanelLook`): light falloff, grain, vignette, tick shadow
  (printed ink casts a shadow below, an engraved cut a dark edge above), hover ring strength,
  and the LED/label positions of tall keys (`keyLedY`, `keyLabelY`). `keyLookHeight` limits those
  to square keys of that height (base units, within 0.5 px; the editor scales by transform, so a
  key's height is the same at every scale), and every other square key keeps the kit's
  height-following layout; 0, the default, applies them to every square key (Umber, whose square
  keys are all 58 px). Cerulean and Mulberry set 48: their 58 × 48 keys only.
- `Theme::studio()`: the studio view's colours (`StudioPalette`, `ui/StudioTheme.h`).

Colours of a plugin's own displays stay in the plugin (`Theme::extras()`). Drawing code defines
no colour literals except neutral black/white shading alphas.

`metrics` holds what every plugin shares (header height, scale range, shadow direction, type
sizes, knob sweep, fade times); each plugin adds its base size and layout grid.

## Widgets

| File | Role |
|---|---|
| `Drawing` | cached layers, the 4-unit grid snap, legends, screws, recesses, grooves, shadows, grain, glow |
| `PanelArtwork` | the static front panel from a spec (knob scales, wells, grooves, legends) |
| `Knob` | rotary control: drag/fine/wheel/keys/typed entry (Alt, Ctrl or Cmd-click; a right-click too, or, where its Tip has a manual entry, a menu with **Type a value...** and **<Name> in the manual**, F1), re-bindable, accessibility; takes the mouse down to just above its printed title (`getHitBounds`: the title's centre less 8 px), so the title's row is the panel's; double-click and Delete return to the parameter's default, or to the view's reset value (`setResetValue`, asked at the gesture, as Slider's double-click return value: Mulberry's A and B, the machine's starting point); disabled, it answers no gesture and keeps its tip and manual entry (JUCE itself sends a disabled component the mouse) |
| `PressOwner` | which pointer holds a control or a handle (*One pointer at a time*, below): the knob, the studio's slider, the workbench's knobs and fields, the displays of every plugin that has draggable ones |
| `LampButton` | console key, a select key (LED bar) or a toggle key (round lamp); square, wide, compact; latching or momentary; Space or Return clicks it; takes the mouse on the key and 4 px around it (`getHitBounds`), not on the rest of its margin (shadow, focus ring) |
| `ValueBubble` | the value read-out while hovering or dragging (above large knobs, over a deck knob's printed value); one per panel, a child of the panel, and a knob converts its anchor into the bubble's parent, so knobs nested deeper (the decks' trays) place it right |
| `HeaderButton`, `PresetDisplay`, `HeaderBar` | the header rail (`HeaderConfig` per plugin) |
| `InlineDialog` | in-editor prompts (save, rename, delete) |
| `FocusReturn` | gives the keyboard focus back when a dialog or a view goes, in both kits |
| `HostKeys` | the keys an editor keeps from the host though nothing in it uses them: Delete and Backspace (a host deletes a track with them), and undo and redo in a text field with nothing left to undo |
| `KitLookAndFeel` | popup menus, tooltips (in sections, below), text fields |
| `Tip` | a tooltip in sections, its plain text and markup; `setTip`, `TipWindow` (below) |
| `TipManual` | F1 growing a Tip into its manual section: `TipCard` (the card in the Tip's look), `TipManual` (the behaviour), `TipManualHost` (*Tooltips*, *The grown Tip*) |
| `TipButton` | the kit's buttons' base (keys, header keys, the preset field, the padlock, studio toggles and rows): a right-click opens the Tip's manual entry where it has one and presses nothing |
| `ManualSectionView` | a manual section or table row as the help card's body, in either kit's look (*Manual*, *The section view*) |
| `LockBadge` | the mix lock's padlock after Mix: dim while off, lit while on; a click, Space or Return toggles the lock; takes clicks only in the hit area its placement gives it |
| `ToggleAccessibility` | what screen readers get from an on/off button (`LockBadge`, toggle keys): a toggle button, checked while on, with JUCE's stock value (On / Off), title and help |
| `ReductionStrip` | a panel's gain-reduction strip (Cerulean's and Mulberry's Duck): a slim LED window set into the panel (a key LED's rim and lens), lit from the top down in the plugin's colour by the value, scale and cut-off of the studio meter's reduction bar (`StudioMeters::reductionDbForGain`, 0–24 dB, `minimumShownDb`); dimmed to 40 % and unlit while inactive. The owner calls `tick (active)` from the frame clock; it repaints its own bounds only when the lit length moves a device pixel (at the scale last painted) or the state changes. No mouse, focus or accessibility of its own. `getPaintCount` lets self-tests count real paints |

**One pointer at a time** (`PressOwner`): on a touch screen the first pointer down owns the press. Any other does
nothing until it lets go: no press, drag, menu or double tap. A release can get lost, when the window goes away
under the pointer; the press then holds nothing back. The same pointer pressing again, or another once the first
is up, ends the old gesture and starts its own.

**Keys have a role** (`LampButton::Role`, a constructor argument; *select* by default):

- **Select**, a key that picks one of a set (algorithm, machine, circuit) or runs an action
  (TAP; Mulberry's CLEAR, bound to a momentary parameter whose press acts once): the thin LED bar, horizontal above the label on `square`, vertical left of it on `wide`
  and `compact`.
- **Toggle**, a key bound to an on/off parameter or UI bool (Sync, Freeze, Hold, Duck, Wet,
  Trails, Slam, Weight, …), momentary-capable ones included: a round lamp of 9 px (8 px on keys
  under 36 px high) centred where the bar would be: above the label on `square`, left of it on
  `wide` and `compact`. In the height-following layout a square toggle's label starts 3 px below
  the lamp's rim (5 px between lamp and caps on the 28 px deck keys); short select keys place
  theirs the same way, so a row of mixed short keys (Mulberry's SYNC, TAP, HOLD) keeps one line.
  Off, a dark lens (`lensOff`) with its rim (`lensOffRim`) and a faint reflection;
  on, `accent` with an `accentCore` centre and a glow on the face, fading with the LED level
  (80 ms) and dimmed to 28 % like the bar. Only the lamp shows the state: the key face is the
  same raised cap as a select key's, on or off. Screen readers get a toggle button that reports its state and JUCE's value, On or Off
  (`ToggleAccessibility`; press and toggle both click, so a momentary key still toggles). Space
  switches it, as Return does.

The key face is one cached layer; the lamp and the label are drawn per frame, and the lamp fades.

The header is the same in every plugin, and the editor shows one header over both views: name
and version, preset browser (SAVE appears in the field with unsaved changes), Bypass, A/B,
undo/redo, PANEL | STUDIO (plugins with two views) and ⚙. The ⚙ menu holds the plugin's own
settings (`HeaderConfig::addSettings`, item IDs from `firstPluginItemId`: JUCE runs an item's
action only if it has an ID), the mix lock, on the send effects a **Start Wet** submenu after it
(`HeaderConfig::startWet`; *Start Wet* below) and the window size. `HeaderConfig` also carries the
mix lock's texts (menu label, the padlock's tooltip while off and while on).
`HeaderBar::settingsMenu()` builds the menu and `performSettingsItem()` runs an item, so the
self-test reaches both without opening it.

## Tooltips

A tooltip is a `Tip` (`ui/Tip.h`), drawn by `KitLookAndFeel` in sections, top to bottom:

- **Title** (the control's name; Inter SemiBold 13, `headerLegend`; it wraps rather than run into
  the tag) and, right of it on the same baseline, the **tag**: the section and kind, the mode or the state ("Electronic machine", "Dual
  mode", "On"). SemiBold 9.5, capitals, tracked, `headerLegendDim`, with an optional 12 px icon
  (`chip`, `reel`). A tag of `State::button` follows the component's toggle state when shown.
- **Description**: what the control does to the sound. Medium 12.5, `headerLegend`, lines balanced
  up to 280 px, exactly the plain bubble's paragraph.
- **Context**: the section's or kind's shared explanation. 11.5, `headerLegendDim`, wrapped at the
  widest width that leaves no word alone on its last line.
- **Gesture row**: 12 px stroke icons (1.3 px, round caps) with short labels, 11, `headerLegendDim`:
  drag (↕), Shift as a keycap for fine, double-click resets (a dot in a dashed ring), catches at
  (a detent cross), "… under Advanced" (≡), type a value (an I-beam). Wraps at the width.
- **Good for**: keycap tags after "Good for", written lower case as in a sentence ("clean guitar");
  a keycap starts with a capital.
- **Choices**: name (SemiBold 11.5, `headerLegend`) and meaning (`headerLegendDim`) in two columns,
  4 px between rows. Keycaps sit on whole pixels.
- **Manual** (#75): where the plugin's map has the Tip's control (`Tip::manual`, its ID in `ManualMap.tsv`), a
  last line: a 12 px open book (`headerLegendDim`), "Manual:" (11, `headerLegendDim`) and the section's heading
  (SemiBold 11, `headerLegend`), or the top-level section a table row sits in ("Controls"), and an F1 keycap at
  the right. A heading too long for the line ends in an ellipsis before the keycap gives way. A Tip whose ID the
  map lacks, or whose entry the manual lacks, shows no line (`Tip::manualSection` is empty).

Every section but the description is optional. Each one after the description sits under a
hairline (white at 11 %, inset to the text, 6 px either side); an empty section leaves its
hairline out. The bubble is as wide as its widest section, at most 280 px of text (a wrapping
section counts at its balanced width); fill, edge, 5 px corner and placement are the plain
bubble's, and the editor's 0.9 s delay stays. One layout gives the bounds and the drawing (the
last one is kept). Icons are paths drawn in the kit; colours come from the palette, with white
alphas for the hairlines and keycap edges.

**Accessibility: `getTooltip()` stays plain sentences.** JUCE's Slider, Label and ComboBox
handlers and `ToggleAccessibility` return it as the accessible help, the Slider copies it to its
value box, and the self-tests read it. `setTip (component, tip)` sets the tooltip to
`toPlainText()` and stores `toMarkup()` (a `[tip]` line, then a `key: value` line per field, line
breaks, tabs and backslashes escaped) in a component property; `TipWindow`, the tooltip window of `PluginEditor` and Inkcap's face, shows the
stored markup while it is still the one the tooltip was made from, else the plain tooltip (only
an on/off tag is filled in on each look; nothing is parsed). A plain
string is a description-only tip: nothing is stored and it draws as one paragraph, as before.
The plain text, in order: the tag as a sentence ("Dual mode.", a state left out since a toggle
reports it), description, context, the gestures as one sentence ("Drag, Shift-drag for fine,
double-click to reset."), "Good for a, b and c.", the choices ("L/R: Everything."), and "Manual:
<section>." where the Manual line shows (the ID rides in the markup's `manual:` line). Labels and
meanings keep their case as written, since they name controls. The title is left out: it is the
control's accessible name.

**Composing tips.** A plugin's `Texts.h` gives one tip per control for both views; a view adds
the gestures it offers (the panel's drag and detents, the studio's typing, "under Advanced" on a
key whose settings are in the deck). Tips that change with a meaning are set again where the
view relabels (machine, mode, Hold Mode); an on/off tag needs nothing (`State::button`). The
shared keys are tips too: the header's (A, B, copy, Save and the view switch with context; preset
arrows and undo/redo stay one line), the preset field, the padlock, the studio meters.
`HeaderConfig`'s tooltips, `LockBadge::setTooltips` and `StudioMeters` take a `Tip`, which a plain
string converts to. A plugin's tips name their manual entries (`withManual`, the control's parameter ID or its own
name), so one ID serves both views; the kit's header keys name `ab` (A, B, copy), `save`, `view` and the preset
field `preset`. The preset arrows, undo and redo stay one-line tips with no entry.

### The grown Tip

F1 grows a Tip into its manual section (#65, #75), in the family editors (`PluginEditor`, both views the same) and
Inkcap's face: `ui/TipManual` around the shared `ManualCard`, `cardPlacement` and `ManualHelp` (*Manual*, *The
card*).

- **What opens it:** F1 on the control under the pointer (the one the tooltip window would show the tip of, before
  or after its delay), else the one in keyboard focus, where its Tip has a map entry (`TipManual::hasEntry`); the
  editor's `keyPressed` hands F1 and Escape to `TipManual::keyPressed`, and `ManualHelp`'s key listener on the window
  takes F1 with nothing in focus. Either way the topic is read from the control's tip as F1 arrives
  (`ManualHelp::onOpening`). The right-click entry **<Name> in the manual** with F1 beside it
  (`TipManual::addMenuItem`, the menu parented into the editor by `menuOptionsFor`, as the header's): on a knob or a
  studio row after **Type a value...** (their right-click typed a value directly before; without an entry it still
  does), alone on a key, the header's keys, the preset field and the padlock (`TipButton`: the right-click then
  presses nothing), and alone on a display with a tip (the tail display and graph, the meters, the echo map, the VU
  meter), which then edits, resets or switches nothing. Only the right button counts: on macOS a Ctrl-click is a
  popup click too, and keeps typing a value. A key whose right-click already does something (Inkcap's undo and
  a/b) keeps it; F1 still works there. Only F1 is bound. The family plugins do not ask the host for keys
  (`KEYBOARD_FOCUS`, *Build*), so on macOS, and in any host that keeps F1, F1 may never arrive: there the right-click
  entry is the way in.
- **What it shows:** `TipCard`, the Tip's own sections as the bubble draws them (`TipSections`; the Manual line
  aside) over a hairline, **From the manual** and the section's heading, the section in `ManualLook::family`, and a
  footer with **See also** and **Full manual ↗** (F1). The Tip's sections take the card's whole width (less the ×
  on the title's row), so their hairlines meet the card's. The tag's row carries the control's current value, as
  #65 settled: after the Tip's own tag where it has one ("DUCK · −40.0 dB"; the tag dim in its capitals, a middle
  dot, the value in `headerLegend`), else alone; a toggle's value is its On or Off, in the tag's capitals; a select
  key's value is its name, so a section with a row per choice marks it (Umber's circuits, Mulberry's modes). A row
  too narrow elides the Tip's own tag first, then the title wraps. The value and the header follow the control while
  the card is open: the frame clock reads the value and the tip again (`TipManual::frame`), and the card is laid
  out and placed again when its header changes height (automation relabelling Param A).
- **When the window is low:** the card has three levels, `ManualCard`'s. Where the window holds the whole Tip and a
  line and a half of section, all of it shows. Where it does not, the Tip's body (description, context, gestures,
  good-for, choices) is left out and only its title row stays, over the section. Where even that does not fit, the
  section goes too and the card is compact: the title row and the footer.
- **Size and place:** 340 px wide (`tipCardWidth`), or the window's width less 32 px; at most 60 % of the window
  tall, then the section scrolls. Placed in the editor's scaled layer in base units, so the card scales with the
  window and its place is the same at every scale: right of the control, else left, else above or below
  (`Axis::horizontal`), inside the window less 16 px, never over the control (`mayCover` unset).
- **Closing:** Escape, the ×, a press anywhere else in the editor (which still reaches its control: a drag turns the
  knob), a switch of view. The pointer leaving does not close it.
- **Following the pointer:** while the card is open, the pointer resting on another control with a tip for the Tip's
  delay (0.9 s) moves the card there: regrown for that control (its tag, its section from the top, its See also),
  placed beside it by the same rules, the keyboard kept in the card if it was there. A control whose tip has no
  entry closes the card instead, and its own tip shows after it. Passing over controls on the way to the card moves
  nothing; the pointer on the card or on bare panel keeps it where it is (`ManualHelp`'s follow delay,
  `setFollowDelay`). From the keyboard the card takes the focus and gives it back. F1 again, or Full manual ↗, opens the section online (`PluginManual::url`, the installed release's).
  While it is open the tooltip window shows no other tip (`TipWindow::shows`); the card's own links keep theirs.
- **The look** (`tipCardLook (palette)`): the bubble's fill made opaque (the card holds a section to read), its edge
  at 80 %, corner 5, padding 11 × 9; title SemiBold 13 over the section's headings (SemiBold 12); "From the manual"
  and "See also" Medium 11 in the section's dim ink; links Medium 11.5 in `accent`; the F1 keycap the Tip's (white
  28 % edge, Medium 9.5); `focusOnDark` for the focus ring. Every pair is in the card's and the section's
  `contrastPairs()`, which the self-tests check on each plugin's palette (the family has no light theme).
- **Tests:** `testing/TipManualChecks.h`, `checkTipManual` (run by `runEditorChecks` on both views, the panel's deck
  open too where it has one, and by Inkcap's self-test on its face): every tip in sections names an entry the map
  and the manual hold and ends its plain text in its Manual line; the bubble draws it; F1 by pointer (the window's
  real mouse events) and by focus; no other tip over the card; the pointer leaving keeps it; resting on another
  mapped control moving the card there (off it, inside the window), a shorter pass leaving it, resting on a control
  without an entry closing it (the follow delay ended at once, `finishFollow`); F1 again and Full
  manual ↗ (recorded through `openUrl`); Escape, the × and a click beside it; a press on another control closing it
  and dragging that control; a switch of view closing it; F1 and Escape through the window's key listener with the
  tip read as F1 arrives; the header holding the Tip's sections (taller than a title for a tip with gestures); the
  tag against the value the control shows (its screen reader value, or a toggle's state), and following it while
  open; the header following the tip while open; the right-click entry, a knob's menu instead of its text field, a
  key's right-click pressing nothing, and without an entry a knob's right-click still typing and a key's still
  pressing it; every shown control's card inside the window at its width and off its control, at 75 % and
  100 %; the title over the headings; contrast. Each snapshot tool renders grown Tips (`openGrownTip`) at 100 % and
  75 % in each view, and a sheet of tips with their Manual line.

## Two views

`PluginEditor` hosts one `EditorView` at a time and scales it (75–200 %, fixed aspect ratio).
It owns the `EditorController` (presets, A/B, undo, parameter access, the stored view), which
outlives the views; the plugin passes a factory that builds the panel or the studio view, and
its `HeaderConfig`. The editor also owns what both views show the same way, in one scaled
layer over the view:

- the `HeaderBar` over the view's top strip (the view still paints the header's shadow);
- the `LockBadge`, the mix lock's padlock, centred where the view's `getMixLockAnchor()` says
  and inked for the view (on the panel `legendDim` at 55 % while off and `legend` while on, the
  focus ring in `focus`; in the studio `textDim`, `text` and `accent`). It is always shown in a
  plugin with lockable parameters. A click, Space, Return or a screen reader's toggle flips the
  lock, as the ⚙ entry does, and both follow `PresetManager::onChange`. It is a toggle button for
  screen readers ("Mix lock", checked while on, value On / Off), takes keyboard focus right after
  the view's Mix control (a ring only when focus came from the keyboard), shows the hand cursor
  and a faint disc while hovered, and its tooltip says the state and what a click does. The
  glyph is 9 × 11. The view's `getMixLockPlacement()` gives the glyph's centre, a 24 × 24 hit
  area (`LockBadge::hitSize`, the kit's minimum target, WCAG 2.5.8) that no control of the view
  takes and that need not be centred on the glyph, and the Mix control. On the panels the hit
  area starts 8 px left of the glyph's centre and hangs from where the Mix knob stops taking the
  mouse (above its legend) towards the key under Mix, which takes the mouse only 4 px around its
  face; in the studio views it is the empty stretch of Mix's name line (a row takes no mouse
  between its name and its value) and the 12 px gap above the row. Mix's text field opens clear
  of it in both. The editor's focus traversers (keyboard, and screen readers, the editor being a
  focus container) are JUCE's order with the padlock moved to just after Mix;
- the `InlineDialog`, on top of everything;
- the `TipManual`, F1's grown Tip (*Tooltips*, *The grown Tip*): its card in the scaled layer, closed when the
  view switches;
- the frame clock: one `VBlankAttachment` that clamps the frame time (at most 0.1 s), calls the
  view's `animateFrame (dt)` and refreshes the header every 6 frames;
- `PresetManager::onChange` (header and padlock) and the session listener: a session restored
  by the host refreshes the header, calls the view's `sessionRestored()` and then follows the
  session's view. Restored on another thread, it touches no component there: the editor follows on
  the message thread, as the workbench's shell does (issue #93; *Restoring on any thread*).

A view keeps only its own controls and per-frame work; it calls `refreshHeader` when it changes
something the header shows. Switching is immediate (the header is not part of the view it
replaces), never resizes the window, and the header keys keep their places. The session stores
its view (`uistate::view`); a new session opens in the view chosen last (`ViewMode`,
`<plugin>.settings`).

The studio view is built from `StudioControls` (`StudioSlider` rows with typed entry, taking
the mouse everywhere but the empty stretch of the name line, `getNameLineGap`, resetting as
`Knob` does and as deaf when disabled, `setResetValue` included, with the tick under the bar at the reset value; `setDimmed`
greys the whole row, `setValueDimmed` only its value, at the same alpha (Mulberry's Circuit on By
machine: a value the plugin picked); `setAccessibleValueText` gives screen readers a value other
than the printed one ("Valve (by machine)"); both off by default; `StudioToggle`
chips/switches/blocks/segments; `SelectorRow` lists), `StudioMeters` (level bars
plus an optional gain-reduction bar, configured per plugin; `reductionDbForGain` and
`minimumShownDb` are the bar's conversion and cut-off, which the panels' `ReductionStrip` shares; a level that is
not finite counts as none and one past +40 dBFS (`highestDb`) as that, so no bad sample stands in it for good) and `studio::drawCard`. Card layout
is the plugin's; the grid (12 px gutters, selector column left, output column right) is shared.

## Workbench

The tools lane's face: a flat, software-style display that is the whole window,
freely resizable, in a dark and a light theme, with the Navy canvas and the **lane palette** every tool shares
(*Lane palette* below): no tool brings a colour of its own. The kit lives in `ui/workbench/` (`myzel::workbench`, target `MyzelWorkbench`), built in
Halite and moved here when the second tool needed it (Galena M2, step 1, 2026-12-10), pixel for pixel:
`tools/ui_diff.py halite` showed no difference. Halite, Calcite, Galena, Agate, Basalt and Spinel use it. A workbench plugin keeps its editor (layout, reflow, frame clock, menus), its displays,
its toolbar and meters, its help texts and its UI state; it does not use `PluginEditor`, the panel
widgets or the studio view.

### What a plugin supplies

- **`brand()`** (`Theme.h`): declared in the kit, defined once per binary in the plugin's UI sources (as
  `Theme::palette()`): its name (the header's wordmark, the settings file) and its version, **never a
  colour**. Every token, the accents and the categorical set included, is the kit's (*Lane palette*). A folder of two plugins whose tests link both into one binary (Calcite's Tap and
  Switch) defines one `brand()`, in a source both plugins' targets list: one name, one accent, one theme;
  each editor keeps its window size under its own name (`userSettings::windowSize ("switch")`).
- **A `Controller`** (`Controller.h`, on `EditorController`): `help (id)`, every control's name and sentence
  by parameter ID or by a name; the kit's own texts cover the header (`preset`, `presetPrev`, `presetNext`,
  `ab`, `undo`, `redo`, `latency`, `settings`), and a plugin falls back to them for what it does not say
  itself (Halite says all of them); `step (id)`, one wheel notch or arrow key in travel (default a fortieth);
  `modeSummary()`, the status line's right side (default none); `undo()`, `redo()`, `canUndo()` and `canRedo()`,
  which the header's buttons run and read (default the history's; a plugin holding an edit the history records
  only when it ends closes it in the first two and counts it in the others, and its keys call the same two). The
  kit's half: parameter access, every edit a host gesture and an undo step, a drag or a wheel burst one gesture,
  the status line's help and short messages (`flash`, 3 s), and `notifyUiChanged` for anything every part may
  show.
- **The editor** derives from `EditorShell` (below), implements `HelpHost` (a control finds it among its
  parents and reports hover and focus) and passes the Header its bypass parameter ID and, where it has one, a
  latency read-out (`setLatencyText`, any time; without it the header shows none).
- **Its contrast pairs**: the self-test computes the WCAG ratio of every pairing the editor draws. The lane
  palette's pairings over the Navy grounds are the kit's (`theme::contrastPairs`); the plugin lists only pairings
  of its own beyond them (Halite's dimmed chip, its solos on their well; Galena and Calcite have none) and hands
  them to `checkContrast` (`testing/WorkbenchSelfTest.h`), which checks both lists in both themes and the
  palette's rules.

### Editor shell

`EditorShell` is what every workbench editor is besides its parts (#59; Halite, Galena, Calcite's Tap and
Switch). The editor gives it a `Window` (limits, the size with none stored, ⚙'s sizes, an editor name where one
brand has two, whether ⚙ offers Help, whether F1 grows the help into the manual card, and ⚙'s Manual ↗ with its
anchor) and calls `restoreWindowSize()` last in its constructor and `closing()` first in its destructor (the focus
leaves while every part that reports help still exists). The shell keeps:

- **the look and the theme**: the `WorkbenchLook` as a base member, so it outlives every part; the user's theme
  applied before the parts are built, every open editor of the plugin restyled on a change, System following the
  desktop; `followThemeFile` polls the settings file for editors of one brand in two binaries (Calcite);
- **the window**: free resizing from the minimum, the stored size, saved 600 ms after a resize settles
  (`setWindowSize` saves at once). An editor whose content grows it sideways (Calcite Switch's reference
  slots) returns the width it adds from `extraWidth (baseWidth)` and calls `extraWidthChanged()` when that
  changes: the limits take it in, the window keeps its base width, and the stored size and ⚙'s sizes are
  base sizes (0 for every other editor, so nothing changes for them);
- **⚙**: Theme, Window size (ticked at the window's size), Help, and Manual ↗ where the editor has no card
  (Calcite Tap: the manual online at `Window::manualAnchor`); ids `themeItem` 200, `sizeItem` 300, `helpItem` 400,
  `manualItem` 401; sections above Theme from `addSettingsSections` (Halite's Latency);
- **the help** (`HelpHost`): every control's hover and focus reach the shell's `showHelp` / `hideHelp`, which
  follow them for the manual card and hand them on to the editor's `helpShown` / `helpHidden` (Halite's status
  line, Galena's help card, Switch's line); `hasManual (help)` and `openManual (source, help, fromKeyboard)` are
  what a status line or a menu item calls; *The manual card* below; `addMenuItems (menu, source, help)` gives the
  editor's own items for a control's right-click menu, after a separator below the kit's (knobs and fields, every
  `HelpedButton`; each item acts through its own action). None by default, so no other editor's menus change.
  Agate's *Add modulation* is the one user;
- **the keys**: F1 (the card), Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z and Ctrl/Cmd+Y run `history()`'s `undo()` and `redo()` (the
  controller's, never its undo manager directly; none leaves the keys to the host), Escape closes the card, else
  runs `dismiss()`;
- **menus** (`showMenu`: async, the choice dropped once the editor is gone, `menuOpening` first; an open one closes with
  the editor; every menu, the parts' own too, opens through `openMenu`, since JUCE's `showMenuAsync` alone draws it in
  JUCE's own look) and **the
  session**: `followSession (state)` with the processor's state tree itself (a redirect reaches only that
  object's listeners), then `sessionRestored()` on the message thread, also for a restore off it;
- **the frame clock's step** (`frameStep`: a sixtieth at the first vblank, never above 0.1 s).

`PresetMenus` gives an editor with presets the kit Header's preset, A/B and ⚙ menus: the list by category
(a factory preset without one under Factory), Save, Save as, Rename and Delete in the editor's `Dialog`, and
A/B's copy. With a status line, saves and copies flash there; without one, only a failed save says so, in a
dialog. The plugin brings the Save as sentence.

The shared checks of the shell are `testing/WorkbenchSelfTest.h` (`checkShell<Editor>`), which each workbench
self-test runs.

### Files

| File | Role |
|---|---|
| `Theme` | the Navy tokens and the lane palette (accent, second accent, categorical set), `brand()`, the lane's contrast pairs, themes (Dark, Light, System), `contrast`, the fonts and type sizes; defines the family kit's `Theme::palette()`, `look()` and `studio()` from the tokens, for what a workbench plugin links (`EditorController`) and never shows |
| `Help.h` | `HelpText` (a name and one sentence), `HelpHost` |
| `Controller` | parameter access, gestures and undo steps, the status line's help and messages, the plugin's hooks (above) |
| `Widgets` | `openMenu`, `ValueControl`, `RingKnob`, `ValueField`, `Segmented`, `ToolButton`, `MenuButton`, `FilledButton`, `Switch`, `SoloButton`, `BandPill`, icons |
| `Bindings` | a parameter as a knob's or field's value (`ParameterBinding`, the ID may follow a mode), and an Auto-or-release pair as one control (`SpeedBinding`) |
| `Header` | the wordmark, the preset field, A/B, undo, redo, the latency read-out, Bypass, ⚙ |
| `EditorShell`, `PresetMenus` | the editor's shell and the Header's preset and A/B menus (above) |
| `StatusLine`, `Dialog` | the help line; the in-editor card |
| `WorkbenchLook` | popup menus, text fields, the corner resizer |
| `UserSettings` | theme and window size in the plugin's settings file |
| `ManualLook` | `manualLook (tokens)`: the section view's look on the help card (*Manual*, *The section view*) |
| `DrawCache`, `Raster.h` | cached chips and dashed lines, the opaque images (`opaque`); column drawing into image pixels |
| `assets/fonts` | Inter 4.1 and JetBrains Mono Medium 2.304 (`MyzelWorkbenchAssets`); JetBrains Mono Regular is the shared kit's (`ui/assets/fonts`, *Build*) |

### Tokens

Drawing code takes every colour from `theme::current()`. Every value is the kit's, the same in every tool.

| Token | Dark | Light | Used for |
|---|---|---|---|
| background | #0e121b | #f3f4f8 | the main view, the toolbar |
| surface | #131927 | #fafbfd | header, control bar, dialog card |
| raised | #1b2234 | #ffffff | fields, the preset field, menus, buttons, knob discs, unselected pills |
| line | #283047 | #d8dce6 | borders, knob tracks, dividers between parts |
| lineSoft | #1a2030 | #e8ebf2 | dividers inside a part |
| canvas | #0b0f17 | #eef0f5 | plots, status line |
| panel | #111623 | #f7f8fb | meters, sidebars |
| text | #e8eaf0 | #141a2b | names, values, the knob's notch |
| secondary | #99a1b4 | #525a6f | labels, axis read-outs, unselected segments |
| faint | #586078 | #a2a9ba | inactive only: disabled buttons, a dimmed value arc, a segment that does nothing now; never the label of a control that can still be edited |
| signal / signalCore | #5c6684 / #8f97ad | #7d87a3 / #4f5872 | a waveform's peak / its RMS core |
| signalFill / signalLine | #1a2132 / #8f97ad | #e3e7f0 / #4f5872 | a spectrum's fill / its line |
| accentFill / accentText | #f0b44c / #f0b44c | #f2b44a / #8f5600 | the lane's accent, amber: areas (a removed part, chips, the filled button) / ink (lines, arcs, handles, dots, accent text) |
| secondFill / secondText | #c06a2e / #de8240 | #d9783c / #7a3212 | the second accent, burnt orange: a tool's second band or stage (Halite's Harsh) |
| removedEdge | transparent | #8f5600 | the accent fill's outer pixel where the fill alone reads too faint; the header cube's outline |
| selectedTint | #2a2418 | #fdf3e1 | a wash of the accent: a selected pill or row, a latched button |
| categories[0–5] | see *Lane palette* | see *Lane palette* | what names things: groups, zones, bands, tracks |
| focus | the accent's ink | the accent's ink | keyboard focus rings |
| caution | #ff7a6e | #b3261e | Bypass engaged only (text and border; its tint is 14 % of it over surface); never an accent |
| track / trackActive | #0b0f17 / #242c42 | #e6e9f0 / #ffffff | segment wells, tab wells, a switch off / the chosen segment, an "on" tool button (`track` in Light) |
| hover | #1f2639 | #eceff5 | pressed buttons, highlighted menu items, a hovered row |
| grid / zeroLine | #161c2a / #343d57 | #e5e8ef / #c2c8d6 | display grids / the 0 dB line, a hovered knob track, the knob disc's rim, a hovered button's border |
| onAccent | #0e121b | #141a2b | navy text on every accent fill |
| meterPeak / meterRms | #3a4462 / #8f97ad | #c9cfdd / #6b7491 | the meters' peak and RMS bars |
| overlay | black 60 % | #141a2b 30 % | behind a dialog |

**The accent in Light is split**: a bright fill reads under 3:1 on the paper, so the
fill is only for areas, which carry navy text or a `removedEdge`, and every mark (a line, an arc, a handle,
a dot, accent text, focus) takes the dark ink. In Dark the two may be one colour. **Flat:** no gradients,
bevels or shadows except the dialog's card; corners 6 px on buttons, the preset field and segment wells,
4 px on a chosen segment, 5 px on fields; pills and value chips fully round.

### Lane palette

**One palette for the whole tools lane** (issue #71, 2026-12-15): every tool, present and future (Halite, Galena,
Calcite, Basalt, Agate and the next), draws only with the kit's tokens. **No tool has an identity colour**, the
header's cube included, and no tool chooses an accent; the name tells the tools apart. The palette started from
Halite's (its amber and Harsh, Halite's *Settled* 172) and is defined once, in `Theme.cpp`; a new colour is a change
to the kit and this section, for every tool, never a plugin's own.

- **The accent, amber**, keeps one meaning in every tool: **what the tool acts on** (the removed part, the
  threshold, the reduction, the Ceiling), plus selection and focus.
- **The second accent, burnt orange**, is the accent deeper: a tool's second band or stage (Halite's Harsh),
  never a third meaning.
- **Caution, coral**, only for Bypass engaged; never an accent.
- **The categorical set "Stepped"**, six colours (`Tokens::categories`, `category (index)`), for **what names
  things**: groups, zones, bands, tracks. Hues stay clear of the accent, the second accent and caution; lightness
  alternates so neighbours differ in brightness as well as hue. Dark uses one colour for fill and ink; Light splits
  each like the accent, the fill for areas (carrying navy text, `onAccent`), the ink for lines, handles and text.

| # | Name | Dark (fill and ink) | Light fill | Light ink | Dark on canvas | Light ink on canvas | Navy on fill |
|---|---|---|---|---|---|---|---|
| 0 | sky | #98dbff | #98dbff | #00729b | 12.7:1 | 4.75:1 | 11.5:1 |
| 1 | violet | #9576dc | #9576dc | #532796 | 5.39:1 | 8.78:1 | 4.87:1 |
| 2 | mint | #70ddb1 | #70ddb1 | #047554 | 11.6:1 | 5.01:1 | 10.4:1 |
| 3 | blue | #6fa7ee | #6fa7ee | #0053a4 | 7.71:1 | 6.64:1 | 6.96:1 |
| 4 | rose | #f594c3 | #f594c3 | #a42c71 | 9.05:1 | 5.80:1 | 8.17:1 |
| 5 | lime | #cef682 | #cef682 | #557200 | 15.6:1 | 4.86:1 | 14.1:1 |

Closest pair (OKLab ΔE ×100): 9.5 or more in normal vision, 3.5–5.1 under protan, deutan and tritan simulation.
Chosen by the user from three sets on a mock canvas (https://claude.ai/artifact/YLZpuJ6vA59rtfb54VpSjJ; A "Even"
and C "Four" not chosen).

Rules that go with it:

- **A colour is never the only cue**: every coloured group, zone or band also carries its name or number. No six
  hues beside the reserved ones stay apart under every colour-vision deficiency.
- **Categorical colours name, they never act**: the selection, the threshold and what is removed stay the
  accent; a selected group gets an accent outline, never a categorical colour.
- **Order is the table's**; a seventh item cycles back to the first (`category (6)` is `category (0)`).
- **Known weak spot:** Light's lime ink sits near the accent's ink under deuteranopia; with the first rule, the
  name beside it tells them apart.
- **Checked by the kit:** `theme::contrastPairs` holds every pairing of the palette over the Navy grounds (text
  4.5:1, marks 3:1; each categorical ink on background, surface, canvas and panel as text, on raised as a mark,
  navy on each fill), and `checkContrast` also checks the rules above it can (amber, its Light split, caution and
  the second accent apart from it, the six apart from the reserved colours, the cycle).

### Type

Inter (Regular, Medium, SemiBold, 4.1) for labels, JetBrains Mono (Regular, Medium, 2.304) for values
(`Fonts`, a `SharedResourcePointer`). Sizes are logical px (`type::`): JUCE multiplies them by the host's
display scale, and resizing the window never does. Wordmark 14 SemiBold; preset 12.5; buttons 11.5;
tabs, segments, fields, status 11; labels and legend 10.5; part titles 10 in tracked capitals; axes 9.5
mono; meters 8; knob values 13 / 11 mono (11.5 / 10 on compact knobs); totals 17 mono. Read-outs spell a minus as U+2212 (`withMinus`).

### Controls and interaction rules

| Control | Looks | Mouse | Keyboard |
|---|---|---|---|
| **Disc knob** (`RingKnob`) | a 2 px 270° track in `line` (`zeroLine` under the pointer), the value arc over it in the control's ink (`accent`, the accent's ink by default), from the start or, on a bipolar knob, from its origin either way (`setArcOrigin`: Galena's Output fills from 0 dB at the top); inside, a disc in `raised` with a 1 px `zeroLine` rim (the ink while dragged) and a 2 px notch in `text` from 30 % of its radius to its edge; under the disc the read-out in mono (the large knob short, in the ink; the small ones with their unit where it fits, in `text`), the label under that. Ring 76 / 56 px (compact 60 / 46), the knob 100 / 80 px tall (81 / 67); typed entry opens over the read-out. The focus ring is open at the bottom like the track: a 1.5 px `focus` arc over the track's 270°, midway between the track and the disc, ending above the read-out at every size. Outside the track it would leave the knob's box at the top and be cut off there; a full circle crossed the read-out (Galena's Settled 98, Halite's 170) | drag up or right (240 px is the whole travel; Shift a fifth); wheel one step a notch (Shift a fifth); **double-click resets**; Alt, Ctrl or Cmd-click types a value; right-click: Type a value…, Reset to default | arrows step (Shift a fifth), Page Up / Down ten steps, Home / End the ends, Delete or Backspace the default, Return or a digit opens typed entry |
| **Typed field** (`ValueField`) | label left, the value right-aligned in a raised box (5 px corners); dimmed, the value turns `secondary` | as the knob, but **double-click opens typed entry** | as the knob |
| **Segmented** (`Segmented`) | a `track` well, no outline, the chosen segment in `trackActive` (4 px corners inside 2 px of well), its text `text`, the rest `secondary`; a segment that does nothing now is faint, and if chosen its text is secondary | click; a right-click opens its menu where it has one (A/B) and chooses nothing | Left / Right move the choice; each segment is a button for Tab; Space / Return choose the focused one |
| **Tool button** (`ToolButton`) | bordered and `raised`, icon or word; "on" in `trackActive` (`track` in Light); a latched one on: the accent's border and ink on `selectedTint`, and its own icon; Bypass engaged in caution | click | Space / Return |
| **Menu button** (`MenuButton`) | bordered and `raised`, text and a caret; accented, its text in the accent's ink | click opens the menu | Space / Return |
| **Filled button** (`FilledButton`) | the bar's only accent fill; while it works, its text over a progress fill: `onAccent` over the part done, `text` over the part still to come (the fill at 45 %) | click | Space / Return |
| **Switch** (`Switch`) | 18 × 10; off: a `track` well with a `line` rim and a `secondary` knob; on: the ink with a `surface` knob | click toggles | Space / Return |
| **Band pill**, **solo** (`BandPill`, `SoloButton`) | Halite's (its `src/ui/DESIGN.md`, *Controls*) | click selects the band; the solo toggles | Space / Return |

- **Space and Return** click every kit button (`HelpedButton`: the table's buttons, the segments, a plugin's own),
  as they do the family's keys, once per press: a held key's repeats change nothing (a menu the click opens takes
  the key's release, so the button also polls the key until it is up). A text field in focus keeps its Space:
  keys reach a button only while it has the focus. No editor binds Space for itself: it is the host's transport
  (Calcite's Settled 40).
- **Steps:** the plugin's `Controller::step` per parameter (Halite: a round step in the unit), the rest a
  fortieth of the travel.
- **Gestures and undo:** a drag is one host gesture and one undo step from mouse-down to mouse-up, and
  starts only after 3 px (a click is no edit). A burst of wheel or arrow steps is one gesture and one undo
  step until 400 ms pass without one; any other edit inside it (Home, End, Delete, typed entry, a click, the
  accessibility interface) closes the burst first. A control closed mid-drag ends the drag's gesture. A second
  finger does nothing, its double tap neither, until the first lets go (`PressOwner`). Typed
  entry, a reset, a segment, a switch: one step each. UI state is never an undo step.
- **Speed** (`SpeedBinding`): an Auto switch and a fixed release as one control; the first eighth of the
  travel is Auto, the rest the release on its own scale. Turning up from Auto with the wheel or keys goes to
  the release as it was left; a drag runs through from the shortest. Typed `auto` or a time.
- **Dimmed, still editable** (`setDimmed`): a control that does nothing in the current mode is drawn
  quieter and stays editable; its label stays `secondary`.
- **Focus rings** (`focus`, 1.5 px) show only for keyboard focus: a click on a control never takes it. The ring lies 2 px outside
  the control where its component has the room, else along its edge (`draw::focusRing`); on an accent fill it lies inside,
  in `onAccent` (`draw::focusRingOnFill`). A dialog or view that closes gives the focus back to where it was, else to
  the editor (`FocusReturn`): JUCE would hand it to the first control beside it. The editor itself wants the focus, in both
  kits, and draws no ring: with no control in focus a host's wrapper would get the keys, and undo and F1 would do
  nothing. Tab goes on from it to its first control (`tabIntoEditor`). On macOS and
  Windows a click on a workbench editor's background leaves the host its keys; on Linux the window has them after any click. Every control
  carries its help as its accessible description; knobs and fields are sliders with a value interface.

### Header, status line, dialog, settings

- **Header** (`Header`; its height is the editor's, Halite's 44 px, 40 compact): the cube filled with `accentFill`, its inner edges cut in
  `background` and its outline in `removedEdge`, the name SemiBold, the version in mono (hidden under
  900 px); 92 px for the cube and the name, more for a name longer than Halite's. The preset field (raised, 28 px) is centred on the window where it fits, otherwise between the
  wordmark and the buttons, 260–380 px wide: ‹ · *Category /* Name (*Unsaved* for a sound not in the list; a
  document always shows its own name) · a 5 px dot in the accent's ink when modified · ›.
  On the right, from the edge in: ⚙ (`Icon::gear`, a six-tooth outline: the rays round a
  ring it had until 2026-12-10 read as a sun, a theme switch), Bypass, the latency read-out (borderless mono; only with
  `setLatencyText`), redo, undo (greyed with nothing to do), A/B. The editor builds the menus (`onPresetMenu`,
  `onSettingsMenu`, `onLatencyMenu`, `onAbMenu`).
- **Status line** (`StatusLine`; Halite's 28 px, 26 compact): on the left the name (SemiBold, `text`) and one
  sentence (`secondary`) of the control under the pointer, else the one in keyboard focus, else a short
  message for 3 s; on the right the controller's `modeSummary` in mono, at most half the line, which yields to the
  help when space is short (down to 30 %, cut with an ellipsis). A help whose control has a manual entry ends in **Manual ›** (Medium 11, `accentText`, underlined under the
  pointer, the pointing hand) and the F1 keycap (`draw::keycap`: mono 9.5 in `secondary` on `raised`, a `zeroLine`
  edge, 15 px tall); where the sentence needs the room, the keycap alone. A click on either grows the help into the
  card. The help of the control the pointer left lingers (*The manual card*), and stays while the pointer is on the
  line (`holdsPointer`), so the link can be reached and F1 still grows it; leaving the line clears it. A flashed message has no link.
- **Dialog** (`Dialog`): a card over a dim, 360 px wide (less in a narrow window), as tall as its message
  needs (never taller than the window less 32 px); Return confirms, Escape or a click beside it cancels.
  `Options::linkLabel` and `onLink` add a link left of the buttons (Medium 11.5 in `accentText`, underlined under
  the pointer), which closes the dialog first: ⚙ › Help's **Manual ↗**, the manual's top online.
- **Settings** (`UserSettings`, the user's, never the session's): in the family's settings file,
  `userApplicationDataDirectory/Myzel Audio/<name>/<name>.settings` (`brand().name`;
  `viewPreference::getSettingsFile`, which the snapshot tool's scratch session redirects), keys `theme`
  (`dark`, `light`, `system`), `windowWidth`, `windowHeight` (`<editor>WindowWidth`, `<editor>WindowHeight`
  for a named editor). Re-read on every use, so open instances agree.
  System follows `juce::Desktop::isDarkModeActive()`; where JUCE reads nothing it is Light. Frozen keys.

### Rendering

- **Every `update()` the frame clock calls compares before it repaints**, the kit's setters included
  (`setText`, `setOn`, `setDimmed`, `Segmented::update` with its dimmed segments): a component with no window
  drops a repaint for free, so only a real window shows one asked for every frame.
- **Opaque images** (`opaque` in `DrawCache.h`): large cached images are opaque ARGB at whole display scales,
  drawn with the source blend mode, a row copy into JUCE's ARGB window image; at a fractional scale they are RGB
  and blended. Only the part inside the clip is drawn. Direct2D and CoreGraphics blend them (Halite DESIGN.md,
  *Display*, Rendering, says why).
- **Cached text and lines** (`ChipCache`, `DashCache`): chips and dashed lines are images blitted on whole
  physical pixels; an opaque chip is drawn as opaque pieces copied and its corners blended.
- **Column drawing** (`raster::`): a scrolling plot draws its columns straight into an opaque image's pixels.
- **Meter bars** are a rectangle with short rounded ends, not one tall rounded rectangle (a tall path costs
  an edge table over its whole height; Halite's `MeterStrip`).

### Not in the kit yet

The display toolbar and the meter strip stayed in Halite (Basalt's are its own too, with the kit's icons;
`Icon::sidebarLeft` is the sidebar button of a panel at the left): their content is Halite's (the Timeline and Cloud
tabs, legend, zoom, freeze and sidebar; In, Out and the two-band Cut). Galena's toolbar (scope window,
oversampling drop-downs, latency) and meters (a reduction from the top, L and R output) are its own,
copied and adapted from Halite's, built from the kit's widgets, with two controls of Galena's own: the labelled
drop-down field (`FieldButton`: "Live 4×") and the lamp button (`LampButton`: Auto Gain). The kit takes them when
a second plugin needs them (Galena's PLAN.md, Settled 91).

Calcite's windows (420 and 320 px wide) are too small for the kit's `Header` and keep no presets: they draw
a header of their own and give the kit's `Controller` an empty preset host (Calcite's `src/ui/DESIGN.md`).

The kit has no tooltips: its controls carry their help as an accessible description and report hover and
focus to the editor's `HelpHost` (the shell), which Halite shows in the status line. Galena has no status line: its
editor shows a help card of its own from the shell's `helpShown` / `helpHidden` (`HelpCard`; its `src/ui/DESIGN.md`,
Settled 84), and F1 grows it into the manual card. The family's `Tip` is for `PluginEditor` and its look.

### The manual card

F1 grows the help of the control under the pointer, else of the one in keyboard focus, into a card with its manual
section (#65, #74): `ui::ManualCard` in `workbench::manualCardLook (tokens)`, 460 px wide (`manualCardWidth`), placed
and opened by `ui::ManualHelp` (*Manual*, *The card*, for what is kit-neutral). The shell owns both and wires them:

- **What opens it:** F1 (the shell's `keyPressed`, and a key listener on the window around the editor for a key
  with nothing in focus); a control's right-click menu, **<Name> in the manual** with F1 beside it
  (`addManualItem`: knobs and fields under Type a value and Reset, every `HelpedButton` on its own, A/B's under its
  copy); a status line's **Manual ›**. A control whose help has no ID, or an ID the map lacks, has none of them.
- **The tag** is what the control holds (`helpValue`): a knob's or field's read-out, the chosen segment, a menu
  button's text, On or Off for a switch, a latched or any toggleable button; for a part that is no kit control (a
  scope, a meter), its parameter's text if the help's ID is one. `helpValueFor` lets an editor say more (Galena's
  toolbar fields: the factor in effect). It follows the control while the card is open (the frame clock,
  `ManualHelp::refreshValue`), and so does a section's marked row.
- **Where:** above the control, else below, placed from the control's bounds again on every resize; shrunk and
  scrolling where a side holds a line and a half of section, compact (name, value, footer) where a side holds only
  that, never over the control. One exception, opt-in for the workbench (`ManualHelp::mayCover`): a display, taller
  than 120 px (`largePart`) and no button (a scope, a timeline), whose sides hold no card with its section, may be
  covered, off the pointer's spot or, from the keyboard, its top 24 px. A button, however large (Calcite Switch's
  panels), never is: at 420 × 240 its card is compact, beside it. The card closes when its control goes or hides.
- **The help lingers:** an editor with a status line link (`helpLinger`, Halite's and Switch's 0.8 s) keeps the
  help of a control the pointer left for a moment, and while the pointer is on the line (`keepsHelp`), so the link
  can be reached across the padding under the control; another control's help, or the pointer leaving the line
  (`HelpHost::releaseHelp`), ends it. Galena's small card does without (0: it goes at once).
- **Closing:** Escape (the card first, then what `dismiss()` closes), the ×, a press anywhere else in the editor
  (which still reaches its control: a drag turns the knob), a menu opening, ⚙ › Help. The pointer leaving does not
  close it.
- **Following the pointer:** while it is open, the pointer resting on another control with help moves the card there
  (regrown and placed for that control), or closes it where that help has no entry; passing over a control moves
  nothing, and the pointer on the card or the status line keeps it. The delay is the editor's own help delay where
  it has one (Galena's small card, 0.6 s), else the family Tip's 0.9 s (`EditorShell::manualFollowDelay`). A control
  whose help lingers for the status line no longer waits to take the card once the pointer has left it
  (`ManualHelp::cancelFollow`). From the keyboard the card takes the focus (Tab reaches its links, the arrows scroll the section) and
  gives it back on closing.
- **The look** (`manualCardLook`): `raised` fill, 1 px `line` edge, corner 8, padding 14 × 12; title SemiBold 12.5
  (`type::preset`) in `text`, the tag mono 10.5 in `secondary`, the sentence Inter 11 in `secondary`; a `line`
  hairline; "FROM THE MANUAL" Medium 10 capitals in `secondary`, then the section's heading SemiBold 11.5 in `text`;
  the section in `manualLook`; "SEE ALSO" and its links (Medium 10.5, `accentText`), **Full manual ↗** with the F1
  keycap at the right; the × in `secondary`, `hover` under the pointer. The title (12.5) stays above the heading
  (11.5) and the section's subsection headings (10.5). Every pair is in `contrastPairs()`, which the self-tests check
  in Dark and Light.
- **Tests:** `testing/WorkbenchSelfTest.h`, `checkManualCard`: every kit control's help has an ID, a map entry and
  a card; F1 by pointer and by focus; leaving keeps it; F1 again and Full manual ↗ open the URL (recorded through
  `openUrl`, no browser); See also swaps; Escape, the × and a press close it, the press dragging the knob; the tag
  following the value; resting on another control moving the card there, a pass leaving it, a control without an
  entry closing it; the card following its control through a resize and closing when it hides; the
  right-click item, and a right-click presses no button; every shown control's card inside the window, off the
  control, at least compact, at the minimum and default sizes; the title over the heading; contrast; the theme.
  `checkStatusLink`: the real pointer (warped under xvfb) from a control over the bare padding onto the status
  line, the help held there, a click on its link growing the card, the help gone off the line. Each editor's own
  checks cover its status line or small card and ⚙ › Help's link. `[manualplacement]` (Galena's suite) tests
  `cardPlacement::place` and the card's levels.

## Manual

Each plugin carries its own `docs/MANUAL.md`, so the help a control shows (F1 grows its help into a card
with the control's manual section, #65) is always the manual of the build. `common/manual/` (`myzel::manual`,
target `MyzelManual`) is JUCE-free: tests and tools walk a manual without an editor. How a manual is written
for it, the map's format and what is checked: [`docs/MANUALS.md`](../docs/MANUALS.md).

- **Embedding**: `myzel_add_plugin` gives each plugin folder a static library `<Project>Manual`
  (`CeruleanManual`, one `CalciteManual` for Tap and Switch): `docs/MANUAL.md` and `src/ui/ManualMap.tsv`
  through `juce_add_binary_data` (namespace `<Project>ManualData`, apart from the kit's fonts and the plugin's
  own binary data), and a source generated from `cmake/ManualEmbedded.cpp.in` that defines `embedded()`: the
  folder's name, the two texts, the ref and the repository. A folder without a manual gets the same library with empty texts; one with a manual and no map stops the configure,
  and adding either file configures again (both are globbed). Every `<Name>Shared` links it and
  `MyzelManual`, so the plugin, its tests and its tools have it. The plugin's shared code is an archive and
  nothing in it calls the manual before an editor shows it, so each format's binary (VST3, CLAP, LV2,
  Standalone, AU) also links `MyzelManualKeep`'s object (`manual/Keep.cpp`): a load-time volatile read of
  the embedded texts, which neither the linker nor LTO may remove, keeps them in every artefact.
- **One manual per binary**: `embedded()` is defined once in each binary, so no binary links two plugins'
  manuals (both would define it; a linker takes one archive's copy and ignores the other). A test that walks
  every manual builds `Document`s from the `docs/MANUAL.md` files on disk, or runs in each plugin's suite.
- **`Markdown.h`**: `Document` splits a manual once: `headings()` (`Heading`: plain text, level, anchor,
  line), `section (anchor)` (`Section`: the heading's plain text, level, anchor, and its body markdown
  without the heading line, from the next line to the next heading of the same or a higher level,
  subsections included, outer blank lines trimmed), `row (anchor, rowName)` (`TableRow`: the heading the
  table sits under and its anchor, then (column header as plain text, cell as markdown) pairs left to
  right; the first row `rowNamed` so in the first table under the section that has one). The table rules
  are public for a renderer that marks a row in a section's body: `tableCells (line)`, `isDelimiterRow
  (line)` and `rowNamed (firstCell, name)` (the whole first cell's plain text, or one of its bold names).
  Anchors are GitHub's (`slug`, repeats numbered `-1`, `-2` as github-slugger numbers them; the anchor `""`
  of a heading with no letters links nothing); `plainText` is a heading's or a cell's text as GitHub shows
  it, the text of `parseInline`'s styled spans (*The section view*), so the two never disagree. `atxHeading`,
  `fenceOf` and `closesFence` are the line rules `Document` and the card's parser share. ATX headings only; fenced code holds no headings or tables; malformed UTF-8 reads as U+FFFD and is
  dropped. `slug` is exact for ASCII, Latin-1 and the heading symbols `docs/MANUALS.md` allows, which
  `tools/release.py check` enforces; beyond them it approximates. Each plugin's `[manual]` test pins its
  manual's anchors to GitHub's.
- **`Manual.h`**: `PluginManual::get()`, this binary's manual, split on first use (never on the audio
  thread). `available()` is false without a manual, and then every lookup is empty, as is a lookup of an
  unknown anchor or row: `std::optional`, never an assertion. `section`, `row`, `link (controlId)` (a
  `ManualLink`: `anchor`, `row` (empty for a section, `isRow()`), `seeAlso` anchors), `links()` (the whole
  map, `parseMap`), `doc()`, and `url (anchor)`: the full manual online,
  `<MYZEL_REPOSITORY_URL>/blob/<MYZEL_MANUAL_REF>/plugins/<folder>/docs/MANUAL.md#<anchor>`.
- **The ref**: `MYZEL_MANUAL_REF` (root `CMakeLists.txt`, default `dev`); the release workflow configures
  every build with `release-<suite>` (`installer/VERSION`), the tag that release is, so an installed plugin
  opens the manual it shipped with and a local or CI build the `dev` branch. Only `<Project>Manual`'s
  generated source changes with it.
- **The map** (`ManualMap.tsv`, beside the help texts): control ID, anchor, row, *See also*, one control per
  line (`docs/MANUALS.md`). The workbench editors' list every ID their help reports (`HelpText::id`, stamped by
  each plugin's `helpFor` and the kit's `Controller::help`); the family's and Inkcap's every ID their Tips name
  (`Tip::manual`, set in each plugin's `Texts.h` and tip builders, and the kit header's `ab`, `save`, `view` and
  `preset`). `tools/release.py check`
  (`check_manual_links`) verifies every entry against the manual, and so do the plugin's `[manual]` tests;
  it also fails on a heading character outside the set `slug` gets exactly right.

### The section view

`ui/ManualSectionView` draws one manual section, or one table row, as the body of the grown help card (#65,
#73); the card around it is `ui/ManualCard` (*The card*), F1 and the look the kits' (#74, #75). It takes markdown (a `Section`'s
body), a `TableRow`, or blocks; the look; the name of a row to mark; a maximum height; and `onOpenFullManual`.
`heightForWidth (w)` returns the height the content needs at `w`, up to the maximum. What the view draws is always
laid out at its own width; a measure at another width goes to a second slot and leaves it alone, and sizing the view
to the width measured last takes that layout instead of making a new one.

**The parser** (`manual/Blocks.h`, JUCE-free): `parseInline` gives styled spans (bold, italic, code; strikethrough,
links and HTML reduced to their text as `plainText` does; an emphasis that does not close styles nothing);
`parseBlocks` gives paragraphs, headings, list items (bulleted or numbered, renumbered from the first as GitHub
shows them; nested one level, anything deeper reads at the second), tables and full manual lines. A table wider than
`maxTableColumns` (3), or a paragraph of nothing but images, is one line, "Table in the full manual ↗" or "Picture
in the full manual ↗"; the table's rows stay in the block. Everything else falls back to a paragraph of its text,
never to an exception: a fenced block's lines in the code face (wrapped only where wider than the card), a quote's
text, an image within text as its alt text (as `plainText`); rules and `<!-- -->` comments are left out. Links
between sections stay text. `rowBlocks` makes a control's row a definition list. The card's title names the
control, so the first cell's bold names are left out, and what else it holds (commas between names aside) comes
first: a range in parentheses, "(0 – 120 %)" (a digit, "…", "–" or a list of choices in it), as a Range definition
when the table has no Range column (the family manuals'); anything else, "(Voice)", "(toolbar)", Calcite's phrases,
as the whole first cell on a line of its own. Then each other column as a term and its cell (Range, Default), then
the description as a paragraph: the column headed "What it does", else the last (Calcite's has no header). Empty
cells are left out.

**What it draws**, in each kit's look (`ManualLook`, a plain value: colours, faces, the line pitch):

| | Workbench (`workbench::manualLook (tokens)`, Dark or Light) | Family (`ManualLook::family (palette)`) |
|---|---|---|
| ground (the fade's) | `raised`, the help card's fill | `bubbleFill`, the Tip's |
| text | Inter 10.5 (`type::label`, the help card's own body) in `secondary`; bold SemiBold in `text` | Inter Medium 11.5 in `headerLegend` (as the Tip's description); bold SemiBold |
| code | JetBrains Mono 10.5 in `text` on a `track` chip | JetBrains Mono Regular 11 (the kit's bundled face, `Fonts::mono`; never a system face) on a white 7 % chip |
| subsection heading | SemiBold 10.5 in `text`: under the grown card's title (SemiBold 12.5) and the small `HelpCard`'s (SemiBold 11) by size, over the body by weight and ink | SemiBold 12 in `headerLegend`: under the Tip's title (SemiBold 13), over the body by size and weight |
| table header, terms | Medium 10 capitals, tracked 0.08, `secondary` (the part titles') | SemiBold 9.5 capitals, tracked 0.08, `headerLegendDim` (the Tip's tag), lifted toward `headerLegend` in twentieths until it reads at 4.5:1 on the bubble (Inkcap's: 4.19 → 4.71) |
| row dividers | 1 px `line` | 1 px white 11 % (the Tip's hairline) |
| marked row | `selectedTint`, the name in `accentText` | `accent` at 16 %, the name in `accent` |
| full manual's line | Medium 11 in `accentText`, underlined under the pointer, a 1.5 px `focus` ring for the keyboard | Medium 11.5 in `accent`, the same, `focusOnDark` |
| scroll bar | 3 px `zeroLine` thumb, `focus` while the view has the keyboard | `headerLegendDim` at 55 %, `focusOnDark` |

- **The card's title stays above a subsection heading:** the editors' cards (#74, #75) set their title larger than
  the look's `heading`, in either kit; the look's sizes are not shrunk to make room (the body is the kit's help text
  size).
- **Contrast:** `ManualLook::contrastPairs()` lists every text the view draws over the card, the marked row's tint
  and a code chip (4.5:1), and the focus ring (3:1). The family plugins' self-tests check them on their own palettes
  (`testing/EditorSelfTest.h`, `checkManualContrast`), Halite's on the workbench's Dark and Light.
- **Layout:** paragraphs 8 px apart, items 3, a heading 12 above and 4 below; lines 15 px in both kits; bullets a
  dot, one level in a dash, numbers in the dim ink; italic is the face slanted (0.18 shear: neither kit carries an
  italic). Table columns take their natural widths where they all fit, the last the rest; otherwise a column under
  35 % of the width (a name, a range) keeps its width and the others keep their longest word and share the rest by
  what they would like; a word longer than a line breaks between glyphs. A run of spaces is one, except in code.
- **The marked row**: the first row, in any table of the section, whose first cell is `rowNamed` the highlighted
  name; the tint under the whole row, the bold name (the whole cell if it has none) in the accent's ink. When a row
  is marked, or the content first laid out, and the row lies outside what the view shows, the view scrolls so it
  starts a line and a half below the top (the line before it whole, for context); a row already in view stays where
  it is.
- **Scrolling:** past the maximum height the view is the maximum tall and scrolls: the wheel (as JUCE's Viewport
  steps, a notch about a line and a half), a drag on the content (or on the bar, moving the thumb), and, while the
  view has keyboard focus, arrows (a line), Page Up and Down (a page less a line), Home and End. The text is then laid
  out once more, 8 px narrower, for the bar; a 24 px fade into the ground covers the bottom edge until the end is
  reached, and a 10 px one the top edge once scrolled down (it hides the cut-off line above). A view that fits draws neither, takes no focus and passes the wheel on. A click never takes the focus
  (the kit's rule); the card gives it, or forwards keys to `keyPressed`.
- **Cache:** the content is laid out once per width (shaped words, placed glyph runs, fills), in two slots: the
  view's own width and the width measured last; scrolling, painting and another `heightForWidth` at either reuse
  them (`getLayoutCount` counts the layouts). Paint draws only what
  the scroll shows.
- **The full manual's line** is a child button: a click, Return or Space calls `onOpenFullManual`; the pointing
  hand; reached by Tab, which scrolls it into view. Its accessible title is the line without the arrow.
- **Accessibility:** static text whose text interface reads the content as plain text in reading order
  (`plainTextOf`: a line per paragraph, heading, item ("• " or its number first), table row (cells joined by "; "),
  definition ("Range: …") and full manual line); the lines are buttons after it.
- **Glyphs:** Inter carries the manuals' symbols (Ⓜ, ↗, →, ↔, …, −, ×, •), in both kits' faces, and JetBrains Mono
  the code spans' (−, ·); `[manualview]` checks them. The gear, ⚙ (U+2699, in the manuals' "⚙ menu"), is not in
  Inter: it is drawn by the system's fallback font, as is any other character none of the faces has.
- **Colours** are the look's: no literal but the family's white hairline and chip alphas.

Tests (Galena's suite, as the manual kit's): `[manualcard]`, the parser (spans, `plainText`'s text pinned on known
answers, lists, tables, rows with what their first cell holds, malformed input); `[manualview]`, the view (every
section of the seven manuals from disk at 280, 340 and 480 px in the workbench's Dark and Light and in the family
look on Galena's palette, a stand-in: each family plugin's own palette is its self-test's; every *Controls* row as a
definition list; scrolling, both fades, the bar, the layout count, a measure at another width leaving the view
alone, the marked row's tint and scrolling into view, the line's callback, the accessible text, the workbench's
contrast). Halite's and Mulberry's snapshot tools render it on their cards (`testing/ManualScenes.h`) and check it
in their self-tests.

### The card

`ui/ManualCard.h` (kit-neutral; #74 for the workbench, #75 for the family's Tip look at 340 px):

- **`ManualCard`**: a control's help grown into its manual entry. Header: the name (`titleFont`), its value as a tag,
  the sentence; under a hairline "From the manual" and the section's heading, then a `ManualSectionView` with the
  section (the current choice's row marked: the tag is the row's name, Halite's Shape *Split*) or the control's
  table row; a footer with the map's *See also* anchors as links that swap the section (the control's own then
  comes back first) and **Full manual ↗** with an F1 keycap, which opens `PluginManual::url` of the section shown
  through `openUrl` (the browser; a test records it). The × closes. `setContent` returns false, and nothing
  changes, when the manual lacks the entry. `heightFor (width, maxHeight)` lays it out to fit: the section scrolls;
  in a window too low for the sentence as well as a line and a half of section, the sentence goes (the status line
  or the small card says it); lower than that (`minimumHeight`), the section goes too and the card is compact
  (`compactHeight`: the name, the value, the footer on one line; See also only where it shares that line with Full
  manual). `setTag` follows the value while open. A kit gives its `Look`: colours, faces, padding, the section's
  `ManualLook`, the line pitches (`titleLine`, `fromLine`, `footerLine`, `closeSize`, `keycapHeight`) and the two
  labels as it writes them (`fromLabel`, `seeAlsoLabel`: the workbench's capitals); and may draw its own header
  (`headerHeight`, `paintHeader`). Accessible as a dialog named "<Name> in the manual"; Escape and an unmodified
  F1 work while it has the focus.
- **`cardPlacement`**: width the kit's (460, 340) or the window's less 32 px; at most 60 % of the window tall;
  `Axis::vertical` above the control, else below; `Axis::horizontal` right of it, else left, else as vertical;
  inside the window less 16 px, never over the control; where neither side holds it whole, the roomier one with the
  height it has, if that holds `minHeight`; where none does, the roomier side at `minHeight`, moved into the window
  over the control's edge (never a card lower than that). An anchor off the window is moved into it first.
- **`ManualHelp`**: the behaviour, for either kit's editor: `shown` / `hidden` follow the help under the pointer
  and in focus (only `linkFor (id)`'s, the map's entries, can open); `handleKey` takes F1 (grow, or the full manual
  while open) and Escape; a nested mouse listener on the editor closes the card on any press outside it, after the
  press has reached its target; a key listener on the window around the editor catches F1 with nothing in focus;
  `valueOf` is the kit's; `setEnabled (false)` for an editor without a card. `place()` reads the control's bounds
  as they are now (a pointer's spot is kept in the control's coordinates), on a resize and when *See also* swaps
  the section, and closes the card when the control is gone or hidden. While open, the help under the pointer
  that rests on another control for the follow delay (`setFollowDelay`) takes the card, or closes it where its ID
  has no entry; one passed over (`hidden`, `cancelFollow`) takes nothing; `finishFollow` ends the delay at once
  (tests). It tries, in order: the card whole beside
  the control; shrunk to `minimumHeight`; where the kit allows it (`mayCover`, unset: never; #75 leaves it so), over
  the control's body, off the pointer's spot or its top edge; compact beside it; compact at the edge, the last
  resort of a tiny window. `onOpening` lets a kit read the control's whole help as the card opens (the family's
  Tip).

## Presets, A/B, session

- `PresetHost`: what the processor offers (state, undo, UI state) and its hooks (preset applied,
  current preset changed, mix lock changed).
- `PresetFormat`: what a plugin's presets are (name, XML tag and version, parameter list,
  lockable parameters, factory snapshots). Tags and IDs are saved in files and sessions: never
  rename them. `stateProperties` adds sound that is not a host parameter (Inkcap's seed): a
  property of the APVTS state tree, stored in presets and A/B, set in the load's undo step, and
  kept while its own lock (a bool in the UI state, `isStateLocked`) is on. Empty for the other
  plugins, whose presets and sessions are unchanged by it.
- `PresetManager`: factory and user presets, one undo transaction and host gestures per load,
  the mix lock. `AbCompare`: two snapshots in the UI state.
- **Document presets** (`PresetFormat::document`, a `PresetDocument`; Agate's instruments, its
  `src/plugin/NOTES.md`, *(i)*): a preset is a file holding the parameters and a document, a child
  of the state tree (`childType`) that is part of the sound. Without it nothing below happens, and
  every other plugin's presets, sessions and A/B are byte for byte what they were (Agate's
  `AgateTests_presetkit` checks a parameter-only and a `stateProperties` format against a golden
  text recorded with the kit before the extension).
  - **Files:** factory presets from a read-only folder (`factoryFolder`), user ones in
    `<app data>/Myzel Audio/<plugin>/<userFolderName>` and anywhere else; both folders listed
    recursively, factory by path, user by name. A preset's name is its file's name; its category
    and info line come from `readHeader`, which reads the file's head only. Compiled
    `FactorySnapshot`s still work beside them.
  - **Loading** reads the file on the manager's own thread (`read`: the snapshot, parameters as
    properties and the document as a child) and applies it on the message thread; the newest
    request wins, and a sound applied meanwhile (an A/B recall, a compiled preset) cancels it.
    `isLoading()`, `getLastLoadResult()`; `deliverPendingLoads()` waits and applies where no message
    loop runs. `loadFile()` opens any file of the kind.
  - **Applying** swaps the document child inside the load's undo transaction, through one undoable
    action that calls `PresetHost::presetDocumentChanging()` and `presetDocumentChanged()` on the
    load, its undo and its redo; the host rebuilds its sound there without blocking on disk. An
    A/B switch between two equal documents swaps nothing. A host whose rebuild is still running
    answers `PresetHost::presetDocumentBusy()` (default false): an undo or a redo of a load then
    refuses whole and JUCE clears the history, so a rebuild in flight never applies over an undone
    document. A gate action opens the load's transaction (a redo refuses before any parameter
    moves) and the swap closes it (an undo refuses before any parameter moves).
  - **Modified** compares the parameters and `PresetHost::documentRevision()` (a number that is
    the same for the same document, a hash of its text) with the baseline the load or save left in
    the UI state (`PresetBaseline`), so it never compares documents and survives a session reload.
    A sound with no baseline reads as modified, except a new instance when its host says the document is
    new (`PresetHost::documentIsNew()`, default false) and every parameter is at its default; an
    edit undone reads unmodified only when the text comes back byte for byte, so a document the host
    rewrites in its own form on the first edit stays modified until saved. The hash runs on the
    message thread when the document changed, once per change.
  - **Saving:** `saveUserPreset` (the user folder), `saveCurrent` (over the current file; refused
    for a factory file), `saveAs` (anywhere, the extension added). `write` is the host's own save of
    the live sound, so the baseline is taken after it. Rename moves the file within its folder;
    delete removes the file only.
  - **Opened by the host** (one instrument of a bank, which no `File` names): `setOpened (name)` makes the
    loaded sound the current one, unmodified, with no file to save over.
  - **A/B** slots keep the document child, the preset's file and its baseline beside the
    parameters (`describeCurrent`, `recallCurrent`): a session with A/B holds up to three documents.
  - **UI state keys:** `presetFile` (the current preset's file: its identity, since names repeat
    across folders, and Save's target), the `PresetBaseline` child with `documentRevision`.
- `ParameterUndoRecorder`: records user edits (gestures) only, never automation.
- `sessionState`: write/read/restore the APVTS tree with a version; restore also fixes raw host
  values on switches that `replaceState()` would skip, and gives a stored value that is not
  finite (a damaged session) the parameter's default.
- `SessionSnapshot`: a copy of the state tree, republished after every change on the thread that made it, so
  `getStateInformation`, which a host may call on any thread, never reads the live tree (issue #84: a save during
  an edit crashed). A processor holds one, declared after the APVTS and whatever else writes the tree while it is
  built, before the presets, and saves with `sessionState::write (snapshot, stateVersion, destData)`; one that adds
  properties changes `snapshot.copyWithParameters()` and writes that, taking the values from atomics (Halite's
  latency mode). `copyWithParameters()` is the published tree with every parameter's value as it is now, since the
  APVTS writes an automated value into the tree only on its timer; at rest the bytes are those of the live tree.
  `testing/SessionChecks.h` has the tests every plugin's session cases use. `sessionState::write (apvts, …)` reads the
  live tree and is for tests. It also takes a restore on any thread (*Restoring on any thread* below).
- `UiState.h`: the shared UI state keys (scale, view, preset name, A/B, mix lock; a document
  preset's file and baseline).
- `SettingsFile`: the user's settings, never the session's: `userApplicationDataDirectory/Myzel
  Audio/<plugin>/<plugin>.settings`, opened afresh by every reader so open instances agree. The
  default view (`viewPreference`), Start Wet and the workbench's `UserSettings` keep their keys
  there; `ScratchSession` redirects it.
- `TypedNumber.h`: typed text and the parameters that read it, for every plugin (issues #103, #107; *to confirm*). Tested in
  Mulberry's `TypedNumberTests.cpp`.
  - **The number** (`plainNumber`): a printed minus or dash is a '-', a decimal comma a point. With a comma and a point the
    last one is the decimal ("1.000,5", "1,000.5"). A comma alone separates thousands only after one to three digits that
    are not just zeros and before exactly three ("1,000 Hz"; "0,125 s" and "1000,125" are decimals), so "19,998 kHz" is
    19998 kHz. A CLAP host's text arrives as UTF-8 read byte by byte; `decodedText` puts it back together first.
  - **Readers**, each nothing where there is no number: `numberIn` (at the start), `numberAnywhereIn`, `sidedNumberIn`
    ("dark 3.5" is negative), and the strict `onlyNumberIn`, `hertzIn` (a k is kilohertz) and `millisecondsIn` (µs, ms, s),
    which refuse a second number or sign ("5-3", "1e4"). Words are the parameter's own.
  - **The text carries the unit, the label stays empty** (`checkNoLabel`, `checkUnit`; *to confirm*): JUCE hands a VST3 host
    the label as the parameter's unit and the host appends it to the text, so REAPER showed "0.0 dB dB" and "Off Hz".
    No `withLabel` in a `Parameters.cpp`.
  - **Parameters:** `floatParameter`, `choiceParameter`, `switchParameter` leave the value where it is when the text says
    nothing; JUCE alone takes 0, the first choice or Off. A choice takes its names in any case, a switch its own two words,
    on/off, yes/no, true/false or a number. A read-out never prints `String (x, 0)`: in JUCE that is as many decimals as
    x needs ("38.028 ms"), not none; `String (roundToInt (x))` is.

### Restoring on any thread

A host may restore a session on a thread of its own, with the editor open or not, a message loop running or not, and its
message thread blocked until the restore returns (issue #101; *to confirm*). So `sessionState::restore (snapshot, state)`
never waits for the message thread, and the live state tree and its listener list belong to that thread alone:

- **On the message thread** a restore is what it was: `replaceState()`, the listeners called before it returns.
- **On any other thread** the parameters are set and the restored tree is published before it returns, so the sound is
  right and a save holds the session at once, to the byte. The live tree waits: the message thread takes the session in
  (*adopts* it) in its next message, with the parameters' values as they are by then (automation since the restore stays;
  a value that arrives during the adoption is noted, atomics only, and set again if the adoption has set it back), clears
  the undo history given to the snapshot, and calls `onAdopted`. An editor follows an adoption a message later
  (`SessionSnapshot::isAdopting()`), since it may happen inside an edit or the editor's own constructor.
- **An edit made after the restore is never lost.** A parameter keeps the value it has when the session is adopted. A write
  to the tree adopts first: `SessionSnapshot::tree()` does, and every writer gets the tree there (`getUiState()`,
  `PresetHost::liveState()`, Agate's `getInstrument()`), never from `getState().state`. `lostWrites()` counts the writes
  that went around it, and `checkRestoreElsewhere` checks that there are none. (The undo step of such an edit goes with
  the old history.)
- **An edit the restore runs into loses whole**, the restore being the newer: a preset load or an A/B recall is a
  `SessionSnapshot::Edit`, and an undo step belongs to the history the restore ends. The parameters they set get the
  session's values back at the adoption.
- **The newest restore wins**, also of two on two host threads at once, parameter by parameter; one that waits is dropped
  with the processor. With no message loop at all it waits for good, and sound and saves are still the session's.
- **A damaged value** (no finite number) becomes the parameter's default on every thread (`withFiniteValues`).
- **While a restore sets its parameters** a save on any thread gets the restored session whole.
- **State that is no parameter** is taken from the restored `state` in `setStateInformation`, never from the live tree. What
  mirrors the tree is set before the restore publishes it, so an adoption or an edit on the message thread always comes
  after it: Galena's oversampling and Inkcap's seed (`follow`), Calcite's link ID, name and Placement, Spinel's role, name, link and
  what it learned, the mix lock and the program. The latency modes, which the tree does not hold, and Agate's instrument document follow it. Switch's slots stay
  with its timer.

A new plugin gives the snapshot its undo manager, returns `snapshot.tree()`'s child from `getUiState()` and the snapshot from
`getSession()`.

Rejected: a lock around `replaceState()` and the listener list, since the message thread reads and writes the tree without
one all over the plugins, and a lock held while listeners and the host are called can deadlock with a host that waits; a
listener that lives as long as the processor and hands restores to the editors, which leaves the same reads and writes; and
replacing the tree on the message thread while the host's thread waits, which hangs a host that blocks it.

Left: JUCE has no compare-and-set for a parameter, so of two values set within the same few nanoseconds (the adoption's
second look at one and the host's next) the older can stay until the host sends another. JUCE keeps the reported latency in a plain `int`, which a restore and a change of it on the message thread at the same
moment both write (seen by ThreadSanitizer in Calcite's Switch); the next adoption writes it again.

A processor's timers and messages run on the message thread, so that thread must not be at work while the processor is
created or deleted. JUCE's LV2 wrapper on Linux did both on the host's thread and crashed (issue #118; *to confirm*); our
patch (`cmake/patches/juce-lv2-wrapper.patch`) holds the message thread meanwhile, for a second at most: with an editor open it is
the host's own UI thread, which the host may be blocking. The "LV2 lifecycle" tests check it.

On Linux an embedded editor has the keyboard after a click into it, and the host sees no key at all. JUCE dropped those the
editor has no use for, so Space no longer started the song. A second patch (`cmake/patches/juce-x11-host-keys.patch`) sends
them on to the window that holds the editor, press and release, but none that another program sent, which could go round
for ever. A key's first press settles where it goes until it is let go: the repeats of an Escape that closed a dialog stay
in the editor, and a key the host has is let go there too, though a menu opened meanwhile. The self-tests press real keys in a plain X11 window (`common/testing/HostKeyTest.h`); in REAPER 7.86 Space
plays and stops from Basalt and Umber.

The LV2 patch also answers `patch:Get` with the value asked for, or all of them (*to confirm*; the "LV2 values" tests). JUCE
offers its LV2 parameters as `patch:readable` but never answered: REAPER ignores `lv2:default` on such a parameter, asks, and
showed 0 for every one not touched, while the plugin ran on the right values. REAPER gives such parameters no envelope
and no modulation either, whatever the plugin does (measured with small test plugins in REAPER 7.86): the README sends REAPER users to the
CLAP or the VST3.

It also gives the plugin the song position and clears it on `activate` (*to confirm*; the "LV2 transport" tests). JUCE read
the host's bar and beat but never passed a position in quarter notes on, so Inkcap's glitches, Mulberry's synced Reverse and
Agate's Flex ran free in every LV2 host. Hosts differ: REAPER sends `time:beat` as quarter notes from the song's start, Carla
as the whole beat within the bar, Ardour not at all. So a `time:beat` that is not the beat in the bar is the position;
otherwise bar, beat in the bar and meter make it, which is off after a change of meter. Ardour also rounds the beat down to
1/1920, a dozen samples at 120 BPM, which Inkcap and Mulberry would take for a jump in every block: while the song simply
runs on, the wrapper keeps its own count. REAPER's messages were recorded; Ardour's and Carla's were read in their source
and are imitated by the tests, not tried in those hosts. LV2 requires `activate` to forget what played before; JUCE did not,
so a second render differed from the first. A plugin whose sound has a history therefore overrides `reset()`; Calcite's
Switch does not, as it would forget the loudness it measured.

## Start Wet

Cerulean and Mulberry are send effects: a new instance can start Wet with the mix lock on (issue
#12; research in `docs/research/return-track-detection.md`). The lock comes with it because a preset
browse would otherwise bring the dry back.

- **The choice**, ⚙ › Start Wet: **On return tracks** (the default), **Always**, **Never**. The
  user's, in the settings file (key `startWet`: `returnTracks`, `always`, `never`; frozen), shared by
  every instance and read when an instance decides. Choosing changes no open instance.
- **The rule** (`StartWet`, `plugin/StartWet.h`, a member of the processor declared after its
  presets): the processor calls `stateRestored()` first in `setStateInformation` and `prepared()` in
  `prepareToPlay`. The first `prepared()` decides, once per instance, on the message thread's next
  turn, never at once: LV2 and AU prepare while they instantiate, before the host restores, and a
  Standalone prepares on its audio device's thread. The decision does nothing if a state was
  restored by then (checked again right before the write); otherwise it turns Wet and the mix lock
  on when the choice is Always, or On return tracks and the CLAP host flags
  `CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK`. The lock goes on first, so the preset does not read as
  modified; no gesture, so no undo step. The host sees one parameter change.
- **A session wins**: a restore, a duplicate or a host's default preset before the decision means
  no decision; a restore after it writes the saved Wet and lock over it (the session carries
  both). Only a restore on another thread that starts and finishes between the second check and
  the write could lose to it. Later track-info changes are never read. The bus and master flags and track names are not
  used (the research's reasons).
- **The CLAP query** (`clapTrackInfo`) is the one place that asks a host about its track:
  clap-juce-extensions passes on only the name and colour. The wrapper hands the host to the
  processor only while building it, through a private static read in `StartWet.cpp`
  (`hostBeingCreated()`); `StartWet` keeps it (`getClapHost()`) and queries when it decides, on the
  main thread after `activate()` (`clap.track-info/1`, then the draft ID). An instance counts as
  CLAP by that host or by `clap_properties::building_clap`, which the wrapper sets around the same
  call, so Always still works if the host is lost.
- **The diagnostic build** (`MYZEL_LOG_TRACK_INFO`, off by default; issue #53): `StartWet` keeps a
  `TrackInfoLog` (`plugin/TrackInfoLog.h`) for a CLAP instance, which appends what the host reports
  (`clapTrackInfo::ask`: the flags, the track name and the ID that answered) to
  `~/myzel-track-info.log` at `after-init` (the first main-thread turn after construction),
  `state.load`, `activate` (the first prepare), `decide` (with the decision's outcome) and `changed`
  (the processors pass `updateTrackProperties`, where clap-juce-extensions delivers the host's
  `changed()`, to `StartWet::trackChanged()`). It asks and writes on the main thread only; an event
  from another thread waits for its next turn. Each line is one `fwrite` to a file opened for
  appending, so instances in other processes keep their lines whole (on Windows, nearly always). `ScratchSession` sends the log
  to its scratch folder. With the option off the log is not compiled in. CMake warns when it is on.
  `docs/research/return-track-detection.md`, *Surveying a host*.
- **Only in a plugin wrapper**: a processor built in a test or a tool (wrapper type undefined, no CLAP
  host) never starts Wet, so the user's choice never reaches a measurement or a golden file. Tests
  build it as a format (`AudioProcessor::setTypeOfNextNewPlugin`) or for a stub host
  (`clapTrackInfo::ScopedHostForTests`, `testing/ClapHostStub.h`), and run a waiting decision with
  the processor's `processPendingRequests()`. The cases both plugins share are in
  `testing/StartWetChecks.h`, each called from a `[startwet]` test of the plugin's.

## Tests and tools

Each plugin's `tools/ui_snapshot` is a snapshot renderer and an editor self-test
(`--selftest`), built on header-only helpers in `testing/`. Its scenes render into a scratch folder: the
plugin's `docs/screenshots/` keeps only those the docs and the website show, re-rendered through oxipng
by `tools/release.py screenshots <id>` (`docs/RELEASING.md`, *The screenshots*).

| File | Role |
|---|---|
| `UiTestKit` | `check`, mouse events and drags, gesture recorder, parameter helpers, `saveSnapshot`, `focusRepaints` (whether keyboard focus changes how part of a component paints: a disc knob's read-out and label must not; the focus returns to where it was), `brightRows` (where a lit key's LED and label caps sit, for placement checks), `stripPixels` (what a `ReductionStrip` draws in its parent's render: the lit run, anything lit outside its window, the unlit window's brightness) |
| `SessionChecks` | a session saved on another thread (*Presets, A/B, session*): `checkSavesWhileEditing` (2 s of saves while the plugin's own edits run, each one whole), `checkSaveLeavesTheTree` (an automated value is in the save, the live tree untouched); one restored on another thread: `checkRestoreElsewhere` (step by step, no message loop: the save right after, a second restore, automation, edits and a preset load after it, one in the middle of an A/B recall and of a preset load) and `checkRestoresOnAHostThread` (2 s of restores while the message loop runs the plugin's edits or opens and closes its editor). Called from each plugin's `SessionTests.cpp` |
| `ParameterTextChecks` | text, value, text (issue #103): `checkTextRoundTrips` reads every parameter of a processor at its ends, its default, 100 even steps and both sides of every place where the text changes its form (Off, a unit, a decimal less), types each text back in, also as the CLAP wrapper hands it over (UTF-8 read byte by byte), and checks the second text equals the first. Issue #107 adds: no text with three decimals or more (unless beside a whole number that means something, "0.001 st") and no more than two counts of decimals for numbers of one size, text that says nothing leaves the value where it stands, and a choice takes its names in any case. `checkTextRoundTrip` takes one parameter, or a pair of functions for a text the editor makes itself. A text that follows another parameter is checked once per value of that one. Called from each plugin's `[text]` test |
| `ScratchSession` | redirects every file written for the user (user presets, the settings file) to a fresh temp folder, and deletes it afterwards. Create it before any processor: the `PresetManager` scans its folder when it is built |
| `SnapshotTool` | the tool's `main()` (`runSnapshotTool`): arguments, `--selftest` (exit 1 on a failure), the 8× `--leakcheck`, scenes and timing, `--tips` (only the tooltip sheet: `saveTipSheet` draws the plugin's representative tips with the real `KitLookAndFeel` into `tooltips.png` and `tooltips@2x.png`), all in a scratch session. The plugin brings its scenes, meter seeding, self-test and tips |
| `StartWetChecks` | Start Wet's cases through a send effect's processor (return track, other tracks, Always and Never, restores in every order, a prepare on another thread, later track changes, outside a wrapper), called from each plugin's `StartWetTests.cpp` |
| `ClapHostStub` | a CLAP host serving only track info (`clap.track-info/1`, or the draft ID alone) with the flags a test sets, counting the queries (Start Wet's tests) |
| `TipManualChecks` | `checkTipManual` (*Tooltips*, *The grown Tip*), for any editor with a `TipManual`; `openGrownTip`, a snapshot scene's card |
| `ManualScenes` | `saveManualScene`: a section view of the binary's manual (a section, a row, or a sample of the subset, `manualSubsetSample`) on a stand-in card over a backdrop, at 1x and 2x, for the snapshot tools (Halite's workbench card, Mulberry's Tip) |
| `ManualChecks` | the `[manual]` checks each plugin's `ManualTests.cpp` runs on its embedded manual (*Manual*): every anchor against the test's fixed list from GitHub, unknown anchors and rows empty, the online link, every map entry resolving; `checkNoManual` for a plugin without one |
| `WorkbenchSelfTest` | `checkContrast`: the lane palette's contrast pairs and the plugin's own in both themes, and the palette's rules (*Workbench*, *Lane palette*); the workbench editor shell's checks (`checkShell<Editor>`, on editors of their own): opening size, limits and free aspect, every ⚙ size set, ticked and stored under the editor's name, the size and theme never in the session, `setWindowSize`'s minimum, Help offered or not, Dark and Light applied, ticked and stored, a new editor in the user's theme, System following the desktop, Escape with nothing open left to the host, the undo keys through the controller (or left to the host without a history), and closing on the desktop with a part in keyboard focus |
| `EditorSelfTest` | the checks of shared editor code, which every self-test runs (`runEditorChecks`): user presets land in the scratch folder, A/B, the mix lock and its padlock (a click, Space and Return lock and unlock in both views, the ⚙ tick and the padlock follow each other, cursor, accessible toggle with its value; per view: a hit area of the kit's minimum holding the glyph, no control of the view, Mix included, taking any point of it, Mix's text field opening clear of it, and the padlock right after Mix for Tab and screen readers), ⚙ › Start Wet where the header has it (On return tracks by default, each choice stored and ticked, the open instance's mix lock left alone), the panel's keys (toggle keys are accessible toggles with their state and value and switch on Space, every lamp's fade settles), tooltips (`checkPlainTooltips`, both views: no tooltip, accessible help or title holds the markup, every stored tip matches its tooltip, and the editor's `TipWindow` shows a tip in sections), the two views (switching, header keys, session and default view, following a restored session, one restored on another thread too), and the manual section view's contrast on the plugin's Tip palette (`checkManualContrast`, also run by Inkcap's own self-test), and the grown Tip (`checkTipManualInViews`; `EditorCheckSpec::setDeckOpen` adds the panel with its deck open). Its pointer checks serve any editor: `checkOnePointer` (a control or a handle under a second finger, its double tap, and after a press whose release got lost), `secondPointer`, `pointerDrag`, `pressAndLoseRelease` |

`Tip` has unit tests in Mulberry's suite (`plugins/mulberry/tests/TipTests.cpp`, `[tips]`: markup
round trip, plain text, a plain string as description only, setTip and the window's choice, the Manual
line), the kit having none of its own. Cerulean's and Mulberry's `[tips]` pin their texts without the Manual line
(`withManual ({})`) and the line itself on a section and a row; Umber's and Inkcap's pin them with it.

Checks of a plugin's own UI stay in its `SelfTest.cpp`. CI runs every self-test on Linux (a
plugin still on the generic editor has no snapshot tool, and CI skips the step for it). Inkcap's
glass face is not a `PluginEditor` (it uses `EditorController`, `InlineDialog`, `KitLookAndFeel`,
`TipWindow`, `LockBadge` and `SnapshotTool`), so its self-test checks presets, A/B, undo and the
mix lock itself instead of calling `runEditorChecks` (and `checkPlainTooltips` on its face).
`testing/PortableRandom.h` gives seeded uniform and Gaussian test noise that is the same on every
platform. The std distributions differ between libstdc++, libc++ and MSVC; this one follows
libstdc++ draw for draw, so a test signal measured on Linux is the one Windows and macOS see. A
test signal whose measurement sits near a margin uses it (Halite's signals do, and Galena's ADAA samplers).

`testing/ProcessorHelpers.h` holds what the processor tests share: parameters by ID (for a processor
with `getState()`), seeded noise, running a buffer in blocks of cycled sizes, the bit-identity checks
(whole, from a sample on, delayed, aligned), state round trips, and `ScratchPresets`, a randomly named
user preset folder for parallel ctest processes. A plugin's `tests/support/ProcessorHelpers.h` brings
in the ones it uses with using-declarations, beside its own (`layout()` stays per plugin: it differs
by bus set).

`testing/Allocations.h` is the counter behind every "no allocation on the audio thread" test:
`CountAllocations` counts operator new and its bytes on the calling thread from construction until
`stop()` or destruction, and nests. Its `.cpp` replaces the global operator new and delete (the
unaligned forms), so it is a CMake target of its own, `MyzelAllocations`, linked only by test
executables and tools, each once. It is JUCE-free, for the JUCE-free suites too.

`testing/Gates.h` is the gate-row kit of the measurement tools (Agate, Basalt, Galena, Inkcap,
Mulberry, Viridian; each plugin's gates in its `tests/support/`, shared with its gate tests): a gate
returns `Row`s (gate, group, item, measured against target and bounds, unit, verdict, note), built
with `gated`, `atMost`, `reported` or `notGated`. A gated row passes when low ≤ measured ≤ high: NaN
fails, and an infinity compares as a number, so it passes against an open side (perfect rejection
against a floor). `notGated` sets a row aside with its reason in the note ("not built: M2", "not
specified: …", "void: load average 3.1 above 2"). `runJobs` runs a gate's jobs on worker threads in job
order; `worstRow` finds the row closest to its bounds. `runMeasureTool` is a tool's `main()`: the
plugin's `MeasureTool` names its gates, what `all` runs, its own options, the report's header line
and any TSV columns of its own. The kit handles the gate names, `--tsv`, `--all-rows`, `--help`, the
tables (a passing group collapses to its row closest to its bounds), the summary and the exit status.
`testing/GateChecks.h` is its Catch side: `checkRows` fails each failing row (the first 40),
and a held row ("group | item") warns instead, then warns again once it passes, so it leaves the list.

`testing/Signals.h`, in the same target, holds the measures the plugins' tests and tools share.
`clickCrestDb` is the click metric: the largest third difference over a window, in dB re the window's
RMS, or re a reference RMS when one is given (a steady state's, for a window that fades to silence).
It computes in double, clamps the window to the signal and floors the peak and the RMS at 10⁻³⁰, so
silence reads 0 dB against its own RMS and about −590 dB against a reference, never −inf or NaN; it
takes float or double samples. A window that holds no third difference reads +inf, so it fails every
gate; a gate relative to a steady reading checks that the steady render sounds. `clickExcessDb` reads
a switch against the steady renders either side of it: how far |Δ³| exceeds twice theirs within two
samples, re the window's RMS (a clipper, whose steady output has corners). `compareGolden` is the
golden check: it records a render (`goldenRecording` reads `<NAME>_UPDATE_GOLDEN=1`) or compares it
with its file, raw little-endian float32. A missing file, or one of another length, fails. The caller
gives the scale (the golden's energy, the energy the processing changed, or the worst sample) and the
limit, so each plugin keeps its own; `checkGolden` in `GateChecks.h` is the same as a Catch check. The
click metric: Agate, Basalt, Calcite, Cerulean, Galena (with `clickExcessDb`), Halite, Inkcap, Mulberry
and Viridian. The golden check: Agate, Basalt, Cerulean, Galena, Halite, Inkcap (through its
`Golden.h`, which lays a render out), Mulberry, Umber and Viridian.

The kit's own tests are in Galena's suite (`plugins/galena/tests/GateKitTests.cpp`, `[gatekit]`).

The manual code's own tests are there too (`plugins/galena/tests/ManualKitTests.cpp`, `[manualkit]`: slugs,
repeats, fenced code, sections, rows, the map file, the online link). The help card's parser and section view have theirs beside them
(`ManualCardTests.cpp`, `[manualcard]`, `[manualview]`; *Manual*, *The section view*).

The root `CMakeLists.txt` builds with `-ffp-contract=off` on Clang and GCC: Apple's arm64 Clang
otherwise fuses `a * b + c`, which rounds differently from the Linux and Windows builds and breaks
the bit-exact identity tests.

Test case and section names are ASCII (-, ..., x, inf, sqrt): ctest hands each name to Catch on
the command line, and Windows re-encodes anything else, so the test matches nothing. The root
`CMakeLists.txt` registers `tools/check_test_names.py` with ctest ("test names are ASCII") over
`common` and the plugins in the build, so a Linux run fails on one. It is a root-level test: the
full gate and CI run it, a single plugin's `ctest --test-dir build/plugins/<name>` does not.

Function arguments that read and move the same object are split into statements: Clang evaluates
arguments left to right, GCC and MSVC right to left.

`tools/ui_diff.py` renders a plugin's snapshots and compares them pixel by pixel with a recorded
baseline: run it before and after any change to shared UI code, for **every** plugin (for
`ui/workbench/`, every plugin that links it).

# Shared code (`common/`)

Everything the plugins share: the UI kit, the two-view editor, presets and A/B, session state,
DSP blocks and the test helpers. A plugin keeps only what is its own: DSP, parameters,
layout, colours, its displays (Umber's VU meter, Cerulean's tail display, Mulberry's echo map)
and its texts.

Includes read `common/<area>/<File>.h`. Namespaces: `myzel::ui`, `myzel::plugin`, `myzel::dsp`,
`myzel::testing`. Each plugin's `ui/Theme.h` imports `myzel::ui`, so plugin UI code uses the
kit unqualified.

## Build

All targets are source-only (CMake `INTERFACE` libraries): each plugin compiles them with its
own JUCE configuration, exactly like its own sources, so JUCE is never linked twice.

| Target | Contents |
|---|---|
| `MyzelDsp` | `dsp/`: header-only DSP blocks (below) |
| `MyzelPlugin` | `plugin/`: undo, presets, A/B, UI state keys, session state |
| `MyzelUiAssets` | the Inter typeface (SIL OFL 1.1, `ui/assets/fonts/OFL.txt`) |
| `MyzelUi` | `ui/`: theme, widgets, header, two-view editor, studio controls |
| `MyzelStandalone` | `standalone/`: the Standalone app, linked into each `<Name>_Standalone` only |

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
(Viridian until M4).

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
| `TapeCore` | the same Jiles–Atherton equations solved fast: tabulated Langevin, RK2 sub-steps of at most 0.2 in field | Mulberry (Loop, Reel at 8x); Inkcap (Crush's Tape and Cassette at 2x) |
| `TapeLosses` | a playback head's gap, spacing and thickness losses (Bertram) and contour bump as fitted low-order filters, matched (Vicanek) direct-form sections, the closed forms | Mulberry (Loop, Reel); Inkcap (Crush's head: its prototypes in TPT form, so Damage can move them) |
| `ClockedDomain` | Holters–Parker's clocked domain: modal filters, a device sampling the input filter's exact output at its own clock instants, its held staircase into the output filter; `setClockPhase` ties the clock to a timeline | Mulberry (Bucket, Rack); Inkcap (Bits) |
| `AnalyticFilters` | linear sections with exact responses: TPT one-pole and SVF, bilinear shelf with an exact inverse | Umber (Reel), Mulberry (Loop, Reel) |
| `Oversampler2x` | per-sample 2x polyphase IIR half-band pair (minimum phase, never gains), 4x/8x cascades, linear-phase half-band FIR | Mulberry (Loop, Reel, Clean); Viridian (the chain's 2x pair, `OpAmpClip`'s FIRs); Inkcap (Crush) |
| `NodalCircuit` | nodal DK solver for a netlist with any nonlinear device (`tubes::`): MNA to discrete state space, Newton on the device ports, adjustable bias supply, compile-time sparsity | Umber (Valve, Fuzz) |
| `TubeMath`, `KorenTriode` | tube currents from shared Hermite tables; Koren's triode with a smooth grid diode (`tubes::`) | Umber (Valve, Fuzz) |
| `TriodeStage` | a common-cathode triode gain stage on `NodalCircuit`, component values from the caller (`tubes::`; validated in Umber's `models/valve/NOTES.md`) | Umber (Valve); Viridian (planned); Inkcap (Crush's Valve) |
| `DkSolver` | nodal DK solver with built-in Ebers–Moll junction and saturating-core ports, state hand-over between rates, Newton cap per instance (default 16; Umber's Class A sets 32) | Umber (Class A) |
| `ClassACircuit` | single-ended class-A transistor stage into a saturating output transformer, switching-event sub-steps, component values from the caller (validated in Umber's `models/classa/NOTES.md`) | Umber (Class A); Viridian (planned) |
| `MagneticCore` | the Jiles–Atherton core of transformers and inductors, SI units, Langevin table (not the tape core above: different units and solver) | Umber (Desk); Viridian (planned) |
| `TransformerStage` | an audio transformer as a WDF with the nonlinear core at its root (validated in Umber's `models/desk/NOTES.md`) | Umber (Desk); Viridian (planned) |
| `LineAmp` | op-amp line stage: soft rail clip in the loop (exact, tabulated), slew limit, input offset | Umber (Desk) |
| `OpAmpClip` | an IC op-amp stage: LineAmp's loop at the chip's loop gain (exact, tabulated in units of the swing); at 4x the caller's rate, on a linear-phase path that runs only near the rails (the output the same to the bit), the input as an interpolating cubic spline, the rails' clip and the slew limit solved exactly on each segment and integrated under a cubic B-spline, the loop's knee under a triangle, the loop's smooth residue under a triangle near the rails (antiderivative antialiasing); `OpAmpClipLanes<2>` runs two channels in one loop, each the same to the bit as alone | Viridian (Console) |
| `Loudness` | ITU-R BS.1770-4 K-weighted mean-square loudness at 48 kHz, offline only (calibration tools and tests) | Umber (Auto gain tables), Mulberry (Drive make-up tables) |
| `FloatCompare` | `isExactly`: an exact comparison where one is meant (a value that did not move, an exact nominal point), without `-Wfloat-equal` | the solvers above |

The circuit stages take every component value from the caller (`ClassAComponents`,
`TriodeStageComponents`, `TransformerParams`, `LineAmpParams`): a plugin keeps its own voicing
(Umber's in its models' `standard…()` functions) and never forks the solver. The first two have
no values of their own: a field left out is NaN, `complete()` says whether all are set, and
`prepare()` asserts it.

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
| `Knob` | rotary control: drag/fine/wheel/keys/typed entry, re-bindable, accessibility; takes the mouse down to just above its printed title (`getHitBounds`: the title's centre less 8 px), so the title's row is the panel's; double-click and Delete return to the parameter's default, or to the view's reset value (`setResetValue`, asked at the gesture, as Slider's double-click return value: Mulberry's A and B, the machine's starting point) |
| `LampButton` | console key, a select key (LED bar) or a toggle key (round lamp); square, wide, compact; latching or momentary; Space or Return clicks it; takes the mouse on the key and 4 px around it (`getHitBounds`), not on the rest of its margin (shadow, focus ring) |
| `ValueBubble` | the value read-out while hovering or dragging (above large knobs, over a deck knob's printed value); one per panel, a child of the panel, and a knob converts its anchor into the bubble's parent, so knobs nested deeper (the decks' trays) place it right |
| `HeaderButton`, `PresetDisplay`, `HeaderBar` | the header rail (`HeaderConfig` per plugin) |
| `InlineDialog` | in-editor prompts (save, rename, delete) |
| `KitLookAndFeel` | popup menus, tooltips (in sections, below), text fields |
| `Tip` | a tooltip in sections, its plain text and markup; `setTip`, `TipWindow` (below) |
| `LockBadge` | the mix lock's padlock after Mix: dim while off, lit while on; a click, Space or Return toggles the lock; takes clicks only in the hit area its placement gives it |
| `ToggleAccessibility` | what screen readers get from an on/off button (`LockBadge`, toggle keys): a toggle button, checked while on, with JUCE's stock value (On / Off), title and help |
| `ReductionStrip` | a panel's gain-reduction strip (Cerulean's and Mulberry's Duck): a slim LED window set into the panel (a key LED's rim and lens), lit from the top down in the plugin's colour by the value, scale and cut-off of the studio meter's reduction bar (`StudioMeters::reductionDbForGain`, 0–24 dB, `minimumShownDb`); dimmed to 40 % and unlit while inactive. The owner calls `tick (active)` from the frame clock; it repaints its own bounds only when the lit length moves a device pixel (at the scale last painted) or the state changes. No mouse, focus or accessibility of its own. `getPaintCount` lets self-tests count real paints |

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
action only if it has an ID), the mix lock and the window size. `HeaderConfig` also carries the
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
double-click to reset."), "Good for a, b and c.", the choices ("L/R: Everything."). Labels and
meanings keep their case as written, since they name controls. The title is left out: it is the
control's accessible name.

**Composing tips.** A plugin's `Texts.h` gives one tip per control for both views; a view adds
the gestures it offers (the panel's drag and detents, the studio's typing, "under Advanced" on a
key whose settings are in the deck). Tips that change with a meaning are set again where the
view relabels (machine, mode, Hold Mode); an on/off tag needs nothing (`State::button`). The
shared keys are tips too: the header's (A, B, copy, Save and the view switch with context; preset
arrows and undo/redo stay one line), the preset field, the padlock, the studio meters.
`HeaderConfig`'s tooltips, `LockBadge::setTooltips` and `StudioMeters` take a `Tip`, which a plain
string converts to.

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
- the frame clock: one `VBlankAttachment` that clamps the frame time (at most 0.1 s), calls the
  view's `animateFrame (dt)` and refreshes the header every 6 frames;
- `PresetManager::onChange` (header and padlock) and the session listener: a session restored
  by the host refreshes the header, calls the view's `sessionRestored()` and then follows the
  session's view.

A view keeps only its own controls and per-frame work; it calls `refreshHeader` when it changes
something the header shows. Switching is immediate (the header is not part of the view it
replaces), never resizes the window, and the header keys keep their places. The session stores
its view (`uistate::view`); a new session opens in the view chosen last (`ViewMode`,
`<plugin>.settings`).

The studio view is built from `StudioControls` (`StudioSlider` rows with typed entry, taking
the mouse everywhere but the empty stretch of the name line, `getNameLineGap`, resetting as
`Knob` does, `setResetValue` included, with the tick under the bar at the reset value; `setDimmed`
greys the whole row, `setValueDimmed` only its value, at the same alpha (Mulberry's Circuit on By
machine: a value the plugin picked); `setAccessibleValueText` gives screen readers a value other
than the printed one ("Valve (by machine)"); both off by default; `StudioToggle`
chips/switches/blocks/segments; `SelectorRow` lists), `StudioMeters` (level bars
plus an optional gain-reduction bar, configured per plugin; `reductionDbForGain` and
`minimumShownDb` are the bar's conversion and cut-off, which the panels' `ReductionStrip` shares) and `studio::drawCard`. Card layout
is the plugin's; the grid (12 px gutters, selector column left, output column right) is shared.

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
- `ParameterUndoRecorder`: records user edits (gestures) only, never automation.
- `sessionState`: write/read/restore the APVTS tree with a version; restore also fixes raw host
  values on switches that `replaceState()` would skip, and gives a stored value that is not
  finite (a damaged session) the parameter's default.
- `UiState.h`: the shared UI state keys (scale, view, preset name, A/B, mix lock).

## Tests and tools

Each plugin's `tools/ui_snapshot` is a snapshot renderer and an editor self-test
(`--selftest`), built on header-only helpers in `testing/`:

| File | Role |
|---|---|
| `UiTestKit` | `check`, mouse events and drags, gesture recorder, parameter helpers, `saveSnapshot`, `brightRows` (where a lit key's LED and label caps sit, for placement checks), `stripPixels` (what a `ReductionStrip` draws in its parent's render: the lit run, anything lit outside its window, the unlit window's brightness) |
| `ScratchSession` | redirects every file written for the user (user presets, the default-view setting) to a fresh temp folder, and deletes it afterwards. Create it before any processor: the `PresetManager` scans its folder when it is built |
| `SnapshotTool` | the tool's `main()` (`runSnapshotTool`): arguments, `--selftest` (exit 1 on a failure), the 8× `--leakcheck`, scenes and timing, `--tips` (only the tooltip sheet: `saveTipSheet` draws the plugin's representative tips with the real `KitLookAndFeel` into `tooltips.png` and `tooltips@2x.png`), all in a scratch session. The plugin brings its scenes, meter seeding, self-test and tips |
| `EditorSelfTest` | the checks of shared editor code, which every self-test runs (`runEditorChecks`): user presets land in the scratch folder, A/B, the mix lock and its padlock (a click, Space and Return lock and unlock in both views, the ⚙ tick and the padlock follow each other, cursor, accessible toggle with its value; per view: a hit area of the kit's minimum holding the glyph, no control of the view, Mix included, taking any point of it, Mix's text field opening clear of it, and the padlock right after Mix for Tab and screen readers), the panel's keys (toggle keys are accessible toggles with their state and value and switch on Space, every lamp's fade settles), tooltips (`checkPlainTooltips`, both views: no tooltip, accessible help or title holds the markup, every stored tip matches its tooltip, and the editor's `TipWindow` shows a tip in sections), and the two views (switching, header keys, session and default view, following a restored session) |

`Tip` has unit tests in Mulberry's suite (`plugins/mulberry/tests/TipTests.cpp`, `[tips]`: markup
round trip, plain text, a plain string as description only, setTip and the window's choice), the
kit having none of its own.

Checks of a plugin's own UI stay in its `SelfTest.cpp`. CI runs every self-test on Linux (a
plugin still on the generic editor has no snapshot tool, and CI skips the step for it). Inkcap's
glass face is not a `PluginEditor` (it uses `EditorController`, `InlineDialog`, `KitLookAndFeel`,
`TipWindow`, `LockBadge` and `SnapshotTool`), so its self-test checks presets, A/B, undo and the
mix lock itself instead of calling `runEditorChecks` (and `checkPlainTooltips` on its face).
`testing/PortableRandom.h` gives seeded uniform and Gaussian test noise that is the same on every
platform. The std distributions differ between libstdc++, libc++ and MSVC; this one follows
libstdc++ draw for draw, so a test signal measured on Linux is the one Windows and macOS see. A
test signal whose measurement sits near a margin uses it (Halite's signals do).

`testing/Allocations.h` is the counter behind every "no allocation on the audio thread" test:
`CountAllocations` counts operator new and its bytes on the calling thread from construction until
`stop()` or destruction, and nests. Its `.cpp` replaces the global operator new and delete (the
unaligned forms), so it is a CMake target of its own, `MyzelAllocations`, linked only by test
executables and tools, each once. It is JUCE-free, for the JUCE-free suites too.

The root `CMakeLists.txt` builds with `-ffp-contract=off` on Clang and GCC: Apple's arm64 Clang
otherwise fuses `a * b + c`, which rounds differently from the Linux and Windows builds and breaks
the bit-exact identity tests.

Test case names are ASCII: ctest hands each name to Catch on the command line, and Windows
re-encodes anything else, so the test matches nothing. Function arguments that read and move the
same object are split into statements: Clang evaluates arguments left to right, GCC and MSVC
right to left.

`tools/ui_diff.py` renders a plugin's snapshots and compares them pixel by pixel with a recorded
baseline: run it before and after any change to shared UI code, for **every** plugin.

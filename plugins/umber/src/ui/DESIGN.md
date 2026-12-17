# Umber UI design

Everything on screen is drawn in code (`src/ui`). No bitmap art is used. The only bundled asset is
the Inter typeface (SIL OFL 1.1, `common/ui/assets/fonts/OFL.txt`).

![Umber](../../docs/screenshots/02-valve-slam-hot.png)

## Identity: studio hardware

The panel should read like a well-made piece of studio outboard: calm, legible, quietly analog.
Nothing on it is decorative. There is no logo, no emblem and no glow effect.

- **Ground:** matte dark umber (deep earth brown) powder coat with a fine grain and a very soft top-left falloff.
- **Silkscreen:** warm cream Inter SemiBold caps. Secondary text is a dim tan.
- **Knobs:** black knurled grips with turned aluminium caps and an off-white pointer inlay. Drive
  is the same knob, just larger.
- **Accent:** one amber, used only for things that are *on*: key LEDs, the selected A/B slot, the
  peak lamp, focus rings and text selection. Everything else is a shade of brown.
- **Keys:** console-style keys in the kit's two roles (`common/DESIGN.md`). The five circuit
  keys pick one: a thin LED bar above the label, a dark slot when off, amber with a little light
  on the cap when on. SLAM (wide), WEIGHT, DELTA and AUTO turn something on and off: toggle keys
  with a round lamp in the bar's place (above the label, left of it on SLAM), a dark lens off,
  amber on. Lamp and label sit centred on the key as a group.
- **Name:** "UMBER" set plainly in the header, small, tracked caps. No mark, no effects.
- **Meter:** a classic cream VU face, the one light surface on the dark brown panel.

The look is original. It does not copy the colours, artwork, layout or knob design of any
existing product.

## Lighting

There is one light source, at the **top-left**, and every element follows it:

- Contact shadows fall down and to the right (`metrics::shadowDx/Dy` × elevation, via melatonin_blur).
- Raised edges (knob rims, key bevels, bezel) are lit on the upper-left and dark on the lower-right.
- Recessed things (wells, the meter window, the pointer inlay, screw slots) are the reverse: their
  upper-left wall is in shadow.
- Knob knurling is shaded by each ridge's *current* angle to the light. When a knob turns, the
  ridges rotate but the highlight stays put. The knob's body, cap and specular highlight are
  cached and never rotate. Only the ridges and the pointer are drawn per frame.
- Glass (meter, preset window) always has its specular highlight on the upper-left.

## Tokens

All tokens live in `Theme.h`:

- `Palette`: every colour (panel, legend, header, knob, accent/LED, meter, feedback).
- `metrics`: the base size (1088 × 580), header height, scale limits, shadow direction, type sizes,
  knob sweep (±135°) and LED fade time (80 ms).
- `layout`: the position of every control (the grid below).
- `Fonts`: Inter Medium (values, menus), Inter SemiBold (name, legends, keys, numerals) and
  Inter Display Black (the VU legend only). They are shared through `SharedResourcePointer`.

Type: legends are SemiBold caps, 12 px, with +0.14 tracking. Scale numerals are 9.5 px (small
knobs), 12.5 px (Drive) or 11 px (MID and SIDE in M/S). Key labels are 10.5 px on every square key,
WEIGHT included (40 px of ink in the 54 px label box; CLASS A takes 43); SLAM's is 13 px. The Drive title is 14 px with +0.30 tracking.
The header name is 12.5 px with +0.26 tracking. Values and menus use Medium 12.5–15 px.

## Layout grid (base 1088 × 580)

```
 0 ┌───────────────────────────────────────────────────────────────────────────────────────┐
   │ UMBER v0.1.0  ‹ [CATEGORY ›    Preset name    SAVE ▾] ›  BYPASS │ A B A→B │ ↶ ↷ │ ⚙      │
50 ├────────────────────────────────┬──────────────────────────┬───────────────────────────┤
   │ STEREO   EMPHASIS   BIAS       │      DRIVE (Ø196)        │   VU meter 256×168        │
   │ 100,178  228,178    356,178    │      centre 608,204      │   at 796,84               │
   │                                │                          │                           │
   │ LOW CUT  HIGH CUT   TONE       │        [ SLAM ]          │   MIX        OUTPUT       │
   │ 100,372  228,372    356,372    │      552,372 112×44      │   860,372    988,372      │
   │                                │ ───── CIRCUIT ─────      │                           │
   │ [WEIGHT]                       │ [REEL][DESK][CLASS A][VALVE][FUZZ]  [DELTA]   [AUTO]  │
   │                                │      keys 58×58, gap 8, rail centre y 498            │
580└───────────────────────────────────────────────────────────────────────────────────────┘
     left block 28–428                centre 444–772             right column 788–1060
```

- Three columns, separated by engraved grooves at x = 436 and 780 (`layout::leftGrooveX`,
  `rightGrooveX`). The left block is a 3 × 2 grid of Ø76 knobs: the top row shapes what the
  circuit sees (Stereo, Emphasis, Bias, ordered towards Drive), the bottom row is the EQ. The
  centre holds Drive, Slam and the circuit selector; the right holds the meter and output.
- **The centre in Stereo M/S.** M/S runs two circuits, so the centre shows two drive knobs of
  equal size instead of the one big Drive. Slam, the circuit keys and everything else stay put;
  outside M/S (L/R, Mid, Side) the centre is the one above, pixel for pixel.

  ```
   444 ─────────────────── DRIVE ─────────────────── 772     heading, y 96
         MID (Ø112)                 SIDE (Ø112)
         centre 522,216             centre 694,216
         0 … 10                     −12  −6  0  +6  +12
                        [ SLAM ]                            552,372 112×44
  ```

  - MID is the `drive` parameter (the Drive knob, restyled and moved), SIDE is `sideDrive`, the
    side circuit's offset from Drive in dB, with a centre detent at 0 ("as hard as Mid").
    Centres 172 apart (`layout::midCentre()`, `sideCentre()`, `twinDiameter`).
  - Both are hero knobs (body, knurling and cap of Drive) with a tighter printed scale than
    Drive's: ticks start 6 past the rim (major 6.5, minor 4), 11 px numerals 16 further out, so
    the two scales' inner numerals keep their distance. Umber draws it (`renderTwinScale` in
    `MainPanel.cpp`); the shared `renderKnobScale` is unchanged. Titles sit 86 below the
    centres; the small DRIVE heading is a section legend like CIRCUIT.
  - SIDE is hidden outside M/S, so it is out of the focus order and the accessibility tree
    while it does nothing.

  ![The centre in M/S](../../docs/screenshots/14-ms.png)
- Each toggle key sits directly under the knob it modifies: Weight under Low Cut, Delta under
  Mix, Auto under Output. All keys share one rail baseline.
- Inside the 58 × 58 keys the LED (bar or lamp) is centred 19.5 below the key's top and the label
  41 (`look.keyLedY`, `keyLabelY`). On a toggle key the lamp, rim included, and the label's caps
  are centred as a group, 14 above and below, and the lamp lands on whole pixels at 100 % and 200 %;
  a circuit key's thinner bar leaves its group 1.5 lower. SLAM's lamp and label sit on the key's
  centre line.
- Stereo is a 4-position rotary switch (`KnobStyle::steps`): L/R, MID, SIDE, M/S, in the order
  of the parameter's indices (M/S was appended, so stored sessions keep their positions). Drag
  snaps, and the wheel and arrow keys move one position at a time.
- Component bounds are snapped to a 4-unit grid. At every menu scale (75/100/125/150/175/200 %)
  they then land on whole device pixels, so the cached layers are blitted 1:1 and stay sharp.

## Controls and interaction rules

| Gesture | Knobs | Keys / buttons |
|---|---|---|
| Drag | vertical. Full range is 260 px (Drive: 320 px). Unbounded: the cursor hides and returns. | — |
| Shift-drag / Shift-wheel / Shift-arrows | ×0.12 (fine) | — |
| Double-click / Delete | reset to the parameter default | — |
| Alt-, Ctrl-/Cmd-click / Return | type a value (parsed by the parameter's own text function) | — |
| Right-click | a menu: Type a value..., then <Name> in the manual (F1) | <Name> in the manual (F1); the key is not pressed |
| F1 (pointer over it, or focused) | its Tip grown into its manual section; F1 again opens the section online | the same |
| Wheel | ±6 % per notch. One host gesture per burst (closed after 350 ms). | — |
| Arrows / PgUp / PgDn / Home / End | step 2 % / 10 % / min / max | Space/Return toggles |
| Hover | shows the value above the knob (over the top of its scale, so the name stays readable), plus a faint ring | brighter key face |

- Tone, Emphasis, Bias and SIDE (Side Drive) have a **centre detent**: dragging through 12 o'clock
  sticks at the centre for a short distance.
- Bypass (header) and Delta (rail) are listening switches: they are not stored in presets or A/B
  slots and do not enter the undo history. Bypass lights in the caution colour (signal red), never
  the amber accent, so a bypassed plugin cannot be mistaken for a selected key.
- Every other edit is wrapped in a host gesture (begin/end) and starts a new undo transaction through
  `ParameterAttachment`. Pending wheel gestures are closed before any other edit, so gestures never nest.
- Keyboard focus shows an amber focus ring, but only when focus arrived by keyboard.
- Accessibility: knobs expose a slider role with a ranged value interface. Screen readers read the
  parameter's own text ("Bright 3.2", "120 Hz") and can type values. Keys are JUCE buttons
  (toggle or radio role) with titles. The meter is a button ("switch Output/Drive"). Drive is
  announced as "Drive", in M/S as "Mid drive"; SIDE as "Side drive", with its tooltip as the
  description.
- Focus runs column by column, each in reading order (explicit, `MainPanel`): Stereo, Emphasis,
  Bias, Low Cut, High Cut, Tone, Weight; Drive, Slam, the five circuits; the meter, Mix (then
  the padlock), Output, Delta, Auto. Slam directly follows Drive; in M/S it is MID, SIDE, SLAM.
  The order is the same in both layouts, and screen readers follow it too.
- **Tooltips** (0.9 s delay) are tips in sections (`common/DESIGN.md`, Tooltips): one per control
  for both views (`Texts.h`), titled with the control's name, saying what it does to the sound and
  how to work it. Drive and MID carry the drag (Drag, Shift for fine, double-click resets) in both
  views; the panel adds where a knob catches with its double-click on Tone and Emphasis (Flat),
  Bias (0) and SIDE (0 dB), since studio sliders have no detent, and the studio's SIDE keeps the
  double-click. A circuit key's
  (and the studio row's) is titled with the circuit and tagged Circuit: what it sounds like, and what
  it is good on as "Good for" tags (`circuitTip`, from the table the studio's circuit note is
  composed of, so the note reads as before). Stereo lists its four positions as choices; Emphasis's
  ends, Bias's per-circuit caveat, Weight's dependence on Low Cut, Auto's off state and Delta's use
  are context. In M/S, MID is titled Mid drive (it drives the sides too, adjusted by Side) and SIDE
  Side drive (an offset from Drive in dB; 0 drives both the same), both tagged Stereo M/S; the tip
  is set again where the view swaps its centre or head (`showCentre`, `showHead`), so it follows
  Stereo whatever changed it. SIDE's accessible description is its tooltip. The toggle keys and
  switches (SLAM, WEIGHT, AUTO, DELTA, Bypass, the padlock) carry an On/Off tag that follows the
  key. The VU meter's says what it shows and that a click switches; the studio meters' that a
  click resets the peaks.
- **The manual in the Tip** (#75; `common/DESIGN.md`, *Tooltips*, *The grown Tip*): every tip names its
  control's entry in `ManualMap.tsv` (the parameter's ID, MID's `drive`; `vuMeter`, `meters`; the kit header's
  `ab`, `save`, `view`, `preset`; Bypass, ⚙ and the padlock `bypass`, `settings`, `mixLock`) and ends in its Manual
  line. The knobs and keys link their section under *Controls* (*Drive section*, *Into the circuit*, *EQ*,
  *Output*, *Header*); the circuit keys and rows *The circuits*, whose three-column table the card draws with the
  key's own circuit marked. F1 grows the tip under the pointer or in focus into the card, 340 px, right of the
  control or left of it; a knob's or a row's right-click is a menu with Type a value... and the manual entry, a
  key's right-click only the entry. The VU meter's right-click offers the entry and leaves the meter as it is. While it is open, the pointer resting 0.9 s on another control moves the card there, or closes it where that control has no entry (common/DESIGN.md, *Tooltips*, *The grown Tip*). On macOS, and in any host that keeps F1, F1 may never arrive (the plugin does not ask the host for keys): the right-click entry is the way in.
- **Host check (REAPER, Ardour): pending.** F1, F1 again, Escape, the right-click entry and a click on another
  control, in both views, in M/S and at 75 %: the result goes here once the maintainer reports it.
- Weight's LED dims to 28 % when Low Cut is Off, because Weight has no effect then.

## Animation

The frame clock is the editor's single `VBlankAttachment` (`PluginEditor`), which calls the
shown view each frame with the clamped frame time. On the panel, each frame:

1. **Key LEDs** fade towards their state with τ = fade / 3 (about 95 % in 80 ms). They are
   steady: no flicker and no level-dependent brightness.
2. **VU meter**: a second-order needle model (ζ = 0.79, ωn = 13.2 rad/s). It reaches 99 % in about
   300 ms with about 1.2 % overshoot, and the scale is voltage-linear like a real VU. 0 VU =
   −18 dBFS for Output and −12 dBFS for Drive. The peak lamp lights when the output peak reaches
   −0.1 dBFS (held 0.6 s). Click the meter to switch modes. The mode is saved in the UI state.
3. **Centre layout** follows Stereo (one atomic read per frame, `MidSideFollower`). On a change
   the panel takes a snapshot of the centre (`layout::centreSwapArea()`, the column between the
   grooves above Slam, at the physical scale it was last painted at), switches the layout and
   fades the snapshot out over the new centre in 180 ms (`metrics::legendFadeSeconds`, eased,
   the old leaving a little faster, as the relabel crossfades in Cerulean and Mulberry). Only
   that area repaints, and only during the fade; then the snapshot is released and the frames
   stop repainting. While Drive or Side Drive is being edited (an open host gesture: a drag, a
   wheel burst; or a value being typed) the change waits until the edit ends, so a knob never
   moves or vanishes under the mouse, and a text field is never moved, clipped or committed
   half-typed by a swap. Gestures are counted per parameter: a preset load, A/B switch or undo
   inside a wheel burst sends its own begin/end, and its end does not release the layout. The
   editor opens in the right layout, without a fade.
4. Every 6 frames Weight's LED follows Low Cut, and the editor refreshes the header: preset
   modified flag (and SAVE) and undo/redo availability.

Each element repaints only its own bounds, and only when its visible state changes by more than a
small threshold. The frame logic costs well under 1 µs and allocates nothing.

## Rendering and caching

`drawing::CachedLayer` renders static artwork into an image at the **physical** pixel scale
(editor scale × display scale). It re-renders only when that scale or the size changes. Cached:
the whole panel (ground and grain, scales, legends, wells, screws; one layer per centre layout,
only the shown one kept: the hidden one, 40 MB at 200 % on a 2× display, is released when the
swap's fade ends, since the fade plays from its own snapshot, and rebuilt on the next swap), knob
bodies and caps,
key faces, the meter bezel, face and glass, the header rail and name, and the preset window. Images are drawn with an explicit opacity: JUCE otherwise uses the current
colour's alpha.

Measured with the snapshot tool (Release): a full warm repaint takes about 2.9 ms at 1× and
9.4 ms at 2×. A cold repaint, which builds all caches, takes about 30 ms at 1× and 105 ms at 2×.
A cold repaint happens only on open or resize.

## Scaling

The editor holds the shown view (`MainPanel` or `StudioPanel`) at the base size, with its header,
dialog and mix-lock padlock over it, and scales them together with `AffineTransform::scale`. The
window is resizable with a fixed aspect ratio, from 75 % to 200 %. The ⚙ settings menu offers
75–200 % in 25 % steps, with the realtime and offline-render quality and the mix lock above them. The scale is stored in `getUiState()` and restored on open.

## Presets, A/B, undo

- `FactoryPresets.cpp` has 38 factory presets compiled into the binary, in seven categories:
  Utility, Drums, Bass, Vocals, Guitar & Keys, Mix Bus, and Lo-Fi & Destruction.
- User presets are XML files (`<UmberPreset name=… drive=… …/>`) in
  `~/.config/Myzel Audio/Umber/Presets` (`userApplicationDataDirectory`). The menu can save, save
  as, rename, delete, show the folder and rescan. Dialogs are drawn inside the editor
  (`InlineDialog`), so no OS windows are opened.
- Presets cover the sound parameters only (including Stereo, Side Drive, Emphasis and Bias).
  Quality, Render, Bypass and Delta are session settings. A preset that predates a parameter
  loads it at its default, so nothing from the previous sound leaks through.
- Loading a preset is one undo transaction. Every parameter change is sent as a host gesture.
- A/B keeps two snapshots in the UI state. The active slot is always the live sound. Switching is
  undoable. "A→B" copies the live sound to the other slot.

UI state keys (`UiState.h`, never rename): `scale`, `meterMode`, `presetName`, `presetIsUser`,
`abActive`, and the `SlotA` / `SlotB` children.

## Two views

The editor has two faces with the same parameters, presets, A/B and header: the **panel**
(everything above) and the **studio** view. PANEL | STUDIO in the header switches between them;
the session remembers its view, and a new instance opens in the view chosen last
(`Umber.settings`). Both views have the same base size, so switching never resizes the window,
and the header keys keep their places.

The studio view is a flat workstation screen in Umber's colours (`Theme::studio()`: near-black
umber cards, cream text, the amber accent; Bypass in signal red). Every control shows its exact
value and accepts typed values; nothing is hidden.

```
 50 ├──────────────┬───────────────────────────────────────────┬───────────────┤
    │ CIRCUIT      │ DRIVE 7.5 (M/S: MID 7.5 SIDE +4.0) [ SLAM ]│ OUTPUT        │
    │ 1 REEL  Tape │ BIAS ────────●───   EMPHASIS ──●──────     │  IN DRIVE OUT │
    │ …            │ FUZZ: a sentence on the selected circuit   │  ▌▌  ▌▌  ▌▌   │
    ├──────────────┼─────────────────────┬─────────────────────┤               │
    │ LISTEN       │ INPUT               │ TONE                │ MIX ───────●  │
    │ AUTO   (on)  │ STEREO  L/R…M/S     │ HIGH CUT            │ OUTPUT ──●──  │
    │ DELTA  (off) │ LOW CUT ──● [WEIGHT]│ TONE                │               │
580 └──────────────┴─────────────────────┴─────────────────────┴───────────────┘
```

- The circuit list replaces the five keys: a row per circuit with a word on its character; the
  Drive card names the selected circuit and says what it sounds like and what it is good on (its
  tooltip's text).
- Drive is the Drive card's headline value (drag it, or click to type). Slam sits next to it.
- In Stereo M/S the Drive card's headline splits as the panel's centre does: MID (Drive) and,
  40 to its right, SIDE (Side Drive, the offset in dB, `studio::sideHero()`). Outside M/S, SIDE
  is hidden and the head reads DRIVE, as before M/S existed. The switch follows Stereo on the
  next frame, waits like the panel's while Drive or Side Drive is being edited or typed, and is
  instant, as the studio view's other changes of meaning are (the circuit note on a new circuit,
  Weight's greying): only a label changes and one value appears. The panel crossfades because its
  whole centre is redrawn; the studio view relabels without fades. The view opens in its final state (head
  and Weight's greying are set in the constructor).
- Weight is a small key at the end of the Low Cut bar, greyed out while Low Cut is off.
- The meters show the input, the level hitting the circuit (after Drive and Slam) and the
  output: RMS bar, peak-hold line, peak read-out (click to reset).
- The padlock after MIX shows the mix lock, as on the panel.

The padlock (`LockBadge`, the editor's) follows the MIX legend in both views: dim while the mix
lock is off, lit while it is on (`legend` on the panel, `text` in the studio). A click, Space or
Return toggles the lock, as the ⚙ entry does; it is a toggle button for screen readers and comes
right after Mix in the focus order. Its 24 × 24 hit area hangs from just above the MIX legend
towards DELTA on the panel, and is the empty stretch of Mix's name line in the studio
(`common/DESIGN.md`).

## Files

| File | Role |
|---|---|
| `Theme` | Umber's colours (kit palette, VU meter extras), panel finish, layout grid |
| `NeedleMeter`, `VuBallistics` | VU meter |
| `Header` | Umber's header: name, texts and its settings entries (quality); the rail itself is the shared `HeaderBar` |
| `FactoryPresets` | the factory presets and Umber's preset format (`presetFormat()`); the preset and A/B logic is shared (`common/plugin/`: `PresetManager`, `AbCompare`) |
| `Texts` | the circuit table (the studio's circuit note, the circuit tips with their good-for tags) and taglines; tips, one per control for both views, and the panel's detents (`catchesAt`) |
| `ManualMap.tsv` | each control's link into `docs/MANUAL.md`, embedded with it (`docs/MANUALS.md`; `common/DESIGN.md`, *Manual*): every ID a tip names |
| `MainPanel` | the panel view: composition, lamps and meter per frame |
| `StudioLayout` | the studio view's layout grid |
| `StudioPanel` | the studio view: composition, meters per frame |
| `MidSideFollower` | when a view switches to or from its M/S layout (Stereo, waiting for Drive and Side Drive gestures) |
| `UmberEditor` | the `PluginEditor` with Umber's two views and header |

From the shared kit (`common/ui/`): `Drawing` (cached layers, legends, screws, recesses, shadows,
grain, glow), `PanelArtwork` (the static front panel), `Knob`, `LampButton`, `ValueBubble`,
`HeaderButton`, `PresetDisplay`, `InlineDialog`, `HeaderBar`, `KitLookAndFeel` (popup menus, tooltips,
text fields), `Tip` (tooltips in sections), `ViewMode`, and for the two views `PluginEditor`, `EditorController`, `EditorView`,
`StudioTheme`, `StudioControls`, `StudioMeters`, `LockBadge`.

## Snapshot tool

`docs/screenshots/` keeps only the scenes the docs and the website show; `tools/release.py screenshots umber`
re-renders them through oxipng (`docs/RELEASING.md`, *The screenshots*).

```
cmake --build build-ui --target UmberUiSnapshot
xvfb-run -a -s "-screen 0 3000x2000x24" build-ui/plugins/umber/tools/UmberUiSnapshot_artefacts/Release/UmberUiSnapshot <scratch dir>
… UmberUiSnapshot --selftest              # drag/fine/reset/wheel/detent/a11y/undo/presets/A-B/mix lock/scale/focus order/studio view/M/S layout/tooltip checks/manual view contrast/grown Tip
… UmberUiSnapshot --leakcheck             # open/close the editor 8× (use a Debug build for the leak detector)
… UmberUiSnapshot <dir> --tips            # the tooltip sheet only: tooltips.png, tooltips@2x.png
```

The self-test's tooltip checks: every tooltip has sections but the preset arrows, undo and redo
(both views, and both again in M/S); the circuit keys and rows are titled with their circuit and
tagged Circuit, with good-for tags; MID and SIDE are titled and tagged Stereo M/S in M/S, their
plain text too, and Drive's tip comes back outside M/S, whether Stereo changed by automation or
with a gesture waiting; Tone catches at Flat on the panel only; Stereo lists its choices; the
toggle keys' On/Off tag follows the key and stays out of the plain text; and the shared checks
(`checkPlainTooltips`, also in M/S). `--tips` draws every circuit's tip, Drive, MID, SIDE on the
panel and in the studio, Stereo's choices, Tone's detent, Emphasis, Bias, the toggles on and off,
the VU meter, the studio meters, Bypass, the mix lock, the settings and a plain string. Scene 17
(SIDE hovered) shows the tip in sections, as the editor's tooltip window does, with its Manual line. The grown
Tip's checks are the kit's (`checkTipManual`: both views, at 75 and 100 %); scenes 20–24 show it: 20 the Reel
key's, its row marked, with @2x; 21 Bias's at 75 %; 22 the studio's Emphasis with @2x; 23 the studio's Auto at
75 %; 24 a sheet of tips with their Manual line.

The xvfb screen must be larger than the editor. On the default 640 × 480 screen, JUCE constrains
the window and the snapshots come out at 75 %. The tool writes user presets and the default-view
setting to a scratch folder only, never to the real ones (`ScratchSession`). CI runs the
self-test on Linux.

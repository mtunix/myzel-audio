# Galena: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Kept local beside PLAN.md (.gitignore). Read it when PLAN.md or
a NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Milestones

- **F1 grows the help card into its manual section (#74), 2026-12-16: built, awaiting the maintainer's look at the cards.** The help card ends in Manual › F1 where the map has the
  control; F1 grows it into the kit's manual card, which it stands aside for (Settled 125, and 126 awaiting review); right-click items; ⚙ ›
  Help's Manual ↗. `ManualMap.tsv` filled for all 24 help IDs (Mode to its *Controls* row, *The four modes* under
  See also). Self-test 189 checks; scenes `23-manual-*` (Auto Gain's section, Ceiling's row; Dark, Light; 920 × 560
  and 760 × 420). Not yet: a host run of F1. Review fixes, the same day: the card placed from its control on every
  resize and closed when it hides; the scope's card keeps its section and the scope's top edge; the value
  follows while open; placement and the card's levels unit-tested (`[manualplacement]`).

- **Released in Myzel Audio 0.3.0, 2026-12-14** (tag `release-0.3.0`, 1ab4749): Galena 0.1.0, its
  first release, in the installers for Linux, Windows and macOS. The tag's run failed twice before
  it passed, both in the Linux build container (ubuntu:22.04) and neither in the plugins: it had no
  `patch` for the JUCE LV2 patch (47d833b), and Docker's 64 MB `/dev/shm` failed two of Calcite's
  pairing tests (1ab4749, `--shm-size=1g`).
- **CI on Windows and macOS (#54), 2026-12-11.** Four causes, each fixed: (1) `chain/EngineDesign.cpp`'s group
  delay passed signed taps to `std::polar` as the magnitude, which libc++ answers with NaN, so Minimum's D(M),
  latency, pads and every gate on them were NaN on macOS (NOTES, *Latency, as built*); now tap times a unit
  phasor, as in three tests; (2) the ADAA reference was exact only in an 80-bit long double, double on arm64
  macOS and MSVC: now exact in double everywhere (NOTES, *Gates*, the ADAA self-test, with figures); (3)
  `tools/ui_snapshot` called `clock_gettime` unguarded, which MSVC lacks: Linux only, wall time elsewhere, as
  Halite's; (4) five test names held −, … or ·, which Windows re-encodes between ctest and Catch: ASCII now,
  and the root ctest checks every name (`tools/check_test_names.py`, `common/DESIGN.md`). No tolerance
  changed. Windows and macOS to be confirmed on CI.
- **Final stages against the safety clip (#52), 2026-12-11** (study; NOTES, *Final stages against the safety
  clip*; `GalenaMeasure finalstages --out DIR`, CSVs not committed): polyBLAMP, the look-ahead limiter on sample
  and BS.1770-5 true-peak readings (H 8–480, with and without a 50 ms release) and margins of 1–12 dB, every
  rate, filter, mode and factor, on sines and programme; the shipped chain unchanged. polyBLAMP rejected as the
  safety clip's correction (deferred for Off). **#48 is the user's choice between a margin** (Linear 2–3 dB,
  Minimum 4.5 dB: gate −62.3 … −97.7 dBc at 4×; level −1.1 … −3.1 dB; no latency, no gain riding, true peak not
  held) **and a true-peak limiter** (H = 32, 50 ms release: gate −59.9 … −61.1 dBc at 44.1 kHz but −32.6 / −26.7
  at 48 kHz, under Settled 41's 15 dB bar and worse than the clip at 8 kHz; −65.8 … −72.0 far from the tone;
  level −0.14 … −1.06 dB; +38 samples; BS.1770 true peak ≤ +0.005 dB as measured, so #51 would need no second
  stage). Recommended the limiter, on level and true peak; a far-figure gate (±100 Hz guard) would hide
  near-harmonic aliasing too, a listening decision. Not measured: aliasing on programme, listening, CPU (load 9;
  cost structure 48 multiply-adds per sample and channel plus O(1)).
- **Final-stage candidates for listening (#55), 2026-12-11** (`GalenaMeasure finalstages-listen --out DIR`;
  NOTES, *Final stages against the safety clip*): today, the margins and the true-peak limiter as WAV files, as
  rendered and RMS-matched, for #48's choice by ear; the shipped chain unchanged.
- **The oversampling filter's floor (#47), 2026-12-11** (Settled 121): M1's 3 dB gap to the study traced to the
  pad, which puts two leaks through JUCE's stage 1 (−109.5 dB) in phase at 12 kHz; Linear now runs Galena's own
  equiripple half-band FIRs at JUCE's lengths (`clip/HalfBand.h`, behind a `Resampler` interface; Minimum stays
  JUCE's IIR), latency unchanged. **`GalenaMeasure all --jobs 2`** (full grids, load average 9–12): 4 095 gated
  rows, every one passes; aliasing at 16× −117.1 dBc worst (Linear, Hard, 44.1 kHz; M1 −110.9, the study
  −114.0), the limits tightened to 16× and 32× −114 dBc, 8× Soft / Smooth / Warm −110 / −108 / −110; latency as
  tabled at every rate; passband ±0.0072 dB; Delta −129.3 dB worst; clicks ≤ −89.4 dB; the four 4× Linear
  goldens re-recorded; tests on the taps' stop bands and on the stages against direct convolution. **Galena's
  ctest 98 of 98; `GalenaTests` 98 test cases, all pass.** Not measured: perf (load above 2; NOTES, *Linear's
  own stages*).
- **Input, Auto Gain and Learn, the docs and the final checks, 2026-12-11**: the manual (Bypass at the same peak
  with Input learned, Auto Gain counting on the peaks reaching the Ceiling, Delta's level with Input, p / c − 1 / g
  on and g · p − c off, the Tip on level matching, idle identity with Input, the limits), the release notes, the
  README, the CHANGELOG's Galena bullet, the root README's Galena line, the site's Galena card, the social
  preview re-rendered (Galena's tile shows Input and Learn, looked at). The demo (`tools/demos/galena.json`,
  `site/audio/galena`) stayed then (Input 0 dB, its source peaking at −0.24 dBFS); re-made later the same day on a
  new song at Ceiling −9 dB (Settled 123). On `build-galena` as built: **Galena's ctest 96 of 96**;
  **`GalenaMeasure all --jobs 2`** (full grids, 118 s, load average 4–5): 4 095 gated rows, every one passes
  (selftest 29, ceiling 272, residue 136, aliasing 136, passband 74, autogain 476, delta 408, clicks 2 428,
  latency 120, determinism 16; goldens −273.1 dB; Delta with Input +7.5 dB −130.7 dB worst, Input sweeps
  −89.5 dB, Auto Gain within 2.9·10⁻⁶ dB, Auto Gain off under Input steps 1 × c); **`GalenaUiSnapshot --selftest`
  140 checks, PASS**; **scenes PASS**, the 14 kept screenshots byte-identical, the editor 1.66 % of a core at
  200 %; **pluginval strictness 10** passes on VST3 and LV2, **clap-validator 0.4.1** 32 passed, 0 failed,
  1 warning (`state-invalid-random`, the known one), 11 skipped; the Standalone runs 12 s under xvfb with no
  output; `tools/package.sh galena build-galena` writes `dist/Galena-0.1.0-linux-x86_64.tar.gz` (30 MB), its
  `install.sh` installs into a scratch `HOME`; `tools/release.py check` 0 errors, 0 warnings (scratch `HOME`
  for everything that loads the plugin). Not done: perf (load average 4–5, over the void rule's 2), a DAW, the
  Learn button's latched look in the light theme, ThreadSanitizer.
- **Input, Auto Gain and Learn, review fixes, 2026-12-11** (Settled 117–120): g · c' never over c
  (`quotientCeiling`, one float step down where the quotient's rounding would pass it; Input 0 dB untouched);
  Learn rounds Input down to the step; Learn's undo step its own, recorded at its end, with undo and redo ending
  Learn first and Learn's button closing the Input knob's burst; `LearnPeak`'s atomics asserted lock-free; a non-breaking
  space in Learn's help ("0 dBFS" on one line, looked at); the scope's fixed scale with Input as drive written
  down. **`GalenaTests`: 96 test cases, 9 115 426 assertions, all pass** (new: every static Ceiling × Input pair
  and 200 000 random ones, none over c, 17 388 stepped; Learn's reset across two threads, 2 000 rounds, no stale
  read). Quick gates (`--jobs 2`): selftest 29, determinism 16 (goldens −273.1 dB, unchanged), ceiling 64,
  autogain 104, delta 96 (worst −131.5 dB), clicks 248 (Δ³ ≤ 1.071×), all pass; **full** `autogain` 476 and
  `ceiling` 272 pass, the Auto Gain off rows under Input steps now exactly ≤ 1 × c with no tolerance (were
  1.0000001 × c). **`GalenaUiSnapshot --selftest`: 140 checks, PASS** (7 new: Learn with a Mode change inside it
  two undo steps, a key burst then Learn "BEBE" and two steps, Ctrl/Cmd+Z and the header's Undo ending Learn and
  undoing it, redo); scenes PASS, the 14 kept screenshots byte-identical to the new renders. Not done:
  pluginval, clap-validator, the clicks and delta full grids, perf.
- **Input, Auto Gain and Learn, the editor, 2026-12-11** (Settled 114–116): the control bar in the signal's order with
  the Input disc (bipolar, open focus ring) and Learn (a latched button beside it); Learn in the editor (one gesture
  and, for its writes, one undo step; ending on a second press, the editor closing, the Input knob or Input moved
  by anything else; listening in Bypass; nothing under −60 dBFS); Auto Gain's read-out −Ceiling − Input dB with
  its sign; help for Input and Learn, Auto Gain's and the scope's reworded; the minimum window 760 × 420 (720
  could not hold six cells). The scope needed no change: the feed carries the signal after Input (Settled 111),
  and an Input change redraws nothing of the past. **`GalenaUiSnapshot --selftest`: 133 checks, PASS** (28 new:
  the layout at 760 × 420 and 760 × 900, Tab through Input and Learn, Learn checkable, Input's value interface, the
  Input knob's focus ring at 1x and 2x, Auto Gain's read-out over both ranges, Input turned up redrawing nothing
  of the past then pushing a quiet programme into the Ceiling (3 298 px removed, Clip 3.0 dB), Input's keys and
  drag one gesture and one undo step, Learn on a sine at exactly −10 dBFS setting +10.0 dB with one gesture and
  one undo step, a quiet groove (4 values, ending at +8.2 dB) still one undo step, Bypass (+16.0 dB from
  −16 dBFS), silence, the knob and an outside write ending it, a Mode change leaving it, the editor closing
  ending its gesture); **scenes: PASS**, two runs byte-identical (35 PNGs, two new: `21-input-learn-dark`,
  `22-input-drive`), every one looked at; 14 kept in `docs/screenshots` (the 13 regenerated, `21-input-learn-dark`
  added). **Editor cost at 200 %**: 1.53–1.54 % of a core (frame clock 0.005 ms, repaints 0.251 ms a frame; the
  scope 0.230 ms, the meters 0.041 ms), idle and silence 0 repaints in 600 frames; warm full repaint 1.18 ms at 1x,
  1.88 ms at 2x (load average 3.6–4.3). `GalenaTests` 94 test cases, 9 105 575 assertions, all pass; the whole
  `build-galena` builds with no warning; **pluginval strictness 10** passes on VST3 and LV2 (scratch `HOME`).
  Docs: `src/ui/DESIGN.md`, `docs/MANUAL.md` (*Input and Learn*, Auto Gain, the guarantee, the signal flow, the
  measured figures), `docs/RELEASE_NOTES.md`, the README. Not done: clap-validator; the social preview
  (`docs/brand/social-preview.png`, outside the plugin) still shows the bar without Input; a real window and a DAW.
- **Input, Auto Gain and Learn, the DSP, 2026-12-11** (the user's decision, Settled 108–113; the editor's
  Input knob, Learn button and Auto Gain read-out follow): the parameter `input` (first in the host order,
  hint 1; older sessions and presets load 0 dB), c' = c / g through the existing chain, the gain after the
  clip 1/c or g, separate glides for c and g, the feed on the Ceiling's scale, Learn's peak
  (`resetLearnPeak()`, `learnPeak()`, `params::inputForPeak`, `params::autoGainDb`). **`GalenaTests`: 94 test
  cases, all pass (10 new: `[input]`, `[learn]`, Learn's mapping, Auto Gain's amount); Galena's ctest 94 of
  94; goldens unchanged (−273 dB), identity unchanged.** `GalenaMeasure all --quick` every gated row passes;
  **full grids** (`all --jobs 2`, 118 s, load average 5.5–5.8): 4 095 gated rows, all pass (M1: 3 031). New
  rows' worst: Auto Gain −Ceiling − Input dB within 2.9·10⁻⁶ dB (off: 0 dB within 5.2·10⁻⁷) over 752 Ceiling
  / Input pairs; output peak under Ceiling and Input steps 1.000000 of the input's, with Auto Gain off under
  Input steps 1.0000001 × c; 0 samples over c' or off the c / g asked for; Delta at Input +7.5 dB −130.9 dB;
  Input sweeps −89.8 dB (Auto Gain off) and −107.2 dB (on), Ceiling sweeps −89.6 on the same run; Input glide
  crest −72.9 dB, c' at 99 % in 20.33–20.36 ms, Δ³ ≤ 1.08×. The user's case (`ChainTests`): a −10 dBFS bus,
  Input +10, Ceiling −6 comes out at −10.000 dBFS with Auto Gain on, −6.000 off, Bypass −10.000.
  `GalenaUiSnapshot --selftest` PASS (105 checks, scratch `HOME`; the editor unchanged). Not done: perf (load
  average 4–6, above the void rule's 2: Input adds per host sample a glide step, a division, a multiply per
  channel in the feed and Learn's compare, and two 128-sample history shifts per internal block, next to the
  oversampled curve; not measured), pluginval and clap-validator (the processor and parameters changed;
  for the manager's final gate), the manual (with the editor).
- **M3 final gate passed 2026-12-11** (the working tree: 639b992 plus M3's uncommitted docs, release and site
  files): a fresh build of every plugin in `build-galena-full` (non-LTO, 4 226 steps, no warning from Galena or
  the workbench kit); `ctest` 1 940 of 1 940 passed in 19.4 min (Galena's 84 among them); **pluginval strictness
  10** passes on Galena's VST3 and LV2 (scratch `HOME`); the UI self-tests pass: `GalenaUiSnapshot` (105 checks),
  `HaliteUiSnapshot` (274) and `CalciteUiSnapshot` (82), each 0 failures; `tools/release.py check` 0 errors,
  0 warnings. Still open before tagging: the CI run on three systems, a DAW run, the listening pass.
- **M3 reviews (docs, release) fixed 2026-12-11:** the manual says how loud Delta gets at a low Ceiling (and in
  Quick start, *Limits*, the release notes' *Known issues*), that the session saves Delta and Bypass, that the
  buttons take Return (Space too since #45, Settled 122), the idle identity's condition (Ceiling and Output at 0 dB; also the release
  notes), the editor's CPU as the drawing alone, Delta's CPU as totals; a *Tips* section (where, level-matching
  from the listening kit's figures, the factor, Minimum phase, Hard); the signal-flow diagram with Bypass joining
  at the end. The README lists `[processor]`; `tools/demos/README.md` gives Galena's −20 LUFS input and render
  oversampling; the social preview's text follows its tiles (re-rendered, looked at); the root README notes
  Galena has not been in a DAW. PLAN's Delta CPU now quotes NOTES. Settled 107. **Before tagging 0.3.0:** a
  green CI run on all three systems after the push (no MSVC or Apple build of M1–M3 yet; the release notes'
  "built by CI" rests on it), and the untracked files of M3 (`plugins/galena/docs/`, `site/audio/galena/`,
  `tools/demos/galena.json`) in the commit.
- **M3, part 2 (Galena in the 0.3.0 release) done 2026-12-11:** `docs/RELEASING.md` sections 1–4, *A plugin
  released for the first time*. `installer/plugins.tsv` gains Galena after Calcite; `tools/release.py prepare --bump
  halite=patch --no-render` (a0837b6's decisions replayed) wrote only the changelog intro's link, every other
  plugin's version, notes and Status line and `installer/VERSION` (0.3.0) unchanged (checked against copies taken
  before). By hand: the `## 0.3.0` changelog line and a Galena bullet; the root README (*The plugins* with its
  manual, out of *In the works* and *In development*, the banner's alt text, the presets sentence); the site (the
  tools lane's roster entry, Available, and a card with the 2× default shot in Light and Dark, the demo and the
  manual), `tools/site.sh`; the issue forms; the social preview (Settled 105, re-rendered and looked at);
  `DEVELOPMENT.md`'s stage loop; the release notes' glibc (Settled 106). **The demo** (Settled 104;
  `tools/demos/galena.json`, `GalenaDemo` from `build-galena`): every version at −20.9 LUFS after matching, Dry
  peaking −1.0 dBFS, the four modes −6.5 to −6.7 dBFS, Delta −38.4 LUFS peaking −1.3 dBFS; unmatched, the modes
  play 5.5–5.7 LU louder than Dry at the same peak. The site built (`tools/site.sh build-site`) and looked at in
  headless Chrome at 1440 px and 390 px. `tools/release.py check`: 0 errors, 0 warnings. Not done here: the full
  gate in `build-dev` and pluginval on the other plugins (no code changed in M3), a listen to the demo by ear,
  Windows and macOS (CI has not built M1–M3), a DAW run, the listening pass.
- **M3, part 1 (Galena's docs and checks) done 2026-12-11:** `docs/MANUAL.md` (the window, every control, the
  modes, Auto Gain, Delta, oversampling with the latency table and CPU, the Ceiling guarantee and its limits,
  presets, settings, keyboard, technical details and measured figures, limits), `docs/RELEASE_NOTES.md` (*0.1.0:
  the first release*, in the form `tools/release.py` checks and `prepare` leaves alone), the README in the
  siblings' form with its `Version 0.1.0` Status line; decisions Settled 99–102. Checked on the committed code
  (639b992, unchanged by M3): Galena's ctest 84 of 84; `GalenaMeasure all --jobs 2` (full grids, load average
  3.5–4.9) every one of 3 031 gated rows passes, as M1; `GalenaMeasure latency` at all six rates as *Latency*;
  **clap-validator 0.4.1** on the CLAP: 44 tests, 32 passed, 0 failed, 11 skipped (no 64-bit audio, note ports,
  preset discovery or port configs), 1 warning (`state-invalid-random`: random bytes load, the CLAP wrapper's,
  as Halite's), the denormal check passed; **pluginval strictness 10** passes on the VST3 and the LV2 (scratch
  `HOME`); the **Standalone** under Xvfb with a scratch `HOME`: its window ("Galena Clipper", 928 × 624) up after
  10 s with no audio device, ended by SIGTERM (status 143), no crash output, its settings file written; the
  **tarball** (`tools/package.sh galena build-galena`, from the non-LTO dev build): VST3, CLAP, LV2, the
  Standalone, LICENSE, NOTICE, LICENSES.txt (AGPLv3 and the fonts' OFL), README and the manual; its
  `install.sh` into a scratch `HOME` put all four in `~/.vst3`, `~/.lv2`, `~/.clap`, `~/.local/bin`, and
  `--remove` took them out. `tools/release.py check` unchanged (0 errors: Galena is not in
  `installer/plugins.tsv` yet). Not done here: the release lists (`installer/plugins.tsv` and the rest of
  `docs/RELEASING.md` *A plugin released for the first time*), a DAW run, the listening pass, Windows and macOS
  (M1 and M2 never ran on CI: only M0 is pushed), a real-window editor timing.
- **M2 done 2026-12-11** (the editor, then two independent reviews, visual and code, and their fixes): layout A
  on the workbench kit as `src/ui/DESIGN.md` describes it: the kit's header; the toolbar with the scope's
  window, Live, Render and Filter showing the factor in effect and the latency; the scope (the input mirrored,
  the kept signal in two tones, what the clip removes in the accent, the Ceiling's two draggable lines and
  chip); Clip and Out meters; the control bar (Ceiling, Mode, Auto Gain and its gain, a bipolar Output, Delta);
  the help card in place of a status line; free resizing from 720 × 420, Dark, Light and System, Tab order and
  accessible names. *Open* 3 closed by Settled 81 (`SessionSnapshot`; the at-rest byte tests are the evidence,
  the concurrent test a smoke test); decisions Settled 81–98. Two additive kit changes on `RingKnob`,
  `setArcOrigin` (Settled 89) and `setOpenFocusRing` (Settled 98, after the audit): each time
  `tools/ui_diff.py` against baselines recorded before it, Halite's 33 and Calcite's 24 images identical,
  `HaliteUiSnapshot` and `CalciteUiSnapshot --selftest` PASS after; `common/DESIGN.md` updated. Review fixes: the scope's
  envelope 40 ms up to each column's end (20 ms centred drew a comb at the bass period; Settled 85), the
  history drawn with the knee and Bypass each record was read under (Settled 96), no repaints with silence
  playing (Settled 97), Clip dimmed in Bypass (Settled 87), Clip's hold line in the full ink (Settled 88),
  Auto Gain's figure `secondary` while off (Settled 90), the latency box fixed so the fields never move
  (Settled 91), deterministic scenes (Settled 94), the self-test's UTF-8 names. **`GalenaUiSnapshot
  --selftest`: 105 checks, PASS** (new: a steady 30 Hz sine's top edge flat within 1 px, shown to fail at
  20 ms with 26 px; Bypass and a Mode switch leaving the past; silence playing repaints nothing, shown to fail
  without Settled 97; a new rate with the editor open; the knobs' focus rings clear of their read-outs at 1x
  and 2x, shown to fail with the kit's full ring); **scenes: PASS**, two runs byte-identical; all 33
  scene PNGs looked at after the fixes (both themes, 75 to 200 %, the minimum, narrow, wide and XL sizes,
  every mode, a low Ceiling, Delta, Bypass, Auto Gain off, a quiet programme, mono, the help card, the menus,
  32× at 96 kHz, Minimum phase, focus); 13 kept in `docs/screenshots`. **Editor cost at 200 %** (image
  timing, the programme playing, load average 4.5–4.8): frame clock 0.004 ms and repaints 0.246 ms a frame,
  1.50 % of a core at 60 fps against 5 % (the scope 0.226 ms a repaint, every frame; the meters 0.040 ms at
  30 Hz); idle, no audio: 0 repaints in 600 frames; silence playing: 0 repaints in 600 frames; a whole window
  warm 0.95 ms at 1x, 1.74 ms at 2x. **`GalenaTests`: 84 test cases, 9 074 167 assertions, all pass; Galena's
  ctest 84 of 84; `GalenaMeasure all --quick`: every gated row passes, goldens unchanged;** pluginval
  strictness 10 passes on VST3 and LV2. Not done: a real-window timing (as Halite's, on a 2560 × 1600
  screen), a DAW run, the menus as real pop-ups in the snapshots (drawn by the look's menu code: Settled 94),
  a `GalenaTests` UI tag (the self-test covers the editor), a ThreadSanitizer run on Settled 81, Windows and
  macOS.
- **M1 done 2026-12-11** (the chain, the gates, then two independent reviews and their fixes): every
  deliverable of the M1 row. Review fixes: the Ceiling smoother could pass its target, so c and the output
  reached 1 + 6.7·10⁻⁶ at a 0 dB Ceiling (192 kHz), now held on the target's side (Settled 76;
  `ChainTests` checks c and the output against the Ceiling asked for at 44.1–192 kHz, red before the fix);
  the Ceiling's own glide gated (Settled 77: shown to fail with the 1 ms average removed or a 5 ms
  smoother), the ceiling gate's c tied to the parameter, the perf crossfade row timed on two-engine blocks
  (Settled 78), a factor crossfade's dip near 20 kHz measured (Settled 79), ADAA's error near ε measured,
  ±inf documented as ±1000 (Settled 59), the budget tightened to 1.3 / 3.7 % (Settled 68), the two-pass
  re-clip study written up and dropped (Settled 41; NOTES, *Two-pass re-clip (M1 study)*). Then an audit's
  gaps closed: the automated Ceiling budgeted and gated (1.5 / 4.0 %, Settled 80), the smoother's overshoot
  stated at its size (Settled 76), the glide's Δ³ and reversal rows read from the step's first sample (a 1 %
  jump there read 1.07× before, 2985× now), the ADAA check in `GalenaMeasure selftest` (shared with
  `[clip][adaa]`), a `-Wshadow` in the perf gate, the latency at 176.4 / 192 kHz marked measured. **Full
  grids** (`GalenaMeasure all --jobs 2`, 44.1 / 48 / 96 kHz, both filters, every factor and mode, load
  average 4.2 at the start, 5.0 at the end): 3 031 gated rows, all pass; quick grids 521, all pass. Worst
  figures: zero samples over c and zero whose c leaves the Ceiling asked for; residue Linear ≤ −0.86 dB re
  c (bound −0.56 … +1.63), Minimum ≤ +4.67 (bound +9.14 … +9.42), 2× −2.39 against −0.56; aliasing before the safety clip Soft 4× −73.9 dBc
  against −71 at 44.1 kHz, Hard 4× −70.5 against −67, after it reported (Linear −20.7, Minimum −17.4 dBc);
  passband ±0.0072 dB, Off bit-identical; Auto Gain within 2·10⁻⁶ dB, peak 1.000000 under automation;
  Output + Delta − L −131.5 dB; clicks: switches ≤ −97.9 dB, Ceiling sweeps −89.4, gain ride −72.6, c at
  99 % of a step in 20.33–20.36 ms, never turning back, Δ³ ln c 1.13× the design; a Minimum factor
  crossfade dips −0.05 dB near 20 kHz (reported); latency as tabled, Minimum 6.938–7.087 at 100 Hz;
  goldens unchanged (−273 dB), bit-identical over 8 block sizes; ADAA2 ≤ 4.9·10⁻⁶ against the exact mean.
  **Perf** (alone, `--cpu 5`, load 3.1–5.3): Linear Warm Delta off 1.07–1.17 % (4×) and 2.93–3.21 % (16×)
  against 1.3 / 3.7 %, with the Ceiling automated 1.26–1.33 % and 3.53–3.61 % against 1.5 / 4.0 %,
  two-engine blocks 3.37–3.71 % against twice the 16× figure; `[.perf]` 1.14 / 3.32 %. **`GalenaTests`: 81
  test cases, 9 074 147 assertions, all pass (the ADAA check's per-draw bound now one check per mode);
  Galena's ctest 81 of 81;** pluginval strictness 10 passes on VST3 and LV2 (run before the audit's fixes,
  which touch only a comment in the plugin's code). Not done: listening (the kit is built, `GalenaMeasure
  listen`); the gates other than latency at 176.4 / 192 kHz (the chain's own tests run there). Why the
  product's resampler floor sat 3 dB above the study's (Settled 72): found and fixed after M3 (#47,
  Settled 121).
- **M1, the gates, built 2026-12-11:** `GalenaMeasure` (`tools/measure`, the gates in `tests/support`)
  with every gate of *Measurement and quality gates*, `--quick` and full, `--jobs`, PASS/FAIL with the
  worst figure; `GalenaTests "[gates]"` (the quick grids, 5 s), `"[golden]"` (8 goldens in
  `tests/golden`), `"[measure]"` (the self-test); the corpus (`tests/corpus`, Basalt's four AlbumDB
  excerpts, Settled 75); the listening kit (`GalenaMeasure listen`). Full grids (44.1, 48, 96 kHz, both
  filters, every factor and mode), every gate passes, 2 537 gated rows, load average 4.4–4.9: zero
  samples over the Ceiling; residue under every bound (Linear ≤ −0.86 dB re c, Minimum ≤ +4.67);
  aliasing within every limit (Hard 4× −70.5 dBc at 44.1 kHz against −67); passband ±0.0072 dB, Off
  bit-identical; Auto Gain within 2·10⁻⁶ dB; Output + Delta − L ≤ −131.5 dB; clicks ≤ −89.4 dB;
  latency as tabled everywhere; goldens identical, every block size bit-identical; perf (alone,
  load 4.0–4.3) Linear Warm 1.08 / 2.95 % at 4× / 16×, crossfades 2.91 %. Every figure in NOTES,
  *Measured in M1*. Found and fixed by the gates: the curve's Ceiling lagged Auto Gain's and stepped
  in slope (Ceiling sweeps −51.4 dB, now −89.4: Settled 70, 71). Decided: Settled 69–75 (the click method, the
  Ceiling's timing, the aliasing limits on the resampler's floor, perf under load, goldens, corpus).
  `GalenaTests` 80 test cases, 9 233 827 assertions, all pass; Galena's ctest 80 of 80.
- **M1, the chain, built 2026-12-10** (the gates, goldens, corpus and listening kit: the bullet above;
  the two-pass re-clip study: Settled 41, measured and dropped): the whole *Signal flow* to `src/dsp/clip/NOTES.md`, files and
  deviations in its *As built (M1)*. Curves and ADAA (`clip/`), one JUCE engine per factor × filter with
  hand-added stages and Delta's own decimator driven down only (`chain/Engine`), latency and pads from
  the engines (`chain/EngineDesign`: Linear 94 / 93 / 91, Minimum 7, as *Latency*), the chain with
  warm-up then 20 ms engine and mode crossfades, Filter change fade out / switch / fade in, the DC
  blocker crossfaded in Warm, the safety clip at the delayed Ceiling, Auto Gain, Output, Delta, Bypass
  (`chain/GalenaChain`); the meters' feed (`src/dsp/feed/`, its `NOTES.md`) and a probe at the safety
  clip for `GalenaMeasure` (`chain/SafetyClipProbe.h`). Decisions Settled 53–68. Measured (product
  code): Off below the knee bit-identical to the input delayed by T, every rate, filter, layout and
  block size; zero samples over the Ceiling after the safety clip, every mode × factor × filter at
  48 kHz (sines +6 … +24 dB, noise, a Ceiling sweep); Output + Delta − L ≤ −132.9 dB; Delta exactly 0
  below the knee; engine magnitude to 20 kHz within ±0.0072 dB (44.1 kHz); the output bit-identical at
  every block size while every control moves. CPU, 48 kHz stereo, one core, load average 3.9–4.4:
  Linear Warm Delta off 1.15 % (4×) and 3.19 % (16×) against 1.5 / 4.5 %; the budget not tightened yet
  (every case in NOTES, *As built (M1)*). `GalenaTests`: 68 test cases, 5 119 342 assertions, all pass
  (the `[.perf]` case hidden; Galena's ctest 68 of 68); pluginval strictness 10 passes on VST3 and LV2.
  M0's identity, Bypass/Output and latency tests now run at Live Off and expect the delay T.
- **M2, step 1 (the kit move) done 2026-12-10:** the workbench kit is `common/ui/workbench/`
  (`myzel::workbench`, target `MyzelWorkbench` with the fonts in `MyzelWorkbenchAssets`), moved with
  `git mv` from `plugins/halite/src/ui/`: `Theme` (the Navy tokens, `Accent`, `brand()`, themes, fonts,
  type), `Widgets`, `Bindings`, `WorkbenchLook`, `DrawCache`, `Raster.h`, `UserSettings`, `Header`,
  `StatusLine`, `Dialog` (split from `StatusLine.h`), the fonts (Inter 4.1, JetBrains Mono 2.304), and a
  new `Controller` (the generic half of `HaliteController`) and `Help.h` (`HelpText`, `HelpHost`).
  Halite keeps its editor, `DisplayToolbar`, `MeterStrip`, displays, help texts, UI state, its Harsh
  tokens and contrast pairs (Settled 42–52). Measured: `tools/ui_diff.py halite` against the baseline
  recorded before the first edit, all 33 images identical; `HaliteUiSnapshot --selftest` PASS (274 checks,
  the log identical to the one before); `HaliteTests` 70 test cases, 101 246 assertions, all pass (as
  before); `HaliteTests_reduction "[golden]"` green (66 assertions); Halite's ctest 208 of 208; the files in
  `common/ui/` itself unchanged, and a configure with every plugin compiles the kit's sources in Halite's
  targets only, so the other plugins build as before (their full gate not run). Docs: `common/DESIGN.md`
  *Workbench*, Halite's `src/ui/DESIGN.md` pointing there, `NOTICE` and `installer/common.sh` (the kit's font licence for every plugin linking
  `MyzelWorkbench`). For Galena's editor the kit does not offer yet: a labelled drop-down field (Live,
  Render, Filter: `MenuButton` has text and a caret, no label), a lamp button in the workbench style
  (Auto Gain; the kit has `ToolButton`'s "on" fill and `Switch`), a bipolar arc on the small disc
  (`RingKnob` fills from the start; Output), tooltips (layout A has no status line: the editor draws
  them from `HelpHost`, or the kit gains one), a toolbar and a meter strip (Halite's, copied and adapted:
  *Shared infrastructure*), and the draggable dashed line with its chip (Halite's `ThresholdLines` on the
  kit's `DashCache` and `ChipCache`). **The rest of M2 waits for M1** (the scope and meters read M1's
  feed); *Open* 3 is still M2's.
- **M0 done 2026-12-05:** the scaffold, built and checked. `myzel_add_plugin()` with
  `GENERIC_EDITOR`; the six parameters as *Parameter IDs*; `osLive`, `osRender`, `osFilter` as
  properties of the state tree, carried by sessions, user presets and A/B, one undo step per change,
  read by the audio thread through atomics; presets with Default only (category "Factory"). The
  chain is the input through Output (two one-poles of 3 ms each, 99 % of a step in 19.9 ms: the
  reading of "smoothed (20 ms)") and Bypass (20 ms raised-cosine crossfade); Ceiling, Mode, Auto
  Gain and Delta are read but act only from M1; the latency is 0, reported per Filter and rate from the
  constructor, `prepareToPlay`, a session restore and a Filter change. `GalenaTests`: 36 test
  cases, 75 035 assertions, all pass. pluginval strictness 10 passes on VST3 and LV2. Read from the
  built artefacts: host name "Galena Clipper", version 0.1.0; VST3 Sub Categories Fx, Dynamics, CID
  ending `4D797A6C476C6E61` ("MyzlGlna"); CLAP `com.myzelaudio.galena` with `audio-effect`,
  `limiter` (CLAP's `CLAP_PLUGIN_FEATURE_LIMITER`), `mono`, `stereo`; LV2 `a lv2:LimiterPlugin`
  (in `lv2core.ttl`, a subclass of `lv2:DynamicsPlugin`). Root `MYZEL_ALL_PLUGINS`, the CI matrices
  (Linux, Windows, macOS; LV2 pluginval), the root README and `CLAUDE.md` list Galena.
  `src/dsp/clip/NOTES.md`: the curves, antialiasing per factor, the oversampler, latency, the
  overshoot bounds, the aliasing limits, the DC blocker, Delta, Ceiling automation, CPU and the
  survey, checked by two independent reviews whose findings were fixed in the NOTES; its 13
  *Proposed changes to PLAN.md* are decided (Settled 29–40). The full gate: 1725 of 1725 ctest
  (every plugin), pluginval VST3 and LV2 from `build-dev`. For M2 (*Open* 3): Live, Render and Filter are written to
  the live state tree on the message thread without the APVTS's lock (as Inkcap's seed and the
  shared preset manager's properties), so a host saving the session on another thread during a
  change could read it mid-write. Not done: the name screen in the registries (*Open* 1),
  clap-validator and clang-format (not installed here), packaging, Windows and macOS CI (nothing
  pushed).

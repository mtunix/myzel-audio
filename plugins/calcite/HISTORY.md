# Calcite: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Kept local beside PLAN.md (.gitignore). Read it when PLAN.md or
a NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Milestones

- **M0 done 2026-12-10** (scaffold, host study in REAPER only, name screen on the web). Two plugins
  from one folder: `myzel_add_plugin()` gained `PLUGIN_NAME` (instead of `TYPE`), `PLUGIN_DIR`,
  `UI_DIR` and `NO_STANDALONE`, and adds `tests/`, `tools/` once per folder; targets `CalciteTap`
  (`src/tap`) and `CalciteSwitch` (`src/switch`), one `project(Calcite VERSION 0.1.0)`, the link ID
  in `src/dsp/link/LinkId.h` for both. `tools/pluginval.sh` and `tools/package.sh` take a folder
  and handle every plugin it builds (one tarball, `Calcite-0.1.0-linux-x86_64`, both plugins, no
  Standalone); CI's macOS `auval` loops over every `CODE`. Tap: no parameters, state `name`
  (default "Reference", one line, ≤ 64 characters, never empty) and `linkId` (16 hex digits from
  `std::random_device`; a damaged one keeps the instance's own); outputs exact zeros in
  `processBlock` **and `processBlockBypassed`** (the host's bypass would otherwise put the reference
  into the mix). Switch: `listen` (Mix/Reference), `match` (on), `trim` (±12 dB, 0.1 dB), `bypass`;
  `referenceId` in the state; Listen forced to Mix on every restore; passes the input untouched
  whatever Listen says until M1. `CalciteTests`: 20 test cases, 1 257 assertions, all pass.
  pluginval strictness 10 passes on VST3 and LV2 for both. Read from the built artefacts: host
  names "Calcite Tap" and "Calcite Switch", version 0.1.0, VST3 Sub Categories Fx, Tools, CIDs
  ending `4D797A6C436C5470` ("MyzlClTp") and `4D797A6C436C5377` ("MyzlClSw"); CLAP
  `com.myzelaudio.calcitetap` / `.calciteswitch` with `audio-effect`, `utility`, `mono`, `stereo`;
  LV2 `a lv2:UtilityPlugin`, URIs `urn:myzelaudio:calcitetap` / `:calciteswitch`. Root
  `MYZEL_ALL_PLUGINS`, the CI matrices (LV2 pluginval), the root README, `DEVELOPMENT.md` and
  `CLAUDE.md` list Calcite. Host study: *Host study (M0)*, Agreed 15–17. For M1: a Tap
  duplicated with its track carries the same link ID; the registry gives the second one a fresh
  ID.
- **M1 done 2026-12-10** (decide-and-report: the choices below are mine, *Settled* 1–14). The
  handover as *The handover* and `src/dsp/NOTES.md`: one segment per user, 16 slots, rings of 2¹⁸
  frames with a per-frame seqlock tag (epoch, clock, position), timeline reads while playing and a
  stream-order FIFO while stopped; pairing by link ID, duplicate IDs renewed, Switch takes the only
  Tap when none is chosen; status for both. Switch: loudness meters (BS.1770, any rate, 30 s window
  of non-silent blocks), match, Trim, a 10 ms source fade, the 20 ms equal-power crossfade on a
  raised cosine, render safety. Gates (`CalciteTests`, all pass):
  **Identity** bit-exact on Mix with a Tap playing, Match on or off; **Reference fidelity**
  bit-exact (mono, stereo, mono Tap into stereo Switch; 44.1, 48, 96 kHz; blocks 1 … 4096);
  **Tap silence**; **Handover** (render-ahead to 1 s, random blocks per side, two seeks, a three-pass
  loop, a pre-roll, 3 % of each side's blocks skipped: every sample the source at its position or
  silence where Tap skipped; a replaced Tap's samples never played; stopped: a gapless copy, and a
  reader away for half the ring skips to the newest); **Clicks** −95.6 dB worst (Reference change)
  against −60; **Loudness** Tech 3341 cases 1–5 within 0.1 LU at three rates, matched within
  0.15 LU after 30 s on synthetic programmes (white against low-passed noise; no committed excerpts
  yet: M3), the +6 dB limit; **Render safety** bit-exact mix; **Pairing**; **Realtime** (no
  allocation on either audio thread, linked, playing and stopped, Taps changing); **Perf** Tap
  0.008 %, Switch 0.05–0.08 % of a core. An independent review found eight defects (the segment's
  mutex on the audio thread, a slot changing hands mid-block, a reclaim race, a name seqlock that
  could hang, process-ID reuse, the first match reading jumping, portability, a full `/dev/shm`):
  all fixed, the testable ones tested (`NOTES`, *From the review*); 44 test cases, 1 954
  assertions. pluginval strictness 10 passes, VST3 and LV2, both.
  **DAW runs:** REAPER 7.85 on Linux (*NOTES*, Measured): bit-exact and aligned through
  anticipative FX and two seeks; aligned with the real-time path. Not run: Bitwig, Ardour, REAPER's
  dedicated-process bridging (not on this machine). Until M2's editors the Reference choice and the
  Tap's name are not editable: with several Taps a Switch needs M2 (or a session) to choose.
- **M2 done 2026-12-10.** The user chose accent B and Switch layout B with A's Match on the mock canvas
  (Agreed 18, 19); the rest decide-and-report (*Settled* 15–24). Both editors on the workbench kit
  (`src/ui/`, `src/ui/DESIGN.md`), `GENERIC_EDITOR` dropped: Switch with the two Listen panels and their
  loudness, the Reference drop-down (every live Tap by name), Match with the difference shown on or off,
  Trim, Bypass, the status line with the link's state; Tap with its name field, lamp and send meter
  (`TapProcessor::takeSendLevels`). `CalciteUiSnapshot`: 20 scenes and the self-test (69 checks: both
  editors, 169 Switch and 81 Tap sizes, interaction, Reference menu, status, Tap's name, theme across the
  two binaries, 17 contrast pairs per theme, lifetime). An independent review found eight defects (keys
  refused on macOS, a menu item choosing another Tap when the list changed, Tap's RMS reading low, the
  theme not crossing to the other plugin, a typed name lost or a restored one overwritten, toggles
  silent to accessibility, a held Space fluttering, the meter past 0 dBFS and "−0.0 dB"): all fixed,
  each tested where the self-test reaches. pluginval strictness 10 passes, VST3 and LV2, both. Repaint 0.44 ms (Switch) and 0.19 ms (Tap) at 1×. Screenshots in
  `docs/screenshots/`.
- **M3 done locally 2026-12-10** (decide-and-report, *Settled* 25–32; the installers by the user's choice,
  Agreed 20). `docs/MANUAL.md` (quick start, how the pair works, both windows, controls, status messages,
  the match, rendering and the real-time bounce warning, latency, several Taps, measured, limits, CPU),
  `docs/RELEASE_NOTES.md` for 0.1.0, `README.md` in the family's form; the root README's row and
  `CLAUDE.md`'s docs list. **The loudness gate on music:** AlbumDB's open and dense masters (Basalt's
  committed excerpts, the same files, `tests/corpus`), three cases at 44.1 kHz, within 0.061 LU (gate 0.5).
  **A threaded handover test** (`[threads]`) found the frame seqlock taking torn frames when Tap rewrites
  a position Switch is reading (1 in 20 000 under load): fixed with 7 bits of write generation in the tag,
  layout 3 (`src/dsp/NOTES.md`, *M3*); REAPER re-run on layout 3: 304 448 of 304 448 frames exact.
  **Validators:** pluginval strictness 10 passes, VST3 and LV2, both; clap-validator 0.4.1 (release binary,
  sha256 checked) on both CLAPs: no fault in Calcite (Settled 27). **Tarball:** `tools/package.sh calcite
  build-dev` gives `dist/Calcite-0.1.0-linux-x86_64.tar.gz`, 36.7 MB, both plugins in VST3, CLAP and LV2,
  the manual, licences, no build path in the binaries; its `install.sh` installs, reinstalls and removes
  all six byte for byte in a scratch home. `CalciteTests`: 46 test cases, 1 993 assertions, all pass.
  **The installers** (Agreed 20; by an agent, reviewed): `installer/plugins.tsv` lists `calcite` as one
  entry ("Calcite Tap and Switch"); `tools/stage.sh` stages every `myzel_add_plugin` of a folder, a
  Standalone only without `NO_STANDALONE`; the three installers take the bundles from the stage and record
  them in their receipts (Linux `bundles=`, Windows `Bundles`, macOS the uninstaller's table), reading
  earlier receipts as one bundle of the receipt's name; `release.yml` validates every VST3 and auvals every
  CODE. Linux: `installer/linux/test.sh` passes with a new multi-plugin section (install, detection,
  update, removal, an earlier receipt), the smoke test loads 22 binaries; Windows: compiled and run
  under Wine with stand-in binaries; macOS: generated and checked in parts only. Single-plugin stages
  are byte-identical to before.
  Left for the user: push (the first CI run is the first build of `Segment.cpp`'s Windows and macOS
  branches), a release dry run (`release.yml` by hand) before a tag, *Open* 1 (the name), and a first
  try in a host on Windows and macOS.
- **Placement, after M3, 2026-12-10** (Agreed 21, the user's; *Settled* 33–37). In the user's REAPER, with
  Tap and Switch on two plain tracks, Switch read every position before Tap wrote it and played nothing
  (*DAW runs*); on the master it worked. Switch's ⚙ menu now has Placement, **Master bus** (default, no
  latency) or **Any track** (20 ms, or a block, reported as latency; the mix and the reference that far
  back), saved in the session; a new status, **Tap late**, says when Switch runs ahead of a running Tap.
  `CalciteTests`: 50 test cases, 2 060 assertions, all pass (`[placement]` new; the click gate covers a
  change of Placement, −95.9 … −101 dB). `CalciteUiSnapshot --selftest`: 78 checks pass; two new scenes
  (Tap late, Any track). pluginval strictness 10 passes, VST3 and LV2, both (LV2 with a scratch `HOME`: an
  installed copy in `~/.lv2` shadows the build's). Any track tried by the user in REAPER (Switch on a plain track): works.
  Then (Agreed 22) Placement moved out of ⚙ into a drop-down at the right end of the status line, and the
  kit's gear got teeth: `CalciteUiSnapshot --selftest` 82 checks pass; Halite's self-test passes and its
  `ui_diff` shows 148 pixels changed per image, all inside the gear's 14 px box; both plugins'
  screenshots re-rendered.
- **Release preparation (2026-12-10):** Calcite 0.1.0 goes into the Myzel Audio 0.3.0 download (Halite
  0.2.1 for the gear, the rest unchanged): `CHANGELOG.md`, the root README's plugin list, the website's
  Minerals roster and a card with a light/dark switch (Switch on Reference at 2×, `tools/site.sh`), the
  issue forms, the social preview; committed a0837b6, with `tools/release.py` febc697. **0.3.0 waits for
  Galena** (the user, 2026-12-10: it ships in the same download); then `tools/release.py ship`.
- **CI on Windows (#54), 2026-12-11:** three tests "failed" on Windows with *No test cases matched*: their
  names held − and …, which Windows re-encodes between ctest and Catch (`ClickTests` ×2,
  `LoudnessTests`). Renamed to ASCII; no code bug. The root ctest now runs `tools/check_test_names.py`
  (`common/DESIGN.md`, *Tests and tools*). macOS and Linux passed already; Windows to be confirmed on CI.
- **Generation widened (#61), 2026-12-13** (*Settled* 39): the threaded handover test failed once in a
  full parallel ctest run (3 wrong frames in 50.8 million). Under 40 parallel copies on 24 cores it failed
  1 run in 120 with a frame torn across passes 123 × 128 apart: the 7-bit write generation wrapped while
  Switch was preempted mid-frame. The ordering was sound. Layout 4: the tag drops the position's low 18
  bits (the ring index) and the generation takes 25 bits; 400 of 400 runs pass under the same load. The
  test splits torn from misplaced frames; `LinkTests` checks the tag layout (`src/dsp/NOTES.md`,
  *Generation widened*).
- **Released in Myzel Audio 0.3.0, 2026-12-14** (tag `release-0.3.0`, 1ab4749): Calcite Tap and
  Switch 0.1.0, its first release, in the installers for Linux, Windows and macOS. The tag's run
  failed twice before it passed, both in the Linux build container (ubuntu:22.04) and neither in the
  plugins: it had no `patch` for the JUCE LV2 patch (47d833b), and Docker's 64 MB `/dev/shm` could
  not hold the 16 slots of 4 MB the pairing tests claim, so two of them found Taps left unlinked
  (1ab4749, `--shm-size=1g`).
- **Listen on the arrow keys (#62), 2026-12-14** (*Settled* 40): Space in a focused Switch window toggled
  Listen and so never reached the host's transport. Left now listens to Mix, Right to Reference; Space
  goes to the host, and Switch's buttons click on it in Tab focus as the kit's do (the kit's
  `setTakesSpace` removed). Help sentence and dialog, the self-test's keyboard checks (102 checks).
- **Match off by default (#64), 2026-12-14** (*Settled* 41): `match` defaults to Off. The loudness gates
  and the snapshot tool's bench turn it on; the parameter and state tests and the UI self-test check the new default. The
  committed screenshots render unchanged.
- **Reference slots (#63), 2026-12-15** (*Settled* 42–50): Switch plays Mix or one of up to sixteen
  reference slots, each a panel one click away, with the 20 ms crossfade between any two. Three are always
  shown in the 420 px window; a Tap in a later slot shows it and widens the window by a panel, through a new
  hook in the kit's `EditorShell` (`extraWidth`; Halite's and Galena's 35 snapshots each pixel-identical,
  their self-tests pass). Parameters `reference` (Ref 1 … 16) and `trim1` … `trim16` beside `listen` and
  `match`; 0.3.0's `trim` and `referenceId` load as Ref 1's. A Tap Switch has not seen before fills the first
  empty slot; a slot's menu moves a Tap or empties the slot; a gone Tap keeps its slot. `SwitchEngine` reads
  and meters every filled slot whatever is heard, so a slot's match is settled when it is chosen; a new
  choice waits until the running crossfade lands (one made mid-fade read −48.7 dB on the click gate before,
  −102.7 dB after). Measured (load average 3.9, so upper figures): Switch 0.11 % of a core on Mix and 0.17 %
  on a reference with three slots filled, 0.46 % and 0.53 % with sixteen; one Tap 0.05 % and 0.11 %. Editor
  layout B from the mock canvas (https://claude.ai/artifact/BGi2T8itYrD6ka4EYmTeKK): each slot's match figure
  and Trim under its panel, the arrows stepping through the filled slots. New `tests/SlotTests.cpp`
  (fidelity per slot and in the sixteenth, identity on Mix with every slot read, clicks between slots and
  mid-fade at −102.7 … −109.7 dB, the match ready at a switch, a Trim per slot); the pairing, state and
  parameter tests and the UI self-test (120 checks, a *Slots* section) follow; the bench fills three Taps,
  two scenes four.
- **F1 grows Switch's help into its manual section, Tap's ⚙ › Manual ↗ (#74), 2026-12-16: built, awaiting the maintainer's look at the cards.** Switch takes the kit's manual card (Settled 52, and 53 awaiting review), its status
  line Manual › F1 (keycap alone where the sentence needs the room, every help fitting beside it at 420 px); at
  420 × 240 the card is 144 px and scrolls. Tap: no card, ⚙ › Manual ↗ to
  *Calcite Tap*. `ManualMap.tsv` filled for every help ID Switch reports (Trim 1 … 16 to one row). Self-test 148
  checks; scenes `17-switch-manual-*` and `18-switch-manual-panel-dark`. Not yet: a host run of F1. Review fixes,
  the same day: the panels are never covered (their card compact beside them); the help lingers 0.8 s so the link
  is reachable by hand, except in Placement's slot away from the link; the card closes when its slot goes.
- **Five bugs fixed (#84, #86, #87, #88, #89), 2026-12-25: *Settled* 54–59, to confirm; not tried in a host.**
  Each has a test that failed on the code before it.
  - **#86, a new Tap at the old one's match:** `readSlot` drops the match with the meter; `matchDb` is NaN until
    measured, which the editor shows as a dash. A slot changed from a quiet to a loud Tap had played 5.8 dB over
    the loud one's own level. Changing a heard slot's Tap with Match on, 12 dB apart, reads −95.2 and −97.1 dB on
    the click gate, the first match reading after it −85.6 and −102.4 dB.
  - **#87, one bad sample froze the reading:** the meter takes NaN and infinity as silence. One bad sample, or
    400 of them, stay within 0.1 LU of a clean run (before: 10 LU off for good). 360 readings of clean noise at
    three rates, mono and stereo, are the same to the last bit as before.
  - **#88, the reference dropped out at a loop's wrap on Any track:** Switch reads the positions its mix's delay
    line holds. Bit for bit in step through loops of 48 000, 1 500 and 700 samples, four seeks and a stop, for
    cycles of 64 to 960 samples, Switch before or after its Tap. A looping 100 Hz sine: −109.8 dB on the click
    gate, −34.5 dB before. A hash of 8 000 blocks on Master bus, live and offline, and offline on Any track,
    is the same as before.
  - **#89, slots after a restore:** the Taps met that hold no slot are state, not memory (`unplacedTaps`). A
    0.2.0 session loads and saves back byte for byte. A Tap listed under a temporary link ID leaves no dead slot.
  - **#84, a save on another thread:** both plugins save from `SessionSnapshot`. The test, one thread saving and
    one editing for 1.5 s, crashed on the old code in 10 of 10 runs for Switch and in all 10 for Tap; it passes since.
  - **Found on the way, not fixed:** a loop slightly longer than the ring (2¹⁸ samples, 5.5 s at 48 kHz) drops
    samples at each wrap (`src/dsp/NOTES.md`, *Loops as long as the ring*).
- **Loops slightly longer than the ring (#97), 2026-12-27: *Settled* 61, to confirm.** Switch copies what a Tap
  has sent ahead and plays from the copy where the ring has been overwritten (`src/dsp/NOTES.md`, *Loops as long as the ring*). The new test
  failed on the code before it. The segment's layout is unchanged. Cost with Taps 0.2 s ahead: Switch with sixteen slots from 0.87 to 1.03 % of a core,
  with three from 0.20 to 0.23 % (i7-7700K). Left: loops longer by less than the Tap sends at once.
  **REAPER 7.86 on Linux, the same day** (VST3, 48 kHz, blocks of 512, a dummy sound card, Switch on the master): five wraps of a loop of 2¹⁸ + 1 024
  samples, 1 494 656 of 1 494 656 samples right.
- **Any track without gaps in REAPER, 2026-12-27: *Settled* 62, to confirm.** Found while trying the loop fix in REAPER 7.86 (as above): with Switch on a
  plain track the reference was silent for 13 to 26 % of the samples at blocks of 512, 9 to 12 % at 480 and 44 to 51 % at 256, in the builds before
  and after #97 alike. The Taps in the slots of a Switch on Any track now report its latency. Four starts each at 512 and 256, and at 512 with an effect of
  4 096 samples' latency before Switch: every sample right while playing; the
  loop above on Any track, two wraps, too. Not tried: a real sound card, other hosts.

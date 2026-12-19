# Agate: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Read it when PLAN.md or
a NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Milestones

- **M2 done 2026-12-18 (Gates 5, 9 and 12 open in part; Gate 8 with four rows held):** analysis,
  Flex and Quick, built in four streams and joined in one integration step, then three independent
  reviews (analysis, Flex, perf and the join) and a fix step.
  - **Analysis** (`src/dsp/analysis`): the job service with its cache, file-name parsing and the
    drop's root-key resolution, root key and fine tune (a pYIN-like track, MPM, the octave check),
    velocity layers by attack-weighted loudness, normalise solved on the stored block powers, crop
    and fades, SuperFlux onsets with beat and equal divisions, auto-loop with ranked candidates and
    the correlated crossfade, zone per note; `AgateMeasure` `rootkey`, `layers`, `loudness`, `crop`,
    `onsets`, `autoloop`, `zonepernote` with `--split`, `--local-corpus`, `--exclusions` and
    `--listening`. Holdout, once (2026-12-18): slicing F 0.938, auto-loop VSCO rank 0 88.3 % and a
    pass among the first three 100 %, layer order 41 of 41, crop 0.289 / 0.353 of the body; fails:
    VSCO root 94.1 % (all six OrganLoud notes an octave under, a 16′ rank inferred), NSynth
    electronic exact note 85.6 % (organ_electronic_007), exact note outside the exclusion list
    93.2 %, Normalise on NSynth 1.22 LU (fixed after the run, the figure stands), zone per note on
    VSCO F 0.887 and root 94.5 %. Details: `src/dsp/analysis/NOTES.md`, *M2 results*.
  - **Flex** (`src/dsp/flex`): the Flex voice on Bungee with the FIFO's 2× plane, the pool per
    config, Speed and Follow tempo through the matrix, the Flex cap, Render Flex; `AgateMeasure flex`
    and `flexperf`. Gate 8: 8a, 8b and 8d Tonal pass; held by name and shown failing: 8c `egmd-117`
    at 1.25× (one onset 26.6 ms off) and 1.5× (one missed), 8d Rhythmic at +7 and +12 st (1.42 and
    1.18 ms against 1). 8e void (load average 3.7): a Flex voice 0.90 % Rhythmic, 1.08–1.11 % Tonal
    at r = 1; pool memory 11.0 MB Rhythmic, 31.4 MB Tonal per config.
  - **Quick and build** (`src/dsp/build`, `src/plugin/InstrumentBuilder`): drops on every target
    (chromatic, velocity stack, round robin, Optimized), Quick's four modes with stashes that survive
    a save, slicing, Record (threshold or now) into Classic, Drag MIDI, the zone jobs (Find root key,
    Auto-loop, Crop, Crop to new file, Normalise, Render Flex) as asynchronous operations with one
    undo step each (`src/plugin/OPERATIONS.md`).
  - **Player and engine:** the per-voice seam buffer (every X = 0 row of Gate 5 at 1.000× the baked
    step); the own-crossfade bound max (1, 1.01× baked). Gate 5: 291 of 295 pass, the four modulated
    rows of #4 fail (1.031–1.035). Gate 12 (#5): the budget voice from 106.8 / 111.2 to 97.9 / 99.0
    cycles at r 0.5 / 1.02, 64 voices 6.94 → 6.30 %, every figure void (load average above 2), so the
    gate stays open. The loader's 62–68 % (#7) is core placement, not a regression; the half-band fix
    took it from 30 to 12 % of a core.
  - **Review fixes**, each with a test (Settled 34–48): loads win over running operations, undo and
    Save; Save writes the pending edit; Crop on slices within each slice; Find root key keeps a root
    no source gives; tempo, take and copy numbers never become roots; overlapping zone jobs chained;
    slicing checks the sound at its commit and re-slices the stash; a cancel after the worker
    finished arrives as cancelled, and file reads honour it; Crop to new file never overwrites;
    Record's stop from either state; Render Flex's loop scaled by the stretched length and its file
    loaded at all (it never played before); the polyphony steal order; the seam buffer cached per
    seam; Gate 8c counts a miss as beyond; the holdout logged and run once; the voice battery gates
    on bit-exact.
  - **Tests:** 460 of 460 pass (`ctest`); the voice battery 696 of 696 bit-exact; `AgateMeasure`
    selftest, identity, golden, determinism, clicks pass after the fixes. Not done: listening to any
    render (`.cache/agate/listening/`), the exclusion list by ear, a valid cycle figure, Windows and
    macOS CI, RealtimeSanitizer, clap-validator.

- **M0 done 2026-12-02:** `plugins/agate` on the generic editor in every format, `INSTRUMENT` added to
  `cmake/MyzelPlugin.cmake` (Settled 7), root CMake and CI matrices; MIDI in, a `Record` input
  (off), `Main` and Out 2 … Out 9; the 22 frozen parameters; the session state with an empty
  `Instrument` child. `AgateTests`: 24 test cases, 868 assertions, pass (identity silence over every
  layout, rate and block size; state round trips; no allocation in `processBlock`); pluginval
  strictness 10 passes on VST3 and LV2; the CLAP descriptor, extensions and ports read by a probe
  host. NOTES for the player, streaming, the engine, Flex, analysis, formats and hosting, checked by
  independent reviews whose findings were fixed in the NOTES or argued there (the instrument data
  reconciled across engine and formats; Settled 6–22). Headline figures: the tiers' worst spur
  −131.8 dB up to rx and High −127.3 dB above (48 kHz host), the player prototype bit-exact at
  r = 1; Bungee Rhythmic ≥ 91.7 % of strong drum onsets within 5 ms at 0.75–1.5×, a Flex voice
  0.85–0.93 % of a core; root key 94 / 94 confident on VSCO, slicing F 0.925, auto-loop rank 0
  85.2 % on sustained notes (tune halves). The corpus: 18 committed excerpts from NSynth, E-GMD and
  VSCO 2 CE with the full tier's fetcher. Every DSP figure is a Python or C++ prototype's, not
  Agate's engine. Not done: the name check (*Open* 1), listening to any render,
  RealtimeSanitizer (no Clang ≥ 20 here), a ConvertWithMoss run, clap-validator, Windows and macOS
  CI (nothing pushed).
- **M1 done in part 2026-12-03 (Gates 5 and 12 open):** the engine built in seven areas with their
  own test targets (`interfaces`, `player`, `stream`, `voice`, `engine`, `formats`, `flex`) joined
  through `Engine (EngineParts)`: zones and groups with every rule, round robin, crossfades,
  release triggers, voices and stealing, choke, mono, legato and glide, pedals; the player's four
  tiers with the rx crossfade and hysteresis; streaming from a shared ring pool with a polling
  loader; two filters, drive, three envelopes, four LFOs, the 24-slot matrix, macros; MIDI, MPE
  and CLAP note expressions, note IDs, chokes, `NOTE_END` and per-note macros; nine output buses;
  `.agate` save and load, the session's `Instrument` child, offline renders that settle the
  instrument first; Bungee and PFFFT as static targets with a smoke test (linked into the plugin in
  M2), the NOTICE paragraph and the MPL-2.0 text; `AgateMeasure` (`tools/measure`: `identity`,
  `aliasing`, `passband`, `clicks`, `seams`, `stream`, `determinism`, `golden`, `perf`, `selftest`,
  `all`), its quick grids in the default tests. Two independent review rounds; their findings were
  fixed with a test each (a CLAP note-off with wildcards ended nothing; a legato line fell silent at
  a key switch; a chord replaced in one block left voices without a ring; an offline bounce right
  after a load was silent; held-key counts drifted after a choke; round-robin counters survived a
  chain's length change; key switches never got `NOTE_END`). Tests: 325 of 325 pass
  (`ctest`); pluginval strictness 10 passes on VST3 and LV2. Full grids: **Gate 1 passes** (1 242
  rows bit-exact, engine and processor); **Gate 2 passes** (r ≤ rx −131.7 dB every tier but Draft
  −23.0; above rx Standard −54.0 / −45.6 / −75.3 dB at 44.1 / 48 / 96 kHz, High ≤ −127.3, Render
  ≤ −135.8); **Gate 3 passes** (worst over the player's and the engine's suites: Draft −2.38 dB,
  Standard −0.023…+0.027, High and Render within 1e-5 dB); **Gate 4 passes** (126 rows, worst
  −66.9 dB, the 2 ms start ramp); **Gate 5 fails in part** (periodic material bit-exact and within
  bounds; real loops with X = 0 at r = 0.5 step 2.5–3.8× their baked loop on three of four, the
  case for the per-voice seam buffer, not built; the viola ensemble's own-crossfade jump 1.050 at
  r = 2.71; under pitch, position and length modulation 4 of 92 rows at 1.031–1.035, on the full grid only: #4);
  **Gate 6 passes** (64 voices × 60 s paced, 0 underruns; a 3 s stall one count per voice and a
  −65.4 dB fade; a failing file fades, the rest plays on; a chord of 64 replaced at one sample, 0
  underruns, 32 forced cuts); **Gate 7 passes** (164 rows identical across block sizes on all 18
  channels; the four tier goldens recorded once and matched); **Gate 12 fails** (the Standard
  budget voice 111–113 cycles per sample at r 0.5 and 1.02 against 97.9, 199 at r = 2 against
  195.8, 285 at r = 4 within 342.6; 64 voices 6.9 % of a core against 6.4 %; confirmed at load 1.56 in the verify run (109.1 /
  110.7 / 198.1 / 283.4 cycles, 6.96 %); 64 voices from disk 0 underruns, loader 28–35 %
  of a core, worst time to empty 0.247 s). Figures: `src/dsp/engine/NOTES.md`, *Measured in M1b*;
  `src/dsp/player/NOTES.md`, *Gates*; `src/dsp/stream/NOTES.md`, *Gate 6 through the engine*;
  `src/dsp/engine/voice/NOTES.md`, *Cost*. Open: Gate 12 (the engine's per-voice overhead of about
  24 cycles and the voice's tick), the seam buffer for Gate 5, cycle figures under load 2,
  RealtimeSanitizer (no Clang ≥ 20 here), Flex Speed clicks (M2), listening to a render, Windows and
  macOS CI (nothing pushed).

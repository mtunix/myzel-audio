# Myzel Audio

Open-source audio plugins (VST3, CLAP, LV2, Standalone), vendor "Myzel Audio". One CMake build
for every plugin:

| Path                | Plugin                                   | Docs                                   |
|---------------------|------------------------------------------|----------------------------------------|
| `plugins/cerulean/` | Cerulean, a creative reverb (ten algorithms) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md` |
| `plugins/mulberry/` | Mulberry, an echo (eight delay machines) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md` |
| `plugins/umber/`    | Umber, an analog-modelled saturator (five models) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md` |
| `plugins/viridian/` | Viridian, a circuit-modelled analogue EQ (five models; unreleased) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/dsp/models/<m>/NOTES.md` |
| `plugins/halite/`   | Halite, a de-esser with an optional Harsh band (three shapes; workbench editor) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/dsp/detector/NOTES.md`, `src/dsp/shapes/NOTES.md` (with `split/` and `spectral/` NOTES), `src/dsp/blocks/NOTES.md`, `src/dsp/feed/NOTES.md` |
| `plugins/basalt/`   | Basalt, a compressor (six models in v1, three more frozen in place for 1.1; Character section, Learn; workbench editor; unreleased) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/dsp/models/<m>/NOTES.md`, `src/dsp/dynamics/NOTES.md`, `src/dsp/character/NOTES.md`, `src/dsp/learn/NOTES.md`, `src/dsp/feed/NOTES.md` (the display's feed) |
| `plugins/agate/`    | Agate, a sampler (groups and zones, analysis on drop, Flex, multi-out; the tools lane's first instrument; workbench editor; unreleased) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/plugin/NOTES.md` (hosting, parameters, state), `src/dsp/<area>/NOTES.md` (player, stream, engine, flex, analysis, build), `src/formats/NOTES.md`, `tools/content/README.md` (the factory library) |
| `plugins/inkcap/`   | Inkcap, a colour-and-damage effect (six modules, seeded chaos; glass-face editor; unreleased) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `src/dsp/common/NOTES.md` (seeds, clock), `src/dsp/chain/NOTES.md` (module interface, telemetry), `src/dsp/modules/<m>/NOTES.md` |
| `plugins/galena/`   | Galena, a clipper (four modes, oversampling; workbench editor) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/dsp/clip/NOTES.md`, `src/dsp/feed/NOTES.md` (the scope and meters' feed) |
| `plugins/calcite/`  | Calcite Tap and Calcite Switch, a reference A/B pair for the master bus (two plugins from one folder; workbench editors) | `PLAN.md`, `src/dsp/NOTES.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md` |
| `plugins/spinel/`   | Spinel, a vocal aligner (lead and doubles linked through shared memory, Learn, live joins; workbench editor; unreleased) | `PLAN.md`, `src/ui/DESIGN.md`, `docs/MANUAL.md`, `docs/RELEASE_NOTES.md`, `src/plugin/NOTES.md` (roles, the worker, session), `src/dsp/<area>/NOTES.md` (link, match, edit, play, learn) |
| `common/`           | shared code: UI kit, the tools lane's workbench kit (`ui/workbench`), two-view editor, presets, session state, DSP blocks, test helpers | `common/DESIGN.md` |

Stack: C++20, JUCE 9, CMake + CPM, Catch2. Shared dependencies, compile settings and vendor IDs
live in the root `CMakeLists.txt`; each plugin brings its own `project()` and version.

## Read the docs before working — always

The plugin docs are the authority on design, signal flow, quality gates and conventions.
**Never start implementing, reviewing, or planning without reading them first.** Do not infer
intent from surrounding code alone; the docs record decisions the code doesn't show.

Protocol, at the start of any task touching code:

1. Identify which plugin(s) the task touches — `cerulean`, `mulberry`, `umber`, `viridian`, `halite`, `basalt`, `agate`, `inkcap`, `galena`, `calcite`, `spinel`, or the shared root.
2. Read that plugin's `PLAN.md` (decisions, controls, signal flow, quality gates, milestones and
   where each stands). Its companions beside it are read on demand, never whole up front; a section
   moved into one keeps a stub heading in PLAN.md that says where it went:
   - `DECISIONS.md`: the decision logs (*Settled N*, and *Deviations N* or *Provisional* where a
     plugin has them). An entry overrides PLAN.md's text, so grep it for the area you touch and read
     every entry a doc or comment cites.
   - `REFERENCES.md`: sources, when a citation points there.
   - Root `LEGAL.md` (local, gitignored): name screening and every legal question, for every
     plugin. Such material goes there and never into a tracked file; a tracked doc points to it
     by plugin section.
   - `HISTORY.md`: the full status entries PLAN.md summarises in one line each, when a doc points
     there or the task needs a past measurement.
3. Then read every doc relevant to the area being touched:

   | Area | Read |
   |---|---|
   | `src/ui/` | `src/ui/DESIGN.md` (tokens, layout grid, interaction rules, caching, UI state keys) |
   | `src/dsp/algorithms/<name>/` (Cerulean) | that algorithm's `NOTES.md` |
   | `src/dsp/models/<name>/` (Umber) | that model's `NOTES.md` |
   | `src/dsp/machines/<name>/` (Mulberry) | that machine's `NOTES.md` |
   | `src/dsp/models/<name>/` (Viridian) | that model's `NOTES.md` |
   | `src/dsp/modules/<name>/` (Inkcap) | that module's `NOTES.md` and `src/dsp/chain/NOTES.md` (the interface) |
   | `src/dsp/common/` (Inkcap: seeds, frozen; clock, capture) | `src/dsp/common/NOTES.md` |
   | `src/dsp/chain/` (Inkcap) | `src/dsp/chain/NOTES.md` |
   | `src/dsp/detector/` (Halite) | `src/dsp/detector/NOTES.md` |
   | `src/dsp/shapes/`, `src/dsp/chain/` (Halite) | `src/dsp/shapes/NOTES.md`, and `split/NOTES.md` or `spectral/NOTES.md` for that shape |
   | `src/dsp/blocks/`, `src/plugin/ScanControl`, `SongState` (Halite) | `src/dsp/blocks/NOTES.md` |
   | `src/dsp/models/<name>/` (Basalt) | that model's `NOTES.md` and `src/dsp/dynamics/NOTES.md` (the shared core) |
   | `src/dsp/dynamics/` (Basalt) | `src/dsp/dynamics/NOTES.md`, and every model's `NOTES.md` (each model builds on it) |
   | `src/dsp/character/` (Basalt) | `src/dsp/character/NOTES.md` |
   | `src/dsp/learn/`, `src/plugin/LearnControl` (Basalt) | `src/dsp/learn/NOTES.md` |
   | `src/dsp/feed/` (Basalt) | `src/dsp/feed/NOTES.md` |
   | `src/dsp/<area>/` (Agate: player, stream, engine, flex, analysis) | that area's `NOTES.md`; the engine's also every area it runs (player, stream, flex) |
   | `src/formats/` (Agate) | `src/formats/NOTES.md` |
   | `src/plugin/` (Agate) | `src/plugin/NOTES.md` (buses, parameters and how they combine, state, what each format delivers) |
   | `src/dsp/clip/`, `src/dsp/chain/` (Galena) | `src/dsp/clip/NOTES.md` |
   | `src/dsp/feed/` (Galena) | `src/dsp/feed/NOTES.md` |
   | `src/dsp/` (Calcite: link, loudness, switching) | `src/dsp/NOTES.md` |
   | `src/dsp/<area>/` (Spinel: link, net, match (with analysis), edit, play, learn) | that area's `NOTES.md`; `src/plugin/NOTES.md` for the worker that runs them |
   | `common/link/` | Calcite's `src/dsp/NOTES.md` and Spinel's `src/dsp/link/NOTES.md`: both plugins' tests |
   | Parameters, presets, user-facing behaviour | `docs/MANUAL.md` |
   | `common/` (anything shared) | `common/DESIGN.md`, plus in **every** plugin's `src/ui/DESIGN.md` the sections on what you change (grep for it) |
   | Build, CI, packaging | root `DEVELOPMENT.md`, root `CMakeLists.txt`, `cmake/MyzelPlugin.cmake`, `tools/` |
   | A release, a version bump, the CHANGELOG, the website, a plugin's first release | `docs/RELEASING.md`, step by step (`tools/release.py`) |

   A large `NOTES.md` keeps its measurement records in a `MEASURED.md` beside it (stub headings
   mark what moved): read it for a past figure, or before changing what a section measured.
   A new `NOTES.md` or `MEASURED.md` starts with the working-notes quote under its title; copy it
   from any other.

4. Read the doc files in parallel in a single message — they are independent.

**Read big docs by section.** A doc under about 40 KB (`wc -c`; about 10k tokens) is read whole.
A larger one: list its headings (`grep -n '^#' <file>`), read its opening and the sections the
task touches with `offset`/`limit`, and grep it for the names you change. Read returns at most
about 25k tokens a call, so a whole read of the largest docs fails part way anyway.

A change to shared code or to code the plugins have in common (header bar, knobs, preset
manager, the UI kit) means checking every plugin that uses it: grep each plugin's docs for the
component and read those sections.

When unsure whether a doc is relevant, read its relevant sections. Under-reading costs a wrong
implementation; reading every doc whole costs more context than the task: the largest plans and
NOTES run to 20–35k tokens each.

**Docs are part of the deliverable.** If a change alters behaviour the docs describe, update
the doc in the same change: `PLAN.md` for where things stand, a new decision as the next entry in
`DECISIONS.md` (in PLAN.md's *Settled* where a plugin has no DECISIONS.md), `DESIGN.md` for UI,
`NOTES.md` for DSP (new measurement records in `MEASURED.md` where one exists), `MANUAL.md` for
anything a user sees. A finished step's status entry goes in
full into `HISTORY.md`, and as its bold lead line into PLAN.md's list. Regenerate the screenshots in
`docs/screenshots/` when the UI changes visibly: `tools/release.py screenshots <name>` (only those the docs and
website show are committed; never render straight into the folder).

## Commits

Work happens on `dev`; `main` receives finished work. CI runs Linux, Windows and macOS on both
(standard GitHub-hosted runners, free because the repo is public; never use larger runners). A push
to `dev` builds, on every system, only the plugins changed since the last green run (`tools/changed_plugins.sh`);
anything outside `plugins/` that isn't docs builds them all. **Commit only when asked.
Never push unless the user explicitly says "push"** — a remote URL or permission to commit is
not permission to push.

### Writing a commit message

**Subject only, by default.** One short line, imperative, no prefix. Most commits need no body
at all — don't add one just because there is room.

**A body, when the subject can't carry it, is a comma-separated list of short labels** — the
areas or items touched, a few words each. Not sentences, not paragraphs, no rationale, no
before/after narrative, no "this was broken because…". One line is the norm:

```
Umber: Rework header bar

Settings menu, Preset field save, Bypass caution colour, Snapshot self-test
```

Never write a multi-paragraph explanation of what was done or why — that belongs in the code
comments or the plugin docs, never in the commit body. Describe the code as it is now; don't
mention old names or superseded details.

**Track the issue.** When a commit refers to a GitHub issue, always end the subject with its
number in parentheses — `Umber: Fix the bypass click (#12)`; several: `(#12, #14)`. GitHub links
it from there. Look the issue up (`gh issue list`) when the task came from one without naming it.

**End every commit with the `Co-Authored-By:` trailer** the session's attribution names. The README's *AI usage* section relies on it.

## Commands

Run from the repo root. The dev build is `build-dev/` (Ninja, Release, LTO off); a fresh one:

```bash
cmake -S . -B build-dev -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_ENABLE_LTO=OFF
cmake --build build-dev                             # every plugin, tests and tools
ctest --test-dir build-dev --output-on-failure -j   # every suite, every plugin

xvfb-run -a tools/pluginval.sh umber build-dev      # pluginval, strictness 10
tools/package.sh umber build-dev                    # dist/ tarball with install.sh
```

`-DMYZEL_PLUGINS=umber` limits a build dir to one plugin. Plugins land in
`build-dev/plugins/<name>/<Name>_artefacts/Release/`. Each plugin's `README.md` lists its own
test, measurement and calibration commands.

## Verify what you changed, not the whole repo

A full `cmake --build build-dev && ctest --test-dir build-dev` builds and runs every suite of
every plugin. It is the **final gate** — run it once, when the change is finished, before
reporting done. It is not the edit loop. While iterating, build and run only what covers the
files you touched.

| Changed only | Loop with |
|---|---|
| one Umber model (`src/dsp/models/<m>/`) | `cmake --build build-dev --target UmberTests_<m>` + `build-dev/plugins/umber/tests/UmberTests_<m>` |
| one Cerulean algorithm (`src/dsp/algorithms/<a>/`) | `cmake --build build-dev --target CeruleanTests_<a>` + `build-dev/plugins/cerulean/tests/CeruleanTests_<a>` |
| one Mulberry machine (`src/dsp/machines/<m>/`) | `cmake --build build-dev --target MulberryTests_<m>` + `build-dev/plugins/mulberry/tests/MulberryTests_<m>` |
| one Viridian model (`src/dsp/models/<m>/`) | `cmake --build build-dev --target ViridianTests_<m>` + `build-dev/plugins/viridian/tests/ViridianTests_<m>` |
| Halite detector (`src/dsp/detector/`) | `cmake --build build-dev --target HaliteTests_detector` + `build-dev/plugins/halite/tests/HaliteTests_detector "[tag]"` |
| Halite shapes (`src/dsp/shapes/`) | `cmake --build build-dev --target HaliteTests_reduction` + `build-dev/plugins/halite/tests/HaliteTests_reduction "[tag]"` |
| Halite blocks (`src/dsp/blocks/`) | `cmake --build build-dev --target HaliteTests_blocks` + `build-dev/plugins/halite/tests/HaliteTests_blocks "[tag]"` (`[finder]`, `[player]`, `[songedit]`); the scan and the session: `HaliteTests "[scan]"`; found esses and edges: `HaliteMeasure blocks` (full corpus) |
| Basalt dynamics core and models (`src/dsp/dynamics/`, `src/dsp/models/`) | `cmake --build build-dev --target BasaltTests_dynamics` + `build-dev/plugins/basalt/tests/BasaltTests_dynamics "[tag]"` (`-s` prints the measured figures) |
| one Basalt model from M2 (`src/dsp/models/<m>/`: vca, fet, opto, varimu, upward) | `cmake --build build-dev --target BasaltTests_<m>` + `build-dev/plugins/basalt/tests/BasaltTests_<m> "[tag]"` (the core and that model only; `"[.perf]"` reports its cost) |
| Basalt Character (`src/dsp/character/`) | `cmake --build build-dev --target BasaltTests_character` + `build-dev/plugins/basalt/tests/BasaltTests_character`; through the chain `BasaltMeasure character --quick`, `aliasing --quick` |
| Basalt, anything else under `src/` | `cmake --build build-dev --target BasaltTests` + `build-dev/plugins/basalt/tests/BasaltTests "[tag]"` (`[chain]`, `[processor]`, `[state]`, `[learn]`, `[feed]`, `[display]`, `[presets]`, `[manual]`, `[golden]`, `[realtime]`) |
| Basalt gates and `BasaltMeasure` (`tests/support/`, `tools/measure/`) | `--target BasaltMeasure` + `build-dev/plugins/basalt/tools/BasaltMeasure selftest`, then `<gate> --quick --model <m> --jobs 2` (Character's gates and `learn` take no model); `BasaltTests "[measure]"`, `"[gates][<m>]"`; `perf --jobs 1` alone, void above load average 2; `corpuslearn` and `presets` need the full corpus (its held-out half has been run, `src/dsp/learn/NOTES.md`); `listen --out DIR` writes the listening kit |
| one Agate area (`src/dsp/<area>/`: player, stream, engine (control), flex, analysis, build; `src/dsp/engine/voice/`: voice; `src/formats/` and `src/dsp/engine/Instrument*.cpp`: formats) | `cmake --build build-dev --target AgateTests_<area>` + `build-dev/plugins/agate/tests/AgateTests_<area> "[tag]"` (that area alone; `AgateTests_interfaces` compiles each contract header; `AgateTests_flex` holds the Bungee smoke test; `AgateTests_formats` `"[sfz]"`, `"[pack]"`, `"[relink]"`, `"[browser]"`, `AGATE_SFZ_FUZZ=full` the full SFZ fuzz, about 9 min) |
| Agate processor, parameters, state, instrument host (`src/plugin/`, `src/dsp/EngineParts.cpp`), or areas together | `cmake --build build-dev --target AgateTests` + `build-dev/plugins/agate/tests/AgateTests "[tag]"` (`"[integration]"` the areas through the processor, `"[processor]"`, `"[presets]"`, `"[gate11]"`, `"[manual]"`, `"[demo]"` the VSCO demo; `AGATE_DEMO_WAV=<path>` keeps its render; `AgateTests_presetkit` for common/plugin's preset kit) |
| Agate gates and `AgateMeasure` (`tests/support/`, `tools/measure/`) | `--target AgateMeasure` + `build-dev/plugins/agate/tools/AgateMeasure selftest`, then `<gate> --quick --jobs 2` (`identity`, `aliasing`, `passband`, `clicks`, `seams`, `stream`, `determinism`, `golden`, `perf`, `flex`, `flexperf`, `browser`; the analysis gates `rootkey`, `layers`, `loudness`, `crop`, `onsets`, `autoloop`, `zonepernote` need `AGATE_CORPUS`); `AgateTests "[measure]"`, `"[gates][<gate>]"`; `stream`, `perf`, `flexperf` and `browser` run alone, `perf --cpu 4` (void above load average 2); the holdout (`--split holdout`) runs once, logged in the corpus's `holdout-runs.tsv`; goldens re-recorded only for an intended sound change (`golden --update-golden`) |
| one Inkcap module (`src/dsp/modules/<m>/`) | `cmake --build build-dev --target InkcapTests_<m>` + `build-dev/plugins/inkcap/tests/InkcapTests_<m>` |
| Inkcap seeds, clock, capture (`src/dsp/common/`) | `cmake --build build-dev --target InkcapTests_common` + `build-dev/plugins/inkcap/tests/InkcapTests_common` |
| Inkcap chain (`src/dsp/chain/`, `Module.h`) | `--target InkcapTests_chain InkcapMeasure` + `build-dev/plugins/inkcap/tests/InkcapTests_chain`, `build-dev/plugins/inkcap/tools/InkcapMeasure all --quick` |
| Galena, anything under `src/` | `cmake --build build-dev --target GalenaTests` + `build-dev/plugins/galena/tests/GalenaTests "[tag]"` (`[parameters]`, `[buses]`, `[identity]`, `[processor]`, `[state]`, `[presets]`, `[latency]`, `[realtime]`, `[clip]` (`[adaa]`), `[engine]`, `[chain]`, `[input]`, `[learn]`, `[feed]`, `[gates]`, `[golden]`, `[measure]`; `"[.perf]"` the cost); DSP changes: `--target GalenaMeasure` + `build-dev/plugins/galena/tools/GalenaMeasure <gate> --quick --jobs 2` (`selftest`, `ceiling`, `residue`, `aliasing`, `passband`, `autogain`, `delta`, `clicks`, `latency`, `determinism`; `all` without `--quick` the full grids, about 2 min; `perf --cpu 4` alone, void above load average 2); goldens re-recorded only for an intended sound change (`GALENA_UPDATE_GOLDEN=1 … "[golden]"`); the editor (`src/ui/`): `--target GalenaUiSnapshot` + `xvfb-run -a build-dev/plugins/galena/tools/GalenaUiSnapshot_artefacts/Release/GalenaUiSnapshot <scratch dir> --selftest`, then the same without `--selftest` and look at the PNGs |
| Calcite, anything under `src/` (both plugins) | `cmake --build build-dev --target CalciteTests` + `build-dev/plugins/calcite/tests/CalciteTests "[tag]"` (`[tap]`, `[switch]`, `[pairing]`, `[fidelity]`, `[handover]`, `[placement]`, `[status]`, `[loudness]`, `[clicks]`, `[render]`, `[realtime]`; `"[.perf]"` the cost) |
| Spinel, anything under `src/` | `cmake --build build-dev --target SpinelTests` + `build-dev/plugins/spinel/tests/SpinelTests "[tag]"` (`[analysis]`, `[net]`, `[match]`, `[roles]`, `[identity]`, `[learn]`, `[edits]`, `[determinism]`, `[transport]`, `[changed]`, `[state]`, `[restore]`, `[parameters]`, `[realtime]`, `[manual]`); one pair offline: `SpinelAlign lead.wav double.wav out.wav` |
| chain, processor, parameters, presets | `--target <Name>Tests` + `build-dev/plugins/<name>/tests/<Name>Tests "<test name or [tag]>"` |
| `src/ui/` | `--target <Name>UiSnapshot` + `xvfb-run -a …/<Name>UiSnapshot <scratch dir> --selftest`, then look at the PNGs (Basalt's wants `xvfb-run -a -s "-screen 0 4000x2600x24"`; Calcite's `CalciteUiSnapshot` covers both editors; Agate's wants `xvfb-run -a -s "-screen 0 4000x2600x24"`, `AGATE_CHECKS_ONLY=<owner>` for one view's checks, `AGATE_TIMING_ONLY=1` the timing) |
| `common/ui/` | every plugin: self-tests, and `tools/ui_diff.py <plugin> build-dev <baseline>` (record the baseline before the change) |
| `common/ui/workbench/` | every plugin that links `MyzelWorkbench` (Halite, Calcite, Galena, Agate, Basalt, Spinel): its self-test and `tools/ui_diff.py <plugin>` against a baseline recorded before the change |
| one plugin, done | `cmake --build build-dev` + `ctest --test-dir build-dev/plugins/<name> --output-on-failure -j` |
| root CMake, `tools/`, shared code | the full gate |

Rules of thumb:

- **Narrowest first.** One test case before its executable, one executable before the plugin,
  the plugin before the full run. Never run every suite to find out whether one new test passes.
- **The plugins are independent.** A change inside `plugins/umber/` cannot break Cerulean or
  Mulberry, and so on. Touching one is never a reason to build or test another.
- **UI changes need eyes.** Tests don't catch a misdrawn panel: render snapshots and look at
  them before reporting done.
- **Golden files are re-recorded only for an intended sound change**
  (`<NAME>_UPDATE_GOLDEN=1 … "[golden]"`), and the commit says so. A golden failure after a
  refactor is a bug, not a reason to re-record.
- **One full run at the end** — and only one. If it comes back red, fix everything it flags,
  verify the fixes with the narrow commands, then repeat the full run once.
- **pluginval is opt-in** — for changes to the processor, parameters, state, bus layout or
  editor lifetime, and before packaging; `tools/clap_validator.sh <plugin> build-dev` checks the CLAP
  the same way (it builds clap-validator with cargo on first use).

## Writing comments

Write comments the way a colleague would leave them: one line, to the point, only where the
code can't say it itself. Match the comment density of the file you're in.

**A comment earns its place when it explains *why*.** A non-obvious constraint, a workaround,
an ordering that matters, a deliberate deviation, a units or range assumption in DSP code.
Never restate *what* the line does.

```cpp
// The chain updates bias every 32 samples; ramp it so the component change does not tick.
```

**Delete on sight:**

- Restatements — `// increment the counter`, `// set gain to unity`.
- Section banners — `// ---- helpers ----`, `// State`, `// Handlers`.
- Narration of your own edit — `// changed this to fix the filter bug`, `// new`,
  `// previously used a std::vector`. Diffs carry that, not the source.
- Multi-line rationale essays. If it takes a paragraph, it belongs in `PLAN.md`, `DESIGN.md`
  or a `NOTES.md`; leave a one-line pointer instead.
- Ceremonial doc blocks that repeat the signature.

**Doc blocks** (`/** … */`, JUCE style): short, on a class or a function whose name and types
leave something open. No `@param`/`@return` blocks restating the signature.

**Tone:** plain and declarative. No hedging, no apologising, no "note that", no exclamation
marks, no TODOs without a concrete next step.

## Conventions

- **Formatting:** JUCE style via `.clang-format` (Allman braces, 4 spaces, space before
  non-empty parentheses).
- **Audio thread:** no allocation, locks, I/O or logging in `processBlock` and anything it
  calls. Engines are pre-allocated in `prepareToPlay`; the UI reads the audio thread only
  through atomics.
- **Frozen identifiers, from 1.0:** parameter IDs, UI state keys (`UiState.h`), preset/state
  tags and plugin IDs are never renamed once a plugin reaches 1.0; sessions and presets depend on
  them. Until then every plugin is beta (root `README.md`): renaming them, or shifting a choice
  parameter's values, is allowed. Note the change in the plugin's `PLAN.md` and update its
  factory presets and tests to match.
- **Vendor identity comes from the root CMake** (`MYZEL_COMPANY_NAME`, `MYZEL_ID_PREFIX`,
  `MYZEL_LV2_PREFIX`, `MYZEL_MANUFACTURER_CODE`). Never hardcode it in a plugin.
- **Options:** shared ones are `MYZEL_*` in the root `CMakeLists.txt`; plugin-specific ones
  (e.g. `CERULEAN_ONLY_HALL`) stay in the plugin's CMake.
- **Colours** come from the plugin's `Theme` palette. Drawing code defines no colour literals
  except neutral black/white shading alphas.
- **The tools lane has one palette** (`common/DESIGN.md`, *Workbench*, *Lane palette*): amber accent, burnt-orange
  second accent, coral caution, six categorical colours, all defined in the workbench kit. A tools-lane plugin
  never brings a colour of its own; `brand()` is its name and version only.
- **Never edit generated files** — JUCE BinaryData (`<Name>Assets.h`), anything under `build*/`
  or `dist/`.

## Agent skills

### Issue tracker

GitHub Issues on `mtunix/myzel-audio`, via the `gh` CLI. See `docs/agents/issue-tracker.md`.

### Triage labels

The five default labels: `needs-triage`, `needs-info`, `ready-for-agent`, `ready-for-human`, `wontfix`. See `docs/agents/triage-labels.md`.

### Domain docs

Single-context: root `GLOSSARY.md` and `docs/adr/`, created lazily. See `docs/agents/domain.md`.

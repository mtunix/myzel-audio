# Calcite Tap and Calcite Switch

A one-button reference switch for the master bus, by **Myzel Audio**. Put a commercial track on its
own track in your project, lined up with your song, with **Calcite Tap** last on that track.
**Calcite Switch** goes last on the master bus and has one button. Press it and you hear the
reference instead of your mix, at the same loudness and without your mastering chain on it. Press it
again and you're back on your mix. Several references sit side by side, each one click away.

I built it for a friend who'd rather press one button than route his project to check a reference.

![Calcite Switch](docs/screenshots/02-switch-reference-dark.png)
![Calcite Tap](docs/screenshots/20-tap-linked-dark.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

Free and open source (AGPLv3). VST3 and CLAP on Linux, macOS and Windows, plus LV2 on Linux and AU
on macOS; no Standalone, since the pair only works inside a host. Tried in REAPER on Linux. In beta
until 1.0: saved sessions may change between releases.

What is in this version and what is not yet verified: [release notes](docs/RELEASE_NOTES.md).

## How it works

- **Tap outputs silence** and hands its track's audio to Switch through memory the two plugins share,
  so the reference never reaches the master bus and never goes through your chain. No routing, no
  mute.
- **By song position.** Tap stores what its track plays at each position; Switch plays what was
  stored for its own position. The reference stays on the grid through loops, seeks and hosts that
  process tracks ahead of time.
- **Switch replaces its own input:** on Mix it passes your master bit for bit, on a reference it plays
  that reference, with a 20 ms crossfade between any two. Your chain keeps running either way.
- **Reference slots:** room for three beside the mix, each Tap in its own; a fourth widens the window,
  up to 16.
- **Loudness match** (off by default): BS.1770 loudness of the mix and every reference over the last 30 s
  of playback; each reference is levelled to the mix (−24 … +6 dB, gliding over about 2 s). The mix is never touched.
- **Safe to bounce:** an offline render always gets the mix.
- **Master bus or any track:** no latency on the master; Placement (bottom right) set to Any track lets
  Switch work on a bus track for 20 ms of latency the host compensates.

## Controls

**Calcite Tap** has no parameters. Its name (default "Reference"), which Switch shows it by, and its
link, which keeps the pairing across sessions, are saved with the session.

**Calcite Switch**, in the host's order: **Listen** (Mix or Reference, default Mix; not saved, so a
session always opens on Mix) · **Reference** (Ref 1 … 16, the slot Listen plays) · **Match** (loudness
match, default off) · **Trim 1 … 16** (±12 dB, 0.1 dB steps, on that slot's reference) · **Bypass**. Each
slot's Tap and Placement (Master bus or Any track) are saved with the session, not parameters. Every detail: the
manual's *Controls*.

Buses, both plugins: **Input** and **Output**, mono or stereo, the same on both.

The windows are the tools lane's workbench, freely resizable, in a dark and a light theme: Switch
from 420 × 240, Tap from 320 × 140 (`src/ui/DESIGN.md`).

## For developers

How it's built, building and testing. Setup for the whole repository: [DEVELOPMENT.md](../../DEVELOPMENT.md).

### How it's built

- **Two plugins from one folder**, `CalciteTap` (`src/tap`) and `CalciteSwitch` (`src/switch`), sharing
  `src/dsp` (the link, the loudness meter, Switch's path) and the editors' brand (`src/ui/common`).
- **One named shared-memory segment per user** (`shm_open` on Linux and macOS, `CreateFileMapping` on
  Windows): 16 slots, each a ring of 2¹⁸ frames with a seqlock tag per frame (epoch, clock, position).
  One writer per slot, any readers, atomics only on the audio threads. The details:
  [src/dsp/NOTES.md](src/dsp/NOTES.md).
- **Gated against the task:** Switch on Mix is its input bit for bit; on Reference, Match off, Trim 0,
  it is Tap's input bit for bit; Tap's output is exactly 0 in every path; the handover stays
  sample-aligned with the playhead through render-ahead up to 1 s, random block sizes on each side,
  seeks, loops and skipped blocks, and on two threads at once; clicks under −60 dB; the meter on EBU
  Tech 3341; the match on album masters; no allocation on either audio thread.
- **CPU budget**, at 48 kHz stereo: Tap 0.05 % of a core, Switch 0.2 %; measured 0.008 % and
  0.05–0.08 %.

### Status

Version 0.2.0 ([release notes](docs/RELEASE_NOTES.md)). Verified on Linux: every test suite (79 cases, three of them on two threads),
the editors' self-test, pluginval at strictness 10 on the VST3 and the LV2 of both plugins,
clap-validator 0.4.1 on both CLAPs (no fault in Calcite; the release notes' *Known issues*), the
release tarball and its `install.sh`, and REAPER 7.85 (aligned bit for bit through anticipative
processing and seeks). Not yet verified: Windows and macOS in a host, Bitwig, Ardour and REAPER's
separate-process bridging, sandboxed hosts, Tap and Switch in two processes at once (the threaded test
shares one process), a screen reader. Known issues: the manual's *Limits and known issues*.

### Building

From the repository root (`../..`); dependencies: [DEVELOPMENT.md](../../DEVELOPMENT.md).
`-DMYZEL_PLUGINS=calcite` builds only Calcite:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=calcite
cmake --build build
```

Plugins land in `build/plugins/calcite/CalciteTap_artefacts/Release/` and
`build/plugins/calcite/CalciteSwitch_artefacts/Release/` (VST3, CLAP, LV2). `tools/package.sh calcite
build` builds one release tarball for both in `dist/`, with an `install.sh`.

### Testing

```sh
ctest --test-dir build/plugins/calcite --output-on-failure        # every Calcite suite
build/plugins/calcite/tests/CalciteTests                          # both plugins
build/plugins/calcite/tests/CalciteTests "[tap]"                  # Tap: metadata, buses, silence, name and link ID
build/plugins/calcite/tests/CalciteTests "[switch]"               # Switch: parameters, buses, identity, state
build/plugins/calcite/tests/CalciteTests "[silence]"              # Tap's output exactly 0, every path, bypassed or rendering
build/plugins/calcite/tests/CalciteTests "[identity]"             # Switch on Mix: the input bit for bit, Match on or off
build/plugins/calcite/tests/CalciteTests "[state]"                # session round trips, Listen not stored, damaged and foreign state
build/plugins/calcite/tests/CalciteTests "[saving]"               # a save on one thread while another edits, and its bytes at rest
build/plugins/calcite/tests/CalciteTests "[pairing]"              # the Tap list, auto choice, re-pairing, two Switches, 16 slots
build/plugins/calcite/tests/CalciteTests "[fidelity]"             # on Reference, Match off, Trim 0: Tap's input bit for bit
build/plugins/calcite/tests/CalciteTests "[handover]"             # render-ahead, seeks, loops, skipped blocks; stopped: stream order
build/plugins/calcite/tests/CalciteTests "[threads]"              # Tap rewriting a loop while Switch reads it on another thread: no torn frame
build/plugins/calcite/tests/CalciteTests "[status]"               # No Tap, No signal, Tap late, Linked, rate mismatch, rendering
build/plugins/calcite/tests/CalciteTests "[placement]"            # Switch run before its Tap: Tap late on Master bus, aligned on Any track; latency, session
build/plugins/calcite/tests/CalciteTests "[render]"               # rendering passes the mix bit for bit
build/plugins/calcite/tests/CalciteTests "[loudness]"             # K-weighting, EBU Tech 3341, the window, the match (synthetic and the committed masters)
build/plugins/calcite/tests/CalciteTests "[clicks]"               # every switch below −60 dB
build/plugins/calcite/tests/CalciteTests "[realtime]"             # no allocation on either audio thread
build/plugins/calcite/tests/CalciteTests "[manual]"               # the embedded manual: every heading's anchor against GitHub's, a section and a table row by anchor, the map's links
build/plugins/calcite/tests/CalciteTests "[.perf]"                # the cost of each plugin (hidden)
xvfb-run -a tools/pluginval.sh calcite build 10 vst3,lv2           # pluginval, strictness 10, both plugins
xvfb-run -a clap-validator validate build/plugins/calcite/CalciteSwitch_artefacts/Release/CLAP/CalciteSwitch.clap   # clap-validator 0.4.1 (a release binary from free-audio/clap-validator); the same for CalciteTap
```

The editors (`src/ui/DESIGN.md`, *Snapshot tool and self-test*):

```sh
xvfb-run -a build/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir> --selftest   # the editors' self-test
xvfb-run -a build/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir>              # both editors to PNG
```

`docs/screenshots` keeps only the scenes the docs and the website show (`tools/release.py screenshots
calcite` re-renders them); the loudness figures come from noise on both sides, not from music.

### References

- ITU-R BS.1770-5, *Algorithms to measure audio programme loudness and true-peak audio level*:
  K-weighting and gating. EBU R 128 and EBU Tech 3341, *Loudness Metering: 'EBU Mode' metering to
  supplement EBU R 128 loudness normalization*: the meter's conformance signals.
- The K-weighting's analogue prototype parameters as libebur128 fits them to BS.1770's 48 kHz
  coefficients (read, not copied).
- H.-J. Boehm, *Can seqlocks get along with programming language memory models?* (MSPC 2012): the
  frame seqlock's fences.

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.
The windows' typefaces, Inter and JetBrains Mono, are under the SIL Open Font License 1.1
(`common/ui/workbench/assets/fonts/OFL.txt` at the repository root, the workbench kit's; versions,
sources and checksums in `ATTRIBUTION.md` beside it). The committed test excerpts are CC BY 4.0 cuts
of AlbumDB's masters (`tests/corpus/ATTRIBUTION.md`); nothing from them is shipped in a plugin.

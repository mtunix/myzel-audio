# Spinel

Lines up doubled vocals, by **Myzel Audio**. Put it on the lead and on every double or harmony, press **Learn all** and
play the part once: the doubles then start and end their words with the lead. It moves words in time and nothing else, and it
does so while you play: no editing, no rendered files, no routing.

![Spinel on a double](docs/screenshots/07-double-learned-dark.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

Free and open source (AGPLv3). VST3 and CLAP on Linux, macOS and Windows, plus LV2 on Linux and AU on macOS, from one installer
per system that holds every Myzel Audio plugin. No Standalone, since it needs a host's song position. In beta until 1.0: saved
sessions may change between releases.

What is in this version and what is not yet verified: [release notes](docs/RELEASE_NOTES.md).

## How it works

- **Learn once.** While the song plays, each double hears itself and the lead, through memory the instances share. It keeps
  the timing it found in the session, never the audio.
- **Matching** is done by a small neural network trained to hear the same word in different voices, so harmonies and other singers
  can be matched too. It runs on your machine, inside the plugin, in a few seconds after Learn.
- **Joins, not stretching.** A word moves by leaving out or repeating whole periods of the voice, or a little of a pause. Between
  joins the output is the recording, sample for sample.
- **Tightness** says how loose the double may stay. A word that is close enough is not touched.
- **You have the last word:** drag, add, keep or remove any match, or leave a part alone. All of it survives learning again.
- **It notices a new take,** of the double or the lead, and names the part to learn again.
- **The lead** passes through bit for bit, without latency.

## Controls

**Tightness** (0 to 100 %, default 80) · **Range** (100, 250 or 500 ms, default 250; it sets the latency) · **Bypass**. The
role (Lead or Double), the name, the lead followed, what was learned and the edits are saved with the session, not
parameters. Every detail: the manual's *Controls*.

Buses: **Input** and **Output**, mono or stereo, the same on both.

## For developers

Setup for the whole repository: [DEVELOPMENT.md](../../DEVELOPMENT.md). Design and decisions: `PLAN.md`, `DECISIONS.md`; each
part's `NOTES.md` under `src/`.

### Status

Version 0.1.0 ([release notes](docs/RELEASE_NOTES.md)), the first beta. Verified on Linux: the test suite, pluginval at strictness 10
(VST3, LV2), clap-validator, and REAPER 7 by hand (VST3, CLAP, LV2). Not yet verified: any other host, any host on Windows or macOS,
hosts that run plugins in separate processes, and doubles from a real song. Known issues: the release notes' *Known issues*.

### Building and testing

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=spinel
cmake --build build
ctest --test-dir build/plugins/spinel --output-on-failure

build/plugins/spinel/tests/SpinelTests "[identity]"       # lead untouched; a double with nothing to do is a plain delay
build/plugins/spinel/tests/SpinelTests "[learn]"          # learning, again and in parts, Learn all, refusals
build/plugins/spinel/tests/SpinelTests "[edits]"          # moved points and parts left alone
build/plugins/spinel/tests/SpinelTests "[determinism]"    # block sizes and start positions
build/plugins/spinel/tests/SpinelTests "[transport]"      # jumps, loops, starts mid-phrase
build/plugins/spinel/tests/SpinelTests "[watch],[changed]" # another recording, in part or whole, in either track
build/plugins/spinel/tests/SpinelTests "[roles],[state],[realtime],[manual]"
build/plugins/spinel/tests/SpinelTests "[parameters]"     # typed text and what is shown
build/plugins/spinel/tests/SpinelTests "[restore]"        # a session restored on another thread
build/plugins/spinel/tools/SpinelAlign lead.wav double.wav out.wav --tightness 80 --range 250   # the same, offline
xvfb-run -a build/plugins/spinel/tools/SpinelUiSnapshot_artefacts/Release/SpinelUiSnapshot <dir> --selftest
xvfb-run -a build/plugins/spinel/tools/SpinelUiSnapshot_artefacts/Release/SpinelUiSnapshot <dir>   # SPINEL_SCENES=song|listen|change|lead|double for one group
```

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option. The window's typefaces, Inter
and JetBrains Mono, are under the SIL Open Font License 1.1 (`common/ui/workbench/assets/fonts/OFL.txt`).

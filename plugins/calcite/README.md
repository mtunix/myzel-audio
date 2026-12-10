# Calcite Tap and Calcite Switch

A one-button reference switch for the master bus, by **Myzel Audio**. Put a commercial track on its
own track in the project, on the grid next to your song, with **Calcite Tap** last on that track.
**Calcite Switch**, last on the master bus, has one button: press it and you hear the reference
alone, without your mastering chain, in place of your mix, matched in loudness. Press it again and
you are back on the mix.

**Status: in development (M2, the editors).** Both plugins work, each with its workbench window:
Tap hands its track to Switch through shared memory, aligned with the playhead (also through
REAPER's anticipative processing and seeks), and Switch plays it in place of the mix with a 20 ms
crossfade, matched in loudness, and passes the mix whenever the host renders. Switch shows Mix and
Reference side by side with their loudness, the match it applies, and which Tap it plays; Tap shows
its name, whether a Switch reads it, and what it sends. Next: the manual and the release (M3). The
plan and every gate: [PLAN.md](PLAN.md); how the handover and the match work:
[src/dsp/NOTES.md](src/dsp/NOTES.md); the editors: [src/ui/DESIGN.md](src/ui/DESIGN.md).

![Calcite Switch](docs/screenshots/02-switch-reference-dark.png)
![Calcite Tap](docs/screenshots/20-tap-linked-dark.png)

Formats: VST3, CLAP, LV2 (Linux first; Windows/macOS build unsigned in CI). No Standalone: the pair
only works in a host. Licence: AGPLv3. A utility of the tools lane, after [Halite](../halite),
[Basalt](../basalt) and [Galena](../galena).

## Controls

**Calcite Tap** has no parameters. Its name (default "Reference"), which Switch lists it by, and
its link ID, which keeps the pairing across sessions, are saved with the session.

**Calcite Switch**, frozen from M0, in the host's order: **Listen** (Mix or Reference, default Mix;
not saved, so a session always opens on Mix) · **Match** (loudness match, on) · **Trim** (±12 dB,
0.1 dB steps, on the reference) · **Bypass**. The chosen Tap is saved with the session, not a
parameter.

Buses, both plugins: **Input** and **Output**, mono or stereo, the same on both.

## Building

From the repository root (see [DEVELOPMENT.md](../../DEVELOPMENT.md)):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=calcite
cmake --build build
```

Plugins land in `build/plugins/calcite/CalciteTap_artefacts/Release/` and
`build/plugins/calcite/CalciteSwitch_artefacts/Release/` (VST3, LV2, CLAP).

## Testing

```sh
ctest --test-dir build/plugins/calcite --output-on-failure        # every Calcite suite
build/plugins/calcite/tests/CalciteTests                          # both plugins
build/plugins/calcite/tests/CalciteTests "[tap]"                  # Tap: metadata, buses, silence, name and link ID
build/plugins/calcite/tests/CalciteTests "[switch]"               # Switch: parameters, buses, identity, state
build/plugins/calcite/tests/CalciteTests "[silence]"              # Tap's output exactly 0, every path, bypassed or rendering
build/plugins/calcite/tests/CalciteTests "[identity]"             # Switch on Mix: the input bit for bit, Match on or off
build/plugins/calcite/tests/CalciteTests "[state]"                # session round trips, Listen not stored, damaged and foreign state
build/plugins/calcite/tests/CalciteTests "[pairing]"              # the Tap list, auto choice, re-pairing, two Switches, 16 slots
build/plugins/calcite/tests/CalciteTests "[fidelity]"             # on Reference, Match off, Trim 0: Tap's input bit for bit
build/plugins/calcite/tests/CalciteTests "[handover]"             # render-ahead, seeks, loops, skipped blocks; stopped: stream order
build/plugins/calcite/tests/CalciteTests "[status]"               # No Tap, No signal, Linked, rate mismatch, rendering
build/plugins/calcite/tests/CalciteTests "[render]"               # rendering passes the mix bit for bit
build/plugins/calcite/tests/CalciteTests "[loudness]"             # K-weighting, EBU Tech 3341, the window, the match
build/plugins/calcite/tests/CalciteTests "[clicks]"               # every switch below −60 dB
build/plugins/calcite/tests/CalciteTests "[realtime]"             # no allocation on either audio thread
build/plugins/calcite/tests/CalciteTests "[.perf]"                # the cost of each plugin (hidden)
xvfb-run -a tools/pluginval.sh calcite build 10 vst3,lv2           # pluginval, strictness 10, both plugins
xvfb-run -a build/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir> --selftest   # the editors' self-test
xvfb-run -a build/plugins/calcite/tools/CalciteUiSnapshot_artefacts/Release/CalciteUiSnapshot <dir>              # both editors to PNG
```

`docs/screenshots` keeps a few of the snapshot tool's scenes at 1×; the loudness figures come from
noise on both sides, not from music.

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.

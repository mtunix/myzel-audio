# Viridian release notes

## 0.1.0: the first release

Viridian is an analogue EQ. Five circuits share one panel: a passive valve program EQ, a class-A
module with coils and transformers, a discrete module whose bands narrow as you push them, a console
channel EQ with two generations of curves, and a clean mastering parametric. The curves, the way
the knobs pull on each other and the colour all come from the circuit you pick. How to use it: the
[manual](MANUAL.md).

### What is in it

- **Five models on the same knobs:** Passive, Inductor, Proportional, Console and Mastering. Changing the
  model never moves a knob; the legends and scales change with it, and what a model does not have dims.
- **A curve window that shows the real thing:** the response the circuit runs, each band behind it, and
  a live analyser (post, or pre and post).
- **Drive** pushes the signal into the amps, coils and transformers. **Auto Gain** (on by default) keeps the
  level where it was; turn it off and Drive gets louder as well, as on the hardware.
- **EQ In** takes out the curve and leaves the circuit in; **Stereo** puts the curve on both sides, the
  middle or the sides alone.
- **Two views:** a hardware-style panel, and a studio view with exact values, meters and nodes you
  drag on the curve.
- **Tolerance** lets left and right differ as two real units do, **Noise** adds the circuit's own hiss and hum.
  Both are off by default.
- **40 factory presets** in seven categories, your own presets, A/B compare, undo, a window from 75 to 200 %, and the
  manual inside the plugin (**F1** over any control).

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2, Standalone | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, *Known issues*). Needs glibc 2.35 or newer. Tried in REAPER 7.86 by scripts only |
| Windows x64 | VST3, CLAP, Standalone | built and tested by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU, Standalone | built and tested by CI, unsigned; not yet tried in a host |

Mono or stereo in and out. Tested at 44.1 to 192 kHz. Latency: 33 samples at every rate, for every model.
Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)).

### Good to know

- Passive lifts the highs by about half a decibel when it is flat, Inductor and Proportional the very top by up to a
  quarter, Console by a tenth. That is the circuit, not a fault. Mastering is flat.
- There is no published schematic for the Mastering and Proportional kinds of EQ: those two are our
  own circuits, built to the behaviour their makers describe.

### Known issues

- **Nobody has done a listening pass.** The models are checked against their circuits and the published figures, the presets
  are levelled by measurement. How they sound on real material is still to be judged, and may change before 1.0.
- **Nobody has worked with it in a DAW yet.** Scripts have, in REAPER 7.86 on Linux: played, rendered, saved and
  opened again, the VST3 and the CLAP with automation. All three formats gave the same audio to the sample.
  Reports are welcome: [issues](https://github.com/mtunix/myzel-audio/issues).
- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.
- **CPU:** Passive, Inductor, Proportional and Mastering have not been measured on a quiet machine. Console, at 48 kHz stereo,
  costs under 1 % of one core with ordinary levels, up to about 4 % near its clipping point, and up to about 11 % with
  Drive at full and a band boosted. Passive and Inductor probably cost more than Console at ordinary levels.
- **clap-validator** gives one warning, not a fault in Viridian: a state of random bytes counts as loaded, because
  the CLAP wrapper cannot report that Viridian ignored it.

### Credits and licences

- Viridian is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The editor embeds **Inter** (The Inter Project Authors) and **JetBrains Mono** (The JetBrains Mono Project
  Authors), unmodified, under the SIL Open Font License 1.1.

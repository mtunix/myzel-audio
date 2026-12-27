# Inkcap release notes

## 0.1.0: the first release

Inkcap makes a sound older, worse and more interesting. Six modules (malfunctions, wobble, saturation,
digital decay, noise and small spaces) sit behind one XY pad: **Damage** sets how much, **Chaos** how
unpredictable. How to use it: the [manual](MANUAL.md).

### What is in it

- **Six modules in a fixed order,** each with an On key, an Amount, a Type and its own controls:
  **Glitch** (a CD that skips, tape being chewed, a transport that stalls, a sampler clock that sags, on
  your song's grid), **Warble** (wow, flutter, drift), **Crush** (tape, cassette, valve, fuzz),
  **Bits** (two samplers and a telephone line), **Hiss** (vinyl, tape, hum) and **Room** (closet, room,
  spring, hall).
- **Damage** takes every module from clean to its Amount. At 0 the output is the input, delayed by the
  latency, bit for bit, whatever is switched on (with Output at 0 dB).
- **Chaos** turns steady, periodic wear into unpredictable wear.
- **Seeds:** everything random comes from one seed and the position in your song, so the same seed gives
  the same glitches at the same bars on every play and every bounce. Copy a seed, paste it into another
  session, or type a word as one. **Lock** keeps it while you load presets, and the last 8 are in the menu.
- **Glitch's page shows the next four bars** of events, exactly as they will play.
- **Match** keeps the loudness about the same while you move Damage; on by default.
- **54 factory presets** in ten categories, each with its own seed; your own presets, A/B and undo.
- **One window** from 75 to 200 %: the pad, the modules and the presets on one display. The manual is inside the plugin (**F1**
  over a key, the seed or the preset's name).

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2, Standalone | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, *Known issues*). Needs glibc 2.35 or newer. Tried in REAPER 7.86 by scripts only |
| Windows x64 | VST3, CLAP, Standalone | built and tested by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU, Standalone | built and tested by CI, unsigned; not yet tried in a host |

Mono in and out, stereo in and out, or mono in and stereo out. Tested at 44.1 to 192 kHz. Latency: 9 samples at every
rate. Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)).

### Measured

Through the plugin's whole chain:

- Damage 0 is bit-identical to the delayed input, for every module and type, at 44.1, 48, 96 and 192 kHz;
- the same render to the bit at every block size from 1 to 4096 samples;
- Match holds the loudness of pink noise within ±1 dB over the whole range of Damage, for every type at its default
  settings;
- Crush's aliasing stays under −80 dBc at every Drive at 44.1 kHz;
- a partial Mix stays within 0.4 dB of the in-phase sum for every type of Crush and Bits, so it does not comb.

### Known issues

- **Nobody has done a listening pass.** The modules, the Damage curves and the presets were set by
  measurement, not by ear, so their sound may change before 1.0.
- **Nobody has worked with it in a DAW yet.** Scripts have, in REAPER 7.86 on Linux: played, rendered, saved and
  opened again, the VST3 and the CLAP with automation. All three formats gave the same audio to the sample.
  Host programs, loops and copying a seed have run in tests only. Reports are welcome: [issues](https://github.com/mtunix/myzel-audio/issues).
- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.
- **clap-validator** gives one warning, not a fault in Inkcap: a state of random bytes counts as loaded, because
  the CLAP wrapper cannot report that Inkcap ignored it.
- **CPU is not measured on a quiet machine.** On a busy one, every module at full Damage at its heaviest type
  read about 3.5 % of one core at 48 kHz stereo at best; the budget is 4 %.
- **Bits can click:** its steps are its sound. The other modules are built not to.

### Credits and licences

- Inkcap is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The editor embeds **Inter** (The Inter Project Authors) and **JetBrains Mono** (The JetBrains Mono Project
  Authors), unmodified, under the SIL Open Font License 1.1.
- Nothing in Inkcap is a recording: its noise, crackle and hum are synthesised.

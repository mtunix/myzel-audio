# Basalt release notes

## 0.1.0: the first release

Basalt is a compressor for everything from one vocal to the master bus. Pick one of six models, press
Learn, play a typical part, and Threshold is set for the amount of compression you asked for. How to use
it: the [manual](MANUAL.md).

### What is in it

- **Six models with the same controls:** **Clean**, transparent; **VCA**, firm, with a Peak or an RMS
  detector; **FET**, very fast; **Opto**, slow to let go, and slower the longer it has worked; **Vari-mu**,
  whose ratio rises with the level; **Upward**, which lifts quiet parts and leaves loud ones alone. They
  are built from the published behaviour of their families, not from any one unit, and add no
  saturation of their own.
- **Learn:** hears 8 seconds and sets Threshold so that the louder half is turned down by **Target** on
  average (Upward: the quieter half lifted). One undo step; nothing moves afterwards. A second press stops it.
- **Character:** saturation apart from the compression, off by default. **Warm**, **Iron** and **Edge**,
  with Drive, before or after the compressor, and a link that raises Drive with Threshold. It is
  oversampled and antialiased, and Mix does not comb with it.
- **A window on one scale:** level histogram, timeline, curve and meters share 0 to −60 dBFS, and the
  threshold is one line through the first three. Drag it, the curve's points or the key filters.
  Resizable from 960 × 520, in a dark and a light theme.
- **Key EQ and side chain:** a high-pass, a low-pass and a bell for what the detector hears, or another
  track as the key.
- **Stereo:** Linked with an adjustable Stereo link, Unlinked, Mid, Side, or Mid and Side apart.
- **Also:** look-ahead to 10 ms, Range, Auto Release, a fixed Auto Gain, Mix with a lock, Listen (Output,
  Key, Delta), and a Live mode that reports no latency.
- **32 presets** by source, each meant to be followed by a Learn. A/B, undo and your own presets.
- **The manual in the plugin:** press **F1** over a control.
- **Idle is identity:** with nothing to do, Character and Auto Gain off, Mix at 100 % and the gains at 0 dB, the
  output is the input, delayed by the latency, bit for bit.

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2, Standalone | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator on the CLAP (no failures; one warning, *Known issues*). Needs glibc 2.35 or newer. Tried in REAPER 7.86 by scripts only |
| Windows x64 | VST3, CLAP, Standalone | built and tested by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU, Standalone | built and tested by CI, unsigned; not yet tried in a host |

Mono or stereo in and out, an optional side chain. 44.1 to 192 kHz. Latency in Normal: 11.7 ms at 44.1 kHz,
11.6 ms at 48 kHz, the same at every setting. Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)).

### Measured

Through the plugin as a host drives it:

- the steady reduction within ±0.25 dB of each model's specified curve, on 1 kHz tones and a constant
  carrier (worst 0.085 dB at 48 kHz); FET and the 50 Hz rows of every model may read further off on low tones,
  since a fast compressor follows the wave itself;
- Learn at the default settings and Target 3 dB, on 180 passages kept aside for the check (voices, guitars, bass, piano, drums, mixes): the
  reduction within 0.15 dB of Target in every model;
- Auto Gain on the same passages, Clean at Target 3 dB: the output 0.13 LU louder than the input in the
  median. Single tracks vary: the middle 80 % lie between 3 LU quieter and 6 LU louder;
- Character's aliasing at most −89 dBc for full-scale tones up to 5 kHz at every Drive, 44.1 to 192 kHz;
- CPU at 48 kHz stereo on an Intel i7-7700K: 0.28 to 0.58 % of one core by model at the defaults; Character adds
  1.3 to 1.6 %.

### Known issues

- **Little listening so far.** Basalt has been checked by measurement; only two changes, both to how the gain moves while a
  control does, were judged by ear. The presets were set by measurement too, and nobody has listened through them.
- **Nobody has worked with it in a DAW yet.** Scripts have, in REAPER 7.86 on Linux: played, rendered, saved and
  opened again, the VST3 and the CLAP with automation. All three formats gave the same audio to the sample.
  The side-chain has not been tried there. Reports are welcome: [issues](https://github.com/mtunix/myzel-audio/issues).
- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.
- **A preset change can jump in level for a moment.** While sound plays, a preset that uses the same model and also
  changes Gain, Mix or Output (or switches Auto Gain) can be up to about 5 dB too loud or too quiet until the compressor
  has caught up. A change of model is even in most cases; on drums it can dip as far.
- **Auto Gain is a fixed figure** from the curve and does not know how loud the track is. Snare, overheads
  and speech usually come out louder with it, bass and whole mixes quieter.
- **Drive and loudness:** steady quiet material keeps its level as Drive rises, loud material gets quieter. Warm also
  holds soft tails down for a moment after a loud part, by up to about 6 dB at the highest Drive.
- **Three models to come:** Diode bridge, PWM and Pumping hold their places in the host's list and run as
  Clean.
- Many hosts take up a change of latency (Normal or Live) only at the next transport stop.
- **clap-validator** gives one warning, not a fault in Basalt: a state of random bytes counts as loaded, because the CLAP
  wrapper cannot report that Basalt ignored it.

### Credits and licences

- Basalt is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The editor embeds **Inter** 4.1 (The Inter Project Authors) and **JetBrains Mono** 2.304 (The
  JetBrains Mono Project Authors), unmodified, under the SIL Open Font License 1.1.
- The gates run on excerpts from **AlbumDB**, **Guitar-TECHS** and **VCTK**, CC BY 4.0
  (`plugins/basalt/tests/corpus/ATTRIBUTION.md`); none of this material is in the plugin.

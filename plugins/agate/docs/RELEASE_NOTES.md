# Agate release notes

## 0.1.0: the first release

Agate is a sampler, Myzel Audio's first instrument. Drop one sound and play it, loop it or cut it
into slices; drop a folder and Agate maps it across the keys, finding each file's pitch, stacking
velocity layers by loudness, looping what sustains and trimming the silence. Everything it maps
stays editable in one window. How to use it: the [manual](MANUAL.md).

A beta: measured throughout and tested in REAPER on Linux, but not yet played by hand or judged by
ear (*Not yet verified*).

### What is in it

- **Two depths, one instrument.** **Quick** for one sound (Classic, One Shot, Slice, Record, two
  LFOs, Drag MIDI of the slices' pattern), and the full instrument: **groups** of **zones** on the
  **Map**, each zone's markers, loop and fades in the **Wave** view, a 24-slot modulation matrix
  with three envelopes and four LFOs in the **Mod** view. Quick is the same data: nothing converts.
- **Analysis on drop:** five targets for a drop (Chromatic, Optimized, Velocity stack, Slice, Zone
  per note); root keys from the file header, the name or the pitch; velocity layers by loudness;
  auto-loop for sustained notes with a correlated crossfade; crop; loudness normalising that keeps
  a velocity stack's balance; slicing at transients, beats or equal divisions. All on worker
  threads, the results cached, every result an ordinary setting.
- **Rules:** key switches, controller ranges, round robin chains (in order or at random, per key),
  chokes, release and legato triggers, voice limits, group crossfades by velocity, a controller or
  a macro.
- **Flex:** a zone keeps its speed at every key, follows the host's tempo, or plays at half or
  double speed, with the Bungee stretcher (Rhythmic and Tonal) and no added latency.
- **Sound:** three interpolation tiers and an automatic fourth for offline renders; a zone at its
  root plays its file bit for bit at every tier; two filters (state-variable 12 and 24 dB, a
  ladder), an antialiased drive; every voice event faded with a raised cosine.
- **Memory and streaming:** an instrument under 1 GiB is held in memory whole; a larger one streams
  from disk with a 32 k-frame head of each sample in memory, the loader shared by every instance.
- **Formats:** imports SFZ, SoundFont 2 and 3, Decent Sampler and Bitwig multisamples with a report
  of what did not carry over; its own `.agate` format and `.agatepack` packs, read in place.
  Samples are found again after a move by path or by fingerprint, with a relink dialog for the
  rest.
- **Nine stereo outputs**, MPE, CLAP note expressions and per-note modulation, a Record input, a
  Browser with preview.
- **The workbench window,** freely resizable from 960 × 600, in a dark and a light theme, with a help
  card on every control that grows into its part of the manual (F1).
- **22 host parameters**, eight of them macros the matrix routes anywhere.

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2, Standalone | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, *Known issues*); VST3, CLAP and LV2 tested in REAPER 7.86 (*Measured*); the Standalone starts and runs. Needs glibc 2.35 or newer (the installer is built on Ubuntu 22.04) |
| Windows x64 | VST3, CLAP, Standalone | built and tested by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU, Standalone | built and tested by CI, unsigned; not yet tried in a host |

An instrument: MIDI in, a stereo Record input (off by default), Main and Out 2 to Out 9 stereo.
Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)). The factory library (17 instruments
from CC0 recordings, about 243 MB; the manual's *The factory library*) is a separate `.agatepack`,
published beside the release.

### Measured

Through the engine and the plugin as a host drives them, at 44.1, 48 and 96 kHz:

- a zone at its root, filters off, plays its file bit for bit (1,242 rows, every tier);
- the worst aliasing spur at a 48 kHz host: up to about a semitone up −131.8 dB at every tier but
  Draft; above it Standard −45.6 dB, High −127.3 dB, Render −135.8 dB; Standard's passband
  ±0.034 dB;
- every voice event (note-on, release, steal, choke, legato, round robin, crossfade) −66.9 dB or
  lower against the −60 dB click gate, in 126 rows;
- 0 underruns streaming 64, 128 and 256 voices; a 3 s disk stall gives each voice one clean fade;
- block sizes 1, 7, 64, 512 and random render all 18 output channels identically;
- in REAPER 7.86 on Linux, by an automated session: VST3, CLAP and LV2 render the same audio, sample
  for sample at 48 kHz and within −170 dB at 44.1, 96 and 192 kHz; a project saved and opened again
  sounds exactly the same; automation (VST3 and CLAP), Follow tempo, the separate outputs, a folder
  dropped from the Browser onto the Map, and undo work;
- on recordings never used for tuning: root key pitch class 99.1–99.7 % (NSynth), the exact octave
  93.2 % (against 98 %), slicing F 0.938
  (E-GMD), the first auto-loop candidate passing the seam metrics on 88.3 % of VSCO's sustained
  notes and one of the first three on all;
- CPU at 48 kHz on the development machine: a Standard voice with two filters and three envelopes about
  0.1 % of one core, 64 of them 6.20 %, within the budget; a Flex voice 0.7–0.9 % at its root,
  0.86 % (Rhythmic) and 1.10 % (Tonal) a semitone up.

### Known issues

- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.
- **No editor control yet** for export (SFZ, Bitwig multisample), writing packs or Render Flex;
  the engine and the formats have them.
- **Octave errors in the root key:** the exact octave is right on 93.2 % of NSynth's notes against
  a goal of 98 % (the pitch class on 99 % or more), 85.6 % on its electronic set against 88 %.
  Organs show it most: notes whose strongest partial is the octave (the loud VSCO organ) land an
  octave under their key. Root key on VSCO 94.1 % of confident results.
- **Zone per note** on orchestral recordings finds the notes less reliably (F 0.887).
- **Flex** starts a note 1.2–1.4 ms late at +7 and +12 semitones (Rhythmic), against 1 ms, and on
  one test loop misplaces or misses a hit at 1.25× and 1.5× speed.
- **Loops under modulation:** where modulation moves a loop, the middle of its crossfade is typically
  1.4–3.5 dB quieter.
- **Tonal Flex off its root** costs 2–4 % over its budget (1.10 % of a core a semitone up against
  1.06 %), and 10 % for a 96 kHz file (2.2 % against 2 %).
- **Many Flex notes at once:** a chord of sixteen Flex notes does about 3.9 ms (Rhythmic) to
  11 ms (Tonal) of read-ahead in its first block, and can drop out at small buffer sizes.
- **SoundFont** levels differ from FluidSynth's on four of 123 test zones; the importers have not
  been run against ConvertWithMoss.
- **LV2** sessions keep absolute sample paths; a moved session relinks by fingerprint.
- **Embedding** has no size warning, and Load into RAM (on, 1 GiB per instrument) no control.
- **clap-validator** gives one warning, not a fault in Agate: a state of random bytes counts as
  loaded, because the CLAP wrapper cannot report that Agate ignored it and kept its instrument.
- **Not in Agate:** effects, Logic `.exs` import (planned), Kontakt `.nki`, VST3 note expressions,
  half-pedalling.

### Not yet verified

- **By ear:** nobody has listened through Agate's sound, Flex or the analysis's loops.
- **By hand:** a real audio device, a MIDI keyboard, an MPE controller, and recording into Agate.
- **Other hosts:** only REAPER on Linux has been tried; no host on Windows or macOS.
- **Samples moved** to another folder on Windows and macOS.

### Sessions

A session saves the instrument, every parameter, A/B and the view. It refers to the samples where
they are; embedding them in the session is an instrument setting (the instrument menu's *Embed
samples in the session*), off by default, and applies to every save when on. Until 1.0 a later version may change parameters or the instrument format in
ways that open 0.1.0 sessions differently.

### Credits and licences

- Agate is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- Flex uses **Bungee**, with **Eigen** and **PFFFT**, under the Mozilla Public
  License 2.0 (Bungee) and their own licences.
- The editor embeds **Inter** 4.1 (The Inter Project Authors) and **JetBrains Mono** 2.304 (The
  JetBrains Mono Project Authors), unmodified, under the SIL Open Font License 1.1.
- The factory library (a separate download) is built from recordings dedicated to the public
  domain (CC0 1.0): **VCSL** and **VS Chamber Orchestra 2 Community Edition** (Versilian Studios;
  VSCO 2 CE with Ivy Audio), **Osiris Piano** and **Virtuosity Drums** (Versilian Studios and
  Karoryfer Samples), and Karoryfer Samples' **legato vocal tutorial** and **Caveman Cosmonaut**.
  Credit is not required; the pack's `Licences/ATTRIBUTION.md` gives it.
- The tests run on excerpts from **NSynth** and **E-GMD** (CC BY 4.0) and **VSCO 2 Community
  Edition** (CC0 1.0) (`plugins/agate/tests/corpus/ATTRIBUTION.md`); none of this material is in
  the plugin.

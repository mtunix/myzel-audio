# Cerulean Reverb

A reverb plugin by **Myzel Audio** with ten algorithms: natural rooms, a smooth hall and a bright
plate, a spring tank that drips and splashes, a dark cloud that never quite ends, shimmer that
climbs in fifths and octaves, notes that swell in like a bow, a tail that keeps blooming after the
note, voices singing vowels in the tail, and a wobbly tape echo smearing into a plate. Freeze turns
any of them into a pad you can play over.

![Cerulean](docs/screenshots/01-default.png)

**[Download](https://github.com/mtunix/myzel-audio/releases/latest)** · **[Manual](docs/MANUAL.md)** ·
[How to install](../../README.md#installing) · [All Myzel Audio plugins](../../README.md)

Free and open source (AGPLv3). VST3, CLAP and Standalone on Linux, macOS and Windows, plus LV2 on
Linux and AU on macOS, from one installer per system that holds every Myzel Audio plugin. Tested in
Reaper, Cubase and Logic Pro. In beta until 1.0: presets and saved sessions may change between
releases.

## The algorithms

| | Algorithm | Character | Param A | Param B |
|---|---|---|---|---|
| 1 | **Room** | Small to medium rooms, early-reflection heavy, natural | Early/Late | Walls |
| 2 | **Hall** | Big, smooth, gently modulated concert hall | Early | Build |
| 3 | **Plate** | Bright, dense, instantly diffuse | Density | Metal |
| 4 | **Spring** | Drippy, boingy amp tank | Springs | Drip |
| 5 | **Nimbus** | Huge, dark, endlessly diffuse ambient cloud | Density | Distance |
| 6 | **Halo** | Shimmer: intervals rising through the tail | Interval | Amount |
| 7 | **Rise** | Volume swell: notes fade in | Rise time | Blend |
| 8 | **Billow** | Keeps building after the note: blooms | Bloom | Feedback |
| 9 | **Choir** | Vowel-like voices in the tail | Vowel | Voices |
| 10 | **Echo** | Multi-head tape echo melting into a reverb | Echo time | Repeats |

## Controls

**Decay** (with **Freeze**) · **Algorithm** keys · **Pre-delay** · **Size** · **Mod** · **Tone** ·
**Param A / Param B** (relabelled per algorithm) · **Mix** (pedal law: the dry stays at full level up
to 50 %) · **Output** · **Duck** · **Wet** (kill dry) · tail display · **Sync** keys under Pre-delay (and Echo
Time with Echo) · **ADVANCED** on the bottom edge: a lower deck with Low End, Diffusion, Mod Rate,
Width, input cuts, Duck settings, BPM, Freeze mode, **Freeze Layer** (play on top of a frozen pad)
and Trails (the window grows while it is open). Header: presets (with **SAVE** while there are
unsaved changes), Bypass (with trails; lights amber), A/B, undo/redo, the view switch and ⚙
(**mix lock**, so presets keep your Mix and Wet; window size).

**Hands-free:** the presets are host programs (factory first, then your own), so a MIDI program
change from a foot controller switches sounds, with trails.

**Two views.** **Panel** is the hardware-style face above. **Studio** shows every control at once on a
flat screen, with exact typed values, input/wet/output and duck meters and a per-band tail graph.
Both views edit the same parameters and presets, and you can switch between them at any time.

![Cerulean studio view](docs/screenshots/21-studio-halo.png)

## For developers

How it's built, building, testing and references. Setup for the whole repository: [DEVELOPMENT.md](../../DEVELOPMENT.md).

### How it's built

- **Zero latency, always.** Mono → stereo and stereo → stereo.
- **Trails everywhere.** Two pre-allocated instances of every algorithm: changing algorithm or
  preset moves the input to a fresh one while the old sound rings out with its old settings.
- **Measured, not guessed.** Every algorithm passes the same quality gates
  (`tests/support/EngineGates.h`): RT60 per band follows Decay, Low End and Tone; echo density
  builds up; the tail always decays; Freeze holds within ±1 dB over 60 s; the wet level matches
  across algorithms; the stereo image is wide but mono-compatible; the sound is the same from
  44.1 to 192 kHz; fast automation of any control is click-free; square waves at 0 dBFS can't
  break it; CPU stays inside its budget. `tools/measure` prints the numbers.
- **Golden-file regression tests** for every algorithm, so refactors can't change the sound
  silently; a missing golden file, or one of another length, fails.

### Building (Linux)

Dependencies (Ubuntu/Debian):

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
    libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev \
    libxinerama-dev libxrandr-dev libxrender-dev
```

JUCE, the CLAP extensions, melatonin_blur and Catch2 are fetched by CPM. Build from the
repository root (`../..`); `-DMYZEL_PLUGINS=cerulean` builds only Cerulean, leave it out to build every plugin:

```sh
export CPM_SOURCE_CACHE=~/.cache/CPM   # optional: share downloads between build dirs
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=cerulean
cmake --build build
```

Plugins land in `build/plugins/cerulean/Cerulean_artefacts/Release/{VST3,CLAP,LV2,Standalone}`. Add
`-DMYZEL_COPY_PLUGINS=ON` to install them into `~/.vst3`, `~/.lv2` and `~/.clap` after each
build. For faster development builds add `-DMYZEL_ENABLE_LTO=OFF`.

`tools/package.sh cerulean` builds a release tarball (`dist/Cerulean-<version>-linux-<arch>.tar.gz`) with
an `install.sh` that installs everything for the current user.

### Testing

```sh
ctest --test-dir build --output-on-failure                           # everything
build/plugins/cerulean/tests/CeruleanTests                          # chain, processor, parameters, presets, golden files
build/plugins/cerulean/tests/CeruleanTests_hall                     # one algorithm's quality gates (likewise _room, _plate, ...)
build/plugins/cerulean/tests/CeruleanTests_hall "[.perf]"           # its CPU report
xvfb-run -a tools/pluginval.sh cerulean build                       # pluginval, strictness 10
build/plugins/cerulean/tools/CeruleanMeasure                        # RT60 per band, echo density, level, width, CPU of every algorithm
build/plugins/cerulean/tools/CeruleanMeasure hall --wav /tmp        # ... and write the impulse responses
CERULEAN_UPDATE_GOLDEN=1 build/plugins/cerulean/tests/CeruleanTests "[golden]"   # re-record after an intended sound change
```

### References

Every algorithm is our own implementation, built on published research. Each algorithm's
`NOTES.md` says which parts come from where.

- J.-M. Jot, A. Chaigne, *Digital delay networks for designing artificial reverberators*
  (AES 1991): feedback delay networks with per-band decay, in every algorithm.
- J. Dattorro, *Effect Design Part 1: Reverberator and Other Filters* (JAES 1997): the Plate tank,
  allpass diffusion in Hall, Echo and Nimbus.
- J. Dattorro, *Effect Design Part 2: Delay-Line Modulation and Chorus* (JAES 1997): Echo's
  modulated delay reads.
- J. B. Allen, D. A. Berkley, *Image method for efficiently simulating small-room acoustics*
  (JASA 1979): Room's early reflections.
- A. Lindau, L. Kosanke, S. Weinzierl, *Perceptual evaluation of model- and signal-based predictors
  of the mixing time in binaural room impulse responses* (JAES 2012): Room's mixing time.
- S. J. Schlecht, E. A. P. Habets, *Time-varying feedback matrices in feedback delay networks and
  their application in artificial reverberation* (JASA 2015): Room's modulation.
- V. Välimäki, J. Parker, J. S. Abel, *Parametric Spring Reverberation Effect* (JAES 2010): Spring.
- J. S. Abel, D. P. Berners, S. Costello, J. O. Smith, *Spring Reverb Emulation Using Dispersive
  Allpass Filters in a Waveguide Structure* (AES 2006): Spring.
- J. Parker, S. Bilbao, *Spring Reverberation: A Physical Perspective* (DAFx 2009): Spring's
  dispersion.
- J. Parker, *Efficient Dispersion Generation Structures for Spring Reverb Emulation*
  (EURASIP 2011): Spring's dispersion.
- J. Parker, V. Zavalishin, E. Le Bihan, *Reducing the Aliasing of Nonlinear Waveshaping Using
  Continuous-Time Convolution* (DAFx 2016): Spring's drive.
- W. Verhelst, M. Roelands, *An overlap-add technique based on waveform similarity (WSOLA)*
  (ICASSP 1993): Halo's pitch shifter.
- G. E. Peterson, H. L. Barney, *Control methods used in a study of the vowels* (JASA 1952) and
  J. Sundberg, *The Science of the Singing Voice* (1987): Choir's formants.
- A. Simper, *Linear trapezoidal integrated SVF* (Cytomic, 2013): the filters.
- J. S. Abel, P. Huang, *A Simple, Robust Measure of Reverberation Echo Density* (AES 2006): the
  echo-density measurement in the quality gates.

Read for ideas; no code taken:

- G. Luff, *Let's Write a Reverb* (ADC 2021): diffusers and Hadamard mixing.
- CloudSeed (V. Erlingsson, MIT): diffusers inside each delay line's feedback, in Nimbus.
- S. Costello, Valhalla DSP blog: notes on shimmer and bloom reverbs, for Halo and Billow.

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option. The
bundled Inter font is under the SIL Open Font License (see `common/ui/assets/fonts/`).

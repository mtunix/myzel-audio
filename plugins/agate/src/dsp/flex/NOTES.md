# Flex: time-stretch per voice

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The time-stretch study for Agate's Flex (`PLAN.md`, *Flex*, *Performance budget*, *Gates* 8, *Open*
2): three libraries measured on real and synthetic material, the choice, how a Flex voice is built
on it, its budget and cap, Gate 8's method, and how the library enters the build. The plain sample
player is `../player/NOTES.md`; voices, ticks and event timing are `../engine/NOTES.md`; the rings a
voice reads from are `../stream/NOTES.md`. Product names appear only here and in `PLAN.md`.

Status: M0 study (2026-12-02); in M1 (2026-12-03) only the Bungee library is built, with a smoke test (*Build*, *As built in M1*); in M2 (2026-12-18) the Flex voice, the pool, Render Flex and Gate 8 are built (*As built in M2*; the figures in `MEASURED.md`). **Bungee** is the recommended library
(*The choice*), with two grain sizes offered as the Flex type (*Flex types*). Each statement is
marked:

- **source**: read in the cited repository file, licence or document, at the place given;
- **measured**: computed in this M0 run by a C++ harness linking the three libraries and Python
  scripts measuring its output (*Set-up*). The harness and scripts are kept in the gitignored
  `.cache/agate/flex/study/`, with the raw result lines in `study/results/`; M2 repeats the gated
  figures through the real voice in `AgateMeasure`;
- **Agate's design**: our choice, with the reason;
- **inference**: reasoning from sources or measurements, not measured itself;
- **not verified**: looked for and not found, or not done.

Nobody listened to the renders. Every quality statement below is a measure, not a judgement by ear.

## Sources

| Source | What it gives | Read |
|---|---|---|
| Signalsmith Stretch, https://github.com/Signalsmith-Audio/signalsmith-stretch, commit `88061fd` (2026-10-22, version 1.3.2), `LICENSE.txt`, `signalsmith-stretch.h`, `README.md`, `CMakeLists.txt` | the API (presets, `process`, `seek`, `outputSeek`, latencies, transpose and formant factors), MIT licence, header-only, its CMake fetches Signalsmith Linear | read |
| Signalsmith Linear, https://github.com/Signalsmith-Audio/linear, tag `0.6.6` (`7bb1c8f`), `LICENSE` | the FFT and vector layer Stretch 1.3 needs; MIT | read (licence, include layout) |
| Bungee, https://github.com/bungee-audio-stretch/bungee, commit `61f52bf` (2026-10-18, tagged `v2.4.39`), `LICENSE`, `README.md`, `bungee/Bungee.h`, `src/Timing.cpp`, `src/Stretcher.cpp`, `src/Assert.h`, `src/Assert.cpp`, `CMakeLists.txt`, `CMakePresets.json` | the granular API (`Request`, `preroll`, `specifyGrain`, `analyseGrain`, `synthesiseGrain`, `next`), the hop rule, the build's definitions and flags, MPL-2.0 | read, the files named |
| Bungee's submodules at that commit: Eigen `c29c800` (2024-07-03, 3.4.90), `COPYING.README`, `COPYING.*`, `Eigen/src/Core/arch/Default/Half.h`, `BFloat16.h`; PFFFT `02fe771`, `pffft.c` header | licences of what Bungee compiles in | read, the files named |
| Rubber Band Library, https://github.com/breakfastquay/rubberband, commit `e4296ac` (v4.0.0), `COPYING`, `rubberband/RubberBandStretcher.h`, `single/RubberBandSingle.cpp` | the reference stretcher (R2 and R3 engines), GPL-2-or-later headers | read (licence, API); used as built |
| Mozilla Public License 2.0, §1.12, §3.1–3.3, Exhibit B (the text in Bungee's `LICENSE`) | Secondary Licenses, Larger Works, source availability | read |
| GNU AGPLv3 (this repository's `LICENSE`), §13; GNU GPLv3 §13 | combining AGPLv3 and GPLv3 code | read |
| Agate's committed corpus, `tests/corpus/ATTRIBUTION.md`, `excerpts.tsv`, the three `egmd-*` excerpts and `.onsets.tsv` | CI material for Gate 8 | read; the E-GMD excerpts measured here |
| Halite's `tests/corpus/ATTRIBUTION.md` (VCTK) | the speech excerpt's licence | read |
| Bungee's own listening comparisons (linked from its README) | | not opened |

## Candidates and licences

| | Signalsmith Stretch | Bungee (Basic) | Rubber Band |
|---|---|---|---|
| Method | STFT phase vocoder; default block 120 ms, interval 30 ms (source, presets) | granular phase vocoder; grain hop 2^(⌊log2 rate⌋ − 6 + adjust) input frames, the transform 8 hops long (source, `Timing.cpp`, `Stretcher.cpp`) | R3 ("finer") and R2 ("faster") engines |
| Licence | MIT, © 2022 Geraint Luff / Signalsmith Audio Ltd; Linear MIT, © 2025 Signalsmith Audio (source, `LICENSE.txt`, `LICENSE`) | MPL-2.0, © 2020–2026 Parabola Research Limited; SPDX `MPL-2.0` in each file, no Exhibit B notice (source) | GPL-2.0-or-later, © 2007–2024 Particular Programs Ltd; commercial licence offered (source, header, `COPYING`) |
| Compiled-in dependencies | none beyond Linear | Eigen (MPL-2.0; `Half.h` carries Fabian Giesen's permissive notice, `BFloat16.h` is Apache-2.0, both reached through `Eigen/Core`); PFFFT (FFTPACK licence, © 2004 UCAR and © 2013 Julien Pommier: binary distributions reproduce the notice and disclaimer) | its own FFT in the single-file build |
| Form | header-only | 14 `.cpp` files plus PFFFT's two `.c` files | `RubberBandSingle.cpp` |
| Random access, reverse, zero speed | sequential input; reverse needs reversed input; `seek` | any position per grain; negative and zero speed (source, README table) | sequential; time ratio only |
| Formant option | yes (`setFormantFactor`, `setFormantBase`) | no (Basic) | yes |

**MPL-2.0 inside AGPLv3** (source, MPL-2.0 §1.12, §3.3; inference for the conclusion). AGPLv3 is a
Secondary License under §1.12, and Bungee's files carry no *Incompatible With Secondary Licenses*
notice, so §3.3 lets Agate ship them inside an AGPLv3 Larger Work. Bungee's files stay under MPL-2.0;
§3.2(a) asks that their source be available and that recipients be told how to get it. Agate's own
code is unaffected. Not legal advice.

**GPL-2.0-or-later inside AGPLv3** (source, the Rubber Band header, AGPLv3 §13, GPLv3 §13; inference
for the conclusion). "Version 2 or (at your option) any later version" lets a distributor take
Rubber Band under GPLv3. GPLv3 §13 and AGPLv3 §13 each permit linking a work under one with a work
under the other into a single combined work; each part keeps its licence, and AGPLv3's network
clause applies to the combination. So Rubber Band could ship in Agate without the commercial
licence. The cost is lock-in: any later non-AGPL distribution of Agate (a relicence, an app store
build) would need Rubber Band's commercial licence. Its measured cost rules it out first.

## Set-up

- **Material** (licences in `.cache/agate/flex/raw/SOURCES.md`, checked 2026-12-02):

  | Name | File | Licence | Use |
  |---|---|---|---|
  | drums | Wikimedia Commons, *Drum loop (Carrai Pass).wav*, Pannage, 12.4 s, 44.1 kHz stereo | CC BY-SA 3.0 | real loop |
  | bongo | Wikimedia Commons, *Bongo sound.wav*, MarleneAyni (freesound 89608), 99 bpm, 4.8 s, mono | CC0 1.0 | real loop |
  | celloA2, celloD4 | VSCO 2 CE, `Strings/Cello Section/susvib`, A2 and D4, first 6 s | CC0 1.0 | sustained, vibrato |
  | speech | Halite's `vctk-p225-033.wav` (VCTK 0.92), 3.0 s, read in place | CC BY 4.0 | speech |
  | E-GMD ×3 | Agate's committed `egmd-*` excerpts, 6 s, mono 44.1 kHz | CC BY 4.0 | CI candidates (*E-GMD*) |
  | kit | synthetic: two bars at 120 bpm, kick on beats 1 and 3 and on the last sixteenth of each bar, snare on 2 and 4, hats on every beat and on every off-beat eighth delayed 40 ms (swing); 4.5 s; onsets exact by construction | ours | onset truth |
  | bursts | synthetic: 12 white-noise bursts every 250 ms, the first at sample 0, each 120 ms with a 20 ms exponential decay; 3.0 s | ours | onset truth, slice start |
  | tone | synthetic: 220 Hz, harmonics 1/k with phases 0.7k², 4 s | ours | partials |
  | vibtone | tone with 25-cent vibrato at 5.5 Hz | ours | partials under vibrato |

  The synthetic generators are `study/prep.py` (`synth_kit`, `bursts`, `harmonic`; NumPy
  `default_rng` seeds 1 and 7). Everything was resampled to 48 kHz (SciPy `resample_poly`) and
  stored as stereo float32; mono files are dual mono.
- **Harness** (`study/flexbench.cpp`): renders one file through one engine at a Speed s and pitch
  p, in host blocks of 512 unless stated, and prints cost, latency, memory and allocations as JSON.
  `malloc`, `calloc`, `realloc`, `free` and the aligned allocators are interposed to count calls
  and live bytes. Every engine is aligned so output sample 0 is input sample 0 (measured: lag 0 for
  all). Engines:
  - `ss` (Signalsmith default preset), `ss-cheap`, `ss-split` (input fed in two halves per block),
    `ss-custom:b:i` (block, interval in s); started with `outputSeek` so no latency is reported;
  - `bg` (Bungee, hop adjust 0), `bg-fine` (−1), `bg-coarse` (+1): granular API, `preroll()` at
    the start, output written into a FIFO the host blocks drain;
  - `rb3`, `rb2`: Rubber Band R3 and R2, real-time mode, the start delay discarded;
  - `*-rs`: the engine run time-only at σ = s/p, followed by a 32-tap Kaiser-windowed sinc (512
    phases, cutoff 0.92·min(1, 1/p)) at ratio p: the *Flex voice* architecture with a stand-in for
    the player.
- **Build:** GCC 13.3, `-O2 -DNDEBUG -ffp-contract=off`, no `-march` (the repository's settings);
  Bungee with its own definitions (*Build*); C++20.
- **Machine:** Intel i9-12900K, shared with other work during the runs. Cost runs were pinned to
  one P-core, engines interleaved, and each figure is the best of 18 renders (two sweeps of three
  rounds of three on cores 8 and 6); the worst-block figure is the median over rounds. Quality runs
  were pinned to E-cores (they do not time).
- **Settings:** Speed 1, 0.5, 0.75, 1.25, 1.5, 2 at pitch 0; pitch −12, −7, +7, +12 semitones at
  Speed 1. Tables list them in that order.

## Measures

- **Spectral distance, TLSD** (time-normalised log-spectral distance). Mono sum. The reference is
  the input read at the output's time scale: frame t of the output is compared with input time
  t·s; for a pitch shift p the reference is the input varispeeded by p (resampled by p, then read
  at s), so a correct pitch shift has distance 0. Hann window 2048, output hop 480; energies in
  1/6-octave bands from 50 Hz to 16 kHz (each band at least 3 bins); each band floored 60 dB below
  the same input frame's loudest band; frames whose input is 50 dB below the loudest frame are
  skipped. Distance = mean over frames of the RMS over bands of the dB difference, after removing
  the overall level offset (reported separately). **Fine TLSD**: the same at 1/24 octave, window
  8192, hop 1920, for tonal material.
- **SNR at 1×**: the output against the input at the cross-correlation lag (always 0).
- **Onsets** (`study/metrics.py`, `onsets`): the 1 ms RMS envelope of the mono sum high-passed at
  150 Hz (2nd order, zero phase), 50 ms of silence prepended. Candidates are peaks of the positive
  slope of the 10 ms log envelope, floored 50 dB below its maximum, at least 1 dB per ms, at least
  60 ms apart (60/s ms when s > 1), with the event's peak within 30 dB of the loudest. The onset is
  the first crossing of half the event's peak (the envelope maximum in the 40 ms after the
  candidate), searched forward from 20 ms before the candidate, linearly interpolated. Candidates
  within 20 ms merge. **Timing:** each reference onset t is expected at t/s; the nearest detected
  output onset within 30 ms is its match, else it is missed. "Within 5 ms" counts matched onsets
  within 5 ms over all references. References: the exact onsets for kit and bursts; the detector
  run on the input for real loops. The detector's own error on the synthetic signals at 1× is
  ≤ 0.71 ms (kit) and ≤ 0.31 ms (bursts) (measured).
- **First onset**: bursts' first onset (truth: sample 0), in ms.
- **Pre-echo**: mean envelope power 25 ms to 3 ms before each onset, dB re the onset's peak; median
  over onsets, mean over the drum inputs. **Rise**: 10 % to 90 % of the peak, ms.
- **HNR, detune, partial AM** (tone, vibtone): Blackman-Harris 8192; the harmonic power within ±5
  bins of each of harmonics 1–12 against the rest; the largest partial frequency error in cents
  from one 32768-point frame; the standard deviation (dB) of the first 8 partials' levels over time.
- **Stereo residual**: L − R of a dual-mono input, dB re L.
- **Cost**: CPU time of the render (start excluded) over the audio duration, as % of one core.
  **Worst block**: the slowest 512-frame block's time over the block's duration. **Note-on**: the
  start alone (construction excluded), min and median of 200. **Memory**: live heap bytes of one
  stereo instance after construction. **Allocations**: calls during the start and during the
  render.

## Results

### Transparency at Speed 1×, root key (measured)

| Engine | TLSD, worst input | Fine TLSD, worst tonal | SNR | Stereo residual |
|---|---|---|---|---|
| ss | 0.00 | 0.00 | 51–126 dB | −74 to −80 dB |
| ss-split | 0.00 | 0.00 | 122–133 dB | |
| bg | 0.12 (tonal mean) | 0.19 | 55 dB on every input | exact |
| bg-fine | 0.61 (kit), 0.49 (drums), others ≤ 0.10 | 0.24 (tone) | 55 dB on every input | exact |
| bg-coarse | 0.09 | 0.30 (tone, vibtone) | 55–56 dB | exact |
| rb3 | 0.51 (drums mean) | 0.43 | 17–43 dB | exact |
| rb2 | 0.05 | 0.05 | 18–44 dB | exact |

Bungee resynthesises every grain, so it is never bit-transparent; its 55 dB is flat over material.
(The `*-rs` rows show 13–18 dB SNR on kit and bursts at 1×: the harness's stand-in sinc cuts above
22 kHz. Agate's player is the identity at ratio 1 (Gate 1), so it does not apply there.)

### Spectral distance (measured, TLSD dB)

Drum inputs (drums, bongo, kit, bursts), 1/6 octave, mean:

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | 0.00 | 5.58 | 3.04 | 2.54 | 3.88 | 6.39 | 7.41 | 4.37 | 3.89 | 6.18 |
| ss-cheap | 0.00 | 9.43 | 5.52 | 3.60 | 5.62 | 8.11 | 9.64 | 7.03 | 4.83 | 6.22 |
| bg | 0.05 | 4.50 | 2.81 | 2.46 | 3.66 | 5.59 | 8.24 | 4.13 | 4.00 | 6.44 |
| bg-fine | 0.29 | 4.05 | 2.55 | 1.88 | 2.97 | 4.77 | 7.33 | 3.21 | 4.26 | 6.48 |
| bg-coarse | 0.01 | 5.73 | 4.18 | 4.31 | 5.80 | 7.98 | 10.23 | 6.22 | 4.88 | 7.09 |
| rb3 | 0.51 | 3.16 | 2.28 | 2.01 | 2.87 | 4.37 | 5.66 | 3.06 | 3.36 | 5.60 |
| rb2 | 0.05 | 4.19 | 2.88 | 3.34 | 4.62 | 6.41 | 7.58 | 4.88 | 3.39 | 5.98 |
| ss-rs | | | | | | | 6.87 | 4.51 | 3.97 | 6.95 |
| bg-fine-rs | | | | | | | 4.92 | 3.13 | 4.05 | 6.38 |
| bg-coarse-rs | | | | | | | 8.02 | 6.35 | 4.74 | 6.99 |

Cello A2 and D4, fine TLSD (1/24 octave, 8192), mean:

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | 0.00 | 3.42 | 2.59 | 1.97 | 2.45 | 2.96 | 3.06 | 2.76 | 3.87 | 5.57 |
| bg | 0.19 | 3.06 | 2.25 | 2.41 | 2.91 | 3.62 | 2.73 | 2.50 | 2.75 | 3.74 |
| bg-fine | 0.19 | 3.71 | 2.97 | 3.36 | 4.06 | 4.88 | 3.63 | 3.48 | 3.52 | 4.31 |
| bg-coarse | 0.17 | 2.34 | 1.90 | 1.69 | 2.12 | 2.65 | 2.40 | 2.00 | 2.36 | 3.15 |
| rb3 | 0.43 | 4.66 | 3.70 | 3.06 | 3.55 | 4.39 | 3.95 | 3.46 | 4.32 | 4.96 |
| rb2 | 0.05 | 4.38 | 3.98 | 3.79 | 4.12 | 4.64 | 3.93 | 3.78 | 4.60 | 4.83 |
| ss-rs | | | | | | | 2.55 | 2.23 | 3.05 | 3.75 |
| bg-fine-rs | | | | | | | 3.59 | 3.45 | 3.47 | 4.26 |
| bg-coarse-rs | | | | | | | 2.32 | 1.92 | 2.28 | 3.08 |

Speech, 1/6 octave:

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | 0.00 | 4.73 | 3.08 | 3.04 | 4.45 | 6.53 | 4.81 | 3.62 | 3.46 | 5.31 |
| bg-fine | 0.02 | 4.16 | 2.58 | 1.79 | 2.90 | 4.58 | 4.80 | 2.70 | 4.10 | 6.48 |
| bg-coarse | 0.02 | 5.64 | 3.94 | 3.88 | 5.10 | 6.68 | 7.10 | 4.98 | 4.32 | 5.89 |
| rb3 | 0.46 | 3.00 | 2.10 | 2.09 | 2.92 | 4.28 | 3.51 | 2.46 | 2.98 | 4.94 |
| bg-fine-rs | | | | | | | 3.83 | 2.71 | 4.00 | 6.40 |

Reading (inference): the finest Bungee grain is best on drums and speech; the coarsest is best on
sustained tones, ahead of every other engine there; Rubber Band R3 is best on drums and speech but
worst on the cello; the time-only path with separate pitch (`-rs`) is as good or better than each
library's own pitch shift, most at −12. Level offsets (mean, all inputs) are about −2 dB at 0.5×,
+1.7 to +2.9 dB at 2× and −3 dB at +12 for every engine.

### Transients (measured)

Onsets within 5 ms, kit and bursts (exact references), pooled:

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 | 0.93 | 1.00 | 1.00 | 1.00 | 1.00 |
| bg | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 | 0.93 | 0.80 | 1.00 | 1.00 | 1.00 |
| bg-fine | 1.00 | 0.97 | 1.00 | 1.00 | 1.00 | 0.93 | 1.00 | 1.00 | 1.00 | 1.00 |
| bg-coarse | 1.00 | 0.97 | 1.00 | 1.00 | 1.00 | 0.93 | 0.90 | 0.97 | 1.00 | 1.00 |
| rb3 | 1.00 | 0.53 | 1.00 | 1.00 | 1.00 | 0.93 | 1.00 | 1.00 | 1.00 | 1.00 |
| rb2 | 1.00 | 0.47 | 0.97 | 1.00 | 1.00 | 0.90 | 0.63 | 1.00 | 1.00 | 0.93 |
| bg-fine-rs | 1.00 | 0.97 | 1.00 | 1.00 | 1.00 | 0.93 | 1.00 | 1.00 | 1.00 | 1.00 |
| bg-coarse-rs | 1.00 | 0.97 | 1.00 | 1.00 | 1.00 | 0.93 | 0.80 | 0.97 | 1.00 | 1.00 |

Largest onset error (ms), kit / bursts:

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | 0.7 / 0.3 | 2.6 / 2.5 | 1.3 / 1.8 | 1.6 / 1.1 | 2.2 / 1.7 | 2.8 / 1.7 | 3.8 / 1.6 | 2.3 / 1.6 | 1.4 / 0.9 | 0.9 / 0.9 |
| bg | 0.7 / 0.3 | 4.0 / 3.5 | 2.1 / 1.1 | 1.0 / 0.9 | 1.3 / 1.0 | 0.9 / 0.8 | 25.5 / 17.9 | 1.8 / 1.7 | 1.6 / 0.9 | 3.1 / 2.0 |
| bg-fine-rs | 0.7 / 0.3 | 2.0 / 2.9 | 1.1 / 0.8 | 0.9 / 0.5 | 0.8 / 0.7 | 1.1 / 0.7 | 2.0 / 0.9 | 1.1 / 1.2 | 0.9 / 0.8 | 3.2 / 1.1 |
| bg-coarse-rs | 0.7 / 0.3 | 6.1 / 3.0 | 3.0 / 1.4 | 1.8 / 1.2 | 1.8 / 1.5 | 1.5 / 1.3 | 16.9 / 2.6 | 3.4 / 2.1 | 2.5 / 1.4 | 1.6 / 1.8 |
| rb3 | 0.7 / 0.3 | 6.5 / 7.3 | 1.9 / 2.3 | 1.4 / 0.5 | 0.6 / 0.4 | 1.0 / 1.4 | 2.2 / 3.4 | 1.0 / 0.5 | 2.4 / 2.4 | 3.3 / 3.8 |

The real loops (drums, bongo) agree: bg-fine finds 100 % within 5 ms at 0.75–1.5× and at every
pitch, 97 % at 2×; ss 98–100 %; rb2 13–75 %. The 2× misses are hits closer than the detector can
separate after compression, the same for every engine.

First onset (bursts, truth 0; the plain input reads −0.11 ms):

| Engine | 1× | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | −7 | +7 | +12 |
|---|---|---|---|---|---|---|---|---|---|---|
| ss | −0.11 | 2.48 | 1.84 | −0.19 | −0.14 | −0.10 | −0.10 | −0.17 | 0.91 | 0.59 |
| bg | −0.11 | 3.47 | 1.03 | 0.09 | 0.22 | 0.47 | 1.71 | 0.36 | 0.35 | 2.03 |
| bg-fine-rs | −0.11 | 2.94 | 0.54 | 0.17 | 0.04 | 0.02 | 0.14 | 0.16 | 0.50 | 0.64 |
| bg-coarse-rs | −0.11 | 2.97 | 0.35 | 0.16 | 0.31 | 0.16 | 0.50 | 0.21 | 0.31 | 1.83 |
| rb3 | −0.10 | 1.10 | 0.22 | 0.53 | −0.10 | −0.19 | 0.03 | −0.17 | 0.07 | 0.31 |

Pre-echo (dB re peak; input −56) and rise (ms; input 5.4), drum inputs:

| Engine | 0.5 | 0.75 | 1.25 | 1.5 | 2 | −12 | +12 |
|---|---|---|---|---|---|---|---|
| ss | −23.4 / 16.9 | −33.0 / 9.0 | −37.4 / 5.7 | −32.7 / 7.0 | −28.3 / 7.5 | −22.8 / 9.0 | −27.7 / 11.0 |
| bg-fine-rs | −30.8 / 14.9 | −35.2 / 8.0 | −38.3 / 5.8 | −36.9 / 5.4 | −35.6 / 4.9 | −27.4 / 7.8 | −35.1 / 11.2 |
| bg-coarse-rs | −27.1 / 20.2 | −26.1 / 9.8 | −27.4 / 7.8 | −25.0 / 8.6 | −23.5 / 9.5 | −19.1 / 14.2 | −30.4 / 15.3 |
| rb3 | −28.9 / 6.0 | −33.6 / 3.7 | −37.7 / 5.5 | −37.1 / 4.8 | −36.8 / 4.9 | −29.4 / 6.7 | −32.6 / 2.6 |

Every phase-vocoder engine (Signalsmith, Bungee) roughly triples the rise time at 0.5×; only R3
keeps attacks sharp, at 10× the cost.

### Partials (measured)

| Engine | HNR, tone (input 88.5 dB), range over settings ≠ 1× | Detune, max cents | Partial AM, tone | Vibtone AM (input 0.78 dB) |
|---|---|---|---|---|
| ss | 47.6–62.0 (88.5 at 1×) | 7.2 at −12, **15.0 at −7**, 1.7 at +12 (its own transposition) | ≤ 0.02 | 0.46–1.29 |
| ss-cheap | 26.7–37.4 | up to 25.3 | ≤ 0.06 | |
| bg-fine(-rs) | 39.9–50.1 (60.1 at 1×) | ≤ 0.1 | 0.00 | 0.49–1.42 |
| bg-coarse(-rs) | 48.5–70.5 (55.4 at 1×) | ≤ 0.1 | ≤ 0.03 | **1.27–2.56** |
| rb3 | 28.8–37.7 | ≤ 0.1 | ≤ 0.01 | 0.39–1.37 |
| rb2 | 16.4–41.1 | up to 84.3 | 0.55–1.20 | 1.11–1.84 |
| ss-rs, bg-rs | as their time-only rows | ≤ 0.1 | ≤ 0.02 | |

The coarse grain adds amplitude fluctuation to a vibrato tone (inference: two neighbouring partials
inside one long grain beat). It is the Tonal type's known weakness (*Flex types*).

### E-GMD, the committed drum excerpts (measured)

The three committed `egmd-*` excerpts (`egmd-1_funk-groove1…`, `egmd-11_rock…`,
`egmd-117_rock…`) are the material Gate 8 can run in CI. The study first ran on a set that differed
by one excerpt (a pop groove, `drummer7/eval_session/7`, which the analysis's lag audit finds about
50 ms off its MIDI and `make_excerpts.py` leaves out); the M0 integration reran `run_egmd.py` and
`egmd_found.py` (`.cache/agate/flex/study/`, the same `flexbench-q` binary) on the committed three,
decoded from their FLAC to 16-bit WAV. Those are the figures here.

- With every detected input onset as reference (27, 25, 30 onsets), scores at 0.75–1.5× are
  81.5–100 % within 5 ms (Rhythmic), 63–100 % (Tonal), 74–100 % (Signalsmith). On these dense kits
  the detector, not the stretcher, is what fails: soft ghost notes and hats lose their slope when
  stretched.
- **Strong, isolated references** (peak within 12 dB of the loudest detected onset, no other onset
  within 80 ms: 12, 18 and 17 onsets in `egmd-117`, `egmd-11`, `egmd-1`) are stable. Per engine and
  speed, the lowest fraction within 5 ms and the largest matched error (ms) over the three:

  | Engine | 1× | 0.75 | 1.25 | 1.5 | 0.5 | 2 |
  |---|---|---|---|---|---|---|
  | bg-fine-rs (Rhythmic) | 1.00 / 0.0 | 0.94 / 5.8 | 0.92 / 1.6 | 0.92 / 3.0 | 0.65 / 10.6 | 0.92 / 2.7 |
  | bg-coarse-rs (Tonal) | 1.00 / 0.1 | 0.75 / 5.2 | 0.92 / 3.7 | 0.83 / 5.1 | 0.42 / 18.4 | 0.92 / 8.4 |
  | ss | 1.00 / 0.0 | 0.83 / 5.3 | 0.92 / 1.5 | 0.92 / 25.9 | 0.53 / 14.4 | 0.83 / 4.6 |

  Rhythmic's 0.92 rows are `egmd-117`, where one of the 12 references is not found at 1.25 and
  1.5× (every found one within 1.6 ms); on `egmd-11` it scores 1.00 at every speed from 0.75 to
  1.5. At 0.5× every engine fails this measure (the smeared rise moves the half-peak crossing).
  With pitch at Speed 1 the scores drop for every engine: the detector reads the changed timbre,
  so pitch rows are not usable on this material.
- The MIDI note-ons in `.onsets.tsv` sit 0.74, 0.66 and 8.78 ms (median) before the detected
  onsets of the unprocessed `egmd-117`, `egmd-11` and `egmd-1`, with 25 of 34, 25 of 26 and 29 of
  44 found; they are kept as labels for the analysis, not as Flex's truth. The first run's "2 of
  27 within 30 ms in the pop excerpt" was the misaligned performance above.

### Cost, latency, memory (measured)

Per stereo voice, 48 kHz, block 512, % of one core (best of 18):

| Engine | Speed 0.5–2 | Pitch ±7, ±12 | Worst block | Note-on, ms (min–median) | Memory | Allocations |
|---|---|---|---|---|---|---|
| ss | 0.94–1.16 | 0.96–1.05 | 6.1 % | 0.57–0.65 | 894 KB | 0 / 0 |
| ss-split | 0.93–1.18 | 0.98–1.12 | 2.6 % | 0.85–0.96 | 905 KB | 0 / 0 |
| ss-cheap | 0.58–0.69 | 0.61–0.71 | 4.3 % | 0.47–0.53 | 758 KB | 0 / 0 |
| ss-custom 60/15 ms | 0.89–1.09 | 0.96–1.05 | 3.5 % | 0.28–0.31 | 446 KB | 0 / 0 |
| bg | 0.89–0.95 | 0.47–1.06 | 2.2 % | 0.065 | 883 KB | 0 / 0 |
| bg-fine | 0.85–0.93 | 0.46–1.05 | 1.3–2.5 % | 0.033 | 701 KB | 0 / 0 |
| bg-coarse | 0.91–0.93 | not run | 2.2–2.7 % | 0.15–0.175 | 1277 KB | 0 / 0 |
| rb3 | 8.2–13.1 | 7.2–16.4 | 36 % | 3.3–6.4 | 6.7 MB | 3 / 0 |
| rb2 | 2.5–5.8 | 3.1–9.0 | 13.6 % | 0.7–1.75 | 7.9 MB | 2 / 0 |
| ss-rs | 1.64–1.87 | 1.15–2.78 | 8.0 % | | 1.2 MB | |
| bg-rs | 1.57–1.80 | 1.08–2.43 | 4.8 % | | 1.2 MB | |

The `-rs` rows include the harness's 32-tap stand-in sinc, about 0.7–0.9 % of each; in Agate the
player's own interpolator takes its place. Their pitch columns show the time-only cost scaling
with the pitch ratio: the stretcher makes p times as many frames (inference from the rows: 1.08 %
at −12, 2.43 % at +12).

- **Bungee's input chunk** (measured over Speed 1/64 … 4): at most 2048, 4096, 8192 frames for hop
  adjust −1, 0, +1 at 48 kHz, independent of the speed; `maxInputFrameCount()` returns 8193, 16385,
  32769; `preroll()` sets up 4 grains. Grain hops at 44.1 and 48 kHz: 256, 512, 1024 frames (5.3,
  10.7, 21.3 ms at 48 kHz), the transform 8 hops long (source, `Timing.cpp`; consistent with the
  chunks).
- **Block size** (one voice, worst block at 32 / 64 / 128 / 256 frames): ss 62 / 25 / 13 / 6.6 %;
  bg 21 / 10 / 4.6 / 2.5 %; bg-fine 11 / 5.6 / 2.9 / 1.5 %; ss-cheapsplit 7 / 3.7 / 3.0 / 1.9 %.
- **Sixteen voices started in one block** (a chord), the note-on block, then the worst and mean
  steady block:

  | Engine | Note-on block | Steady worst at 512 / 128 / 64 | Mean |
  |---|---|---|---|
  | ss | 17.4 ms (163 % of a 512 block) | 66 / 257 / 530 % | 17.5 % |
  | ss-cheapsplit | 12 ms | 24 / 43 / 56 % | |
  | ss-custom 60/15 | 8.2 ms | | |
  | bg | 1.78 ms (16.7 %) | 21 / 58 / 146 % | |
  | bg-fine | 1.46 ms (13.7 %); 0.58 ms at 64 and 128 | 17.9 / 30.7 / 48.6 % | 13.5 % |
  | bg-coarse | 2.86 ms | 30.6 / 102 / 200 % | 16 % |

  Signalsmith cannot start a chord inside a block: its note-on processes 60 ms of input per voice.
  Bungee's chord cost is low, but sixteen voices started together compute their grains in the
  same blocks, and at small blocks those bursts exceed the block (*Grain scheduling* fixes it).
- **Determinism:** bg-fine, bg-coarse and ss at Speed 0.8 render identically to the bit at host
  blocks of 1, 7, 64 and 512 frames.
- **Pitch-step latency** (+7 st step, measured to the output): `-rs` paths 0 ms (the step is in the
  resampler); rb3 ≈ 5 ms; bg-fine ≈ 8 ms; bg ≈ 16 ms; bg-coarse ≈ 41 ms; ss ≈ 60 ms (its output
  latency).

### Features (measured)

- **Reverse:** Bungee at Speed −1 from the last frame against the reversed input: TLSD ≤ 0.48 dB,
  SNR 55 dB, lag 0, all three hops. Signalsmith and Rubber Band would need reversed input.
- **Zero speed** (cello A2 held at 1 s; level against the input, 50 ms RMS deviation dB, LTAS
  distance dB):

  | Engine | Speed 0 | Speed 0.01 |
  |---|---|---|
  | ss | −5.3 / 2.2 / 3.85 | |
  | bg | −2.3 / 0.04 / 4.4 | |
  | bg-fine | −7.1 / 0.10 / 12.5 | −6.0 / 1.2 / 2.0 |
  | bg-coarse | −0.9 / 0.05 / 4.8 | 2.24 (LTAS) |
  | rb3 | crashes (time ratio 10⁶) | −4.8 / 2.5 / 3.6 |

  Bungee at exactly 0 repeats one grain (a static, buzzy spectrum); a crawl of 0.01 is better.
- **Per-sample pitch modulation:** none of the libraries takes a per-sample pitch: Signalsmith and
  Rubber Band take one factor per call, Bungee one per grain (5–21 ms). The `-rs` path gives
  per-sample pitch with no latency.
- **Formants** (speech; envelope distance to the input, plain shift → formant-preserving): ss
  −7 st 6.52 → 3.33 dB, +7 st 10.18 → 6.41 dB; rb3 6.46 → 4.26, 10.22 → 8.14; Bungee Basic has no
  option (6.54, 10.23).
- **Speeds 0.25 and 4** (kit and cello, `-rs` paths and ss): TLSD on the kit 3.8–6.9 dB at 0.25,
  7.6–10.6 at 4; cello 3.1–4.0. The onset measure breaks down at 0.25 (attacks too slow to detect)
  and at 4 (78–83 % within 5 ms, bg-fine-rs worst 20.8 ms).

## The choice (answers Open 2)

**Bungee**, at commit `61f52bf` (`v2.4.39`) (**Agate's design**, from the tables above):

1. **Starts on time, in a chord.** Note-on 0.03–0.18 ms per voice against Signalsmith's 0.57 ms:
   sixteen Signalsmith voices started together take 17.4 ms, more than a 512-frame block, and no
   preset brings it under a block (8.2 ms at 60 ms blocks). Bungee needs no early read: `preroll()`
   computes the history at the note-on.
2. **Random access.** The voice tells it which input frame each grain is centred on, so reverse,
   loops, Speed changes and Follow tempo are the voice's arithmetic, not the library's state;
   reverse measured clean.
3. **Quality where Flex is used.** Its fine grain beats Signalsmith on drums and speech at every
   speed (TLSD 1.88–4.77 against 2.54–6.39) and on onset timing; its coarse grain beats every
   engine on sustained cello. Signalsmith is better at 1× (it is near-transparent there) and on
   fine-TLSD cello at 1.25–2× with the fine grain, which the coarse grain covers.
4. **Exact partials.** ≤ 0.1 cent; Signalsmith's own transposition detunes partials by up to 15
   cents (moot with the `-rs` path, which both share).
5. **Cost.** 0.85–0.93 % of a core per stereo voice, the best worst block of the three, no
   allocation, exact stereo.

Rejected:

- **Signalsmith Stretch** (MIT, header-only, formant option, near-transparent at 1×): the note-on
  burst and 60 ms latency decide against it for a polyphonic sampler; quality on drums is lower.
  It remains the fallback if Bungee fails a gate in M2 (it builds by `FetchContent`, no source
  list).
- **Rubber Band** (R3 the best on drums and speech, attacks kept sharp): 8–16 % of a core per voice
  and 36 % worst block, 3 allocations at each start, 6.7 MB per voice, a crash in the harness at
  a 10⁶ time ratio (zero speed), and the GPL lock-in.
- **Bungee's middle hop (0) alone**: between the two on most measures, and it fails onsets at
  −12 st (kit 25.5 ms) where Rhythmic passes.

Bungee's header says non-zero hop adjustments "are likely to result in degraded audio quality"
(source, `Bungee.h`). Measured here, each of −1 and +1 beats 0 on the material it is offered for;
the warning is noted and Gate 8 holds each type to its own figures.

## Flex types

A zone with Flex on chooses its **Flex type** (**Agate's design**):

| Type | Bungee hop adjust | Grain hop at 48 kHz | For | Measured strength | Known weakness |
|---|---|---|---|---|---|
| **Rhythmic** (default) | −1 | 256 frames (5.3 ms) | slices, drums, speech, anything with attacks; the default everywhere | best Bungee TLSD on drums and speech, every synthetic onset within 3.2 ms at 0.75–1.5× and at ±12 st, pre-echo −35 to −38 dB at 0.75–1.5×, 0.033 ms note-on | fine-TLSD on sustained tones 1–2 dB worse than Tonal |
| **Tonal** | +1 | 1024 frames (21.3 ms) | pads, strings, sustained notes | best fine-TLSD on cello of any engine, HNR 48–70 dB | pre-echo −19 to −30 dB, onsets fail at −12 st (16.9 ms), vibrato gains AM (1.3–2.6 dB), 2.86 ms for a 16-voice chord's note-on |

The default is Rhythmic for every zone, Tonal is opt-in (rejected: choosing it from the analysis's
root key, which would give a piano's attack the Tonal smear). Speech is Rhythmic.

## The Flex voice

**Agate's design**, built on the measured `-rs` path.

### Structure

A Flex voice is a plain voice (`../engine/NOTES.md`) whose player reads, instead of the file, the
output FIFO of its own Bungee stretcher:

```
source reader (ring or resident data, unrolled zone timeline)
  → scratch (maxInputFrameCount × channels)
  → Bungee, time only, at σ = s / p
  → output FIFO (3 hops + the interpolator's taps)
  → the voice's player interpolator at ratio p · fileRate / hostRate (its tier)
  → filters, amp, outputs as any voice
```

- **Pitch is the player's, time is Bungee's.** Bungee runs with `pitch = 1` and its sample rates
  both set to the file's rate; it stretches the zone's audio by 1/σ. The player then reads the FIFO
  at ratio ρ = p · fileRate / hostRate, per sample, exactly as it reads a file.
- **The FIFO's 2× plane** (decided in the M0 integration): the player's tiers read plane O of a 2×
  source up to rx (`../player/NOTES.md`, *Tiers*), which a file gets at load. A Flex voice makes it
  in real time: `LinearPhaseHalfBand<47>` runs on each hop Bungee pushes, writing plane O beside
  plane E in the FIFO (its 48-frame delay covered by the FIFO's lead), so every tier's Gate 2 and 3
  figures carry over. Cost: the player study's block half-band takes 5.9 ns per frame per channel,
  about 0.06 % of a core for a stereo voice at r = 1 (**inference** from that figure), counted in
  the Flex budget. Rejected: a Flex-only kernel on plane E (the scaled kernel at r ≤ 1 measured
  −20 to −46 dB at −12 st in the player study) and Draft-only Flex. Measured in M2 through the
  real voice; the study's `-rs` rows used a 32-tap stand-in sinc (cutoff 0.92), not the tier
  kernels. Per host sample the
  file advances σ · ρ = s · fileRate / hostRate frames: Speed s at every pitch. This gives Flex the
  plain voice's pitch path unchanged (per-sample glide, bend, vibrato, MPE, no latency; the tier's
  aliasing and passband), one interpolation pass for rate and pitch together, and partials exact
  (measured, `-rs` rows). Rejected: Bungee's own pitch, which adds 8–41 ms of pitch latency and is
  per grain.
- **Cost scales with r = p · fileRate / 48 000** (the stretcher makes p · fileRate frames per second;
  inference from the cost rows). The intermediate rate is capped at r ≤ 4; beyond it the excess
  pitch q = r / 4 goes to Bungee's `pitch` (q ≤ 4: Bungee's limit is 2 octaves, source,
  `Timing.cpp`) and the player's ratio is divided by q. That part of the pitch has Bungee's grain
  latency; reaching it takes two octaves up on a 48 kHz file or one on a 96 kHz file.
- **The FIFO** holds Bungee's output, one hop per grain, at the file rate, both planes. Its capacity
  is 3 hops plus P = 400 frames on each side (the player's padding rule, `../player/NOTES.md`), all
  preallocated.

### Reading the source

- Bungee works on the **unrolled zone timeline**: frame positions as a plain voice at Speed 1 would
  pass them, loops unrolled (forward, reverse and alternate passes, the loop crossfade applied as
  the player applies it), reverse zones counted from the end. A request position is a `double` on
  this timeline; the reader maps each unrolled frame to a file frame.
- For each grain, `specifyGrain` returns the input chunk `[begin, end)`; the voice fills the
  scratch from the reader, then calls `analyseGrain` with `muteFrameCountHead` = the frames before
  the zone's `start` and `muteFrameCountTail` = the frames past `end` (one-shot and post-release
  passes), so no audio outside the zone leaks into a grain. The scratch is sized by
  `maxInputFrameCount()` at construction (32 769 frames × channels for Tonal at 48 kHz).
- **Streaming:** the chunk reaches up to half its width (1024 / 4096 frames at 48 kHz) behind and
  ahead of the position. A Flex voice keeps its ring's trailing edge at the oldest frame the next
  chunk can need, publishes its consumption rate as |s| · fileRate, and its zone's resident regions
  grow by the half-chunk (`../stream/NOTES.md`, *Flex voices*).
- **Release with a loop:** the timeline after the release is fixed at the release, from the first
  loop pass that no grain has yet read; grains already analysed keep what they read. Deterministic,
  since it depends only on sample times.

### Grain scheduling

- **Refill rule:** at each control tick (16 samples, `../engine/NOTES.md`), while the FIFO holds
  fewer than `hop + lead` frames ahead of the read point, compute one grain: set the request's
  speed to σ, `next()`, `specifyGrain`, fill, `analyseGrain`, `synthesiseGrain`, push the output.
  The rule depends only on sample counts, so the output is the same at every block size (Gate 7;
  measured on the harness at 1, 7, 64, 512).
- **Stagger:** `lead = (slot mod 16) · hop / 16` rounded down to a tick, by the voice's Flex slot.
  Sixteen voices started in the same block then compute their grains in different ticks, at most
  ⌈16 · B / hop⌉ + 1 grains per block of B frames instead of 16 at once (inference: about
  3 × 0.2 ms = 22 % of a 128-frame block for Tonal, where the unstaggered chord measured 102 %).
  M2 measures it.
- **Speed is read per grain**, at the tick the grain is computed: up to two hops early (10.7 ms
  Rhythmic, 42.7 ms Tonal). Speed is a slow control; pitch, which needs to be fast, is the
  player's.

### Note-on

1. Take a free Flex slot (the Flex cap, *Budget and cap*); set the request to position
   `start` (or its reverse equivalent), speed σ, pitch 1, `reset = true`.
2. `preroll()`, then compute grains until the FIFO covers the first hop past the note-on: the
   output for times before `start` is dropped, so the first sample out is the zone's `start`, at
   the note-on sample. Measured cost 0.033 ms (Rhythmic), 0.15–0.175 ms (Tonal); first onset within
   0.75 ms of the plain voice's (Rhythmic), 1.94 ms (Tonal, +12 st).
3. The voice's fade-in, envelopes and stealing run as for any voice.

No latency is reported to the host and no early read is needed. `anchor` therefore keeps only its
musical meaning: the frame in `[start, end)` that lands on the beat under Follow tempo (settled in
the M0 integration; `../engine/NOTES.md`, *Zone*).

### Speed, Follow tempo, reverse

- **Speed** s = Speed knob × 2^(Σ Flex-speed modulation, octaves); the sum is clamped to ±2
  octaves, so |s| ∈ [1/4·knob, 4·knob] and never 0 (zero speed is a freeze, not offered:
  measured poor at exactly 0).
- **Follow tempo:** s = hostTempo / zoneTempo × Speed, with hostTempo from the play head once per
  block, or the instrument's tempo where the host gives none (`../../plugin/NOTES.md`). The
  position is integrated grain by grain (double), not locked to the host's beat position: a note
  starts at `start` whatever the bar position, as any sampler note.
- **Reverse zone or reverse loop pass** (as built in M2 the timeline reads them backwards and σ stays
  positive: *As built in M2*): σ negative on the unrolled timeline; Bungee handles it
  (measured, *Features*).
- **Keep speed** (Follow tempo off): s = Speed.

### Render Flex

(As built in M2 the render is the zone's `[start, end)` straight, and the player loops the rendered file: *As built in M2*.)
Render Flex runs the same stretcher offline, time only (p = 1), at the zone's fixed s, from
`start` to `end` (loops unrolled to the zone's `end`, then the loop region rendered once so the new
file loops), and writes the FIFO's output as the new sample at the file's rate. Live and rendered
agree to the bit at the root key, file rate = host rate, constant Speed: the live voice at ρ = 1 is
the player's identity (Gate 1). A rendered zone plays as plain audio, so its speed follows the key,
which is why `PLAN.md` limits it to zones that never change tempo.

### File rates

The file's sample rate is a number in its header, and Bungee takes any `int` without a check. Its
sizes follow from it (**source**, `src/` and pffft): hop h = 2^(⌊log₂ rate⌋ − 6 + a), a = −1 Rhythmic
and +1 Tonal, transforms of 8h and, for the synthesis window, 4h.

| Limit | Rhythmic | Tonal |
|---|---|---|
| pffft's real transform needs a multiple of 32 (an `assert`, gone in Release: a crash): h ≥ 8 | from 1 024 Hz | from 256 Hz |
| `Stretch` keeps h · 2¹⁶ in an `int32`: h ≤ 2¹⁴, past it the grain times overflow | below 2²² Hz | below 2²⁰ Hz |
| Bungee's table of transform kernels ends at 2²⁰: 8h ≤ 2²⁰, past it a read out of bounds | below 2²⁵ Hz | below 2²³ Hz |

**Agate's design** (#110): one range for both types, **1 024 Hz to below 1 048 576 Hz** of the rate
rounded to whole Hz as the stretcher takes it (`acceptsFileRate`, `Flex.h`), so a zone does not lose
Flex by changing its type. `FlexVoice::make` is the only way to a voice and returns null outside it:
the pool's slots stay empty, Render Flex fails with the reason. The snapshot asks before it plans
Flex, so such a zone plays as a plain one, and the editor says why (`fileRateRefusal`). Rejected: each
type's own range (a second rule for rates no file has); running the stretcher at a rate clamped into
the range (the grains would have the wrong length and the zone would sound broken, not refused).

### Memory and threads

- **Pool per type:** `flexPolyphony` Flex slots of each type the instrument uses, built with the
  instrument data on the background thread (`../engine/NOTES.md`, the data swap), never on the
  audio thread; an instrument without Flex allocates none. Per stereo slot (measured plus scratch
  and FIFO, inference for the sum): Rhythmic ≈ 0.78 MB, Tonal ≈ 1.55 MB; 16 slots ≈ 12.5 MB and
  25 MB. *(M2, measured, `MEASURED.md`)* A pool holds the cap and 4 slots per config: 11.0 MB
  Rhythmic and 31.4 MB Tonal at 48 kHz stereo (Settled 45).
- **Audio thread:** no allocation in a note-on, a grain or a Speed change (measured: 0 calls).
  Bungee built with `BUNGEE_SELF_TEST=0` leaves the floating-point environment alone (source,
  `Assert.cpp`), so the processor's denormal handling stays as set.
- **Off is untouched:** a zone with Flex off never takes a Flex slot or touches the stretcher
  (Gate 1 holds by construction).

## As built in M2

**Agate's design** as built (2026-12-18), with the decisions the build took (each also listed as
provisional in the M2 report, with the alternative it rejected). The figures are `MEASURED.md`.

**Files.** `Flex.h` (the contract: `Config`, `Voice`, `Pool`, `Factory`, `../engine/INTERFACES.md`),
`Timeline.h/.cpp` (the unrolled zone), `FlexVoice.h/.cpp` (one slot), `Pool.cpp` (the pool and
`makeFactory()`), `RenderFlex.h/.cpp`. The voice's side is `../stream/VoiceSource.h`; the cap and
stealing are the engine's (`../engine/NOTES.md`, *Voices*). Bungee links into `AgateDsp`.

**The FIFO is a stream.** A slot's output is a private `StreamRing` (both planes, the 1 024-frame
mirrored guard) behind a stub `SampleData` (no regions, not whole-file, 2³¹ − 2P frames): the voice's
player reads it as it reads a streamed file, unchanged, with a region from 0 and no loop or fades
(the stretcher has the zone's), and its `keep` moves the FIFO's trailing edge. FIFO frame 0 is the
zone's start; frames before it are zeros. Plane O is `halfBand::computeOdd` over staged plane E,
48 frames behind it, so the FIFO's leading edge is plane O's. Size: the next power of two above
2P + 3 hops + 1.25 · 4 · (16 + 1 152) + 256 + the stagger, sized for a 192 kHz host at the player's
ratio cap of 4, so a pool does not depend on the host rate. Rejected: a Flex-only player path reading a plain array.
That would mean a second interpolator per tier, against the tiers' Gate 2 and 3 figures.

**Refill.** At the note-on and after each `beginTick` of the player, grains until both planes
cover the player's read point + P + ⌈1.25 · ρ · (16 + fade)⌉ + 2 + the stagger lead, with ρ the larger of this tick's and the last tick's ratio
(the player keeps P frames either side of its position). At most 64 grains a call; a grain also
needs room in the ring. Bungee centres the chunk on the rounded position ± 4 hops (`Grain.cpp`), so the
chunk is read before `specifyGrain`. A grain whose frames are not in the view yet is not computed, and the stretcher is left
as it was (`Supply::needData`, the frames in `wanted()`). The stagger lead is as designed.

**Pitch split.** The player's ratio is ρ = p · fileRate / hostRate up to 4; above it Bungee takes
q = min (ρ / 4, 4) as its `pitch` (resample mode `autoOut`) and the player reads at ρ / q. The input
then advances σ = s · fileRate / (ρ_player · hostRate) per FIFO frame, whatever q is.

**The timeline.** Positions u ≥ 0 count frames in playing order and σ is always positive. A reverse
zone and the backward passes of a reverse or alternate loop are read backwards by the timeline,
in a mirrored q-space as the player mirrors them. Bungee then only ever runs forward. That is a deviation from
*Speed, Follow tempo, reverse*: the crossfades and fades then apply per frame exactly as the
player's formulas say. Rejected: negative σ, which would need Bungee's
reverse reading to meet the crossfade at the loop's ends. The passes are the player's:
- forward: the run-up to `le`, then `[ls, le)`, the last x frames blending toward `ls − x`;
- reverse: the run-up to `le`, then backward passes from `le − 2`, then from `le − 1`, the last x frames blending toward `+L`;
- alternate: down and up, each turning frame once, no crossfade.

The laws are equal gain, equal power, and correlated (Fink's g(t) = t / √(1 − 2(1 − r) t (1 − t))), computed
exactly. Fades are the player's raised cosine at the zone's ends, in q.

**Release and loop changes.** Pieces of the timeline are kept (256 at most), each with the
generator state it was made from. A release with play to end, or a new loop (the matrix's loop
position and length), remakes the first kept piece whose landing no grain has read yet, from its
own state with the change. The frames before its landing are the same, so what grains read stays as
it was. A loop mode change takes effect at the end of the current pass, without a blend (it can
click; it is an edit, not a performance control). A loop shorter than about a chunk / 256 frames is
made again on each read rather than kept (the same frames, deterministically).

**End.** The FIFO's end is the first output frame whose position reaches the timeline's end; the
voice is finished one transform (8 hops) later, when the engine gives it the sample-end fade.
`position()` for telemetry is the file frame at the newest grain the player has reached (a
16-grain history).

**Pool.** One pool per snapshot. For each distinct config (type, channels, file rate) among its Flex
zones that are not rendered, it holds `flexPolyphony` + 4 slots: the 4 serve voices fading after a
steal. The pool is built with the snapshot on the message thread and handed back for the next snapshot
when the configs and slot count match (`Engine::buildSnapshot` keeps a weak pointer to the last). A
slot returns to the pool at the voice's end; the owner snapshot keeps the pool alive. Memory goes
into the snapshot's `memoryBytes`: Bungee's share is the heap glibc reports around its construction
(on other C libraries, 0: only the scratch and FIFO count).

**Speed.** Each tick: Speed knob × 2^clamp (Σ Flex speed, ±2) × (host tempo / zone tempo with
Follow tempo and a host tempo), clamped to [1/32, 32]. Without a host tempo the zone plays at its
own tempo (factor 1), and LFO sync runs at 120 BPM (Settled 44: the instrument has no tempo of its own). The zone's tempo is `flex.tempo` for the acid, grid and manual sources (the
analysis writes the first two), and for `loopLength` it is `beats` · 60 / the loop's length in seconds (the
zone's without a loop). The matrix compiles Flex speed from M2.

**Render Flex.** The zone's `[start, end)` straight, at its fixed s and p = 1, through a slot as
the live voice runs it (read in ticks at ratio 1), until the tail has rung out; written as 32-bit
float WAV at the file's rate, `<instrument> Flex/<zone id>.wav` beside the instrument. Rendering runs on a worker
(`renderFlexFile`); the document's `SampleRef` and `flex.renderedSampleId` are written by
the build operation that calls it (*(integration)* `startRenderFlex`, `../build/NOTES.md`, *Zone analysis
and the files a zone gets*; with Follow tempo it renders at the host tempo of the moment). The snapshot plays the rendered
sample when the id resolves. That zone keeps its reverse, and its loop, crossfade and fades are scaled
by the stretched zone's length over the original's. *(M2 review, Settled 40)* The file is the
stretched zone and then the stretcher's tail, so the render records the first part's length
(`renderFlex`'s `stretchedLength`, stored as `flex.renderedLength`); points scale by it, a loop with
no end ends there, and the zone's end is the file's end (the tail plays as it does live) unless the
zone fades out or is reversed, when it ends at the stretched length. Scaling by the file's whole
length had put a loop at Speed 0.5 about 2 000 frames late. The stream's residency plan loads the
rendered file beside the original (`../stream/NOTES.md`, *Resident regions*): before, it planned
only a zone's own sample, so a rendered zone played live Flex, and the bit-exact test compared live
with live. Live equals rendered to the bit at the root key, file rate = host rate, without fades or a
loop, and the rendered file at half level plays at half level (tests). Rejected: *Render Flex*'s "loops unrolled to the zone's end,
then the loop region rendered once" — the player loops the rendered file itself, and a loop
rendered on its own would need its own seam.

**Gate 8 as built.** `AgateMeasure flex` (8a–8d and Gate 4's Speed jump) and `flexperf` (8e,
pinned, void above a load average of 2); ctest `[gates][flex]` and `[.perf]`. Four rows measure
past their thresholds and are findings for `PLAN.md`, not reasons to loosen them (`MEASURED.md`):
- 8d Rhythmic at +7 and +12 st (1.42 and 1.18 ms). The threshold came from one noise
  realisation against the truth; the plain-voice difference the gate defines is 1.04 ms at +12 st even on
  the study's bursts.
- 8c `egmd-117` at 1.25×: one reference is matched 26.6 ms away. The study had not found that reference at all.
- 8c `egmd-117` at 1.5×: 11 of 12 strong onsets found. *(M2 review, Settled 43)* The worst row
  counts a reference with no match as beyond 10 ms, as 8b does; it used to report the worst of the
  matched ones only, which passed this row.

ctest sets these four aside by name (`checkRows`, a held row that passes warns that it can be
dropped); `AgateMeasure` shows them failing. On Windows (MSVC) two more are held there only (Settled 103): 8c
`egmd-117` at 0.75× (11 of 12 found) and Gate 4's Speed-jump crest (0.036 dB over the steady state's
worst, both about −88.3 dB). 8e's cycle figures were
taken at a load average of 4.2 and are void.

**Listening.** The renders for the first listening pass are in `.cache/agate/listening/flex/`, with
a README. They are the E-GMD loop at 0.75, 1 and 1.5×, sustained strings at ±7 and ±12 st beside the plain voice, and Speed jumps
(`AgateMeasure flex --dump DIR` renders every gate input and these).

## As built in M5

M5's gates step (2026-12-19), Gate 8e and the held rows; the figures are `MEASURED.md`, *Gate 8 in M5*.

**A used slot starts as a fresh one.** After `reset = true` on a stretcher that has run, Bungee's
first two output chunks still blend the previous run's grains, and carry valid positions (a probe:
768…1 024, then 1 024…−256). `FlexVoice` pushed every chunk with a position at or above 0, so a
slot's second note began with up to 512 (Rhythmic) or 2 048 (Tonal) frames of the note before it.
The first two chunks after a reset are now always dropped (`grainCount >= 2`); a fresh slot's are
NaN and were dropped all the same, so every fresh-slot render is unchanged (Gate 8's 193 rows and
its 189 dumps byte-identical, the goldens hold no Flex). The test: a slot that played other material
at Speed 1.3 equals a fresh one to the bit, both types, Speeds 1 and 0.7. An intended sound change
for a slot's second note on; nothing was re-recorded.

The same flaw made the earlier cost figures low. A note-on of a used slot computed fewer grains,
and the M0 bench reused its engines across repeats and took the median: its 1.46 ms note-on for
sixteen Rhythmic voices reproduces only with reuse (`flexbench bg-fine in/drums.f32 --voices 16
--block 128`, wall clock at a load average of about 4.8: `--repeat 9` 0.47 ms, `--repeat 1`, a
fresh engine, 2.1–2.4 ms). Fresh, the honest figure is above the threshold (below).

**What a note-on costs.** The first output frame needs four grains (the preroll a hop back, then 0,
one hop and two: the chunk after grain n covers grains n − 2 to n − 1). `start` computes five
(Rhythmic slots 0–2) or six (slots 3–15, the stagger lead) Rhythmic grains, and four (slots 0–8)
or five (9–15) Tonal ones, the fade's cover included. A grain costs about 33–42 µs Rhythmic and
153–193 µs Tonal (wall clock, first eight grains of a note, under load). Sixteen Rhythmic voices in
one block are therefore at least 64 grains, about 2.1 ms, whatever the scheduling: the 1.5 ms
threshold is out of Bungee's reach and was set from the reuse artefact. Considered and not built:
deferring the stagger lead to later ticks (about 14 % of the block), and a start that computes only
the four grains (the fade's cover forces a fifth within a 128-sample block).

**Timeline::read copies runs.** Outside the blend and the fades, where one run of the source holds
the frames, `read` copies the run (`std::copy`, or a reversed loop for reverse) instead of a call
per frame; `Frames::locate` makes the run hold a frame. The same bits (Gate 8 and the dumps).

**Plane O when the player wants it.** At the root key with file rate = host rate the player copies
plane E (ratio 1 at both ends of the tick, a whole position: `../player/NOTES.md`, *The identity*),
and plane O is never read. `refill` takes `planeO`: without it the grains still come but the
half-band waits, and the FIFO's frontier (`ring->hi`) is plane E's less the half-band's margin. When
a tick wants plane O again it is made from the player's trailing edge on (frames the player passed
while copying are never read). `VoiceSource::beginTick` passes it from the player's own test
(`toPos` of both ratios and the position's fraction); `start`, `RenderFlex` and the tests pass true.
The same bits; it saves the half-band at r = 1 (about 0.06 % of a core a voice). Off the copy path
nothing changes; `flexperf` gates the rows off the root with the half-band (*Budget and cap*). The
fix step's test (`FlexTests.cpp`, `[planeo]`) bends a voice from the root to +1 st and back through
the engine, its slots wrapped to count how the source asks for plane O: 256 ticks without it, then
plane O wanted again, and the render equal to the bit to the same one with plane O forced on, both
types.

**`flexperf` measures held notes.** The one-voice rows render the notes for 0.1 s first and measure
the held notes after (the note-on is the sixteen-voice row's figure); the old figure, from the
note-on, is in each row's note. With the reuse fixed the note-on's grains, Tonal's above all, fall
inside a 1 s window from the note-on and the figure mixed two costs the budget treats apart.

## Budget and cap

**Agate's design**, from the measured cost:

- **A Flex voice ≤ 1 % of a core** at 48 kHz, r = 1, Speed 0.5–1, stereo, beyond the plain voice's
  own budget, the FIFO's half-band included (measured 0.85–0.93 % for both types, best of 18, plus
  about 0.06 % inferred for the half-band); **≤ 1.2 % at Speed 2** (the M0 review's rerun of the
  same binary measured 1.08 % at Speed 2, best of 3 at a load average of about 10, against 0.93 %
  best of 18 on a quieter machine). The cost scales with r (≤ 4 % at the cap r = 4). **Since M5**
  (`DECISIONS.md`, Settled 89, 90) the root is the player's copy path and skips the half-band, so the
  root rows gate the copy path and the rows off it carry the budget as written, the half-band included:
  ≤ max (1, r) % at Speed 1 at ±1, ±12 and +24 st and for 44.1 and 96 kHz files at their root. Measured
  (load 1.44–1.57, core 4): Rhythmic passes every row; Tonal fails +1 st (1.098 % against 1.059), r 2
  (2.06 %), r 4 (4.10 %) and the 96 kHz file (2.21 % against 2).
- **Flex cap 16** (`flexPolyphony`, default 16, 1…64): 16 Flex voices ≤ 16 % at r = 1. Flex voices
  count against the polyphony and steal among themselves first (`PLAN.md`).
- **Note-on:** sixteen Flex voices started in one block ≤ 1.5 ms (measured 1.46 ms Rhythmic;
  Tonal 2.86 ms, reported). Both were reused engines; fresh slots measure 3.8 ms, at the least
  about 2.1 ms (*As built in M5*). The bound stays and the row fails (Settled 91): what it protects is
  a 128-sample block (2.67 ms at 48 kHz), which a bound fitted to the measurement would not; meeting it
  needs a chord's start-up grains spread over blocks.
- **Worst block** with sixteen staggered voices at block 128: ≤ 50 % of the block (inference from
  the stagger; measured in M2).
- Memory: 16 Rhythmic slots ≤ 16 MB, 16 Tonal slots ≤ 32 MB (inference, measured in M2).

## Build

**Agate's design**:

- **CPM, pinned:** `CPMAddPackage (NAME bungee GITHUB_REPOSITORY bungee-audio-stretch/bungee GIT_TAG
  61f52bf34be577d189d388772ddfa3696dee77d8 DOWNLOAD_ONLY YES)` with its Eigen submodule (`c29c800`;
  `GIT_SUBMODULES` limited to it, cxxopts is for Bungee's command line only), and PFFFT `02fe771`
  as its own package from `bungee-audio-stretch/pffft`, the org mirror: the submodule URL at
  `61f52bf` points at a Bitbucket workspace deactivated in 2026-12 (CI failed cloning it; Bungee
  `f52feaf` moved the submodule to the mirror). Bungee is not header-only. Its own
  `CMakeLists.txt` requires CMake 3.30 (source) and builds a shared library by default, so Agate
  compiles it as its own static target in `plugins/agate/CMakeLists.txt` (not the root: it is
  Agate's only):
  - sources `src/*.cpp` (14 files) and PFFFT's `pffft.c`, `fftpack.c`;
  - definitions `BUNGEE_VISIBILITY=` (empty: static), `BUNGEE_SELF_TEST=0`,
    `eigen_assert=BUNGEE_ASSERT1`, `EIGEN_DONT_PARALLELIZE=1`, `BUNGEE_VERSION="61f52bf"` (on
    `version.cpp`), and `EIGEN_MPL2_ONLY` (measured: every source compiles with it at this Eigen;
    the guard is no longer referenced in this Eigen, so it documents intent only);
  - `-fwrapv` on GCC and Clang (Bungee's own flag); PFFFT with `-ffast-math
    -fno-finite-math-only` on GCC and Clang, `/fp:fast` on MSVC (inference; Bungee's file passes
    the GCC flags unconditionally); `_USE_MATH_DEFINES` on MSVC, whose `math.h` otherwise lacks
    the `M_PI` `fftpack.c` uses (measured: CI's MSVC build failed without it);
  - C++20 (Bungee's sources use `and`/`not` in preprocessor lines, which MSVC accepts under
    `/permissive-`, the C++20 default; **not verified** on MSVC);
  - the repository's `-ffp-contract=off` applies.
- **Windows is the risk:** Bungee's presets build Windows with MinGW, not MSVC (source,
  `CMakePresets.json`); nobody here compiled it with MSVC or for macOS universal binaries. Build the
  target in M1 (a library with one smoke test) so CI on all three systems answers this before M2
  needs it.
- Signalsmith, if it ever replaces Bungee: header-only, Linear 0.6.6 beside it, nothing compiled.

**As built in M1** (2026-12-03, the integration; `plugins/agate/CMakeLists.txt`):

- `CPMAddPackage` as above, `GIT_SUBMODULES "submodules/eigen" "submodules/pffft"` (measured: the
  cache holds Bungee `61f52bf`, Eigen `c29c800`, PFFFT `02fe771`, and no cxxopts). Two static
  targets: `AgatePffft` (the two C files, `-ffast-math -fno-finite-math-only` on GCC/Clang,
  `/fp:fast` on MSVC) and `AgateBungee` (the 14 sources, C++20, the definitions above;
  `BUNGEE_VISIBILITY=` is public so users of `Bungee.h` see the same empty attribute, the rest
  private; `-fwrapv` on GCC/Clang). On MSVC it adds `/permissive- /Zc:preprocessor` for the
  `and`/`not` in `#if` lines (design; **not verified**: CI on Windows and macOS answers it).
- Not linked into the plug-in yet: only `AgateTests_flex` links `AgateBungee` (M2 links it into
  `AgateDsp` with the Flex voice). Linux, GCC: the library compiles without a warning under the
  repository's flags (measured).
- The smoke test, `tests/flex/BungeeTests.cpp` (`AgateTests_flex`, `[bungee]`): one second of
  stereo noise at 48 kHz, padded by `maxInputFrameCount()` with the mute counts given at either
  end, through `Stretcher<Basic>` at Speed 0.75 and at Speed 1.5 with +7 st; every output sample
  finite, a peak between 0.05 and 2, the output length within 20 % of length / Speed, the edition
  "Basic" (measured: passes, 453 assertions).
- The licences: the root `NOTICE`'s *Third-party code* paragraph, and `plugins/agate/licenses/`
  (MPL-2.0, Apache-2.0, the PFFFT/FFTPACK notice, Eigen's `Half.h` notice) which
  `myzel_write_licenses` (`installer/common.sh`) appends to `LICENSES.txt` for every plugin id that
  has such a folder.

**NOTICE** (root, beside Agate's corpus paragraph) needs a *Third-party code* paragraph: Agate
contains Bungee (© 2020–2026 Parabola Research Limited, MPL-2.0, source at the repository URL and
commit above), Eigen (MPL-2.0; one file with Fabian Giesen's 2016 permissive notice and one under
Apache-2.0, © 2017 The TensorFlow Authors) and PFFFT (© 2013 Julien Pommier, © 2004 UCAR, under the
FFTPACK licence, whose conditions, notice and disclaimer it reproduces). `LICENSES.txt`
(`myzel_write_licenses`) adds the MPL-2.0 text, the Apache-2.0 text and the PFFFT/FFTPACK and Half
notices. MPL §3.2(a): the NOTICE's URL and commit tell recipients where the source is; whether that
alone suffices if the upstream repository disappears is for the lawyer's list (a release could
carry the fetched Bungee source). Not legal advice.

## Gates

What each `PLAN.md` gate checks for Flex. Material: the synthetic kit, bursts and tone (*Set-up*,
generated in the test), the committed `egmd-*` and `vsco-*` excerpts. Measures as defined under
*Measures*. All at 48 kHz host rate.

| Gate | Flex check |
|---|---|
| 1 Identity | a zone with Flex off renders bit-identical to the same zone with Flex absent from the data; no Flex slot taken |
| 7 Determinism | a Flex voice (each type, Speed 0.8, +7 st, a Speed modulation by an LFO) renders identically at blocks 1, 7, 64, 512; Render Flex at constant Speed equals the live voice at the root key, file rate = host rate, to the bit |
| 8a Transparency | Speed 1×, root key, file rate = host rate, every gate input: **Rhythmic** TLSD ≤ 0.8 dB, **Tonal** TLSD ≤ 0.2 dB and fine TLSD ≤ 0.4 dB on tonal inputs; both SNR ≥ 50 dB at lag 0, dual-mono stereo exact (measured: 0.61, 0.09, 0.30, 55 dB) |
| 8b Onsets, truth | kit and bursts, exact references, Speed 0.75, 1, 1.25, 1.5 at the root key: every onset found and within 5 ms, both types. Rhythmic also at pitch −12, −7, +7, +12 at Speed 1 (measured worst 3.2 ms). Tonal's pitch rows reported (−12: 16.9 ms) |
| 8c Onsets, loops | the three committed `egmd-*` excerpts, strong isolated references (peak within 12 dB of the loudest, 80 ms clear; 12, 18, 17 references), Speed 0.75, 1.25, 1.5: **Rhythmic** per excerpt ≥ 90 % within 5 ms, none matched beyond 10 ms (measured ≥ 91.7 %, worst 5.8 ms). Tonal reported (measured down to 75 % on `egmd-117` at 0.75×: Tonal is for sustained material). All-onset scores, 0.5×, 2× and pitch rows reported |
| 8d Starts on time | bursts at the note-on: the first onset of a Flex voice minus a plain voice's, Speed 0.75, 1, 1.25, 1.5, 2 and pitch 0, ±7, ±12 at Speed 1: Rhythmic ≤ 1 ms; Tonal ≤ 1 ms except +12 st ≤ 2 ms (measured 0.75 and 1.94). 0.5× reported (≈ 3 ms) |
| 8e Cost | `[.perf]`, run locally on the reference machine (i9-12900K), pinned to one P-core, best of 18, the load average recorded beside the figures (the gate is void above a load average of 2): one Flex voice ≤ 1 % at r = 1 and Speed 0.5–1, ≤ 1.2 % at Speed 2, stereo; 16 voices' note-on ≤ 1.5 ms (Rhythmic); 16 staggered voices' worst block at 128 ≤ 50 %. Reported: r = 0.5, 2, 4, each type, 44.1 and 96 kHz files |
| Real-time | no allocation, lock or I/O in a Flex note-on, grain, Speed change, steal or release (`AllocationTests`) |
| Clicks (4) | Flex voices take the same note-on, release and steal events as plain voices; a Speed jump (½× to 2×) adds no event above the steady state |

Every figure in 8a–8d is to be re-measured in M2 on the committed excerpts through the real voice;
a gate input that measures worse than these thresholds is a finding to report, not a reason to
loosen them.

## Proposed changes to PLAN.md

Applied in the M0 integration (2026-12-02), with 8c gated for Rhythmic only and 8e's Speed range
and load rule added (*Gates*).

- **Decisions, Time-stretch:** Bungee (MPL-2.0) at `61f52bf` (`v2.4.39`), chosen by the M0
  measurement (this file); Signalsmith the fallback; Open 2 closed.
- ***Flex*:** the library paragraph replaced by the choice and the two Flex types (Rhythmic,
  default; Tonal), with a *Flex type* selector beside Follow tempo and Speed. The per-voice
  paragraph: the time-only stretcher feeding the player's interpolator; latency hidden by a pre-roll
  computed at the note-on, not by an early read (so `anchor` is only the beat point, in
  `[start, end)`); Speed modulation clamped to ±2
  octaves, never 0.
- ***Performance budget*:** a Flex voice ≤ 1 % at r = 1 (pitch ratio × file rate / 48 kHz), scaling
  with r; 16 Flex voices' note-on ≤ 1.5 ms; measured locally under `[.perf]`.
- ***Gates*, 8:** replace the text with 8a–8e above (TLSD as defined here; synthetic truth and
  E-GMD strong references; Tonal's +12 st start limit 2 ms).
- **Instrument format** (`../../formats/NOTES.md`, `flex`): add `type` ∈ `rhythmic tonal`.
- ***Milestones*, M1:** build the Bungee static target on all three CI systems with one smoke test
  (retires the MSVC risk); M2 as planned.
- **NOTICE and `LICENSES.txt`:** the third-party paragraph and texts under *Build*.
- ***References*:** Bungee `61f52bf` (MPL-2.0) with Eigen `c29c800` and PFFFT `02fe771`;
  Signalsmith Stretch `88061fd` and Linear 0.6.6 (MIT); Rubber Band `e4296ac` (GPL-2+); E-GMD,
  VSCO 2 CE, Wikimedia Commons loops as study material.

## Not verified

- **Listening.** No render was auditioned; Tonal's vibrato AM and every pre-echo figure need ears
  in M2.
- **MSVC and macOS universal builds** of Bungee; only GCC 13 on x86-64 was compiled.
- **Other rates:** files at 44.1 and 96 kHz on a 48 kHz host (the hop rule says 96 kHz grains
  double in frames, same in time; cost doubles with r), hosts at 44.1 or 96 kHz.
- **The stagger's effect** on the worst block, and the per-type memory sums: inference, for M2.
- **Bungee's `resampleMode`** for the excess pitch past r = 4: its quality there was not measured.
- **The E-GMD MIDI offsets** on the committed excerpts (medians 0.7, 0.7 and 8.8 ms against the
  detector): why `egmd-1`'s labels lead by 8.8 ms.
- **The tiers' Gate 2 and 3 figures through a Flex voice:** plane O is the loader's half-band to the
  bit (M2 test), so they carry over by construction; not measured through a Flex voice.
- **Signalsmith's own split preroll** and smaller blocks beyond 60 ms: explored only as far as the
  chord figure.
- **Speeds below 0.5 and above 2** beyond the quick look under *Features*.
- **Bungee's listening comparisons** linked from its README: not opened.
- **Whether a URL and commit satisfy MPL-2.0 §3.2(a)** on their own: for the lawyer's list.

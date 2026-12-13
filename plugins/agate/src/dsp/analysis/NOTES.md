# Analysis: root key, layers, loops, crop, slicing, loudness

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The offline jobs that run when files are dropped, sent from the browser or asked for by a command
(`PLAN.md`, *Analysis*, *Browser*, *Formats*): root key and fine tune, velocity layers, auto-loop,
crop and fades, slicing, zone per note, normalise, and the file-name and header reading that comes
before them. Every job runs on a worker thread, never on the audio thread; its results become one
undoable edit of the zones, and never overwrite a field the user set by hand. Product names appear
only here and in `PLAN.md` (root `NOTICE`).

Status: M0 specification. Pitch, onsets, layers and loops were prototyped in Python (NumPy, SciPy)
and measured on the **tune half** of the labelled corpus (*Corpus*); the holdout half was only
counted. M2 implements this file in C++ under `src/dsp/analysis/` and measures every gate through
`AgateMeasure` on the holdout half (Gate 9). Each statement is marked:

- **source**: read in the cited document, at the section given;
- **measured (prototype)**: the M0 Python prototype on the material named next to the numbers.
  The scripts lived in the M0 session's scratch space and are not kept; every constant they used is
  in this file, so M2's C++ reproduces them. Python timings say nothing about C++ cost;
- **Agate's design**: our choice, with the reason;
- **inference**: reasoning from sources, not measured;
- **not verified**: looked for and not found, or not read.

## Sources

| Document | What it gives | Read |
|---|---|---|
| S. Böck, G. Widmer, *Maximum filter vibrato suppression for onset detection*, DAFx-13 (SuperFlux) | §2.1: frame rate 200 fps, N = 2048 at 44.1 kHz, μ = max(1, ⌊(N/2 − min{n \| w(n) > r})/h + 0.5⌋) with r = 0.5 giving μ = 2, 138 triangular quarter-tone filters over 27.5…16,000 Hz, log(λ·X + 1); §2.2: maximum filter over ±1 filter bin on the earlier frame; §2.3: the three peak-picking conditions with pre_max = post_max = 30 ms, pre_avg = 100 ms, post_avg = 70 ms, combination width 30 ms, δ "the tunable threshold"; §3: annotations within 30 ms combined, ±25 ms evaluation window | read (PDF) |
| M. Fink, M. Holters, U. Zölzer, *Signal-matched power-complementary cross-fading and dry-wet mixing*, DAFx-16 | §2: power-complementary curves for correlated signals; eq. 12 f(α) = w/wᵢ, eq. 13 the curves, eqs. 16–17 the tangent and the α/(1−α) designs, eq. 18 the correlation coefficient | read (PDF) |
| M. Mauch, S. Dixon, *pYIN: a fundamental frequency estimator using probabilistic threshold distributions*, ICASSP 2014 | the method `PLAN.md` names | **not read**: three fetches failed (a bot-check page, a TLS failure, a 403). The probabilistic-threshold YIN below is built from the plan's description; its constants (prior, HMM) are Agate's, set on the tune half, and are not claimed to be the paper's |
| A. de Cheveigné, H. Kawahara, *YIN, a fundamental frequency estimator for speech and music*, JASA 111(4), 2002 | difference function, cumulative mean normalised difference d′, parabolic interpolation | record only (the standard formulation; not opened in this run) |
| P. McLeod, G. Wyvill, *A smarter way to find pitch*, ICMC 2005 (MPM) | normalised square difference, key maxima, k = 0.9 | record only |
| R. Bristow-Johnson, loop splicing posts on the music-dsp list | the correlation-matched splice | record only (`PLAN.md`'s citation; the posts were not located) |
| ITU-R BS.1770 (K-weighting, gating) | the loudness measure | **not opened**. Filter constants below are the commonly published analogue prototype; the prototype read a −20 dBFS 997 Hz sine at 48 kHz as −23.01 LUFS, which is what the definition implies (**inference**); M2 checks its coefficients against the Recommendation's 48 kHz table and the EBU Tech 3341 signals when those are opened |
| JUCE 9.0 `juce_WavAudioFormat.cpp`, `juce_AiffAudioFormat.cpp` (CPM cache) | metadata keys: `smpl` → `MidiUnityNote`, `MidiPitchFraction`, `NumSampleLoops`, `Loop<i>Type/Start/End/Fraction/PlayCount`; `inst` → `MidiUnityNote`, `Detune`, `Gain`, `LowNote`, `HighNote`, `LowVelocity`, `HighVelocity`; `acid` → `acid root note`, `acid tempo`, `acid beats`, `acid one shot`; AIFF `INST` → `MidiUnityNote`, `Detune`, `LowNote`…, `Loop0Type`, `Loop0StartIdentifier`/`EndIdentifier`; `MARK` → `Cue<i>Identifier`, `Cue<i>Offset`, `CueLabel<i>Text` | read |
| `../../formats/NOTES.md` (*Fingerprint*, *WAV, AIFF metadata*), `../engine/NOTES.md` (*Zone*, the pitch formula), `../stream/NOTES.md` (*Loader pool*) | the cache key, the zone fields the jobs write, the threads they must not compete with | read |
| NSynth, E-GMD, VSCO 2 CE dataset pages and licences | the corpus (`../../../tools/corpus/README.md`) | read |

## Corpus

Two tiers, as Halite's and Basalt's (`tools/corpus/README.md` has the sources, licences and the
split rules; `tests/corpus/ATTRIBUTION.md` the attribution).

| Set | Material | Tune / holdout | Used for |
|---|---|---|---|
| NSynth test split | 4096 notes, 4 s (3 s held, 1 s release), 16 kHz, 53 instruments, keys 9…119, velocities 25…127 | 27 / 26 instruments, 2169 / 1927 notes | root key (label audit, *Root key*), loops (role `loop`), the layer-order fallback |
| VSCO 2 CE | 213 samples of 21 instruments at 44.1 kHz, the lowest and highest velocity layer at 6 keys each, root from the library's SFZ | 11 / 10 instruments, 112 / 101 samples | root key, fine tune, file names, layer order (low vs high layer), loops |
| E-GMD 1.0.0 | 86 drum renders (43 kits × 2), 44.1 kHz, ≤ 40 s, MIDI note-ons as labels | 22 / 21 kits, 44 / 42 renders | slicing |
| Synthetic tones | harmonic tones with known f0 (*Root key*, *Measured*) | generated | fine tune |
| Committed excerpts | 18 FLAC files, 2.0 MB, from the tune half only (`tests/corpus/excerpts.tsv`) | | CI |

Two measured facts about the labels shape the gates:

- **NSynth notes are peak-normalised** (**measured**: on every seventh tune note, the median peak
  is −1.0 to −1.14 dBFS at each of the five velocities). Velocity is not loudness in NSynth: the
  attack-weighted loudness of 130 of 158 tune stacks spans less than 1 LU from velocity 25 to 127.
  NSynth cannot carry the layer-order gate; VSCO's natural levels can (*Velocity layers*).
- **Three E-GMD renders run about 50 ms late against their MIDI** (**measured**: best lag 50, 50
  and 55 ms; F-measure 0.008, 0.008 and 0.062 at zero lag, 0.996, 0.976 and 0.993 at the best lag).
  They are the two renders of performance `drummer7/eval_session/7` and one of
  `drummer8/eval_session/9`; the dataset page says recordings are aligned within 2 ms. The excerpt
  rules leave those performances out (`make_excerpts.py`, `EGMD_MISALIGNED`), and Gate 9 audits
  every render's lag first (*Gates*).

## Conventions

- **MIDI keys:** A4 = 69 = 440 Hz. Agate's displayed octave follows the user setting *Middle C*
  (C3 = 60 default, as the inventory's reference; C4 = 60 the alternative). Stored values are key
  numbers, never names.
- **Fine tune** is the zone's `fineTune` in cents, added to the played pitch
  (`../engine/NOTES.md`, the pitch formula). A sample measured `c` cents sharp of its root key gets
  `fineTune = −c`, rounded to 0.1 cent.
- **Root key from a frequency:** `k = round(69 + 12·log2(f / 440))`,
  `c = 100·(69 + 12·log2(f/440) − k)`, so `c ∈ [−50, +50)`.
- **Analysis range:** f0 from 25 Hz to 4400 Hz (MIDI 19.4…109); root keys are reported for 21…108.
  Outside it the job reports *no pitch*.
- **Rate:** every job reads the file at its own rate. Pitch analysis decimates to at most 48 kHz
  first (by 2 for 88.2/96 kHz, by 4 for 176.4/192 kHz, a linear-phase half-band chain), because its
  frame length grows with the rate (**Agate's design**; the prototype ran at 16 and 44.1 kHz).
- **Channels:** pitch, onsets and loop search use the mono mix (mean of channels); loudness uses
  BS.1770's channel sum with weight 1 for each of two channels; crop uses the maximum over channels.
- **Samples are never changed** by analysis. Crop's *write new file* command is the only writer
  (*Crop and fades*).

## The drop pipeline

A drop (or *Send to* from the browser) carries a list of files and a target: Chromatic, Optimized,
Velocity stack, Slice, Zone per note (`PLAN.md`, *Browser*, *Map*). The message thread creates the
zones at once with provisional values (root 60, full ranges, a *pending* mark in the Map) and
submits one job per file; results arrive per file, and the drop-level steps (convention vote,
layer sorting, key ranges) run when the last file of the drop has reported.

| Target | Jobs per file | Then, per drop |
|---|---|---|
| Chromatic | root key | key ranges: each root to the midpoints to its neighbours |
| Optimized | root key, layers' loudness, auto-loop (sustained files only), crop | duplicates on one root become velocity layers (*Velocity layers*); key ranges as Chromatic; balance gain (normalise, stack-preserving) |
| Velocity stack | loudness | sort, velocity ranges (even by default) on the drop key |
| Slice | onsets | slices (*Slicing*) |
| Zone per note | onsets, then root key per slice | *Zone per note* |

### Where the root key comes from

Three sources, tried in the **user-set order** (a Settings list, default *header → name →
analysis*, the inventory's order, `PLAN.md` *Lessons* 2). The first source that yields a valid key
wins; the others still run, and the zone keeps every source's answer so the inspector can show
them and the user can pick another. Each source's validity rule:

| Source | Valid when | Fine tune from it |
|---|---|---|
| Header | `smpl` or `inst` (WAV) or `INST` (AIFF) present and `MidiUnityNote` in 1…127. 0 is read as unset: no real sample sits at the lowest MIDI key (**inference**), and the one VSCO file of 213 with a `smpl` chunk has unity note 0, fraction 0 and one loop over the whole file, the marks of an editor's defaults (**measured**) | `smpl`: `MidiPitchFraction` read as the sample's pitch above the unity note in units of 2⁻³² semitone, so `fineTune = −100·frac/2³²`; `inst`/`INST` `Detune` in cents taken as the zone's `fineTune` directly. Both meanings **not verified**: the chunk specifications were not read, and JUCE only passes the numbers through. When both `smpl` and `inst` exist Agate reads `smpl` (`formats/NOTES.md`: JUCE writes both into one key) |
| Name | the file-name grammar (*File names*) yields a candidate, resolved per drop | none (0) |
| Analysis | the pitch job reports a confident result (*Root key*, *Confidence*) | the measured cents |

When analysis is confident and the chosen source disagrees with it by more than 1 semitone, the
zone carries a *disagree* flag (an amber root marker in the Map, the two values in the inspector);
nothing is changed automatically. An octave disagreement between name and analysis is common and
expected (*File names*); the flag still shows it.

Instrument formats (`.agate`, SFZ, `.multisample`, the importers in `../../formats/NOTES.md`)
carry their own roots and are never re-analysed on load; *Analyse* on selected zones runs the same
jobs on demand.

Loops from the header: `smpl` loop 0 (forward, type 0; alternate, type 1 maps to `alternate`;
reverse, type 2, to `reverse`), `End + 1` as Agate's exclusive `loopEnd` (`formats/NOTES.md`,
**not verified** against the specification text), are taken unless the loop spans the whole file
(start 0 and end at the last frame): **measured** on the VSCO file above, that is an editor's
default, not a loop. A header loop sets `loopOn`; Optimized then skips auto-loop for that file.

## File names

The grammar (**Agate's design**, tested on VSCO and NSynth names):

1. Take the name without its extension. Protect a minus sign between a note letter (with its
   accidental) and a digit when the letter stands at the start or after a separator, so `C-1`
   stays one token.
2. Split at runs of `[\s_\-.,;()\[\]{}+=~]`.
3. A token is a **note name** if it matches `^([A-Ga-g])(#|♯|b|♭|s(?=-?\d))?(-?\d{1,2})$` (`s` as
   a sharp only before the octave digit: `Fs3`). It gives two keys:
   `C3 = 60 → key = (octave + 2)·12 + pc`, `C4 = 60 → key = (octave + 1)·12 + pc`, pc counted from
   C with `#`/`♯`/`s` = +1 and `b`/`♭` = −1. Keys outside 0…127 drop that reading.
4. A token is a **number** if it is 2 or 3 digits with value 12…127 (leading zeros allowed: `060`).
   A number is a root candidate only when the name has exactly one such token, or when the same
   token position varies across the drop's names while the rest is equal (a numbered key set).
5. Tokens that are neither (`v1`, `pp`, `RR2`, `sus`, instrument words) are kept as **dynamic
   marks** for layers: `ppp pp p mp mf f ff fff` in that order, `v<n>`/`vel<n>`/`L<n>` by `n`, and
   numbers 1…127 next to `vel`.

| Name | Candidates |
|---|---|
| `PSBassoon_A#0_v1_1` | note A#0 → 34 (C3 = 60) or 22 (C4 = 60); dynamic `v1` |
| `Sum_SHTrumpet_sus_C3_v3_rr1` | C3 → 60 or 48; dynamic `v3` |
| `UR1_C3_f_RR2` | C3 → 60 or 48; dynamic `f` |
| `068-049-025` (NSynth) | three numbers: no single candidate; resolved only by analysis |
| `Bb2`, `eb3`, `Fs3`, `C#4` | 46/34, 63/51, 66/54, 73/61 |
| `kick 60`, `Piano_060` | number 60 (one number token) |
| `Snare_04` | none (4 < 12) |
| `Toy Xylo C2` (`formats/NOTES.md`) | C2 → 48 or 36; a `.multisample` keeps its own root 60 regardless |

**Resolution per drop.** The octave convention is a property of a library, and both occur in one:
**measured** on VSCO's 21 instruments against its SFZ roots, 13 instruments name in C3 = 60
(Bassoon, Cello, Clarinet, Contrabass, Horn, Flute, Marimba, Oboe, Trombone, Trumpet, Tuba, Viola
and Violin ensembles), 3 in C4 = 60 (solo Violin, the VS upright piano, Harp), Piccolo,
Glockenspiel and Xylophone name the written note an octave below the sounding one, and two
number their files by index (Organ, the other upright). So:

- When at least 3 files of the drop have a confident analysis and a note-name candidate, each votes
  for the convention(s) whose key is within ±1 semitone of its analysed key; the convention with
  more votes is used for every file of the drop. A tie, or fewer than 3 votes, uses the *Middle C*
  setting.
- A number candidate is accepted when analysis is not confident or agrees within ±1 semitone.

**Measured** on the VSCO tune half (95 files after leaving out the 17 of the transposing
instruments; drop = one instrument folder): the vote picks a convention for all 8 folders, and the
resolved name equals the SFZ root for 95 / 95 files; a fixed C3 = 60 reading gets 71 / 95, a
fixed C4 = 60 reading 24 / 95. On Piccolo, Glockenspiel and Xylophone the vote picks the reading
that matches the **sounding** pitch, an octave above the SFZ mapping; that is the right root for a
sampler (the key plays the pitch it shows), and those 17 files are left out of the pitch gate
because the label, not the analysis, is off.

## Root key and fine tune

### Pitch track

A probabilistic-threshold YIN with a Viterbi path (**Agate's design**, after the method `PLAN.md`
names; the pYIN paper was not read, see *Sources*). All constants:

| Step | Specification |
|---|---|
| Frames | `tau_max = ceil(fs / 25)`, `tau_min = max(2, floor(fs / 4400))`, integration window `W = tau_max`, frame length `L = W + tau_max + 2`, hop `round(0.004·fs)` (4 ms). Frame `i` starts at `i·hop`; frames past the end are not formed (a file shorter than `L` is zero-padded to one frame) |
| Difference | `d(τ) = Σ_{j<W} (x_j − x_{j+τ})²`, by FFT: `d(τ) = e₀ + e_τ − 2r(τ)`, `e₀ = Σ_{j<W} x_j²`, `e_τ = Σ_{j<W} x_{j+τ}²`, `r(τ) = Σ_{j<W} x_j x_{j+τ}`, clamped at 0 |
| d′ | `d′(0) = 1`, `d′(τ) = d(τ)·τ / Σ_{u=1..τ} d(u)` (1 where the sum is 0) |
| Troughs | local minima of d′ over `tau_min…tau_max − 1` (`d′(τ−1) > d′(τ) ≤ d′(τ+1)`) |
| Threshold prior | 100 thresholds `s = 0.01…1.00`; weight of each the Beta(2, 18) probability of its bin `(s − 0.01, s]`. Each threshold gives its weight to the **first** trough below it; thresholds with no trough below them give `0.01 ×` their weight to the global minimum trough |
| Candidate | each trough with weight > 0; its lag refined by a parabola through `d(τ−1), d(τ), d(τ+1)` (the raw difference, not d′); the vertex is used only if it lies within ±1 sample, else the integer lag; `f = fs / τ` |
| HMM | states: 10-cent bins from 25 Hz up to 4400 Hz (897 bins) × {voiced, unvoiced}. Observation of a voiced bin: the sum of candidate weights falling in it; of every unvoiced bin: `(1 − Σ weights)/897`. Transitions: within the same voicing, a triangular weight over ±25 bins (±250 cents per hop), `w(o) ∝ 26 − \|o\|`, normalised; voicing switch probability 0.01. Uniform start. Viterbi in the log domain |
| f0 per frame | for a voiced frame, the candidate with the largest weight within ±15 cents of the path's bin centre, else the bin centre |

### The stable part

| Step | Specification |
|---|---|
| Level | per frame, RMS of the first `W` samples, in dB |
| Onset | the first frame within 40 dB of the loudest frame |
| Candidates | voiced frames from onset + 50 ms, within 20 dB of the loudest voiced frame (if fewer than 3, every voiced frame) |
| Reference | the energy-weighted median of the candidates' pitch (cents), weights RMS² |
| Runs | candidates within ±50 cents of the reference; runs of them with gaps of at most 3 frames bridged |
| Stable part | the run with the most energy (sum of RMS² of its member frames) |
| f0 | `exp(median(log f0))` over the stable part's frames |

The energy weighting is what keeps a piano's quiet tail from outvoting its strong first second
(**measured**: an earlier unweighted median picked the tail run and misread decaying notes).

### Octave check

The tracker errs by octaves on real material (**measured**: plain f0 on VSCO tune 93 / 95 notes,
both errors an octave up on bassoon and oboe; on NSynth's audited labels 96.9 %, most misses whole
octaves). A spectral check over the stable part corrects what it can (**Agate's design**):

| Step | Specification |
|---|---|
| Spectrum | up to 2 s of the stable part from its start, mean removed, Hann window, FFT zero-padded to the next power of two ≥ 4× the length; magnitude in dB |
| Partial at `f_k` | in a ±30 cent band around `f_k`: the peak bin's level, and its **prominence**: the peak over the median level from `f_k − s/2` to `f_k + s/2`, `s` the partial spacing being tested. A partial **counts** if its prominence is ≥ 10 dB |
| Halve | `g = f`: the strongest counting partial among `k·g`, k = 1…8 (below 0.45 fs) is the top. If any of the odd partials of `g/2` (`(2m+1)·g/2`, m = 0…3) counts and stands within −25 dB of the top, and `g/2 ≥ 25 Hz`, halve; at most twice |
| Multiply | if nothing was halved: for m = 2, then 3 (`m·f ≤ 4400 Hz`): partials `k·f`, k = 1…4m. If every partial with `k mod m ≠ 0` is absent or below −25 dB of the strongest counting partial with `k mod m = 0`, multiply by m and stop |

**Measured** (VSCO tune, 95 notes): octave errors 2 → 0. A d′-based guard (halve when d′ at 2τ is
below a quarter of d′ at τ) was tried first and kept the errors; rejected.

### Fine tune

| Step | Specification |
|---|---|
| Multiple | `m = clamp(floor(0.5·tau_max·f/fs), 1, 8)`: the period multiple that fits in half the lag range |
| Per frame | each stable frame's own pitch, scaled by the octave check's factor, gives `P = fs/f_t`; search the minimum of d′ over `round(m·P) ± w`, `w = max(1, min(m/2 + 2, floor(P/3)))`; refine it by a parabola on d′; `f_t' = m·fs / τ` |
| Result | `exp(median(log f_t'))` over the stable frames |

The parabola's error on an integer lag divides by m, which removes the high-note bias the plain
period has (**measured** before the change: 5–11 cents sharp above 2 kHz on synthetic tones).
Capping m at 8 and the window at a third of a period keeps a frame from slipping to the neighbouring
multiple under vibrato (**measured**: larger m failed on vibrato tones). Rejected: refining from the
frequency of a low partial in the long spectrum (**measured** on VSCO tune: median 2.17, p90 8.50,
p99 23.9 cents, against 0.43, 4.25, 12.2 for the period method; better only on stretched partials).

### MPM fallback

McLeod's normalised square difference over the same frames:
`n(τ) = 2 r'(τ) / m'(τ)` with `r'` over the whole frame, `m'(τ) = Σ_{j<L−τ} (x_j² + x_{j+τ}²)`;
key maxima (the highest point between each positive-going and the next negative-going zero
crossing, from `tau_min`); the first key maximum ≥ 0.9 × the highest; parabola; clarity = the
interpolated value. Frames with clarity < 0.8 are unvoiced; the stable part as above. MPM runs when
the tracker finds no stable part of 10 frames or more, and its result is used if its own stable part
is 0.1 s or longer and passes the octave check. MPM alone had the same accuracy as plain pYIN on
VSCO (93 / 95) and on audited NSynth labels (96.4 % against 96.9 %), so the HMM buys stability,
not accuracy, on single notes.

### Confidence

A result is **confident** when its stable part is at least 0.10 s and the mean over the stable
frames of d′ at the period (minimum of d′ at the rounded lag ± 1) is ≤ 0.20. Otherwise the zone
shows the value with a *?* and the drop treats the file as unpitched (root from the name, else 60).

**Measured**: NSynth tune: 93.3 % of all notes and 98.5 % of audited notes confident; E-GMD tune:
308 single drum hits (isolated by ≥ 0.2 s from the next note-on, ≤ 1 s each) are confident in 3.6 %
of cases (29 % have a 0.05 s stable part, none 0.2 s). A stricter rule (0.30 s, d′ ≤ 0.10) raises
audited NSynth accuracy from 98.85 % to 99.80 % but drops coverage from 98.5 % to 86.5 %: an
unconfident root costs the user a click, a wrong one a search; the gate passes either way, so the
looser rule stays.

### Measured

**Synthetic tones** (44.1 kHz, 2 s, 10 ms attack, decay `exp(−t/3)`, partial k at amplitude 1/k up
to 0.45 fs with random phases, keys 21…108 in steps of 4 with a random offset in ±50 cents, 22
notes per kind; error against the exact f0):

| Kind | Wrong note | \|cents\| median | max |
|---|---|---|---|
| harmonic | 0 | 0.02 | 0.45 |
| vibrato ±30 cents at 5.5 Hz | 0 | 1.21 | 1.56 |
| white noise at −20 dB re the tone | 0 | 0.08 | 0.65 |
| weak fundamental (partial 1 at −20 dB) | 0 | 0.02 | 0.67 |
| stretched partials, `f_k = k·f·√(1 + B k²)`, B = 4·10⁻⁴ | 0 | 7.28 | 19.31 |

Stretched partials read sharp of the first partial because the period method follows the partials'
common period; for a piano the perceived pitch also sits above the first partial, so this is a
known ambiguity, not a gate.

**VSCO 2 CE, tune half** (95 notes of 8 instruments; labels: the SFZ root, `tune = 0` for all):

| Result | Correct note | \|cents\| median | p90 | p99 | ≤ 5 cents |
|---|---|---|---|---|---|
| plain f0 (stable-part median) | 93 / 95 | 0.39 | 4.22 | 10.37 | 90.3 % |
| + octave check | 95 / 95 | 0.39 | 4.22 | 10.33 | 90.5 % |
| + fine tune (Agate's result) | **95 / 95** | 0.43 | 4.25 | 12.23 | 92.6 % |
| MPM | 93 / 95 | 0.38 | 4.17 | 10.07 | 90.3 % |

The cents are against a label that is itself not exact: the solo violin and the VS upright read a
median of 4.0 and 4.1 cents off, every other instrument 0.2–0.4. Played intonation, not the
analysis, sets that floor, so real recordings cannot carry a 5-cent gate (*Gates*).

**NSynth, tune half** (2148 notes with labels 21…108, 16 kHz):

NSynth labels the key the note was played on. For some patches that is not the sounding pitch: an
organ with a 16′ or 4′ stop, a synth with a sub-oscillator, a mallet's strongest mode. Scored
against every label, any tracker looks poor; scored against the labels that pass the **label
audit** (*Gates*), the analysis is measured rather than the labels. The audit passes 1761 of the
2148 notes (82.0 %); 114 of the rest had no stable spectrum to audit; the most excluded instruments
are flute_synthetic_000 (107 of 125, a strong sub-octave), mallet_acoustic_062 (89),
brass_acoustic_046 (41), organ_electronic_001 (37, the label an octave above the sounding
fundamental) and
organ_electronic_113 (25, the label's odd partials absent: it sounds an octave up).

| Labels | Result | Confident | Correct note | \|cents\| median | p90 | ≤ 5 cents |
|---|---|---|---|---|---|---|
| every label | plain f0 | all | 84.3 % (−12: 175, +12: 42 of the misses) | 2.68 | 15.40 | 65.1 % |
| every label | Agate (octave check, fine tune) | all | 83.0 % (−12: 220, +12: 34) | 1.94 | 11.12 | 72.9 % |
| every label | Agate | 93.3 % | 86.3 % | 1.85 | 9.58 | 75.0 % |
| every label | MPM | all | 83.9 % | 2.60 | 14.71 | 65.9 % |
| audited | plain f0 | 98.5 % | 96.9 % | 2.32 | 11.15 | 69.2 % |
| audited | MPM | 98.5 % | 96.4 % | 2.32 | 11.15 | 70.0 % |
| audited | **Agate** | **98.5 %** | **98.85 %** (1714 / 1734) | 1.85 | 9.53 | 75.0 % |
| audited | Agate, stricter confidence (0.30 s, d′ ≤ 0.10) | 86.5 % | 99.80 % | 1.66 | 8.83 | 77.6 % |

Per source (audited, confident, Agate): acoustic 97.7 % of 726, electronic 100 % of 617, synthetic
99.2 % of 391; cents median 2.79 / 1.52 / 0.96. The remaining 20 errors: string_acoustic_014 11
(dark, reverberant low strings: 5 a semitone flat, 4 three octaves and 2 two octaves low),
mallet_acoustic_056 3, vocal_synthetic_003 3, mallet_acoustic_062 2, keyboard_acoustic_004 1.

Against every label the octave check trades: it fixes octave errors the audit confirms and moves
notes whose label is an octave off the sound further from the label (−12 misses rise from 175 to
220: mallet_acoustic_062 from 10 to 72, a mallet with a partial an octave below its key (the audit
excludes 89 of its notes); flute_synthetic_000 from 92 to 99, whose sub-octave stands 5–8 dB under
its strongest partial). For a sampler the sounding pitch is the right root; the audit makes that
the scored quantity. The
audit and the octave check use the same partial measure, so the audit alone would flatter the
check: hence the plain-f0 row (96.9 % on the same labels) and the raw rows stay in the gate's
report.

NSynth's 16 kHz rate and its synthetic patches' tuning make its cents a check of consistency, not
of accuracy: the fine-tune gate is on synthetic tones (*Gates*).

## Velocity layers

| Step | Specification |
|---|---|
| K-weighting | high shelf f0 = 1681.974 Hz, gain 3.99984 dB, Q 0.70718; high-pass f0 = 38.1355 Hz, Q 0.50033; bilinear transform at the file's rate (the analogue prototype commonly derived from the Recommendation's 48 kHz coefficients; *Sources*) |
| Blocks | 400 ms, step 100 ms (integrated) or 50 ms (attack); block power = Σ channels of the mean square; `L = −0.691 + 10·log10(power)` |
| Integrated | absolute gate −70 LUFS, then relative gate −10 LU below the mean of the blocks that passed; the mean power of the blocks passing both. A file shorter than 400 ms is one block over its whole length |
| Attack-weighted (the sort key) | 50 ms steps; from the first block within 20 dB of the loudest; weights `exp(−t/0.5 s)`; blocks below −70 LUFS get weight 0; `−0.691 + 10·log10(Σ w·p / Σ w)` |

**Order** (user-set, like the root key; default *header → name → loudness*):

1. Header `inst` `LowVelocity`/`HighVelocity` present on every file of the stack and not all the
   full 1…127: ranges taken as they are.
2. Dynamic marks in the names (*File names*), when every file of the stack has one and they are
   distinct.
3. Attack-weighted loudness, ascending.
4. If the stack's attack loudness ranges less than 2 LU from quietest to loudest (a normalised
   library), the spectral centroid of the first 0.5 s after the onset, ascending, and the stack is
   flagged *order uncertain*. **Measured**: NSynth tune stacks range a median 1.5 LU, 59.5 % of
   them under 2 LU; the smallest VSCO pair is 2.94 LU apart.

Ranges: *even* (default): layer i of n gets `velHi = round(127·i/n)`, `velLo` = the previous
`velHi + 1`. *Loudness-proportional*: each layer's centre velocity `v_i = 127·10^((A_i − A_max)/40)`
(the 40·log10 velocity-to-level curve, **inference**: the common square-law velocity curve), the
boundaries at the midpoints between centres, the lowest layer from 1, the loudest to 127.

**Measured** (tune halves):

| Material | Measure | Order correct |
|---|---|---|
| VSCO, 47 (instrument, key) pairs of the lowest and highest layer, 8 instruments | attack-weighted, τ 0.5 s | **47 / 47**; span median 14.67 LU, p10 5.95 |
| | integrated | 47 / 47; span median 12.27, p10 5.59 |
| | attack, τ 0.2 s | 47 / 47; span median 14.54, p10 5.34 |
| | peak | 47 / 47; span median 11.09, p10 3.97 |
| | spectral centroid, first 0.5 s | 36 / 47 |
| NSynth, 158 stacks of ≥ 3 velocities | attack-weighted | exact 30 / 158 (19 %); adjacent pairs 43 % (chance: peak-normalised notes) |
| | spectral centroid | exact 100 / 158 (63 %); adjacent pairs 78 % |

The attack window gives the widest margin, which is why it sorts. The centroid is a fallback only:
it is right two times in three on normalised notes and wrong on a quarter of the natural pairs.

## Auto-loop

**Agate's design**, from the prototype. Runs on the stable part of the pitch job (start `a`, end
`b`, in frames; `P = fs/f0` the period, `P = 0.01·fs` when unpitched).

| Step | Specification |
|---|---|
| Window | half-width `h = max(2P, 10 ms)` |
| End points | 24 points `e` evenly from `b − 0.3·(b − a)` to `b − h − 1` |
| Start range | from `a + 0.1·(b − a) + h` to `e − max(0.1 s, 8P)` (the minimum loop length) |
| Match | normalised cross-correlation of `y[e−h, e+h)` against `y[s−h, s+h)` for every `s` in the range (FFT, running window energy), on the mono mix. A window whose energy is below −60 dB of the stable part's mean is not a candidate, and NCC is clamped to [−1, 1] (**measured**: the prototype, without either guard, reported 3.7 on one NSynth note, which no true correlation can; the guards are **Agate's design**) |
| Peaks | local maxima of the NCC at least 0.8·P apart; the 4 highest per end point |
| Rank | seam error `ε = 1 − NCC`; candidates sort into octave buckets `ceil(log2(ε/ε_best))`, and within a bucket the **longer** loop first: a loop twice as long that is almost as good wins |
| Dedupe | a candidate within one period of an earlier one at both ends is dropped |
| Refine | `s` within ±2 samples: the smallest `\|y[s] − y[e]\| + \|(y[s] − y[s−1]) − (y[e] − y[e−1])\|` |
| Crossfade length (the *corr* rule) | `X = min(0.25·(e − s), s − a, max(10 ms, 4P)·(1 + 50·(1 − NCC)))` |
| Crossfade gains | Fink, Holters, Zölzer eq. 17: `w(α) = α/√(1 − 2(1 − r)α(1 − α))`, `wᵢ(α) = (1 − α)/√(…)`, `α = (n + 0.5)/X`; `r` the correlation coefficient (eq. 18, means removed) between the last `X` frames before `e` and the last `X` frames before `s`, clamped to [−0.5, 1] so the gains stay ≤ 1. The end of the loop fades into the material before its start (a pre-loop crossfade) |
| Output | `loopStart = s`, `loopEnd = e`, `loopCrossfade = X`, `loopCrossfadeShape` = *correlated* with `r` stored; `loopOn` |

**Next candidate:** the job keeps the first 8 ranked candidates; the *Auto-loop* button applied
again on the same zone takes the next one, wrapping after the last; any manual edit of the loop
resets the index. The Wave view draws all 8 as faint seams (`PLAN.md`, *Wave*).

**The seam metrics** (Gate 9): render the loop three times with its crossfade baked in, mono:

- *step*: the energy of the second difference in 1 ms windows; the worst window centred on either
  seam, divided by the 99th percentile of the windows inside the second pass (5 ms away from the
  seams);
- *jump*: the log-spectral distance between the ≈ 23 ms Hann frames (2^round(log2(0.023·fs))
  samples) ending and starting at each seam (levels floored at −80 dB re the louder frame's peak),
  the worse of the two seams, divided by the 95th percentile of the same distance at quarter-frame
  steps inside the second pass.

A loop **passes** when both ratios are ≤ 1: its seam is no rougher than the loop's own body.

**Measured** (tune halves; rank 0 is what a drop applies):

| Material | Crossfade rule | Rank 0 passes | A pass among the first 3 | Rank-0 step ≤ 1 / jump ≤ 1 |
|---|---|---|---|---|
| VSCO sustained, 88 notes | none | 55.7 % | | 81.8 % / 65.9 % |
| | `max(10 ms, 4P)` | 76.1 % | 93.2 % | 98.9 % / 77.3 % |
| | **corr** (above) | **85.2 %** | **94.3 %** | 98.9 % / 86.4 % |
| NSynth `loop` role, every 4th note: 458, 437 with candidates | none | 43.5 % | | 65.7 % / 63.4 % |
| | `max(10 ms, 4P)` | 60.6 % | 75.3 % | 91.1 % / 62.9 % |
| | **corr** | **64.1 %** | **82.4 %** | 91.3 % / 67.3 % |

Rank-0 NCC median 0.9975 (VSCO), 0.9967 (NSynth); rank-0 loop length median 0.49 s (VSCO), 0.20 s
(NSynth); corr crossfade median 1067 samples (24 ms at 44.1 kHz). Per VSCO instrument, rank 0 under
*corr*: Bassoon 8/12, Horn 10/11, Oboe 10/12, Piccolo 5/5, solo Violin 8/12, Trumpet 11/12, Viola
ensemble 11/12, Violin ensemble 12/12. With the jump bound loosened to 1.15, rank 0 passes 97.7 %
of VSCO: the misses are near misses of the spectral bound.

NSynth's notes are short, often evolving or decaying synth patches; a loop over a decaying stable
part joins a louder start to a quieter end, which the jump metric rightly fails. A level ramp across
the loop is not in v1; the gate is set on sustained material (*Gates*).

## Crop and fades

**Agate's design** (not prototyped):

| Step | Specification |
|---|---|
| Envelope | maximum absolute sample over all channels in 1 ms blocks |
| Threshold | relative to the file's peak, default −60 dB (setting −90…−30 dB) |
| Start | the first block above the threshold, moved back by a 5 ms pre-roll, then to the nearest zero crossing of the mono mix at or before it within 1 ms |
| End | the last block above the threshold plus 1 ms, then to the nearest zero crossing at or after it within 1 ms; never before `start + 10 ms` |
| Fades | `fadeIn = fadeOut = round(0.001·fs)` frames, raised cosine (the player's shape, `../engine/NOTES.md`) |
| Writes | zone `start`, `end`, `fadeIn`, `fadeOut`; a header loop outside the new range is dropped with a note |

*Crop to new file* writes `start…end` with the fades applied as a new WAV beside the instrument
(same rate and channels, 24-bit integer for integer sources and 32-bit float for float sources,
`smpl` root and loop shifted by `−start`), and points the zone at it with `start = 0`.

Gate: "no clicks at the new ends" is measured with the loop's *step* metric at the two new ends:
the second-difference energy in the 1 ms window at each end (the fade included, silence outside)
against the 99th percentile of the cropped body; ≤ 1 passes.

## Slicing

### Onset detection function (SuperFlux, **source** for every constant except where marked)

| Step | Specification |
|---|---|
| Frames | 200 fps (hop `fs/200`, fractional hops rounded down per frame start); frame length `N = 2^round(log2(2048·fs/44100))` (2048 at 44.1/48 kHz, 1024 at 16 kHz, 4096 at 88.2/96 kHz: **Agate's** rate scaling); Hann window of N; frames centred on `i·hop` (the signal padded by N/2 in front) |
| Filterbank | triangular filters on quarter-tone centres `440·2^(j/24)` within 27.5…min(16000, fs/2) Hz, each centre rounded to an FFT bin, duplicate bins merged, each filter rising from the previous centre's bin to its own and falling to the next; peak 1, not area-normalised (**measured**: 138 filters at 44.1 kHz with N = 2048, as the paper; 135 at 48 kHz, 124 at 16 kHz with N = 1024) |
| Log | `log10(X·F + 1)` on magnitudes |
| Lag | `μ = max(1, floor((N/2 − min{n : w(n) > 0.5})/hop + 0.5))` (= 2 at 44.1 kHz, 200 fps; **measured** 2 on every E-GMD file) |
| ODF | `SF*(n) = Σ_m max(0, X(n, m) − max(X(n − μ, m − 1), X(n − μ, m), X(n − μ, m + 1)))` |

### Peak picking

`SF*(n)` is an onset when (§2.3): it is the maximum over `n − 30 ms … n + 30 ms`; it is at least
the mean over `n − 100 ms … n + 70 ms` plus `δ`; and it is more than 30 ms after the previous onset.
Window lengths in frames are `round(t·200)`. Agate slices offline, so the post windows stay (the
paper's online mode sets them to 0).

**Sensitivity** (a 0…100 % control, default 50 %): `δ = 0.4 · 2^((50 − s)/12.5)`, so 50 % → 0.4
(the tuned value), 100 % → 0.025, 0 % → 6.4 (**Agate's design**: a doubling of δ per 12.5 % covers
the measured sweep in both directions).

**Slice start:** the onset frame time, moved back to the minimum of the 1 ms RMS envelope within the
preceding 20 ms, then to the nearest zero crossing at or before it within 1 ms (**Agate's design**,
not measured: matched detections run up to +9.0 ms late at the upper quartile and +25 ms at p95,
see below).

### Measured

E-GMD tune half, 41 renders (44 less the three late ones), 17.4 minutes, 5767 reference onsets
(MIDI note-ons within 30 ms combined, as the paper's evaluation; the last 50 ms of a file left out):

| δ | F at ±50 ms | P | R | F at ±25 ms | per-file F min / p10 / median |
|---|---|---|---|---|---|
| 0.10 | 0.893 | 0.876 | 0.910 | 0.869 | 0.625 / 0.816 / 0.890 |
| 0.20 | 0.913 | 0.931 | 0.896 | 0.890 | 0.727 / 0.848 / 0.926 |
| 0.30 | 0.923 | 0.965 | 0.885 | 0.900 | 0.842 / 0.873 / 0.932 |
| **0.40** | **0.925** | 0.983 | 0.874 | 0.904 | 0.840 / 0.887 / 0.946 |
| 0.50 | 0.924 | 0.990 | 0.866 | 0.904 | 0.830 / 0.887 / 0.946 |
| 1.00 | 0.908 | 0.997 | 0.834 | 0.888 | 0.798 / 0.837 / 0.935 |
| 2.00 | 0.864 | 0.997 | 0.763 | 0.849 | 0.665 / 0.779 / 0.886 |
| 4.00 | 0.782 | 0.998 | 0.643 | 0.770 | 0.435 / 0.677 / 0.828 |

Pooled counts (TP, FP, FN over all files). The misses are quiet hits: recall at δ 0.4 by the
loudest velocity in a reference onset is 0.662 for 0–31 (715 onsets), 0.928 for 32–63, 0.989 for
64–95, 1.000 for 96–127. Timing, detected − reference over matched onsets: median −1.25 ms,
quartiles −5.7 / +9.0 ms, p5 −15.9, p95 +25.0 ms. With the late renders in, F at δ 0.5 drops to
0.863: label checks matter more than the constant.

On the three committed excerpts (6 s each) at δ 0.4: F 0.805, 0.963, 0.875 (the first is the
*Unplugged* kit, many ghost notes); these numbers pin M2's implementation against the prototype in
CI, not the gate.

### Beat and equal divisions

- **Equal:** n slices (2…128) of equal length between the zone's start and end; each boundary
  snapped to the nearest onset candidate within ±30 ms when one exists (*Snap* on by default).
- **Beat:** a grid of 1/4, 1/8, 1/16 or 1/32 notes at the file's tempo, anchored at the first onset
  (or the start when there is none), snapped as above. Tempo, in the user-set order *header →
  name → length*: the `acid` chunk's tempo; a name token `\d{2,3}(\.\d+)?\s?bpm` (case-insensitive,
  60…200); the tempo in 70…180 BPM, closest to 120, at which the file's length is a whole number of
  4/4 bars within 1 %; else the host tempo. The inspector shows which.
- **Manual markers:** added, moved and removed in the Wave view; a manual marker is never moved by
  a re-run.

## Zone per note

1. Onsets as *Slicing*, sensitivity default 40 % (fewer splits inside a note: **Agate's design**),
   plus a split wherever the pitch track's 50 ms median changes by more than 80 cents and stays for
   at least 80 ms (legato lines have soft onsets that the flux misses: **inference**, not measured).
2. Each segment from its slice start to the next slice start minus 1 ms, crop applied at the end.
3. The pitch job on each segment; unconfident segments are kept as unpitched zones at the drop key.
4. Segments with the same root become velocity layers by attack loudness (*Velocity layers*);
   segments within 1 LU of each other on one root become round-robin members instead.
5. Key ranges as Chromatic.

Gate (`PLAN.md`: "as root key and slicing"): measured on sequences built from holdout notes
(*Gates*), since no labelled multi-note recording with an open licence was found in M0.

## Normalise

Per zone, `levelDb = clamp(T − I, −96, +24)`, `T` the target (default −12 LUFS integrated, a
setting −36…0), `I` the integrated loudness of the zone's `start…end` (*Velocity layers*, the
integrated measure). For a velocity stack (one key range, several layers) Optimized applies **one**
gain, set by the loudest layer, so the layers keep their balance (**Agate's design**; per-zone
normalising of a stack would erase what the layers are). *Normalise* from the Map menu does per
zone unless *keep stack balance* is ticked.

Because the gate is relative and gain is linear, the result equals the target up to the absolute
gate's change of membership (**inference**); Gate 9 checks the meter itself (*Gates*).

## Threading, jobs and the cache

### Jobs

**Agate's design.**

```cpp
namespace agate::analysis
{
enum JobKind : uint32 { pitch = 1, loudness = 2, onsets = 4, loop = 8, crop = 16 };

struct JobRequest
{
    SampleRef sample;          // path, fingerprint (../../formats/NOTES.md)
    uint32 kinds;
    Options options;           // root order, middle C, sensitivity, crop threshold, target
    int64 start = 0, end = -1; // a region (Zone per note, slices); -1 = the file's end
};

struct JobResult;              // every kind's fields, plus status: done, cancelled, failed (why)

class Service                  // one per process, shared by plugin instances, message-thread API
{
public:
    JobId submit (JobRequest, std::function<void (const JobResult&)> onDone);
    void cancel (JobId);
    float progress (JobId) const;   // 0…1
};
}
```

- **Threads:** a pool of `clamp(hardware_concurrency − 2, 1, 4)` threads at background priority,
  separate from the stream loaders, which always win (`../stream/NOTES.md`). One job per thread at a
  time, so results do not depend on the thread count.
- **Order:** jobs run in submission order, except that the browser's selected file jumps the queue
  and a drop's files run before any browser prefetch.
- **Reading:** the job decodes through the same readers as the loader into its own float buffer
  (mono mix plus what loudness and crop need); files longer than 30 minutes are refused with a
  reason (a 30-minute stereo file at 48 kHz is 0.7 GB of float; **inference**).
- **Cancel:** an atomic flag, checked between stages and every 64 frames inside the pitch, onset and
  loop loops, so a cancel lands within about 50 ms (a target for M2 to measure). A cancelled job
  posts `cancelled` and writes nothing. Closing an instrument cancels its jobs; removing a zone
  cancels the jobs that would write it.
- **Progress:** an atomic float per job, the stages weighted by their measured share of cost (M2).
  The Map shows a drop's progress as a bar in the header row; a zone pending analysis is drawn
  hatched.
- **Results into a zone edit:** `onDone` runs on the message thread (posted with
  `MessageManager::callAsync`). A drop's results are applied together, as **one** undo transaction
  (*Analyse 12 files*). Each zone keeps an edit counter per field group (root and tune, loop,
  start/end/fades, level, ranges); a request records the counters at submission, and a group the
  user edited since is left as the user set it. Applying a result builds the next engine snapshot
  like any edit (`../engine/NOTES.md`, *Snapshots*).
- **Determinism:** the same file, options and analysis version give bit-identical results on every
  platform the CI runs (no threading inside a job; FFTs from the one library the plugin uses).

### The cache

Results that do not depend on the options are cached on disk, keyed by the sample's fingerprint
(`../../formats/NOTES.md`, *Fingerprint*: size plus XXH64 over the first and last 64 KiB) and the
region:

| Stored | Lets the UI change instantly |
|---|---|
| pitch: f0 (tracker, octave factor, fine), stable part, confidence figures, MPM f0, the name-independent part of the root decision | root order and Middle C (the name and header are re-read: cheap) |
| loudness: integrated, attack-weighted, peak, centroid | layer order and ranges, normalise target |
| onsets: every ODF peak passing the maximum and spacing conditions, as (frame, height above the moving mean) | sensitivity: an onset is a stored peak with height ≥ δ |
| loop: the first 8 candidates (s, e, NCC, r, X) | *next candidate* |
| crop: the 1 ms envelope's level per 10 ms block (int8 dB re peak) | crop threshold |

- **Where:** `userApplicationDataDirectory/Myzel Audio/Agate/AnalysisCache/` (shared by every
  instance and format), one file per entry, `<first 2 hex>/<xxh64>-<size>-<region>.agac`.
- **Format:** little-endian; magic `AGAC`, format version (uint16), analysis version (uint16), then
  tagged sections (`uint32 tag, uint32 length, payload`); unknown tags skipped. A file whose
  analysis version differs from the build's is ignored and overwritten: the version is bumped
  whenever a constant in this file changes.
- **Writes:** to a temporary name then renamed, so concurrent instances never read half a file; a
  file that fails to parse is deleted.
- **Size:** capped at 256 MB, oldest-used first (file modification time, touched on read); trimmed
  at start-up and after every 100 writes, on the pool's thread.
- The browser's info line reads the cache first; a miss queues the pitch job for the selected file
  only, never for a whole folder.

## Gates

Gate 9 (`PLAN.md`, *Gates*) runs every check below on the **holdout half** through `AgateMeasure
analysis`, prints the table and exits non-zero on a failure. The tune-half numbers are this file's
prototype figures. The C++ must reproduce the prototype on the committed excerpts first (the CI
test, *Tests*).

| Check | Signal (holdout) | Method | Pass | Tune half (prototype) |
|---|---|---|---|---|
| Root key, VSCO | VSCO 2 CE (10 instruments, 101 samples; none transposing), every label | Agate's root (analysis only, names hidden) against the label | correct note on ≥ 98 % of confident results, confident on ≥ 90 % | 94 / 94 confident (95 / 95 all), confident 98.9 % |
| Root key, NSynth pitch class | NSynth notes 21…108, every label, per source (acoustic, electronic, synthetic) | the root's pitch class against the label's | ≥ 98 % of confident results in each source, confident on ≥ 85 % in each | acoustic 98.3 %, electronic 100 %, synthetic 99.2 %; confident 87.1, 97.8, 98.6 % |
| Root key, NSynth exact note | NSynth notes 21…108, every label, per source | the root against the label | ≥ 85 % (acoustic), ≥ 88 % (electronic), ≥ 76 % (synthetic) of confident results: floors 2 points under the tune half, so a regression shows; the instruments whose labels are not the sounding octave are listed, never dropped | 87.4 %, 90.6 %, 78.6 % |
| Root key, NSynth by ear | the NSynth instruments of the **exclusion list** (below) | listening, M2 | the list is committed with a reason per instrument; the exact-note gate then also runs on the notes outside it at ≥ 98 % | the audit's diagnostic: 98.85 % on 1734 audited confident notes |
| Fine tune | synthetic tones as *Measured* (seeded, 22 per kind, harmonic, vibrato, noise, weak fundamental) at 44.1 and 48 kHz | \|cents\| against the exact f0 | max ≤ 5 cents | max 1.56 |
| Fine tune, real notes | VSCO holdout | \|cents\| against the SFZ `tune` | reported (median, p90), no bound | median 0.43, p90 4.25 |
| File names | VSCO holdout names with a note-name token (the organ and the second upright number by index), drop = instrument folder | resolved name root against the SFZ root | ≥ 98 % | 95 / 95 (transposing instruments out) |
| Layer order | VSCO holdout: every (instrument, key) with a low and a high layer | attack-weighted loudness sorts the pair | every pair | 47 / 47 |
| Slicing | E-GMD holdout renders after the **lag audit** (below) | F-measure, ±50 ms, references within 30 ms combined, δ 0.4, pooled | ≥ 0.90 | 0.925 |
| Auto-loop | VSCO holdout sustained instruments | rank 0 under the corr rule; seam metrics | rank 0 passes ≥ 80 %, a pass among the first 3 ≥ 90 % | 85.2 %, 94.3 % |
| Auto-loop, NSynth | NSynth holdout `loop` role | as above | reported | 64.1 %, 82.4 % |
| Crop | VSCO and NSynth holdout | step metric at both new ends | every file | not prototyped |
| Zone per note | sequences of 8 holdout notes (VSCO, NSynth) joined end to end with 0–50 ms gaps, 20 sequences per set | slice F at ±50 ms against the joins, and root per slice | F ≥ 0.9, root as the root gate | not prototyped |
| Normalise | 20 holdout files of each set, and the EBU Tech 3341 signals if their licence allows | Agate's integrated loudness against an independent BS.1770 implementation (libebur128, MIT: record only) | within 0.1 LU; after normalising, within 0.1 LU of the target | the −20 dBFS sine read −23.01 LUFS |

**Label audit (pitch), a diagnostic only.** A label is the sounding pitch when, in the stable
part's spectrum, the label's odd partials (1, 3, 5) include one that counts (prominence ≥ 10 dB)
within −25 dB of the strongest of the label's first six partials, and no odd partial of half the
label (1, 3, 5 × f/2) counts within −25 dB of it. The audit uses the same partial measure as the
octave check, so it would flatter the analysis if it chose the gated notes: on the NSynth tune half
it removes 387 of 2148 notes, among them 339 of the analysis's disagreements and 197 acoustic notes
(M0 review). It is therefore **not** a gate subset (decided in the M0 integration). The gates use
every label (pitch class per source, exact-note floors per source); the audit's exclusions per
instrument are printed beside them.

**Exclusion list (pitch), by ear.** On the tune half, four instruments carry most of the octave
disagreements with their labels (analysis minus label, **measured**): `flute_synthetic_000` (−12 on
99 of 125 notes), `mallet_acoustic_062` (−12 on 72 of 108), `organ_electronic_001` (−12 on 37 of
72), `organ_electronic_113` (+12 on 25 of 68). Whether these instruments sound an octave off their
labels or the analysis is wrong is decided by listening in M2 (each against a reference tone at the
labelled pitch, three notes per instrument), not by the tracker; the list is committed with that
reason per instrument, and only then does the exact-note gate run on the notes outside it.

**Lag audit (onsets).** For each render, the lag in −100…+100 ms (5 ms steps) that maximises the
matches at ±25 ms; a render whose best lag exceeds 20 ms is a label error, listed and left out. On
the tune half this found exactly the three renders above.

## Tests

The M2 CI test (`AgateTests "[analysis]"`) runs on the committed excerpts and pins the C++ against
the prototype (**measured**, tune-half excerpts):

| Excerpt | Expected (prototype) |
|---|---|
| `nsynth-keyboard_acoustic_004-026-100` | root 26, +3.8 cents, confident |
| `nsynth-guitar_acoustic_015-024-100` | root 24, d′ 0.308: **not confident** |
| `nsynth-brass_acoustic_006-034-100` | root 34, −0.2 cents |
| `nsynth-reed_acoustic_018-085-100` | root 85, −1.0 cents |
| `nsynth-organ_electronic_028-041-100` | root 41, +3.7 cents |
| `nsynth-bass_synthetic_068-036-100` | root 36, +3.4 cents |
| `nsynth-guitar_acoustic_010-024-{025,075,127}` | root 24; attack loudness −18.02, −19.03, −18.94 LUFS (range 1.01 LU < 2: the normalised-library case); centroid 111.8, 168.5, 514.5 Hz, so the fallback orders 025 < 075 < 127, flagged *order uncertain* |
| `vsco-PSBassoon_A#1_v2_1` | root 46, +0.5 cents (name C3 = 60); loop rank 0 passes (step 0.22, jump 0.81) |
| `vsco-LLVln_ArcoVib_G4_f` | root 67, +4.0 cents (name C4 = 60); loop passes (0.41, 0.81) |
| `vsco-Sum_SHTrumpet_sus_C3_v3_rr1`, `…_v1_rr1` | root 60, −1.7 / −1.9 cents; attack loudness −22.33 / −37.25 LUFS, so `v3` above `v1`; loop passes (0.08, 0.91) |
| `vsco-ViolaEns_susvib_B2_v2_1` | root 59, −0.2 cents; loop passes (0.44, 0.95) |
| `vsco-UR1_C3_f_RR2` | root 48, +4.5 cents (name C4 = 60) |
| `egmd-1_funk-groove1_…`, `egmd-11_rock_…`, `egmd-117_rock_…` | F at δ 0.4: 0.805, 0.963, 0.875 |

Tolerances: root exact; cents ±0.5; loudness ±0.05 LU; centroid ±1 %; F ±0.02; loop metrics on
the same side of 1.
The values were computed from the FLAC excerpts (decoded to 64-bit float).

## Not verified

- The pYIN paper (not read): whether its prior, its HMM and its voicing model match the constants
  here. They are Agate's, set on data, either way.
- BS.1770's coefficient table and EBU Tech 3341's signals (not opened).
- The meaning of `inst` `Detune` and `smpl` loop-end inclusivity against the chunk specifications.
- Slice-start backtracking, crop, zone per note and normalise were not prototyped; their constants
  are design values for M2 to measure.
- The holdout halves were counted, not analysed.

## Proposed changes to PLAN.md

1. *Analysis*, Velocity layers: "NSynth (CC BY 4.0, pitch and velocity labels) for root key and
   layering" → NSynth for root key and loops only; layer order is gated on VSCO 2 CE's low and
   high layers (natural levels). Reason: NSynth notes are peak-normalised (measured).
2. *Analysis*, Root key gate: applied in the M0 integration in a changed form: VSCO correct note
   ≥ 98 % of confident results on every label; NSynth pitch class ≥ 98 % per source on every label;
   NSynth exact-note floors per source; an exclusion list decided by ear in M2, not by the
   tracker's own partial measure; fine tune within 5 cents on synthetic tones. Reason: real
   recordings' labels are not cents-exact (VSCO's solo violin reads 4 cents off), NSynth labels the
   key, not the sounding octave, for some patches, and an audit built from the tracker's own
   measure cannot choose the notes the tracker is scored on.
3. *Analysis*, Slicing: the onset set is E-GMD 1.0.0 (CC BY 4.0), chosen in M0; the gate runs after
   a lag audit (three tune renders are 50 ms late).
4. *Analysis*, Auto-loop gate: "rank 0 passes on ≥ 80 % of sustained notes, a passing candidate
   among the first three on ≥ 90 %" with the seam metrics defined here.
5. *References*: Fink, Holters & Zölzer's title is *Signal-matched power-complementary cross-fading
   and dry-wet mixing* (DAFx-16); add VSCO 2 CE (CC0) and E-GMD to the labelled material; the pYIN
   paper is unread (fetch failed), its constants are Agate's.
6. *Formats*/*Browser*: the analysis cache is keyed by the formats fingerprint (head and tail, as
   `formats/NOTES.md` already proposes) plus an analysis version.
7. *Analysis*, Normalise: Optimized keeps a velocity stack's balance (one gain per stack).

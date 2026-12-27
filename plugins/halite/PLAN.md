# Halite: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `REFERENCES.md`
(sources), `HISTORY.md` (full status entries). Each section moved there keeps a stub
heading here.

> Plugin: **Halite** (`Hlte`) · Vendor: **Myzel Audio** · First plugin of the **third lane**
> (the tools), beside the family ([Umber](../umber), [Cerulean](../cerulean),
> [Mulberry](../mulberry), [Viridian](../viridian), [Ochre](../ochre)) and the second lane
> ([Inkcap](../inkcap))

An open-source de-esser that finds **esses, not treble**. It compares each sibilant with the
voice around it, so a whisper and a belt get the same treatment. It removes only the part of the
ess that sticks out, so the voice keeps its air and never lisps. Its interface is a precise
software display, not a hardware panel.

The capability target is the *category* of modern software de-essers: FabFilter Pro-DS
(detection modes, split/wide band, look-ahead, a clear display), Waves Sibilance (level-free
operation), Sleepy-Time DSP Lisp (level-independent detection), and soothe-style spectral
reduction. The DSP, names, look and presets are our own. We don't use these products' names in
the product, presets or marketing; they appear here only as references.

**What's missing in the scene, and what Halite brings:**

- **The established open de-essers ride a fixed threshold.** LSP, Calf (end-of-life), TAP, mda
  and Airwindows all detect with a filtered band level against an absolute threshold, none is
  spectral, and x42 has no de-esser (survey, M0, `src/dsp/detector/NOTES.md`). Two new AGPL
  projects (Nebula, Axell Velvet) describe relative or level-independent detection, so release
  text never says "none". Halite measures each ess against the voice around it, checks that it
  is noise-like, offers a spectral shape, and ships VST3, CLAP, LV2 and Standalone (AGPLv3).
- **Threshold de-essers need riding.** A threshold in dBFS catches every ess in the chorus and
  none in the verse. Halite's default threshold is **relative**: how much louder the ess is than
  the vowel around it (*Detection*).
- **Treble detectors catch the wrong things.** A sung "ee" with bright harmonics, the breath
  on a close mic and guitar bleed all trip a band-energy detector. Halite also asks whether the
  sound is **noise-like** (the noise cue, chosen in M1 on the corpus): esses are noise, bright
  vowels are harmonic.
- **Reduction dulls the voice.** Split-band and wideband reduction pull down the whole band for
  the length of the ess. Halite's **Spectral** shape reduces only the bins above the voice's own
  top-end spectrum, so the ess keeps its shape at a lower level.
- **You can see what it did.** Every ess it caught is marked on the display with its
  reduction, and **Learn** sets the threshold from the passage you just played.
- **Harshness is the other half of the job.** A second, optional **Harsh** band (a dynamic band
  around 2–5 kHz) tames the edge of a voice that pushes in its upper mids, measured against the
  same voice, so the de-esser and the harshness fix live in one place and never fight.

## The third lane: tools

| | Family (Umber … Ochre) | Second lane (Inkcap …) | Third lane (Halite …) |
|---|---|---|---|
| Promise | the real thing, modelled | character, quickly | does exactly one job, transparently |
| DSP | validated against hardware, physics, SPICE | voiced by ear | **measured against the task**: detection accuracy on labelled material, null tests, reduction accuracy. No colour |
| Controls | many knobs on a relabelled panel | few controls, a display that explains | few main controls, everything else one click away; direct manipulation in the display |
| Look | engraved panel + studio view | appliance with a glass display | **software**: a flat display that is the whole window, freely resizable |
| When idle | adds the circuit's colour | clean at Damage 0 | **bit-identical to the latency-aligned input** |

Shared with the other lanes: `common/plugin/` (presets, A/B, undo, session), `common/dsp/`
blocks, the build, CI, packaging and every engineering gate.

**The lane's two rules** (2026-11-13, for Halite and every plugin after it):

- **Names are minerals, never colours or pigments.** Myzel is the mycelium; the colour family
  is named after the pigments of the earth it grows in, the second lane after what fruits above
  it, and the tools lane after the rock beneath: hard, exact, crystalline. A name is a real
  mineral species or rock, short, easy to say in English and German, and not a colour word or
  an earth pigment (excluded: ochre, umber, sienna, cinnabar, malachite, azurite, lapis, jet,
  onyx, slate, amber, jade). Checked for trademarks and audio name clashes before its plugin
  code freezes.
- **One style: the workbench** (*UI*), one view. Flat vector drawing, no skeuomorphism, a
  navy canvas in a dark and a light theme (*UI restyle: Navy*, N2), the display as the main surface, a slim control bar, one palette for the whole lane
  (Halite's amber and Harsh, moved to the kit; *Settled* 172), free resizing. The kit starts in Halite's `src/ui/` and moves to
  `common/` when the second tool needs it.

**Halite:** rock salt. Sibilance is a voice's salt: a little makes it, too much ruins it.
Halite crystals are perfect cubes: the lane's clean geometry in one image.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings |
| Framework | **JUCE 9** (9.0.5), C++20, CMake + CPM, Catch2, from the repository root (`plugins/halite`, `myzel_add_plugin()`) |
| Platforms | **Linux first.** Windows/macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone. AU later with macOS |
| DSP approach | **Task-measured.** A detector built from published cues (band level relative to the voice, a noise-likeness cue), gated on recall and precision against phoneme-aligned public speech corpora (*Gates*). Reduction paths that are exact identities when idle |
| Sample rate | Host rate. No oversampling: gain reduction is smooth and band-limited by construction |
| Latency | Two settings, constant within each and reported: **Normal** (default, one STFT frame, ≈ 10.7 ms at 48 kHz; look-ahead and every shape) and **Live** (0 samples; Split and Wide, no look-ahead) (*Latency*) |
| Quality modes | **None** |
| Side chain | Optional external key input (a second stereo bus) |
| Channel layouts | Mono → mono, stereo → stereo; key mono or stereo |
| MIDI | None |
| Mix | **None** in v1 (a de-esser's Range is its mix) |
| UI | **One view**: the workbench display (*UI*) |

## Controls

The control bar shows the selected band's controls (Ess or Harsh) and the shared ones; More
opens the Advanced row (*UI*).

| Control | Behaviour |
|---|---|
| **Threshold** | Relative: −36 … +24 dB of sibilance over the voice, default −17.0 (M3: what Learn sets over the whole tune split of the corpus, where a typical /s/ or /z/ reads −13.6 dB; Settled 57). Absolute: −60 … 0 dBFS, default −16 (M3: derived from an assumption, not the corpus: what Learn sets on soloed synthetic hi-hats and ride that `HaliteMeasure` generates at −18 dBFS RMS; on a bus or a mixed track it would do little, and a voice's labelled esses put it near −34 dBFS; Settled 57, *Open* 3). Also the draggable line in the display |
| **Range** | 0 … 24 dB, the most an ess is reduced (default 8). An ess is pulled down to the threshold, never further than Range |
| **Detect** (Low, High) | The sibilance band, 1.5 … 20 kHz, default 4.5 … 12 kHz. Two handles on the spectrum; Low also sets where the voice's body is measured |
| **Vowel Guard** (ID `focus`) | 0–100 % (Voice only, default 50, Settled 167; M3 chose 70, Settled 53): how much the noise cue and the shape cue count (M1b), linearly (M3). 0: a pure relative band detector. In the control bar with the Ess band. Shown as Vowel Guard since issue #18 (Settled 162); the detector's notes keep the name Focus |
| **Shape** | **Split** (default; dynamic shelf or bell over the band), **Spectral** (per-bin, only what exceeds the voice's top end), **Wide** (the whole signal) (*Reduction*) |
| **Detection** | **Voice** (default; relative threshold, noise cue on) or **Allround** (absolute threshold, band level only: instruments, cymbals, buses) |
| **Listen** | Output (default); **Removed** (what Halite takes out, both bands); **Ess removed**, **Harsh removed**; **Ess trigger**, **Harsh trigger** (what each detector hears). Not stored in presets, not undoable (as Umber's Delta) |
| **Learn** (key) | Captures the next 8 s, then sets Threshold (and Harsh Threshold with Harsh on); with too few esses Threshold stays and the display says so, whether or not Harsh Threshold moved (*Learn*, Settled 60). A button, not a parameter (Settled 55) |
| **Harsh** (key) | The second band on or off (default off) (*The Harsh band*) |
| **Harsh Threshold** | Relative: −36 … +12 dB of upper-mid level over the voice's body, default −9.9 (M3: what Learn sets over the tune split; M1's −10 was the loudest tenth of its vowel frames). Absolute (Allround): −60 … 0 dBFS, default −22.4 (M3: Learn on the tune split's speech at −18 dBFS RMS). A second line in the display, in the Harsh tint (Settled 57) |
| **Harsh Range** | 0 … 12 dB (default 4) |
| **Harsh Freq**, **Width** | Centre 1.5 … 6 kHz (default 3.2), width 0.3 … 2 octaves (default 1). A second band on the spectrum |
| **Harsh Speed** | Auto (default: release follows how long the band stays over, half of it within 30 … 150 ms) or a fixed release 10 … 300 ms (default 80 ms; both measured in M3, Settled 49–50). In the control bar with the Harsh band |
| *Advanced:* **Speed** (Ess) | Auto (default: release follows the event's length, a quarter of the time over within 15 … 30 ms; M3, Settled 48) or a fixed release 5 … 200 ms (default 20 ms, Settled 49) |
| *Advanced:* **Look-ahead** | 0 … 10 ms (Normal latency only, default 5; confirmed in M3, Settled 51) |
| *Advanced:* **Stereo** | Linked (default), Unlinked, Mid, Side |
| *Advanced:* **Key** | Internal (default), External (side chain), with the key's own high-pass: **Key HPF** 20 Hz … 2 kHz, where the lowest position is Off (default Off) |
| **Output** | ±12 dB |
| **Bypass** | Latency-aligned, crossfaded |
| **Latency** (settings) | Normal / Live. Session setting, not in presets: loading a preset never changes the latency the host sees |

### Parameter IDs

Frozen from M0: `threshold`, `thresholdAbs`, `range`, `detectLow`, `detectHigh`, `shape`,
`detection`, `focus`, `speedAuto`, `release`, `lookahead`, `stereo`, `key`, `keyHpf`, `output`,
`bypass`, `listen`, `harshOn`, `harshThreshold`, `harshThresholdAbs`, `harshRange`, `harshFreq`,
`harshWidth`, `harshSpeedAuto`, `harshRelease`. Relative and absolute thresholds are separate parameters so switching Detection
never throws away the other's setting.

**Frozen with the IDs** (M0, 2026-11-13). Hosts store automation as normalised values, so a range,
mapping or choice list cannot change once a session uses it:

- every range and choice list in *Controls*, in the order given there (Shape: Split, Spectral,
  Wide; Detection: Voice, Allround; Stereo: Linked, Unlinked, Mid, Side; Key: Internal, External;
  Listen: Output, Removed, Ess removed, Harsh removed, Ess trigger, Harsh trigger);
- the mappings: Detect Low and High, Harsh Freq, Key HPF and both fixed releases are logarithmic
  (equal travel per octave or doubling); every other continuous parameter is linear in its unit
  with 0.01 steps (Harsh Width in octaves, Focus in %);
- **Key HPF**: 20 Hz … 2 kHz, logarithmic; positions the read-out rounds to 20 Hz read and act as
  Off.
- **Relative thresholds** (Settled 31, 35; frozen at the end of M1b, 2026-11-14): `threshold`
  −36 … +24 dB and `harshThreshold` −36 … +12 dB, linear with 0.01 steps (`src/dsp/detector/NOTES.md`,
  *Measured (M1)*, *M1b*).
- **Detect Low above Detect High swaps them** (M1): the band is the one the two handles mark,
  whichever is lower; a band narrower than a third of an octave widens around its centre.

Defaults are not frozen (a default only applies where nothing is stored). All were set or confirmed
in M3: the relative thresholds and Harsh Absolute are what Learn sets on the corpus, Absolute what it
sets on synthetic cymbals, an assumption (Settled 57, 62); the fixed releases 20 ms (Ess, was 40) and
80 ms (Harsh) (Settled 49).

Not parameters (state tree): `latencyMode` (session only), Learn and its histograms (a button, not
stored; Settled 55).
`latencyMode` is an int property of the state tree's root, **0 = Normal, 1 = Live**; absent or
any other value loads as Normal. Key and values are frozen.

## Detection

Per channel (or on the linked/M/S sum), at the host rate, in 32-sample hops:

1. **Band level** `B`: the Detect band (4th-order band-pass, TPT SVFs from `Filters`): power
   averaged over 4 ms, then a 0.5 ms attack and a 5 ms release (M1: ripple 0.45 dB against the
   0.5 dB gate; a 20 ms release left `B` high into the next vowel). `B` and `V` use the **same
   detector type**, RMS (power), so the dB difference does not depend on crest factors.
2. **Body level** `V`: from 120 Hz up to the lower of about 2 kHz and Detect Low / 2, so /ʃ/ and
   the skirt of /s/ do not raise their own reference; the cap is swept in M1 against the vowel
   (a body without F2/F3 makes `S` depend on the vowel). 5 ms attack, 80 ms release, and **held
   while a sibilance candidate is active** (hold ≥ 250 ms, then release): a free release lets
   `V` fall up to ≈ 11 dB through a 100 ms ess. During an ess the vowel before it stays in `V`,
   so `B − V` (dB) reads as "this ess against the vowel around it". `V` also holds while the
   body is more than 20 dB under it, for at most 1 s (M1), so breaths and room tone in pauses
   never become the reference; the rule is relative, so it does not depend on the input gain.
   `B − V` never divides by less than an absolute floor (−60 dBFS body), so before any voice a
   first breath does not read as a huge ratio. (The plan's earlier "below −60 dBFS `V` holds"
   made `V`, and every later `S`, depend on the input gain; *Measured status*, M1.) The floor
   itself still makes `S` depend on the gain wherever `V` is under it: at −30 dB that is most of
   VCTK's events (*Measured status*, M1; Settled 46 keeps the floor and reports the share). While the body rises, `B` is the smaller of
   itself and `B` with the body's averaging (the rise rule, M1).
3. **Noise cue** `N`: is the band noise-like? M0 measured that spectral flatness over a 256-point
   frame resolves no harmonics below 750 Hz f0 (128 points: 1.5 kHz), i.e. it does nothing for
   speaking voices. M1 builds two candidates and keeps the one that passes the gates on the
   corpus: **(a)** the periodicity of the band's envelope, high-passed at ≈ 60 Hz (detrended; with
   only the mean removed, ess onsets and decays read periodic), on the envelope decimated to
   ≈ 6 kHz with running sums (≈ 0.005 % of a core measured); **(b)** spectral flatness over
   ≥ 2048 points (scaled with the rate) on envelope-normalised sub-bands at a coarser hop. A
   blend is allowed if it measures better. **M1 kept (a), periodicity**: on the tune split it
   reduces 23 % of vowel frames at 95 % recall where flatness reduces 40 %, and 2 % of sung frames
   where flatness reduces 51 %. **Persistence** (M1b): while `B` stays within 6 dB of its lowest
   over 40 ms and the cue read clearly harmonic in that time (ρ over 0.8), it keeps that reading,
   because the periodicity of a sustained or gliding note dips for a few tens of ms and an ess
   raises `B`. No zero-crossing-rate cue (*Open* 1).
   Esses, voiced or not ("s", "z", "sh", "ch"), are noise-like; bright harmonics, sung vowels
   and string bleed are not; /z/ is the hard case and is gated on its own.
4. **Sibilance** `S` = `B − V` (Relative) or `B` (Absolute), lowered by up to 40 dB (M1b; M1's
   30 dB left flat-spectrum harmonics over the threshold, the plan's first 12 dB belted vowels) as
   `N` falls below the noise range, linear in Focus (20 dB at the default 50 %). For 30 ms after
   `V` rises (2 dB in 5 ms) the band counts as harmonic: a voice starting, which an ess never is.
   `V` is held through closures and pauses, so a voice coming back does not raise it; the body's
   averaged level does. For 30 ms after that **jumps** (10 dB in 5 ms, whether `V` is held or not:
   M1b), `S` is lowered by at least 10 dB × Focus. A jump is a vowel's onset and a stop's burst
   before an ess alike, so it only asks an ess for more: a clear one is caught at once, a marginal
   one after the hold (M1b review; as first built the jump counted the band as harmonic and cost
   the start of affricates, *Measured status*). **Shape cue** (M1b): an ess rises toward the Detect
   band, a vowel's top end and a stop's aspiration fall; where `B` is weaker than the presence band
   under it (the body filter's upper band-pass, about 1 … 3.9 kHz) by more than 4 dB, `S` is lowered
   by 6 dB per dB, at most 40 dB, linear in Focus. Neither cue raises `S`: for an ess (outside a
   jump's hold) it stays `B − V`, dB of sibilance over the voice, so the threshold line and Learn
   keep their meaning. Voice mode uses all of it; Allround uses `B` alone.
5. **Gain reduction** = `min (Range, max (0, S − Threshold))` with a 3 dB soft knee: an ess is
   brought down to the threshold. Attack is covered by look-ahead (Normal); in Live it is `B`'s
   own rise, within 3 dB after about 4 ms and within 1 dB after about 7 ms (measured, M1); release
   by Speed.
6. **Events:** an ess starts when reduction exceeds 0.5 dB and ends 20 ms after it falls back;
   each event carries its peak reduction and peak `S` for the display and Learn. Up to 256 recent
   events in a lock-free ring for the UI.

Exact constants (band orders, the noise-cue mapping, Focus curve, body cap and hold) were set in M1 against the corpus
and revised in M1b, and are recorded in `src/dsp/detector/NOTES.md` (*Implementation (M1)*, *Measured (M1)*, *M1b*).

### The Harsh band

Harshness is the opposite kind of problem from sibilance: harmonic, not noisy, and it lasts
through vowels instead of coming in bursts. Its detector is a second, simpler one on the same
hop:

- **Harsh level** `H`: a band-pass at Harsh Freq and Width, RMS envelope (2 ms attack, 40 ms
  release), against a **body** from 150 Hz to half an octave below the band (slow, as `V`, and
  held with it). Relative: `H − body`, with the Ess band's rise rule; Absolute (Allround): `H`.
  No flatness cue.
- **Reduction** = `min (Harsh Range, max (0, level − Harsh Threshold))`, soft knee, release from
  Harsh Speed.
- **During an ess** the Harsh detector holds its reduction instead of reacting to the ess's own
  energy below Detect Low, so the two bands don't stack on one event (the Ess band handles it).
  It also holds while its own band is noise-like (the noise cue on the Harsh band), because the
  default Harsh band contains the /ʃ/ peak (2.5–3.7 kHz) whether or not the Ess band fires.
- No events: the display draws Harsh reduction as a continuous fill, not marks.

Constants and the hold rule are set in M1 (`src/dsp/detector/NOTES.md`, its own section).

## Reduction

All three shapes compute **what to remove** and subtract it from the latency-aligned input:
`out = dry − removed`. With no reduction, `removed` is exactly zero, so the output equals the
delayed input to the bit (*Gates*). Listen Removed plays `removed` as is.

- **Split:** a modulated cut over the Detect band, high shelf (Detect High at the top of the range)
  or bell; `removed = x − cut(x)`: zero at 0 dB reduction. A high shelf (no upper edge) whenever
  Detect High is at or above 0.4 · fs; below that a bell, matched to its analog magnitude so the
  shape doesn't cramp near Nyquist (gate: within 0.5 dB of the analog response up to 0.45 · fs).
  M0 measured that neither the closed-form matched bell nor the bilinear SVF meets it. M2 built a
  matched 2nd-order bell (half the depth at the edges, one fit per band, 0.29 dB near Nyquist): its
  shape failed accuracy and collateral (Settled 38). **Built in M2b** (`src/dsp/shapes/split/NOTES.md`):
  a **steep cut**, the full depth from Detect Low to Detect High and back within 0.1 dB a third of an
  octave past each edge at every depth to 24 dB in the analog prototype (exactly 0.1 dB at the deepest;
  digitally within 0.066 dB to 16 dB of cut, and up to 0.19 dB near 0.45 · fs at 24 dB at 44.1/48 kHz,
  `split/NOTES.md`, *The edges*): a cut shelf at Detect Low times a boost shelf a third
  of an octave past Detect High, each an elliptic analog low-pass turned into a shelf (order 6; the
  Harsh band's order 5), digitally a cascade of TPT SVFs (6 for the Ess bell) on first-order bases read
  from a table in fc / fs, so nothing is fitted per band. The design runs once per 32-sample hop (two
  designs: the hop's last sample and the one before) and the coefficients follow a cubic with a
  continuous slope between, on the hops' grid, where every depth of a hop is known: no lag, no click.
  A depth that steps within a hop (never the chain's spline) is taken as a step, not a slope, so the
  filter stays stable on any depth (M2b review). The stereo pair runs in one SIMD register's two lanes.
  Near Nyquist −0.425 dB at worst at 44.1 kHz (−0.460 at 48 kHz, ≤ 0.04 dB from 88.2 kHz).
- **Spectral:** STFT, Hann, 75 % overlap, frame 512 at 44.1/48 kHz (scaled with the rate, so the
  frame's length in ms stays the same). A **target envelope** is the voice's own top end: the
  long-term average spectrum of frames the detector called non-sibilant, in the Detect band,
  ERB-smoothed and scaled to the current body level. In an ess, each bin above
  target + threshold is reduced to it, never by more than Range. Against musical noise the
  per-bin **level estimate** is smoothed first (≈ 1/6 octave and ≈ 10 ms: a raw bin's 5.6 dB
  spread on noise drops to 0.86 dB, measured in M0), then the gains lightly in time. Bins outside the band
  and frames outside events have gain 1, so their `removed` bins are exactly 0.
  - **Warm start:** the target starts from a neutral voice curve (a fixed tilt, frozen with the
    golden files) and is the average of the last **2 s of non-sibilant frames** (a finite ring of
    block averages, not an exponential: an exponential needs ≈ 14 s to forget its start by
    60 dB). It resets in `prepareToPlay` and when the host transport starts or jumps. The STFT
    frames, detector hops and ring blocks are anchored to the host timeline (sample position
    modulo the grid), so a bounce of bar 17 alone and bar 17 of a full bounce analyse the same
    frames and differ only until the ring has refilled (gate *Warm-up*; the manual says so).
  - **Allround:** there is no voice, so the target is the signal's own spectrum smoothed across
    ≈ 1 octave and over ≈ 300 ms: Spectral then trims peaks that stick out of their
    neighbourhood (a cymbal's ring, a hi-hat's spit).
  - **Side chain:** the key decides *when* and *how much* (the detector's reduction is the
    ceiling for every bin); the main signal decides *which bins*, judged on its own spectrum
    against the target.
  - **Built in M2** (`src/dsp/shapes/spectral/NOTES.md`): the detector's reduction is what the
    band loses in all, weighed as the detector weighs it, not a ceiling per bin (read per bin, it
    contradicts the accuracy gate: every bin would have to lose exactly the reduction); the bins
    that stick out of the target the most give it up first, none by more than Range and, in Voice,
    none below the voice's own top end (the target at the current body level). The target is the
    mean in dB of the ERB-smoothed frames the detector's Ess target left at 0 (and 8 ms after),
    relative to their body; the neutral curve is −8 dB/oct (the m1 tune split's VCTK median). A
    transport start or jump restarts the analysis on the new grid; the audio in flight keeps its
    reductions. **M3** (Settled 44): the band is its own bins, weighed as the detector weighs them;
    what the band filter's skirts pass from outside it is not in the sum, so the band loses the
    reduction and `B`, which hears the skirts too, a little less.
- **Wide:** the whole signal follows the reduction: `removed = (1 − g) · x`.

**The Harsh band** follows Shape where that makes sense: in **Split** and **Wide** it is a
modulated steep bell, Split's cut on the Harsh band (a wideband duck for harshness would dull the
whole voice); in
**Spectral** its bins are reduced against **their own reference, not the learned target**:
per frame, a straight line (in dB over log frequency) through the smoothed level at the band's
two edges. Harshness lives in the vowels the target learns from, so a learned reference would
absorb steady harshness and never cut it; the line has no memory, needs no warm-up and is
the same in Voice and Allround. Both bands together: Split/Wide cascade the filters (`removed = x − harsh (ess (x))`,
still exactly zero when neither acts); Spectral takes each bin's smaller gain, so overlapping
bands never reduce a bin twice.

**Changing Shape** (automatable) crossfades over 30 ms with both shapes running during the
fade; the CPU peak of a fade is part of the budget (*Performance budget*). Built in M2: a new
Spectral lane starts from the frame of input before it and is heard one frame later, when its
overlap-add is complete; after a Stereo change the fade starts once the new mode's reductions reach
the output, and each lane reads only the reductions made in its own mode (`src/dsp/shapes/NOTES.md`,
*Crossfades*).

Stereo: Linked uses the louder channel's detector for both; Unlinked runs two; Mid/Side detect
and reduce only that component (encode/decode around the shape, exact at 0 reduction).

### Latency

- **Normal:** latency = one Spectral frame (512 samples at 48 kHz), the same for every shape, so
  switching Shape never changes what the host sees. Look-ahead is the part of that window the
  detector sees early (0 … 10 ms). The frame scales with the rate and always holds the longest
  look-ahead and one hop, which lining the reductions up needs (M2: `src/dsp/shapes/NOTES.md`).
- **Live:** 0 samples, for tracking and live monitoring. Split and Wide only (Spectral dims in
  the display with a one-line reason), Look-ahead dims. The detector's attack is then `B`'s rise:
  within 3 dB after about 4 ms (M1; the plan's first 0.5 ms did not count `B`'s averaging).
- Changing the setting reports a new latency to the host (`setLatencySamples`), which hosts
  handle on the next transport stop; the manual says so. The audio fades out, switches and fades
  back in (10 ms each way, M2; into Spectral once its first frame is complete, 10.7 ms later).

## Learn

The events sidebar always shows a **live histogram** of the peak `S` of the esses of the last
60 s. Pressing **Learn** captures the next 8 s instead: the histogram shows only the capture while
it runs, and when it stops, Threshold is set so the median ess is reduced by 4 dB and the quietest
quarter by none. The captured histogram stays, marked *Learned*, with the new threshold across it,
until the next edit or a click on it; then the live histogram returns. With Harsh on, Learn also
sets Harsh Threshold from the distribution of `H − body` over voiced frames, so the loudest tenth
of them is reduced. Learn is one undo step and never runs on its own.

**As built in M3** (`src/dsp/detector/Learn`, `src/plugin/LearnControl`; NOTES, *M3: Learn*;
Settled 54–56):

- **An ess**, for both histograms, is a run of `S` over −24 dB (Voice) at least 25 ms long, ended
  20 ms after it falls back; its value is the run's peak. It does not depend on the threshold, so
  the histograms show the esses left alone too, and pressing Learn twice learns the same thing. In
  Allround the run is of `B` over −60 dBFS, and a fall of 6 dB from its peak also ends it.
- **A capture** counts the esses that begin inside it: one open at the press (its peak reached
  before it) is left out, and one still open when the capture stops counts with its peak so far,
  once, even if Learn is pressed again at once (Settled 59).
- **The rule:** Threshold = the larger of the median less 4 dB and the quietest quarter's top
  (the plan's two conditions; the second binds for most voices). With fewer than **3** esses in the
  capture Threshold stays and the display reports *too few esses*, also when Harsh Threshold was set
  from the same capture (`LearnState::tooFew` follows Threshold, `result().harshSet` says whether
  Harsh moved; Settled 60). Harsh Threshold: the loudest **7 %** of voiced frames (harmonic in both
  bands, the body present, no ess), which in speech matches the loudest tenth of its vowels; it needs
  1 s of them.
- **The thresholds** are set on the message thread when the capture is done, as one change per
  parameter between gestures the host sees; the processor opens its undo transaction just before
  (Settled 72). The result stays until a gesture on a sound parameter or a click on the histogram
  (Settled 92).
  The audio thread captures into preallocated histograms and allocates nothing. A host preparing
  again at the same rate (a new block size, a latency change) leaves a capture running and a finished
  one waiting to be read; a new rate restarts a running capture and keeps a finished one (Settled 61).
- **What an 8 s capture yields** (tune split, VCTK, after the M3 review's capture fix): a threshold
  in 94.7 % of captures, within 3.5 dB of what Learn reads over the speaker's whole recording in 90 %
  of them, centred on the plan's rule read from the labels (+0.12 dB); no tune capture of the sung
  VocalSet vowels sets one (holdout, read before the fix: 0.3 %).

## Blocks

Halite's second way of working (2026-12-26, from a mix engineer's advice: the usual fix is to cut each ess out,
crossfade it and pull it down by hand, and it is tedious). **Scan** plays the song once and lays a **block** on every
ess, each with one steady gain; the user corrects the few that are wrong. It is automatic until touched, and the live
detector works wherever no valid block does, so it is a layer over Auto, never an empty manual mode. What it does to
the audio, its rules and its parts: `src/dsp/blocks/NOTES.md`.

A plugin cannot cut a host's regions, in any format. It need not: for one unmoved recording a cut, a crossfade and a
gain are one gain curve. Not in it: real regions, a split into two tracks, blocks written as automation, ARA, moving blocks
along with a moved region (the plugin notices and asks for a new scan).

| Block | Its cut | Looks |
|---|---|---|
| **auto** | what Threshold and Range make of its level, the S it holds for 20 ms in all (Burst Guard) | filled, its cut in a chip |
| **trimmed** | the same and the user's trim | the trim beside the cut |
| **off** | none | hollow |

### The view

- **Auto | Blocks** leads the display toolbar. In Blocks the Timeline and Cloud tabs give way, the main view is the
  **block view**, the sidebar lists blocks, Learn's button is **Scan**, Shape edits Blocks' own shape. Everything else stays.
- **The block view** has song time across: an overview strip of the whole scanned song with the visible window on it, the
  waveform with the removed part in the accent, the blocks' cuts hanging from the top on the Timeline's scale with their
  fades drawn true, S and the threshold line as in the Timeline, the playhead, time in `m:ss`. Unscanned stretches are
  hatched and say that Auto works there; a place whose audio changed is marked in caution.
- **Mouse:** drag a block up or down for its trim (Shift fine), its edge for its length; several selected blocks move together;
  double-click a block to reset it, an empty place to add one; drag over an empty place to select; right-click for
  the menu. The wheel scrolls, with Ctrl it zooms at the pointer; the overview strip drags the window.
- **Keys:** Left and Right step through the blocks, Up and Down trim 0.5 dB (Shift 0.1), Delete removes or turns off,
  Return resets, Ctrl + A selects all, Escape lets go. Every edit is one undo step.
- **Follow** (in freeze's place): the view turns the page with the playhead; it lets go when the user scrolls away.
- **Scan** has four faces: *Scan*; *Play the song* while it waits; *Scanning 1:12*, blocks appearing as they are found; and *Scan
  again* in caution when settings the blocks depend on have changed.
- **Options** for all blocks, in the Advanced row while Blocks is on: **Fade** 5 to 50 ms (10), **Curve** Smooth or Linear, **Burst Guard** Off to 40 ms
  (20). The song's, heard without a new scan, undoable, not parameters (Settled 184).
- **Empty:** one sentence in the view says what to do: press Scan, then play the song.

### Gates

| Gate | Target | Measured |
|---|---|---|
| Blocks off | bit-identical to Auto, goldens untouched | met |
| A block (Wide) against the same edit done by hand on the samples | 1e-6 of peak on plateaus, 1e-4 in fades; outside blocks the aligned input exactly | plateaus 5e-8, outside exact; **fades missed:** 9e-4 at 44.1 and 48 kHz, 1.6e-4 at 96 kHz |
| Esses with a block (labelled speech, holdout) | 95 % of /s/, 90 % of all sibilants | 98.5 %, 92.2 % |
| Edges (holdout) | median within 12 ms, 90 % within 35 ms of the labels | starts 10.5 ms, 91.3 %; ends 9.5 ms, **87.0 %, missed** |
| Clicks | the click gate's -60 dB, at edges, edits, mode changes, starts and loops | -76 dB or lower in Wide |
| Any block size | the same output, bit for bit | met |
| Audio that was scanned | never taken for changed | none on 135 recordings, with other gains, noise and rates |

The fade misses because the chain keeps one gain per 32 samples and joins them by a smooth curve: the fade is a little rounder than
a raised cosine, without a step (Settled 180). The ends miss with every setting tried; the labels' own ends are no closer to the
sound (`src/dsp/blocks/NOTES.md`, *Measured*).

## Signal flow

```
in ──► latency delay ───────────────────────────────┐
  │                                                  ▼
  └► (key: in or side chain) ─► Detectors (Ess, Harsh) ─► GR ─► Shape ─► removed ─► (−) ─► Output ─► Bypass ─► out
                                  │                              └─► Listen: Removed / Trigger
                                  └─► events, levels ─► UI (atomics, lock-free ring)
```

- **Display data:** the audio thread writes levels, reductions and events to atomics and a
  lock-free ring, and copies input and output samples into a pre-allocated lock-free FIFO. The
  display's spectrum FFT runs on the message thread from that FIFO at 30 fps; it never touches
  the Spectral shape's STFT and costs the audio thread only the copy. Built in M4 as the display
  feed (`src/dsp/feed/NOTES.md`: the streams, the Timeline's 60 s history, Spectral's cut and
  target, the events' time stamps and the transport log that stamps any record; Settled 65–71, 89).
- Denormals: FTZ/DAZ plus flushing in filter states, as the siblings.
- `getTailLengthSeconds()`: 0 (the release is the only memory, and it acts on input).

## UI: the workbench

Software, not hardware: the window is a tool. The aim is the clarity of the best software
plugins (FabFilter's among them), not their look: layout, colours and controls are our own.

Decided from mocks on 2026-11-13 (*Settled* 6). Board
**E · Combined (Timeline, Ess band)**.
Boards A–D are kept as reference (Timeline, Lens, Inspector, Ess cloud). E combines their strong
parts: A's timeline and control bar, B's spectrum with draggable bands, C's events list, Learn
histogram and status line, and D's ess cloud as a second display view.

### Layout

Base size 1200 × 720, top to bottom:

```
┌ header ──────────────────────────────────────────────────────────────┐  44
├ display toolbar: Timeline | Cloud · legend · zoom · freeze · events ⇥ ┤  32
│ main view (Timeline or Cloud)                 │ meters │ events sidebar │ 268
├───────────────────────────────────────────────┤ In Out │ totals, list,  │
│ spectrum: Ess and Harsh bands, cut curves     │  Cut   │ Learn histogram│ 220
├ control bar: band selector · band controls · Shape, Detection · Learn, Listen · More ┤ 128
└ status line: help for the control under the pointer · mode summary ──┘  28
```

### Colours and themes

Two themes in v1 (*Settled* 29), the same tokens with different values: **Navy** (*UI restyle: Navy*, M4c),
a navy-ink canvas with an amber accent in Dark and a cool paper with navy-ink text in Light. **Dark** is the
default. ⚙ › Theme: Dark, Light or System (System follows the desktop where JUCE can read its dark mode;
where it reads nothing, JUCE reports no dark mode, so System shows Light). A user setting
(`halite.settings`), not part of the session or presets.

| Token | Dark | Light |
|---|---|---|
| background | #0e121b | #f3f4f8 |
| surface, raised | #131927, #1b2234 | #fafbfd, #ffffff |
| line | #283047 | #d8dce6 |
| text, secondary | #e8eaf0, #99a1b4 | #141a2b, #525a6f |
| signal: waveform peak, RMS core | #5c6684, #8f97ad | #7d87a3, #4f5872 |
| Ess accent: fill, ink | #f0b44c, #f0b44c | #f2b44a, #8f5600 |
| Harsh: fill, ink | #c06a2e, #de8240 | #d9783c, #7a3212 |
| caution (Bypass) | #ff7a6e | #b3261e |

Halite's amber and Harsh became the tools lane's palette, defined in the kit (`common/DESIGN.md`,
*Workbench*, *Lane palette*; *Settled* 172): Ess is the lane's accent, Harsh its second accent.

- **Ess** colours everything the Ess band does: the removed part, the cut, event tags, the
  threshold, the Learn button. **Harsh** is the same accent, deeper: burnt orange.
- Bypass uses a caution colour apart from the accent in both themes: coral red (N4).
- Text and every value read-out meet 4.5:1 against their background in both themes (checked by
  the self-test from the token table); the accent's ink differs from its fill in Light for that
  reason, and the Light removed part carries a 1 px ink edge (N7).
- Every token, its use and the contrast figures: `src/ui/DESIGN.md`, *Tokens*.

### Parts

- **Header:** wordmark and version; preset browser centred (category / name, a dot when
  modified, ‹ › to step); A/B; undo/redo; the latency read-out (`10.7 ms` / `Live`); Bypass; ⚙
  (Latency, help, window size). Its own header, not the shared `HeaderBar` (*Shared
  infrastructure*).
- **Display toolbar:** the view tabs **Timeline | Cloud**; the legend (Output, Removed,
  Sibilance, Harsh); zoom (Timeline 2–10 s, default 6; Cloud 10–60 s, default 30); freeze (holds
  the display, audio runs on); the events-sidebar toggle at the right end.
- **Timeline** (the default view): the output waveform in two tones (its peak and an RMS core) with
  the removed part in the accent around it; the cut hanging from the top; the sibilance level `S` as a thin line; the
  threshold as a dashed line with a value chip (drag it, double-click to type); a tag on every
  ess with its cut in dB; the Harsh cut as a band along the bottom; a time axis.
- **Cloud:** every ess from the zoom window as a dot, its height its `S` (dB over the voice). An
  ess over the threshold has a hollow dot where it was, a stem, and a filled dot where Halite
  left it; one under the threshold is a small grey dot. The threshold line drags here too. The
  overview for setting Threshold and Range at a glance.
- **Spectrum:** 200 Hz–20 kHz under the main view, full width of the display. The input
  spectrum filled, the output as a line, the live cut of each band as a curve under a 0 dB line
  (Ess in the accent, Harsh in its tint), each band a shaded region. Ess: a handle on each edge.
  Harsh: drag inside it for Freq (no handle, *Settled* 169), edges drag for Width. Clicking a band selects
  it: stronger tint, filled handles, and its controls in the control bar. In Spectral, the target
  envelope as a thin line. A chip per band above the axis copies its band pill: select, Harsh's
  switch, solo (issue #43, Settled 168).
- **Meters** (≈ 44 px, at the display's right edge, over the main view and the spectrum): Input
  and Output (peak with a hold and an RMS bar, dBFS) and **Cut**, hanging from the top: the Ess
  cut in the accent, the Harsh cut in its tint beside it. In mock E. A
  click on a meter resets its hold.
- **Events sidebar** (260 px, **collapsible, shown by default**, *Settled* 7):
  - totals at the top: esses caught, average cut, largest cut; a click on them, or the transport starting, resets the
    totals, the list and the histogram (issue #16, Settled 164); while Harsh is on, a Harsh line: its average cut while
    cutting more than 0.5 dB and its largest (issue #15, Settled 165);
  - the event list: time, peak `S`, cut (— for none), newest at the bottom, the last 60 s (at
    most 256 events). **Time** is the host's song position (`m:ss.cc`) while the transport plays;
    stopped or in the Standalone it is the time since processing started, shown in the secondary
    colour with a leading `~`. As built (Settled 88): every ess of the minute, the caught ones (the
    events) and those left alone (Learn's candidates no event overlaps, cut —); the totals count the
    caught ones;
  - clicking an event marks it in the Timeline or Cloud. One older than the Timeline's zoom
    window turns on freeze and scrolls the Timeline back to it (the display keeps 60 s of
    history); unfreezing returns to live;
  - the **Learn histogram** at the bottom: the esses' `S` values, bars over the threshold in
    the accent, the threshold as a line, the median as a read-out. Learn fills it while it
    listens (as built: Settled 91–92, `src/ui/DESIGN.md`, *Events sidebar*).
  - Collapsing it gives the display its width. The toggle sits in the display toolbar; its
    state is stored with the session (`eventsShown`, default on).
- **Control bar:**
  - **Band selector** at the left: Ess and Harsh pills; Harsh's pill carries its on switch; each pill ends in its solo
    ("S": Listen to the band's trigger and back; issue #17, Settled 163).
  - **The selected band's controls:** Ess: Threshold (the larger disc knob), Range, Vowel Guard, and
    Detect Low / High as typed fields. Harsh: Threshold, Range, Speed, and Freq / Width as
    fields.
  - Shape and Detection as segmented controls, the same for both bands.
  - **Learn** (the bar's one filled button) and the Listen menu.
  - **More** opens the Advanced row above the bar (Ess Speed, Look-ahead, Stereo, Key, Output);
    the display gives up the height. Its state is remembered.
- **Status line:** the name and one-sentence help of the control under the pointer or in focus
  (left), and a summary of the mode (Detection · Shape · Stereo · look-ahead, right).

### Behaviour

- **Free resizing** (*Settled* 3): any size from 720 × 420, no fixed aspect. The layout is
  computed from the window's size in code (no scaled base image). Reflow, in this order as the
  window shrinks:
  1. Below ≈ 1000 px wide the events sidebar collapses on its own (the toggle opens it as an
     overlay; the user's choice comes back when the window grows).
  2. The spectrum shrinks to a minimum of ≈ 120 px, the main view keeps the rest.
  3. Below ≈ 900 px wide the control bar wraps into two rows.
  Exact breakpoints go into `src/ui/DESIGN.md`. S/M/L/XL sizes in ⚙. The window size is a user
  setting, not part of the session.
- **Editor** (*Settled* 28, replaced by *Settled* 63: Halite's own editor on `EditorController`, `common/ui`
  unchanged; as built, `src/ui/DESIGN.md`): built on the shared `PluginEditor`, which gains two options: a
  **free layout** (no scale transform; the view gets the real window size and a minimum size,
  and lays itself out) and **no shared header** (`HeaderConfig` hides the `HeaderBar` for a view
  that draws its own). Halite keeps the shared frame clock, `InlineDialog`, preset and session
  handling and the editor self-test. Inkcap can use the header option; the family's plugins stay
  pixel-identical (`tools/ui_diff.py` for every plugin).
- **Interaction:** everything in the display is draggable; wheel and Shift for fine steps on
  every control; double-click resets a knob and opens typed entry on a value; full keyboard focus
  order; every control in the accessibility tree; the status line explains whatever has focus.
- **UI state keys** (frozen since M4): `displayView`, `selectedBand`,
  `eventsShown`, `advancedOpen`, `timelineZoom`, `cloudZoom`; with Blocks `blocksZoom`, `blocksFollow`.
- **Rendering:** the timeline scrolls by blitting a cached image and drawing only the new columns;
  the Cloud adds dots, it doesn't redraw; the spectrum is redrawn at 30 fps; nothing repaints the
  whole window per frame. A `[.perf]` UI check keeps the editor under 3 % of a core at 200 % on
  Linux (as built: a ring image for the Timeline, the snapshot tool's timing for the check; Settled 84–85,
  `src/ui/DESIGN.md`, *Display*, Rendering). Measured in M4 (after its review): 2.6–2.8 % drawing into the editor's
  own images; in a real window on Linux (Xvfb) 31–33 % at 200 % and 12–13 % at 100 % (Settled 97, 105–106).
  **M4b** (Settled 117–123) found the cause (the governor's clock under a light load, and JUCE's ARGB window image
  taking an RGB image pixel by pixel), copies opaque ARGB images (in JUCE's software renderer only, Settled 141) and
  repaints only what changed, and **replaced
  the budget with 5 % of a core at the full clock at 200 %**, measured as the window paints (4.1–4.5 % under a
  background load); the window's own figure is reported with its clock, not gated (`src/ui/DESIGN.md`,
  *Performance*).
- **Type:** Inter for labels, JetBrains Mono for values (OFL, bundled; shared with Inkcap). Sizes
  follow the host's display scale; free resizing changes the space, not the type size.
- Grid, tokens and states are in `src/ui/DESIGN.md` (M4). The UI snapshot tool renders both
  views, both bands selected, the sidebar open and collapsed, both themes, and five window sizes
  (minimum, S, M, XL, a tall one).

## UI restyle: Navy (M4c, done 2026-11-16)

Done. The section (decisions N1–N8, tokens, shapes, steps, risks) moved to `HISTORY.md` (*UI
restyle: Navy*); the look as built is in `src/ui/DESIGN.md`.

## Presets

About 25 factory presets: **Utility** (Init, Gentle, Firm, Live tracking), **Vocals** (Lead
female, Lead male, Rap, Choir, Backing stack, Whisper, Harsh lead, Shouty rock), **Speech**
(Podcast, Voice-over, Audiobook, Harsh room mic), **Instruments** (Acoustic guitar, Hi-hat tamer, Cymbal bus, Brass), **Mix**
(Mastering air, Bus). User presets and A/B from the shared `PresetManager`.

**As built in M4** (`src/plugin/FactoryPresets.cpp`; Settled 94): those 22 and three more, **Wide band**
(Utility), **Bright pop** (Vocals) and **Centre vocal** (Mix), 25 in all, in the plan's categories and order.
Each lists only what it changes from Init (every default, M3). They are set from the M3 measurements
(the default threshold, a typical /s/ at −13.6 dB, T95 at −22.8 dB, the absolute default on synthetic
cymbals) and from what each control does, not by ear: **nobody has listened to them** (*Open* 3). Choir
and Backing stack keep Vowel Guard at 70 % since the default moved to 50 % (Settled 167). The
absolute thresholds assume a source near −18 dBFS RMS. Live tracking matches what Live does (no
look-ahead) but cannot choose Live itself, since the latency is the session's. What each changes and
why: `README.md`, *Factory presets*.

## Shared infrastructure

- `common/plugin/`: `PresetManager`, `AbCompare`, `ParameterUndoRecorder`, `sessionState`
  as-is. Learn's threshold change is an ordinary parameter gesture; the processor opens the undo
  transaction in `LearnControl::beforeApplying` (M3, Settled 55; the processor rather than the editor,
  Settled 72). Halite has no Mix, so it
  declares no lockable parameter and the mix lock (setting and padlock) never shows, as in
  Viridian.
- `common/ui/`: unchanged (Settled 63). Halite's editor uses `EditorController` and the snapshot tool's
  `common/testing` helpers; its kit, dialog and look are its own until the second tool (Settled 73).
- `common/dsp/`: `Filters` (SVF, one-pole) and `Blocks` (envelope follower, smoothers) as-is.
  New blocks start in Halite (`src/dsp/common/`): `EventRing` and `RealFft` (M1), `Stft` (M2:
  frame, window, overlap-add with an exact zero path). The flatness cue, measured in M1 and not
  kept, lives with the detector (`src/dsp/detector/NoiseCues`). `Stft` moves to `common/dsp/`
  when a second plugin needs it; the detector is a candidate for Viridian's later dynamics (*Open for a channel
  strip*).

## Performance budget

At 48 kHz, stereo, one core: Split or Wide ≤ 0.5 %, Spectral ≤ 1.5 %, detector included;
Harsh adds ≤ 0.3 %. Peaks: a Shape crossfade (two shapes for 30 ms) ≤ 2 %; Unlinked stereo with
Spectral (two STFTs) ≤ 2.5 %. The Spectral frame scales with the rate, so the budgets double at
88.2/96 kHz and quadruple at 176.4/192 kHz. A `[.perf]` test reports every case (M2 and M2b: all within, at
every rate, after the M2b review's fix of Split Unlinked; *Measured status*) and each case's costliest block. **No block does more than its share**
(M2 review): nothing that starts a Spectral engine (a Shape or Stereo change, a transport start or
jump, a change of latency) runs frames for input before it within one block; CI checks it by count
(`"[spectral][realtime]"`) and `[.perf]` times each such event's block.

## Measured status

Where each step stands, one line each; the full entries, with every measured number, are in HISTORY.md (*Measured status*).

- **M0 (2026-11-13), done.**
- **M1 (2026-11-14), detectors built and measured; three gates fail.**
- **M1b (2026-11-14), one more detector round; the separability gate passes on both halves.**
- **M2 core (2026-11-14): Wide and Split with the Harsh bell, the latency model; Spectral next.**
- **M2 Split (2026-11-14): the magnitude-matched Split filter; the near-Nyquist gate passes.**
- **M2 Spectral (2026-11-14): Spectral, its `Stft`, the timeline's grids; the Warm-up gate passes.**
- **M2 gates (2026-11-14): every M2 gate measured; golden renders recorded; M2 is done.**
- **M2 review (2026-11-14): three reviews, 16 findings; two defects fixed, the gates hardened.**
- **M2b (2026-11-14): Split's steep cut; the gates re-read as settled (Settled 38–40).**
- **M2b review (2026-11-14): two reviews, 8 findings, all confirmed; one latent defect and one budget overrun fixed, three gate results restated.**
- **M3, Spectral's water-fill (2026-11-14): the band's own bins lose the reduction (Settled 44).**
- **M3, Speed and Spectral's constants (2026-11-14): the release-tail and accuracy gates pass; the rest confirmed by measurement.**
- **M3, Learn, the defaults and Focus (2026-11-15): Learn built and tuned; every default from it or measured; the milestone's final holdout reading.**
- **M3 review (2026-11-15): Learn's captures at their edges, the docs restated.**
- **M4, the editor frame (2026-11-15): Halite's own editor replaces the generic one.**
- **M4, the display feed (2026-11-15): what the workbench reads from the audio thread, before the editor.**
- **M4, the display (2026-11-15): Timeline, Cloud, spectrum and meters from the feed.**
- **M4, the events sidebar, Learn, presets and settings (2026-11-15): the workbench is complete.**
- **M4, polish, performance and docs (2026-11-15): M4 done; the editor's CPU in a real window is open.**
- **M4b, the editor's CPU in a real window (2026-11-15): cause found, cost cut, budget revised.**
- **M5, the manual and the user-facing docs (2026-11-15).**
- **M5, packaging and validators (2026-11-15): M5 done locally.**
- **M5 review, findings resolved (2026-11-15).**
- **M4c, the Navy restyle (2026-11-16).**
- **Vowel Guard 50 % (issue #35, 2026-12-07): the M3 gates re-read at the new default.**
- **F1 grows the help into its manual section (#74), 2026-12-16: built, awaiting the maintainer's look at the cards.**
- **Blocks (2026-12-26, options 2026-12-27): one gain per ess from a scan of the song, edited by hand, with Fade, Curve and Burst Guard for all; built and run in REAPER, not yet heard or run in Logic.**

## Measurement and quality gates

`tools/measure` renders through the real detector (`dsp::probe`, the class the chain runs) and,
with `--reduction`, through the real chain in every shape (M2). Gate thresholds below were first guesses, to be fixed in M1; M1
measured them on the corpus and left them unchanged, and the user revised detection, vowel frames
and level independence after it (Settled 34). M1b measures those: separability passes, bright
fails on sung material, level independence at −30 dB is untested (its working range holds no
event); Settled 46 reads the Harsh gate as the pooled mean on VCTK and reports the flat spectrum (*Measured status*, *Open* 2). Test material comes in two tiers:

- **Committed (CI):** twelve short excerpts (≈ 3 s each, mixed speakers, sung and spoken; 31 /s/,
  11 /z/, 7 /ʃ/, 3 /tʃ/, 3 /dʒ/, no /ʒ/) from CC BY 4.0 corpora with their phoneme labels, under
  `tests/corpus/` with an `ATTRIBUTION.md` and a line in the root `NOTICE`; plus synthetic
  signals generated in the tests (harmonic vowels, noise-burst esses, resonant peaks). Golden
  renders and every CI gate use only these.
- **Full corpora (local, `[.corpus]`):** VCTK and LibriSpeech (CC BY 4.0) and VocalSet (CC BY
  4.0); LibriSpeech is 16 kHz, so it serves timing and the band below 8 kHz only; Hi-Fi TTS
  (CC BY 4.0, 44.1 kHz, ≥ 13 kHz bandwidth by selection) is an optional addition. All fetched by `tools/corpus/fetch.sh` into `~/.cache`. Phone labels: LibriSpeech uses the
  alignments Lugosch made with the Montreal Forced Aligner and published (CC BY 4.0); VCTK and the
  committed excerpts are aligned there with pocketsphinx (BSD-style), which agrees with those
  MFA alignments on 86 % of 10 ms frames and overlaps every MFA sibilant (measured on LibriSpeech,
  `tools/corpus/README.md`). MFA itself is optional for VCTK and was not run in M0. Never committed
  or shipped. The detection gates' numbers come from here and go into *Measured status*; CI never
  downloads them. M1 measures on the rule-chosen subset `m1` (`fetch.sh --subset m1`: 40 VCTK
  speakers balanced by sex and accent, VocalSet sung /i/ and /e/, LibriSpeech test-clean), split
  by person into `tune` (constants are chosen on it alone) and `holdout` (the final gates are
  reported on it); neither half shares a speaker or singer with the committed tier
  (`tools/corpus/README.md`, *Subsets*).

- **Idle is identity:** no esses (vowels, sines, pink noise below threshold, silence) → output
  equals the latency-aligned input bit for bit, every shape, every stereo mode, Live and Normal.
- **Detection (Voice; revised 2026-11-14, Settled 34):** a separability gate, independent of the
  default threshold: at the threshold where ≥ 95 % of /s/ phonemes produce an event, ≤ 2 % of
  vowel frames are **detector decisions** (own target over the event level, 0.5 dB: `S` over the
  threshold + 0.23 dB with the 3 dB knee, the rule that makes an /s/ count; `S` over the threshold
  itself is reported beside it), counting frames more than 30 ms from any sibilant label (aligner
  boundaries differ by up to 30 ms). /z/, /ʃ/, /ʒ/, /tʃ/, /dʒ/ reported per phoneme at that
  threshold and at the default, with what happens inside each label (frames decided and reduced,
  the first decision's time), which token recall cannot see. Release tails running into the
  next vowel are not detection; they have their own gate (Settled 47: at the defaults at most 2 % of
  those vowel frames carry more than 1 dB of Ess reduction, measured in M3). The default threshold
  comes from M3 voicing (Learn rule). Also measured: ess onsets right after vowels and vowel onsets
  right after esses. Reported per speaker, per phoneme and per corpus, tune and holdout.
- **Level independence (Relative; revised, Settled 34):** input gain −30 … 0 dB changes each
  event's reduction by ≤ 0.5 dB and the event list not at all, for voices whose body stays at
  least 20 dB above the body floor at the quietest gain (the documented working range). The share
  of events this covers is reported next to the result.
- **Bright isn't sibilant:** sung vowels with harmonics up to 12 kHz (synthetic and from VocalSet,
  CC BY 4.0) at the default Vowel Guard (70 % in M3, 50 % since Settled 167): ≤ 0.5 dB reduction,
  once a voice has been heard; a recording's cold start is reported (Settled 171).
- **Reduction accuracy:** a synthetic ess (band noise burst over a harmonic vowel) X dB above
  threshold: in Wide it comes out at threshold ± 0.5 dB (Range permitting); in Spectral (Settled 39)
  and in Split (M2b reads it the same way, for the user to confirm) the band's own power loses the
  detector's reduction within ±0.5 dB, Range permitting, and where the ess lands on `B` (which also
  hears its skirts past the edges) is reported.
- **No collateral:** Spectral and Split: outside the Detect band, magnitude change ≤ 0.1 dB during
  events; Spectral outside events: exactly unchanged.
- **Harsh band:** off or idle → identity (as above). A synthetic vowel with a harmonic peak
  X dB over Harsh Threshold: the Harsh band's power loses the detector's reduction within ±0.5 dB,
  Harsh Range permitting, where `H` lands reported (Settled 40); outside its
  band ≤ 0.1 dB change; input gain −30 … 0 dB changes its reduction by ≤ 0.5 dB (Relative);
  on the corpus, Harsh at defaults adds ≤ 0.5 dB reduction during sibilant phonemes (no stacking
  with the Ess band).
- **No clicks or zipper noise:** shape, detection and stereo changes, bypass, fast automation:
  3rd-difference crest ≤ −60 dB on sines. In Live a target that jumps every block (Detect automated
  every block, Wide: −59.2 dB) is Live's attack, reported (Settled 40).
- **Latency:** reported equals measured for both settings and every shape, 44.1–192 kHz.
- **Warm-up:** a render started mid-clip (at any sample offset; the grids are anchored to the
  host timeline) matches the same span of a render from the start within −60 dB once 2 s of
  non-sibilant frames have passed (Spectral, Voice); before that it differs only by the target's
  adaptation. Split, Wide and the Harsh band learn nothing, but the detector they follow rebuilds its
  state after a start (the body level, its holds, the cues): they match within −60 dB once 1 s has
  passed (measured, M2 review: within −60 dB of what they remove after up to 0.9 s, bit for bit
  after about 1.1 s).
- **Split near Nyquist:** the bell and shelf within 0.5 dB of their analog responses up to
  0.45 · fs at 44.1 kHz.
- **Side chain:** key routing and key high-pass behave; missing key bus falls back to internal.

Plus the family gates: every channel layout; sample rates 44.1–192 kHz; block sizes 1–4096 and
variable; state round-trip; bit-identical offline renders; pluginval at strictness 10; golden
renders per shape × detection × band from the committed excerpts; Reaper, Bitwig and Ardour on
Linux.

## Voicing process

1. Detector against the corpus gates; tune constants, never per-file hacks.
2. Each shape against the reduction gates.
3. Listen on openly licensed vocal recordings (sung, spoken, rapped, whispered, close and
   distant mics), licence checked per file (*Settled* 24); nothing from them is committed or
   shipped. Reference de-essers set by ear for comparison. Tune defaults, Auto speed, Focus curve
   and the Learn rule.
4. Lock with golden renders; write the presets.

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold + research** | `plugins/halite` with `GENERIC_EDITOR`, side-chain bus, Catch2, pluginval passing at strictness 10 on the VST3 and the LV2 (both in CI; pluginval loads neither CLAP nor a Standalone, so those two have no validator until M5); root CMake, CI and `CLAUDE.md` entries; frozen parameter layout; format metadata (*Plugin metadata*). `src/dsp/detector/NOTES.md` (sibilant acoustics, detection literature, flatness, prior art), *References* filled, the open-source de-esser survey. `tools/corpus/` (fetch, alignments) and the committed excerpts with attribution. Name check |
| **M1: Detectors** | Ess: band, body (capped, held), the noise cue (two candidates measured, one kept), Relative/Absolute, Voice/Allround, events. Harsh: band, body, hold during esses and on noise-like energy. `tools/measure` with the detection (per phoneme), level-independence and bright-vowel gates; the relative threshold ranges set from the corpus and frozen; a `[.perf]` detector cost check |
| **M2: Reduction** | Split, Wide, Spectral (`Stft`), both bands in each; latency model (Normal/Live), Listen, stereo modes, side chain; identity, accuracy, collateral, Harsh and click gates; golden renders; perf pass. **Done 2026-11-14:** every gate measured (*Measured status*, M2 gates); the failing ones were the user's, decided in Settled 38–40 (M2b) |
| **M2b: Steeper Split** | Settled 38–40: a two-or-more-section Split cut (Ess and Harsh) in the matched design, its gates, the Split goldens re-recorded (an intended sound change), perf; Spectral and Harsh accuracy re-gated as settled. **Done 2026-11-14** (*Measured status*, M2b) |
| **M3: Voicing + Learn** | Defaults, Auto speed (both bands), Focus curve, Learn (both thresholds); listening pass. **By measurement done 2026-11-15** (*Measured status*, M3 entries; Settled 48–58); the listening pass is open (*Open* 3) |
| **M4: UI** | Halite's own editor on `EditorController` (Settled 63; `common/ui` unchanged); the workbench kit and layout E in both themes: header, Timeline and Cloud views, spectrum with bands, meters, events sidebar with live and Learn histograms, control bar with band selector, status line, free resizing with reflow; ~25 presets; `src/ui/DESIGN.md`; screenshots at several sizes. **Done 2026-11-15** in five parts (*Measured status*, M4 entries); open: a DAW, the presets by ear. **M4b, the editor's CPU in a real window, done 2026-11-15** (Settled 117–123): the budget is now 5 % of a core at the full clock at 200 % (4.1–4.5 % measured under load), the real window's figure reported (Xvfb: 31 % → about 20 % on a quiet machine at under 1 GHz, one run of an intermediate build; 12–13 % → 9–10 % under load) |
| **M5: Ship v1.0** | Manual, Linux tarball, CI on all three platforms, clap-validator on the CLAP, first release. **The manual, the release notes and the README done 2026-11-15** (*Measured status*, M5; the version stays 0.1.0, Settled 124). **Done locally 2026-11-15:** the tarball and its `install.sh`, clap-validator, pluginval, the Standalone, portability read and fixed (Settled 134–140). Left for the user: settle *Open* 1 (`LEGAL.md`), add Halite to `installer/plugins.tsv`, commit and push, a green CI run on Linux, Windows and macOS, tag and release, a DAW run (Reaper, Bitwig, Ardour), the listening pass (*Open* 3), the release's prerequisites outside Halite's folder (*Open* 5). **The M5 review's findings resolved 2026-11-15** (*Measured status*, M5 review; Settled 141–147) |
| **M4c: Navy restyle** | The shipped layout in the Navy style, both themes (*UI restyle: Navy*, N1–N8): tokens, disc knobs and shapes, the display's two-tone waveform with the feed's RMS, docs and screenshots. **Done 2026-11-16** (*Measured status*, M4c; Settled 148–161): both themes restyled, the layout and every identifier unchanged, the 11 screenshots re-rendered |
| **M6: Later** | Breath and plosive tools as siblings or modes; AU |

## Plugin metadata

- **VST3:** category `Fx|Dynamics`.
- **CLAP:** features `audio-effect`, `de-esser`, `mono`, `stereo`. `de-esser` is
  `CLAP_PLUGIN_FEATURE_DEESSER` in `clap/plugin-features.h` (checked in M0 in the CLAP headers
  clap-juce-extensions brings).
- **LV2:** class `lv2:DynamicsPlugin`.
- Names, IDs and the manufacturer code from the root CMake, as every plugin.
- **Version:** 0.1.0 for the first release, as the family's first releases (Settled 124); each later release that
  changes Halite bumps `project()`.
- **Buses:** `Input` and `Output` (mono or stereo, the same on both), and `Side Chain`, a stereo
  input that is off by default and may be mono, stereo or off.

## References

Moved to `REFERENCES.md`.

## Repository layout

```
plugins/halite/
  CMakeLists.txt       project() + myzel_add_plugin(Halite …)
  src/plugin/          Processor, parameters, buses, state (latency mode), presets (FactoryPresets), Learn and Blocks' scan on the message thread (LearnControl, ScanControl; SongState: the song in the session)
  src/dsp/common/      EventRing, RealFft (M1); Stft (M2)
  src/dsp/detector/    Detector, noise cues, the offline probe (NOTES.md); Learn (M3)
  src/dsp/shapes/      the time-domain shapes and the lanes the chain crossfades (NOTES.md); split/ (NOTES.md); spectral/ (NOTES.md)
  src/dsp/chain/       HaliteChain: latency, the reductions on the audio's clock, stereo, Listen, Bypass, Output
  src/dsp/blocks/      Blocks (NOTES.md): the finder, the player in the chain, the song's edits
  src/dsp/feed/        the display feed (NOTES.md): sample streams, history, Spectral's cut; the spectrum, meters, cut curves (M4)
  src/ui/              the workbench editor, its kit and parts, themes, fonts (assets/fonts), DESIGN.md
  tests/               unit, identity, gates, golden, perf; corpus/ (committed excerpts, ATTRIBUTION.md); golden/ (the recorded renders, ATTRIBUTION.md)
  tools/               measure/, corpus/, ui_snapshot/
  docs/                MANUAL.md, RELEASE_NOTES.md, screenshots
  .gitattributes       raw audio (.f32, .wav) as binary
```

## Lane ideas (after Halite)

Names unchecked. Each is a workbench plugin: one job, measured, transparent when idle.

| Name | Tool | Mineral |
|---|---|---|
| **Fluorite** | Dynamic EQ (Halite's detector and Split shape per band) | glows under UV: shows what's hidden |
| **Calcite** | Stereo and phase meter, correlation, M/S view | double refraction: one image becomes two |
| **Flint** | Transient shaper | knapped to a sharp edge |
| **Basalt** | Bus compressor | dense, solid, holds things together |
| **Feldspar** | Loudness meter and limiter | the most common mineral: on every master |
| **Gypsum** | Gate and expander | soft enough to scratch with a fingernail: gentle edges |

Fluorite first: it reuses the most of Halite (detector, Split, display, kit) and makes the kit's
move to `common/` worthwhile.

### Name screening (2026-11-13)

Moved to the local `LEGAL.md` at the repository root (kept out of the repository).

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. **The name and the legal checks**, before the release: in the local `LEGAL.md` (*Halite*).
2. **Left from the M1 gates** (Settled 34–37 and 46 took the rest; numbers in the NOTES, *M1b*):
   - **Bright on VocalSet** still fails mid-take, and stays gated (Settled 46; cold starts reported since Settled 171,
     the committed excerpts' 1.62 dB judged inaudible): at the M3 defaults 3.4 / 8.0 dB
     on tune / holdout (1 / 2 recordings, 0.005 / 0.034 % of frames); at Vowel Guard 50 % (Settled 167) the
     same largest reductions on 2 / 3 recordings (0.007 / 0.040 %). M3 measured that Focus does not
     reach it (3.8 dB on tune at every Focus from 50 to 100 %): tune's worst hop is a noise burst in a
     pause before a note with the body under the −60 dBFS floor (N 1.00, a rising spectrum), which no
     cue lowers. What would: the rule that no ess exists until a voice has been heard (*M1b*,
     *Proposals* 1), a detector change for the user, not a voicing constant.
   - **The /ʃ/ class:** Settled 46 accepts the shape cue's cost (at T95, 4–7 points of token recall on
     VCTK holdout, 5–20 on 16 kHz LibriSpeech, 7–8 points of /ʃ/ and /ʒ/ label frames on tune) unless
     M3's voicing finds a change that keeps the separability gate and does not worsen VocalSet. A
     −6 dB knee gives back about 3 points of those frames and worsens VocalSet (5.4 dB on 4
     recordings, against 4.5 dB on 2); M3 found none either: Detect High at 10 kHz gives back about 2
     points of label frames and reduces a third VocalSet recording, Focus under 70 % gives back more
     and fails the synthetic bright gate at 25 %. The default is 50 % since Settled 167 (*Measured status*,
     *Vowel Guard 50 %*). A presence band that stops under the /ʃ/ peak was not
     measured.
3. **For the listening pass** (Settled 38–62 took the rest; numbers in `src/dsp/shapes/NOTES.md`,
   `split/NOTES.md`, `spectral/NOTES.md`, `src/dsp/detector/NOTES.md` *M3: Speed* and *M3: Learn*):
   - **What Learn sets** (Settled 54, 57): the plan's "median ess reduced by 4 dB" is met at the ess's
     peak only where the quietest quarter does not bind; for most voices it does, and the median ess is
     cut 2.4–3.2 dB at its peak, 0.9–1.4 dB in its band energy over the label. Whether that is the
     de-essing a user expects from Learn, or the rule should ask more (a larger median cut, or the
     quietest quarter's own reduction), is for the ear. An 8 s capture lands within 3.3–3.4 dB of
     what a whole take would learn in 90 % of captures.
   - **The absolute defaults** (Settled 57): −16 dBFS is an assumption, what Learn sets on soloed
     synthetic cymbals at −18 dBFS RMS, not a corpus measurement; on a bus or a mixed track, and on a
     voice in Allround, it does almost nothing. The speech-based alternative: the plan's rule on the
     labelled esses of tune speech at −18 dBFS RMS reads −34.2 dBFS pooled (−33.9 median of speakers);
     Learn in Allround reads a voice 7 dB under that (it cannot tell an ess from a vowel's top end). The
     instrument presets (M4) and the ear decide what Allround's default should serve.
   - **The Threshold default, −17.0 or −17.6 dB** (Settled 57, 62): Learn's pooled reading against the
     labels' pooled rule; −17.0 detects fewer /s/ at the default (tune 74.8 against 79.0 %, holdout 71.4
     against 74.8 %) and reduces fewer of each ess's label frames (/s/ 50.7 against 54.0 % on tune) for
     fewer release tails (1.19 against 1.33 %).
   - **Harsh Learn on singing** (Settled 54): over a whole take Learn's 7 % sits on the labelled sung
     vowels' 7 % (VocalSet tune, +0.05 dB median), about 0.7 dB over their tenth (Learn −1.79 against
     the vowels' tenth −2.50 dB, medians over singers): the side that reduces less. An 8 s capture
     does not: it reads −2.51 dB under the vowels' 7 % (median over captures; p10 −7.9, p90 +1.9; p90 distance to the
     whole take 7.9 dB), about 1.8 dB under their tenth, the side that reduces more, since an exercise
     changes vowel and pitch within 8 s. Whether a sung capture's Harsh Threshold cuts too much is for
     the ear.
   - **Split's ringing** (Settled 42): the removed impulse rings 3–3.6 ms on the default band, about
     10 ms on a 1.5 … 3 kHz band (M2 0.2–1.2 ms).
   - **Ess Speed Auto, 15 … 30 ms** (Settled 48): whether long esses stay smooth (the shaped
     reduction's std on a steady ess 0.33 dB at 30 ms, 0.28 at M1b's 60–80 ms) and whether the dips
     inside a label that the old release bridged are heard (/ʒ/ label frames reduced 27.5 → 22.4 %).
   - **The onset** (Settled 51): the test ess's first 5 ms lose 0.9 of its 6 dB at the 5 ms
     look-ahead (2.0 dB at 10 ms, which ducks the vowel before by up to 1.18 dB in Wide); whether an
     ess's first milliseconds are heard, and whether the detector's cues should decide sooner (a
     detector change, not a constant).
   - **Harsh pumping** (Settled 50): Auto dips by more than 1 dB 0.60 times per second of sustained
     sung vowel (VocalSet tune), fixed 80 ms 0.77, fixed 150 ms 0.51 (stacking 0.35 dB).
   - **Spectral's gain smoothing** (Settled 52): 2.5 ms, musical noise 0.45 dB of gain std and a
     stepped depth within 0.5 dB after 8.0 ms; none 0.50 dB and 2.7 ms; 5 ms 0.40 dB and 13.3 ms. The
     Voice floor sits about 1 dB under the voice's level (a mean in dB).
4. **The editor's CPU beyond Xvfb** (narrowed by M4b, Settled 117–123: the cause, the cut and the budget are settled,
   5 % of a core at the full clock at 200 %, 4.1–4.5 % measured under load; numbers in `src/ui/DESIGN.md`,
   *Performance*). Left for the user, since only a real machine shows them:
   - **a real desktop** (a 60 Hz frame clock where Xvfb paints the main view 50 times a second, a compositor), in a
     DAW, and on Windows and macOS, whose renderers (Direct2D, CoreGraphics) take other paths: they blend the opaque
     images (Settled 141). The editor itself is seen on both (2026-12-06, below); its CPU there is not measured;
   - **a 120 or 144 Hz display:** the main view repaints at the display's rate, so about 2–2.4 times the 60 Hz cost
     (estimated); a cap at 60 repaints a second would hold the cost and the look;
   - **a GPU renderer** (Settled 122) only if those show the software path short.
5. **Before the first release, outside Halite's folder** (the M5 review; the user's, since these are shared files or
   other sessions' work):
   - **`tools/package.sh`** ships neither `docs/RELEASE_NOTES.md` (the README links it), `docs/screenshots/` (the
     manual shows five) nor the fonts' licence: the binaries embed Inter and JetBrains Mono, and OFL 1.1 asks that the
     licence go with each copy; `NOTICE` names it only by source path. Proposed, after the manual's copy: the release
     notes and the screenshots into `docs/`, and the plugin's `src/ui/assets/fonts/OFL.txt` (else
     `common/ui/assets/fonts/OFL.txt`) beside `NOTICE`. It affects the whole family.
     **The fonts' licence done 2026-11-20:** every installer and tarball carries `LICENSES.txt` (`LICENSE`, `NOTICE`,
     each embedded font's OFL; `installer/PLAN.md`, *Install locations*). The release notes and screenshots in the
     tarball stay open; the installers are the release artefact.
   - ~~**Halite's line in `installer/plugins.tsv`**~~: added 2026-11-20 for the first release (a friends' beta).
   - **`cmake/MyzelPlugin.cmake`'s uncommitted changes**, committed with Halite: its CMake needs `LV2_CLASS`, and the
     release notes' macOS AU assumes the `APPLE` format list.
   - **The NOTES' PLAN.md citations** (22 in the detector's, 5 in the shapes', 3 in the feed's, 3 in Spectral's, 1 in
     Split's), dead on GitHub since PLAN.md is local (Settled 125).
   - ~~**A green CI run on Linux, Windows and macOS**, then the release notes' platform rows (Settled 147), and a look at
     the editor on Windows (Settled 141).~~ Done: built by CI for 0.1.0, and verified by hand on Linux, Windows and
     macOS in Reaper, Cubase and Logic Pro (the user, 2026-12-06); the release notes, the manual and the README say so.

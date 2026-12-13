# Detector: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

### The gates as measured

`tools/measure` and `tests/support/Gates.cpp` implement Settled 34:

- **Separability (gated on VCTK):** T95 is the highest Relative threshold, to 0.02 dB, at which at
  least 95 % of /s/ tokens produce an event (an event overlaps the label, as in M1). A *decision* is
  a vowel frame (more than 30 ms from every sibilant label) whose own target exceeds the event
  level, 0.5 dB: `S` over T95 + 0.23 dB with the 3 dB knee, the same rule that makes an /s/ count.
  Gate: decisions ≤ 2 % of vowel frames at T95. PLAN's wording, "own `S` over threshold", read
  literally (`S` over T95) counts a few more: `HaliteMeasure` prints it beside the gate (*S over
  T95*). Reported there: /z/, /ʃ/, /ʒ/, /tʃ/, /dʒ/; the decisions per speaker (min / median / max)
  and by kind; LibriSpeech and the committed tier at their own T95; the sung sets at VCTK's T95.
- **Inside the labels** (added after the review): a token counts as detected when any event
  overlaps it, so recall cannot see an ess caught late or let partly through. Per sibilant, at the
  threshold set and at T95: the label's frames with a decision, its frames reduced by more than
  0.5 dB, the mean reduction over them, and the first decision's time after the label's start
  (median, p90, share over 20 ms). A /tʃ/ or /dʒ/ label includes the closure, so its first decision
  comes 55–65 ms in even in M1: the times compare configurations, not the absolute onset.
- **Release tails** (vowel frames reduced by more than 0.5 dB that are not decisions) are reported
  at the threshold set, apart from the decisions; their gate comes with Speed in M3.
- **Level independence:** an event is in the working range when `V` stays at least 20 dB over the
  absolute body floor on every hop from 300 ms before it to its end, in the quietest render; the
  share of events this covers is reported beside the result. Each quieter gain is also reported
  against 0 dB in its own render's range, and every event without the range.
- **Harsh**, on VCTK and LibriSpeech, in every reading: the pooled mean over sibilant hops (the
  gate column), held and own, *added* (each token's mean Harsh reduction over what the hop before
  it carried), tokens over 0.5 dB by mean, peak and added, the worst speaker and the number of
  speakers over 0.5 dB.
- **Bright** per set: VocalSet; the synthetic vowels by tilt (0, −3, −6, −12 dB per octave; the
  flat spectrum reported apart, Open 2), at the default threshold (the gate) and at T95 (frames
  with a decision, largest `S` − T95).

M1 under these definitions (VCTK tune streams, T95 −22.28 dB): 2.03 % of vowel frames are
decisions (per speaker 0.23 / 1.74 / 7.22 %), /z/ 88.8, /ʃ/ 95.2, /ʒ/ 87.1, /tʃ/ 95.3, /dʒ/ 92.8 %.
73 % of the decisions fall in a vowel's first 50 ms, 83 % after a consonant (/t/ 29 %, /d/ 14 %).
Read literally (`S` over T95), M1 is at 2.17 % (holdout 1.93 %). The studies' own scoring (`S`
over T on any hop of the token, no knee) put M1 at 2.33–2.34 %.

### Measured in C++ (tune, streams)

Each candidate behind `DetectorTuning` constants, the same build, VCTK tune streams for
separability, VocalSet tune and the synthetic tune set for bright. A uses the study's band here
(1–3 kHz, 4th order, scaled with Detect Low) and slope 4 at Focus 70 %.

| Configuration | T95 | Decisions (worst speaker) | /z/ | /ʃ/ | /ʒ/ | /tʃ/ | /dʒ/ | VocalSet at T95: frames, largest S − T95 | Flat synthetic at T95 |
|---|---|---|---|---|---|---|---|---|---|
| M1 | −22.28 | 2.03 % (7.22) | 88.8 | 95.2 | 87.1 | 95.3 | 92.8 | 0.234 %, +17.4 dB | 14 of 14, +9.6 dB |
| relative floor alone (C1) | −22.28 | 2.00 % (7.16) | 88.8 | 95.2 | 87.1 | 95.3 | 92.8 | 0.235 %, +17.4 | 14 of 14, +13.2 |
| A | −22.28 | 0.75 % (1.57) | 88.4 | 94.1 | 85.7 | 95.3 | 94.0 | 0.101 %, +10.3 | 14 of 14, +9.6 |
| D, noise range 30 dB | −22.32 | 0.78 % (2.18) | 88.2 | 95.2 | 87.1 | 95.3 | 91.6 | 0.118 %, +10.5 | 14 of 14, +9.6 |
| D, noise range 40 dB | −22.32 | 0.76 % (2.18) | 88.2 | 95.2 | 87.1 | 95.3 | 91.6 | 0.018 %, +10.2 | 14 of 14, +2.6 |
| C7 | −8.10 | 0.61 % (1.23) | 88.7 | 93.5 | 82.3 | 95.3 | 94.0 | 0.003 %, +6.0 | none, −5.0 |
| A + D (40 dB) | −22.32 | 0.40 % (1.09) | 87.9 | 94.1 | 85.7 | 95.3 | 91.6 | 0.002 %, +8.5 | 14 of 14, +2.6 |
| A + D + relative floor | −22.32 | 0.39 % (1.09) | 87.9 | 94.1 | 85.7 | 95.3 | 91.6 | 0.002 %, +8.5 | 14 of 14, +6.2 |
| C7 + D | −8.10 | 0.33 % (0.92) | 88.1 | 93.5 | 83.0 | 94.2 | 91.6 | 0.001 %, +2.3 | none, −5.0 |

One constant at a time around A + D (40 dB), the same table's columns. These were measured with
the study's 4th-order 1–3 kHz presence band and the jump's first hold (N = 0), before either was
replaced; the final detector's sweep is under *After the review*:

| Constant | Values (decisions, worst speaker; what else moved) | Chosen |
|---|---|---|
| shape slope at Focus 100 % | 2.9: 0.43 % (1.25); 4.3: 0.41; 5.7: 0.40 (1.09); 8.6: 0.39 (1.08), /dʒ/ −1.2 | 6 (4.2 at Focus 70 %): flat, a round value |
| shape knee | −2 dB: 0.33 % but /ʃ/ 90.9, /ʒ/ 81.0, /dʒ/ 85.5; **−4: 0.40 %**; −6: 0.46 % | −4 dB |
| noise range | 30 dB: 0.41 %, VocalSet over T95 0.099 %, tilt −3 fails; **40: 0.40 %, 0.002 %**; 50: 0.40 %, the flat spectrum passes at T95 (−4.4 dB), /dʒ/ −1 token | 40 dB (28 at Focus 70 %); 50 is the option if the flat spectrum stays in the gate (Open 2) |
| longest lag | 12.5 ms: 0.43 % (1.18), /dʒ/ 92.8; 20: 0.41; 25: 0.40; bright identical | 12.5 ms: with A on, 25 ms adds 0.03 points and nothing on bright, at the most CPU of D's parts |
| jump onset | off: 0.67 % (1.41), VocalSet 5.8 dB; 8 dB: 0.36 %; **10: 0.40 %**; 12: 0.43 %. Its hold 20 ms: 0.40 %; **30 ms: 0.34 % (1.02)**, /tʃ/ +1.2 | 10 dB over 5 ms, sharing M1's 30 ms onset hold |
| persistence | off: 0.42 %, VocalSet default 5.5 dB, synthetic 1.8 dB; **40 ms: 0.40 %, 4.4 dB, none**; 60 ms: 0.41 % | 40 ms, ρ 0.8, B within 6 dB |
| presence averaging | 2 ms: 0.41 %; **4 ms (B's): 0.40 %**; 8 ms: 0.39 %, /ʃ/ −0.6 | B's 4 ms, so R is B's own ratio |
| shape term's bound | 24, 40, 200 dB: identical gates | 40 dB × Focus: `S` stays readable on vowels (it reached −150 dB unbounded) |

**The floor** (A + D, tune; per file means every recording starts cold): separability does not
depend on it; what it trades is level coverage against cold starts.

| Absolute floor | Relative floor (30 dB under the 3 s loudest body) | Decisions, streams / per file | VocalSet reduced, largest: streams; per file | VCTK events per file | Every event at −10 … −30 dB: list changes |
|---|---|---|---|---|---|
| **−60 dBFS** | off | 0.35 / 0.48 % | 0.016 %, 4.4 dB; 0.027 %, 5.7 dB | 2958 | 771 of 6989 |
| −60 dBFS | on | 0.34 / 0.48 % | 0.015 %, 4.4 dB; 0.027 %, 5.7 dB | 2957 | 628 of 6840 |
| −70 dBFS | on | 0.34 / 0.75 % | 0.055 %, 7.4 dB; 0.224 %, 8.0 dB | 3568 | 310 of 6918 |
| −80 dBFS | on | 0.34 / 0.76 % | 0.064 %, 7.4 dB; 0.677 %, 8.0 dB | 3641 | 126 of 6919 |
| −80 dBFS | off | 0.41 / 0.76 % | 0.084 %, 7.4 dB; 0.685 %, 8.0 dB | 3654 | 309 of 7258 |
| −100 dBFS | on | | | | 5 of 6906 |

The relative and background floors (and C7) were measured with code that was removed when they
were not taken, so `HaliteMeasure` can no longer reproduce those rows.

A lower absolute floor makes the score level-independent for nearly every event (5 list changes
with −100 dBFS and the relative floor), and costs every cold start: before a voice has been heard
the floor is the only reference, and the room's hiss (VocalSet f4: band −98, body −84 dBFS, `S`
−14 dB, noise-like) and the breath before the first note (m7: the body rising 20–25 dB over the hiss)
read as esses; the release of those events runs into the first note (8 dB). A third floor, 15 dB
over the body's quietest of 3 s (held over 50 ms), took VocalSet streams from 0.093 to 0.028 % at a
−120 dBFS absolute floor, fixed the hiss case, and not the breath (per file 0.816 → 0.435 %). The
−60 dBFS floor shows the other side: quieter input reads *fewer* esses (A + D, VocalSet streams at
−20 / −30 dB gain: 0.002 % / 0 % against 0.019 % at 0 dB), the floor binding more.
**Kept: the −60 dBFS absolute floor alone.** The relative and background floors are not built:
their gain inside the chosen cue is small, and the trade is the user's (*Proposals*).

**The presence band.** The study's 4th-order 1–3 kHz band, with its averager, cost 25 M
instructions per 4 s of stereo in the C++ port (callgrind, *CPU*; the study estimated 21.5 M). A 2nd-order band-pass on the same edges measured the same (0.35 %, /ʃ/
94.6 %) at half the cost. The body filter's own low-pass stage gives a band-pass output for free:
centred on the body's top (2 kHz, or Detect Low / 2), Q 0.707, −3 dB at about 1.0 and 3.9 kHz.
On tune it measured as well or better than both (0.34 %, worst speaker 0.96 %, /z/ 89.2, /ʒ/ 86.4 %,
VocalSet largest 4.5 dB) and costs only its averager. **Kept**, after the first holdout
run, for the CPU gate; holdout was run again (*Gates*).

**Robustness (tune, the final detector):** Live (no look-ahead) 0.42 %, as Normal, /z/ 89.1 %;
Focus 100 % 0.36 %; Focus 0 is a pure relative detector (`S` = `B − V` exactly, a test). Detect
Low 3 kHz: T95 −21.81 dB, 0.68 % (worst speaker 1.74 %; M1 at the same band 4.76 %), /ʃ ʒ tʃ dʒ/
97.3, 93.9, 98.8, 96.4 %; Detect Low 6 kHz: −23.99 dB, 0.32 % (0.92 %; M1 1.38 %), but /ʃ/ 80.1,
/ʒ/ 74.1, /tʃ/ 86.0, /dʒ/ 77.1 % against M1's 89.8, 82.3, 95.3, 89.2 %: a band starting at 6 kHz
leaves /ʃ/'s energy to the presence band, and the shape cue reads it as falling. (Before the
review these read, with the separate 1.3–4 kHz band: Live 0.37 %, Detect Low 6 kHz 0.26 % and /ʃ
ʒ tʃ dʒ/ 76.3, 70.7, 80.2, 72.3 %.)

## Measured (M1)

2026-11-14, M1 part 3: the detector on labelled speech and singing through `tools/measure`
(`HaliteMeasure`), which runs the plugin's own `Detector` through `dsp::probe` and the gate code in
`tests/support/Gates.cpp` (shared with the corpus tests). Every number here was printed by it,
on the m1 subset (`tools/corpus/README.md`, *Subsets*) unless marked: 48 kHz VCTK (40 speakers,
1597 recordings), 44.1 kHz VocalSet sung /i/ and /e/ (18 singers, 302 exercises), 16 kHz
LibriSpeech test-clean (40 speakers, 2620 recordings), the committed tier and synthetic vowels.
The episode and token counts under *Failure cases* were counted from its `--dump` output by a
script outside the repository (the dumps are per hop, so a token there is a run of equal labels).
**Constants were chosen on the `tune` split alone; `holdout` was run once the constants were
fixed and changed none of them.**

### Definitions

- **Detection:** a phoneme token is detected when an event overlaps its labelled span. Gated on
  VCTK (the 48 kHz corpus) and the committed tier; LibriSpeech (nothing above 8 kHz, so its band
  is 4.5–7.2 kHz) is reported.
- **Vowel frames:** 32-sample hops whose centre lies in a vowel label more than 30 ms from every
  sibilant label; *reduced* means more than 0.5 dB of Ess reduction (release tails included, as
  the plan words it); *own S* means the hop's own `S` is over the threshold (the detector's
  decision, without the release tail).
- **Onset cases:** recall of sibilants whose previous label is a vowel; reduced frames in vowels
  whose previous label is a sibilant (after the 30 ms guard).
- **Bright:** vowel frames of sung material (VocalSet, synthetic, the committed VocalSet
  excerpts) at Focus 70; the gate is "at most 0.5 dB" on every frame. The synthetic vowels come in
  two sets of 42: the *tune* set (f0 110 … 880 Hz, ±50 cents at 5.5 Hz) was seen while constants
  were chosen; the *held-out* set (f0 98 … 784 Hz, ±35 cents at 6.2 Hz, other phases) was built
  after the review and only reports.
- **Harsh:** mean Harsh reduction over the hops of sibilant tokens (all six sibilants), Harsh on at
  its defaults. Reported beside it: the share of tokens whose mean (or peak) Harsh reduction is
  over 0.5 dB, the worst speaker, and the mean split into *held* (hops where Harsh keeps the
  target it had before: during an ess, on noise in its band, the warm-up) and *own* (hops where it
  follows the sibilant itself).
- **Level independence:** renders at −10, −20 and −30 dB compared with 0 dB; an event counts when
  `V` is above the body floor (−60 dBFS) in the −30 dB render on every hop from 300 ms before it
  to its end. That is M1's reading of the plan's "above the body floor": the plan names no window,
  and the 300 ms lookback (the longest Auto release, an earlier event's tail) is M1's own (PLAN.md,
  Open 2). Gate: no event appears or disappears, no peak reduction moves by more than 0.5 dB.
  Every event, the floored ones too, is reported beside it (*Gates*).
- **Stream and per file.** VCTK recordings are single sentences, each a cold start for the
  detector, which a vocal track in a session is not. The gates are reported both ways: *stream*
  plays each speaker's recordings back to back (one cold start per speaker), *per file* starts
  every recording cold. Constants were chosen on streams.

### The noise cue: periodicity

At the threshold where /s/ and /z/ both reach 95 % on VCTK tune (T95), with the final constants
but the onset hold (added last; `--stream --set onsetHoldMs=0 --set cue=… --set threshold=…`,
synthetic: the tune set):

| Cue | T95 | Vowel frames reduced | Own S over threshold | VocalSet frames reduced | Synthetic frames reduced |
|---|---|---|---|---|---|
| **(a) periodicity** | −24.9 dB | **23.4 %** | **5.2 %** | **1.9 %** | 52 % |
| (b) flatness | −24.2 dB | 40.0 % | 17.7 % | 50.9 % | 62 % |
| blend | −24.8 dB | 24.3 % | 5.5 % | 13.8 % | 61 % |
| blend, flatness mapping retuned to −3 … −8 dB (best of −3, −4.5, −6 × −8, −12, −16) | −24.8 dB (/z/ 94.9 %) | 23.3 % | 4.9 % | 7.6 % | 61 % |

With flatness's mapping retuned the blend matches periodicity on spoken vowel frames (23.3
against 23.4 %, own `S` 4.9 against 5.2 %). **The choice of periodicity rests on the sung
material:** 1.9 % of VocalSet frames reduced against 7.6 % for the best blend, and 52 against 61 %
of the synthetic frames.

The same order held with the provisional constants (an earlier run, not repeated: 12 dB noise range, 0.6 … 0.85 mapping:
periodicity 26.2 % / 5.8 %, flatness 38.3 % / 15.9 %, blend 29.3 % / 8.2 %, VocalSet 36 %, 65 %,
51 %) and with flatness's ends moved to −4 … −10 dB (37.8 %, VocalSet 49.5 %). /z/ needs the
same threshold with every cue (T95 within 0.7 dB), so /z/ does not choose. **Periodicity is
kept**; flatness and the blend stay in the code behind `DetectorSettings::noiseCue` for
measurement only. On sung vowels the periodicity cue reads harmonic throughout (mean N 0.01–0.03
on five VocalSet exercises); flatness fails on vibrato as M0 predicted.

### Sweeps (tune, streams)

Each line changes one thing from the configuration of its time; "@T95" is at the /s/+/z/ 95 %
threshold, "@default" at −17.5 dB.

| Constant | Values (vowel frames reduced) | Chosen |
|---|---|---|
| `B` averaging / release | 2/20 ms: 28.8 %, own 9.7 %; 3/8: 25.3 %, 5.9 %; **4/5: 24.5 %, 5.1 %** (@T95). Ripple ≤ 0.5 dB holds for 4/5 (0.451–0.459 dB), 4/3 (0.48), 3/5 (0.49–0.50), 1/20 (0.47–0.48) | 4 / 5 ms |
| noise range (Focus 70 %) | 12 dB: 26.2 %, VocalSet 36 %; 18: 25.2 %, 15 %; 24: 24.8 %, 5.5 %; **30: 24.5 %, 2.0 %**; 36: 24.3 %, 1.6 % (@T95) | 30 dB |
| periodicity mapping | 0.60…0.85: 24.5 %, VocalSet 2.0 %; **0.55…0.70: 22.5 %, 1.3 %**; 0.50…0.80: 23.5 %, 1.7 %; 0.60…0.75: 24.0 %; 0.65…0.80: 25.2 % (@T95) | 0.55 … 0.70 |
| body cap | 1 kHz: 7.1 %; 1.5: 6.7 %; **2: 6.6 %**; 2.5: 6.5 %; 3 kHz: 6.4 % (@default, share 0.67); recall within 2 points | min (2 kHz, Detect Low / 2), as planned |
| `V` release | **80 ms: 26.2 %**; 160: 27.9 %; 320: 30.1 % (@T95) | 80 ms |
| candidate level, hold | −30 dB: 27.4 %; −25: 25.4 %; **−20: 26.2 %**; −15: 27.1 %; 500 ms hold: 26.2 % (@T95) | −20 dB, 250 ms |
| rise rule | 1, 2, 4 dB, off: 26.2–26.3 % (@T95) | 2 dB (it matters on synthetic onsets, not on streams) |
| gap hold | none: 25.5 %; 12 dB/2 s: 23.4 %; 15/1: 23.6 %; **20/1: 23.4 %**; 20/2: 22.2 %; 30/1: 23.6 % (@T95) | 20 dB, 1 s (2 s is 1.2 points better; 1 s keeps `V` following a quieter voice) |
| onset hold | 0: 7.35 %, own 0.68 %, /z/ 68.7 %; 20 ms: 6.68 %; **30: 6.60 %, 0.50 %, 68.6 %**; 50: 6.50 %, /z/ 68.4 %; 80: 6.29 %, /z/ 66.9 % (@default); synthetic tune set: recordings reduced 25 → 14, largest 8.0 → 4.8 dB; the held-out set (built after the choice): 26 → 14, 8.0 → 5.6 dB | 30 ms |
| Detect Low | 3 kHz: 10.3 %, /ʃ ʒ tʃ dʒ/ 84.9 %; 3.5: 8.6 %, 80.9 %; 4: 7.5 %, 74.7 %; **4.5: 6.6 %, 69.3 %**; 5: 6.0 %, 64.7 % (@default; VocalSet frames 0.74 % at 3 kHz, 0.12 % at 4.5) | 4.5 kHz, as planned |
| look-ahead, Live | 0, 5, 10 ms and Live: 24.5–24.8 % (@T95) | no effect on these gates |
| Speed | Auto: 24.5 %; fixed 5 ms: 10.8 %; fixed 15 ms: 18.2 %; Auto share 0.25 with 5 … 40 ms: 13.6 % (@T95). @default: Auto 6.6 %, **fixed 5 ms 1.2 % (holdout 1.2 %)**, fixed 15 ms 3.6 % | unchanged (M3); see *Gates* |

The knee (3 dB) is not swept: on these gates it acts as a threshold offset (an event needs
`S` > T + 0.23 dB with a 3 dB knee).

### Threshold ranges and defaults

From the tune histograms (streams), by the plan's own Learn rules (*Learn*): the default
Threshold reduces the median ess by 4 dB and the quietest quarter by none; the default Harsh
Threshold reduces the loudest tenth of voiced frames.

| Largest `S` per token (dB) | p1 | p5 | p25 | p50 | p75 | p90 | p99 |
|---|---|---|---|---|---|---|---|
| VCTK /s/ + /z/ | −29.2 | −23.8 | −17.6 | −13.5 | −9.3 | −4.7 | 8.5 |
| VCTK /s/ | −26.9 | −22.5 | −16.8 | −12.7 | −8.2 | −3.1 | 12.8 |
| LibriSpeech /s/ + /z/ | −23.1 | −18.2 | −11.8 | −7.3 | −2.6 | 2.0 | 11.7 |
| VCTK /s/, per file (cold starts) | −26.9 | −22.5 | −16.8 | −12.6 | −8.2 | −3.0 | 18.7 |

| Vowel frames (dB) | p1 | p10 | p50 | p90 | p99 | p99.5 |
|---|---|---|---|---|---|---|
| VCTK `H − body` | −32.4 | −23.1 | −16.3 | −10.1 | −5.2 | −3.6 |
| VocalSet `H − body` | −29.1 | −16.8 | −8.0 | −0.7 | 4.9 | 5.8 |
| LibriSpeech `H − body` | −34.6 | −21.6 | −13.3 | −5.8 | 0.6 | 2.2 |
| VCTK `S` | −64.4 | −55.0 | −46.3 | −29.1 | −19.6 | −17.3 |

- **Threshold:** max (median − 4, p25) = max (−17.5, −17.6) → **default −17.5 dB**. Range **−36 …
  +18 dB**: 7 dB under VCTK's p1; 5 dB over the streams' p99 of VCTK /s/ (+12.8; /s/ + /z/ +8.5)
  and 6 dB over LibriSpeech's (+11.7). It is **0.7 dB under the cold-start p99 of VCTK /s/
  (+18.7)**: just over 1 % of the /s/ peaks of recordings started cold read above the top. Those
  are the first syllables before `V` knows the voice, not a voice in a session; M0's top (+24 dB)
  would clear them. The user moved the top to +24 dB (Settled 35); M1b set the default to −17.6 dB
  (*M1b*).
- **Harsh Threshold:** VCTK p90 → **default −10 dB**. Range **−36 … +12 dB**: under every corpus's
  p1, 6 dB over belted VocalSet's p99.5.
- A typical ess reads −13.5 dB (Settled 31's "below 0 dB").

### Gates

Defaults (Threshold −17.5 dB, Range 8, Focus 70 %, Detect 4.5–12 kHz, look-ahead 5 ms, Normal,
Speed Auto, Harsh on at −10 dB). **Bold** fails the plan's gate.

| | VCTK tune, stream | **VCTK holdout, stream** | VCTK holdout, per file | Committed tier | Gate |
|---|---|---|---|---|---|
| /s/ detected | **80.4 %** (1125) | **75.7 %** (1067) | **75.9 %** | **64.5 %** (31) | ≥ 95 % |
| /z/ detected | **68.6 %** (910) | **61.5 %** (844) | **61.5 %** | **72.7 %** (11) | ≥ 95 % |
| /ʃ/, /ʒ/, /tʃ/, /dʒ/ | 75.8, 57.1, 76.7, 68.7 % | 76.5, 50.0, 78.4, 53.0 % | 76.5, 50.0, 78.4, 52.0 % | 85.7, –, 33.3, 66.7 % | reported |
| sibilants after a vowel (/s/, /z/) | 79.8, 67.0 % | 75.3, 58.0 % | 75.3, 58.0 % | 61.5, 72.7 % | reported |
| vowel frames reduced | **6.60 %** | **5.79 %** | **6.10 %** | **5.14 %** | ≤ 2 % |
| … by their own `S` | 0.50 % | 0.50 % | 0.49 % | 0.60 % | (diagnostic) |
| … in vowels right after an ess | 24.7 % | 25.2 % | 25.5 % | 10.2 % | reported |
| … in vowels right after a pause | 8.3 % | 6.7 % | 11.5 % | 6.3 % | reported |
| bright, VocalSet / committed sung: frames reduced, largest | **0.118 %, 8.0 dB** | **0.264 %, 8.0 dB** | **0.275 %, 8.0 dB** | **0.34 %, 1.8 dB** | ≤ 0.5 dB |
| bright, synthetic | **14 of 42 reduced, 4.8 dB** (tune set) | **14 of 42, 5.6 dB** (held-out set) | | | ≤ 0.5 dB |
| Harsh during sibilants | 0.145 dB | 0.143 dB | 0.244 dB | 0.184 dB | ≤ 0.5 dB: ok |
| … held / own | 0.122 / 0.022 dB | 0.120 / 0.023 dB | 0.212 / 0.032 dB | 0.176 / 0.008 dB | (diagnostic) |
| … tokens with a mean (peak) over 0.5 dB | 8.2 % (12.3 %) | 7.7 % (11.8 %) | 12.0 % (17.2 %) | 5.5 % (5.5 %) | reported |
| … worst speaker: mean, its tokens over 0.5 dB | p334: 0.639 dB, 32.8 % | p317: 0.550 dB, 32.5 % | p317: 0.634 dB, 35.0 % | p311: 0.710 dB, 20.0 % | reported |
| level independence, events above the floor (excluded): list changes, largest change | 1408 (1529): 0, 0.000 dB | 1163 (1356): 0, 0.000 dB | 1113 (2181): 0, 0.000 dB | 31 (10): 0, 0.000 dB | ok, on these events |
| … every event: list changes, largest change | 1121 of 8859, 7.48 dB | 922 of 7580, 7.45 dB | 3251 of 9977, 7.49 dB | 3 of 124, 6.61 dB | reported (Open 2) |
| /s/, /z/ detected at −10, −20, −30 dB | 80.4, 79.9, 73.3; 68.6, 68.6, 62.0 % | 75.6, 75.2, 71.1; 61.5, 61.5, 55.9 % | | | reported |

LibriSpeech (reported): tune /s/ 96.3 %, /z/ 89.6 %, vowel frames 10.3 %; holdout 93.1 %, 84.8 %,
11.2 %; level independence 0–2 changes per half at file starts (0.07–0.64 s in), largest
5.2 dB. Per file, VCTK tune: /s/ 80.4 %, /z/ 68.5 %, vowel frames 6.96 % (after a pause 17.4 %
against 8.3 % in streams: the cold starts).

**Level independence passes only on the events its rule keeps.** In the −30 dB render VCTK's body
sits at a median of −53.6 dBFS in vowels (holdout streams; −61.1 … −48.7 dBFS per speaker), within
a few dB of the −60 dBFS floor, so the rule leaves out
52–54 % of the streams' events (66 % per file). Over every event the gain changes the event list in
about one comparison in eight (one in three per file) and moves a peak reduction by up to 7.5 dB, and recall at −30 dB
falls by 4.6–7.1 points (/s/, /z/; table). The gap hold is relative and does not depend on the
gain; the absolute floor does, wherever `V` is under it. Options, measured on the streams (holdout;
tune in brackets), for the user (PLAN.md, Open 2):

- *Start every recording at the same level* (median `V` in vowels at −20 dBFS) before the 0 …
  −30 dB sweep: 904 events excluded (965); every event 761 of 7778 changes, 7.46 dB (856 of 9052,
  7.47 dB).
- *Narrow the claim to 0 … −20 dB*: 569 excluded (737); every event 368 of 5050, 7.43 dB (454 of
  5908, 7.48 dB).
- *Lower the floor*: at −80 dBFS 450 excluded (528), every event 397 of 7956 (364 of 9139), at
  −90 dBFS 148 of 7949 (132 of 9116); detection does not move and streamed vowel frames rise 5.79 →
  6.06 % (6.60 → 6.76 %), but per file, where the floor guards cold starts, they rise 6.10 → 8.52 %
  (6.96 → 8.67 %) at −80 dBFS. At −100 dBFS an eligible event moves by up to 0.002 dB (5.5 dB),
  per file by up to 2.9 dB (4.3 dB).

None leaves every event unchanged: the largest change over every event stays 7.4–7.5 dB in each.

**The Harsh gate passes as a pooled mean** (0.14 dB over every sibilant hop) but not evenly: 7.7–8.2 %
of sibilant tokens get more than 0.5 dB on average, and one speaker in each half averages more
than the gate (tune p334 0.64 dB, holdout p317 0.55 dB, a third of their tokens over 0.5 dB). Most
of it is held (0.120 of 0.143 dB on holdout): the reduction Harsh had on the vowel before, kept
through the ess as the plan's hold asks, not the ess's own energy (0.023 dB). Whether the gate is
the pooled mean, a bound per token or per speaker, and whether held reduction counts, is for the
user (PLAN.md, Open 2).

**Trade-off** (VCTK, streams, Speed Auto; the threshold is the only change):

| Threshold | −30 | −27 | −24 | −21 | **−17.5** | −15 | −12 | −9 | −6 |
|---|---|---|---|---|---|---|---|---|---|
| tune /s/, /z/ | 99.7, 99.2 | 99.0, 97.3 | 96.9, 93.8 | 92.4, 85.3 | 80.4, 68.6 | 64.3, 51.3 | 45.2, 31.2 | 29.1, 17.0 | 16.3, 7.8 |
| tune vowel frames | 39.2 % | 28.6 % | 19.0 % | 11.8 % | 6.6 % | 4.2 % | 2.3 % | 1.1 % | 0.6 % |
| holdout /s/, /z/ | 100, 99.3 | 99.9, 98.3 | 98.3, 92.9 | 92.8, 82.6 | 75.7, 61.5 | 59.6, 44.8 | 38.9, 26.4 | 23.8, 12.6 | 13.2, 5.6 |
| holdout vowel frames | 36.3 % | 25.8 % | 17.4 % | 11.1 % | 5.8 % | 3.5 % | 1.9 % | 0.9 % | 0.6 % |

**No threshold passes both the detection and the vowel-frame gate on VCTK.** /s/ and /z/ at 95 %
need about −24.5 dB, where 17–19 % of vowel frames are reduced; 2 % of vowel frames allows about
−12 dB, where /s/ is at 39–45 % and /z/ at 26–31 %. With a fixed 5 ms release instead of Speed
Auto the vowel-frame gate passes at the default (1.22 % tune, 1.15 % holdout) and detection barely
moves (79.3 / 67.8 % tune, 74.8 / 60.9 % holdout): the reductions' release tails, not the
detector's decisions (0.50 %), make the vowel-frame number.

**Per speaker** (VCTK streams, /s/, /z/, vowel frames reduced; min / median / max): tune 25.0 /
90.4 / 100 %, 12.5 / 70.4 / 100 %, 1.2 / 6.1 / 13.0 %; holdout 42.9 / 78.5 / 100 %, 23.5 / 55.2 /
100 %, 1.8 / 4.2 / 16.1 %. 6 of 20 tune and 4 of 20 holdout speakers reach 95 % on /s/. The
speakers whose esses read low against their own voice (tune p263, p304, p323, p364; holdout p248,
p261, p347, p376) are the ones a fixed relative threshold leaves alone; the speakers with the
most reduced vowel frames (p238, p249, p297; p336, p340) have bright esses and are reduced most.
Learn (M3) sets the threshold per voice for this reason.

### Failure cases

- **Vowel frames after voiceless and alveolar stops.** Of the vowel frames whose own `S` is over
  the threshold (holdout), 81 % follow a consonant (/t/ 29 %, /d/ 16 %, /n/ 8 %, /k/ 5 %), 69 % lie
  in the vowel's first 50 ms and 100 % read noise-like: the stop's burst and aspiration, labelled
  as vowel by the aligner and physically noise in the band. Of the events that overlap no
  sibilant (tune streams: 1154 of 2937), the label they overlap most is a pause (`sil`, 256), then
  /t/ (181), /ɪ/ (119), /ʌ/ (100).
- **Release tails.** Vowels right after an ess have 25 % of their frames reduced past the 30 ms
  guard (above: Speed Auto). Recordings with the most reduced vowel frames: p238, p297, p249
  (tune; largest 8 dB in p238_004 at 3.47 s, p297_005 at 2.30 s), p336, p265, p340 (holdout;
  p336_001 at 0.98 s, p265_182 at 3.68 s).
- **Missed esses** are mostly quiet ones. Of the 577 missed /s/ /z/ tokens in the holdout streams'
  dumps (the gate counts 584), 555 have frication in the band and a label longer than the
  aligner's 30 ms minimum; their largest `S` has a median of −19.8 dB, 2.3 dB under the threshold
  (detected tokens −12.2 dB), the cue reads them as noise (median of the token's mean `N` 0.87),
  and they are a little shorter (median 90 against 100 ms). The highest of them read −17.3 dB,
  inside the knee, where the reduction stays under the event's 0.5 dB; the lowest are /z/ of p376,
  p302 and p345 at −34 … −28 dB. The lowest-`S` misses in the tool's list are label errors: p274_372
  at 2.50 s /z/ is a 30 ms label 35 dB under `V` with no frication near it; p265_055 at 5.24 s /s/
  lies after the frication of *terrorists* (5.10–5.22 s, inside the label /t/, where `S` reaches
  −17.5 dB). 22 of the 577 look like that (a 30 ms label, or `B − V` never over −30 dB).
- **Sung vowels**: the periodicity cue drops for a few tens of ms inside sustained and gliding
  notes, not at note onsets. The 18 VocalSet streams (both halves) hold 67 episodes of 2 dB or more
  in vowel labels: 61 start more than 500 ms after the last body rise; against the
  Annotated-VocalSet note files, 21 start inside a transition between notes, 43 inside a sounding
  note and 3 outside both; only 8 lie within 50 ms of a note's first sound, 8 within 150 ms of the
  vowel label's start, and 4 on a body more than 20 dB under the singer's median `V` (breaths and
  gaps). At the start of 66 of them the cue reads noise (`N` ≥ 0.5). Example, m11 (holdout) at
  27.27 s into its stream, a steady sung /i/ with `B − V` −8 … −10 dB: ρ falls from 0.95 to about
  0.4 for ≈ 35 ms, `N` goes to 1, `S` to −8 dB and the reduction to 8 dB. The labels give one
  vowel span per phrase (the note files' notes and transitions are merged), so a gate per note
  needs the note files. The committed f2 scale: 1.8 dB within its first 0.25 s (a cold start, the
  excerpt cut mid-scale), nothing after.
- **Synthetic**: every flat-spectrum vowel (harmonics of equal amplitude to 12 kHz) is reduced
  through its steady state (`S` about −15 dB, 2.5 dB over the threshold) and most at its onset (up
  to 4.8 dB at 0.30–0.31 s; held-out set 5.6 dB): `B − V` reads +4.4 … +6.0 dB, 21 dB of noise
  range takes it to −15 … −16 dB. Belted /i/ in VocalSet reads `B − V` −10 … −13 dB. Spectra
  falling 3 or 6 dB per octave pass in both sets, onsets included.

### Proposed gate revisions (for the user to decide)

None is applied; the gates in `PLAN.md` stand and fail as above.

1. **Vowel frames:** count the detector's decisions (own `S`, 0.50 % on both halves) and give the
   reduction's release its own gate in M2/M3 with Speed; or keep the gate and let M3 choose Speed
   Auto so that it passes (a fixed 5 ms release passes at 1.2 %). Either way, consider a 50 ms
   guard after voiceless stops' releases, as the 30 ms guard round sibilants: the frames there are
   aspiration.
2. **Detection:** 95 % of /s/ and /z/ at one default threshold contradicts ≤ 2 % of vowel frames on
   VCTK (trade-off above) and the plan's own Learn rule (which leaves the quietest quarter
   alone). Gate recall at the threshold Learn sets per speaker (M3), or gate a lower recall at the
   default (measured: 75.7 / 61.5 % on holdout).
3. **Bright** (revised after the review): the earlier proposal, to gate sung frames past a note's
   first 50 ms, is **withdrawn**. Only 8 of the 67 VocalSet episodes lie there, and the labels
   cannot measure it. The failure is the periodicity cue dropping inside sustained and gliding
   notes, a detector problem for M3 (for example keeping `N` harmonic while the body is steady
   and the cue read harmonic just before), not a gate to move. What remains for the user: the
   synthetic flat spectrum (0 dB per octave to 12 kHz) fails in both sets on its own, and no voice
   has that spectrum; whether it belongs in the gate (−3 and −6 dB per octave pass).
4. **Level independence:** the gate holds only on the events M1's eligibility rule keeps (46–48 %
   of the streams' events). Choose what the gate means: keep the rule and report the share;
   normalise each recording first; narrow it to 0 … −20 dB; or lower the floor (it trades against
   cold-start vowel frames). Numbers for each: *Gates*, Level independence.
5. **Harsh:** choose the reading: the pooled mean (passes, 0.14 dB), a bound per token (7.7–8.2 %
   of tokens over 0.5 dB) or per speaker (one per half over 0.5 dB), with or without the held
   reduction (most of it).
6. **Threshold top:** +18 dB is frozen but lies 0.7 dB under the cold-start p99 of VCTK /s/
   (*Threshold ranges*); confirm it, or move it to +24 dB before anything ships. (Decided: +24 dB,
   Settled 35; the user took 1, 2, 4 and 6 in Settled 34–35, *M1b*.)

### Not verified

- Sung sibilants (no labelled source, `tools/corpus/README.md`).
- Live latency on the corpus beyond one run (no effect on these gates, above); look-ahead was not
  swept for timing against the labels.
- The flatness cue on its own with a re-tuned frame or noise range: it lost by 17 points of vowel
  frames and 49 points of VocalSet frames; only its mapping was retuned, inside the blend (*The
  noise cue*).
- Rounding across compilers: the corpus tests' bounds leave two tokens and about 1.5 points of
  margin; Windows and macOS were not run here.

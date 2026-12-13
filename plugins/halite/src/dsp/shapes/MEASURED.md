# Reduction: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured (M2 core, 2026-11-14)

`HaliteTests_reduction`, 48 kHz unless stated.

- **Identity: pass.** Vowels, sines (110, 440, 1000 Hz), pink noise under the threshold (both bands
  at 0 dB; it reads about −5 dB) and silence, in Split, Wide and Spectral (Split in Live), every
  stereo mode, Normal and Live, Harsh off and on, mixed block sizes: the aligned input bit for bit,
  no event. Also a mono bus with a stereo key, Shape and Stereo changes with denormals in the input,
  and processor-level runs at 44.1–192 kHz (both Ranges 0).
- **Reduction accuracy, Wide: the chain applies what the detector asks.** What B loses is the
  detector's mean reduction within 0.03–0.07 dB. **End to end the gate fails by 0.06–0.07 dB:**
  the ess comes out 0.56–0.57 dB under the threshold, because the shaped reduction is about
  0.5 dB larger than the mean target (instant attack, look-ahead maximum and a slower release
  follow the peaks of S's 0.45 dB ripple: 0.54 dB over the target at Speed Auto, 0.17 dB with a
  fixed 5 ms release, 0.65 dB with 200 ms). That is Speed's, M3.
- **Split near Nyquist: pass** (`split/NOTES.md`): the real filter within 0.5 dB of the analog bell
  and shelf up to 0.45 · fs, worst +0.283 dB (bell) and −0.134 dB (shelf) at 44.1 kHz, +0.162 dB
  for the Harsh bell; at most +0.290 dB at any rate 44.1–192 kHz.
- **Reduction accuracy, Split: fails** (the bell's shape; `split/NOTES.md`, *Options*): the ess comes
  out +0.19, +0.93, +2.63, +4.76 dB over the threshold at 3, 6, 12, 18 dB over (Range 8, 8, 24, 24),
  against +0.45, +1.40, +3.58, +6.12 with the provisional bilinear bell; 3 dB over passes.
- **Harsh accuracy: fails from about 9 dB over** (the bell, in Split and Wide alike): +0.13 / +0.37 dB
  at 3 / 6 dB over (Range 4: pass), +0.77 at 9 dB and +1.36 at 15 dB over (Range 12).
- **Collateral: fails** for both bands outside their bands, a little more than with the cramped
  bilinear bell (Ess at 8 dB: −0.19 dB at 1 kHz, −0.99 at 2.25 kHz; `split/NOTES.md`).
- **Clicks, Normal: pass**, worst −61.1 dB (Wide, Stereo through all four modes; −74.6 dB since
  each lane reads its own mode's reductions, *After the review*); Spectral at worst −75.3 dB; Shape −76.1, Detection −76.1, Bypass −76.7, Output −70.8, Threshold
  −73.6, Range −74.9, Detect −73.4, Look-ahead −74.6, Harsh −78.0, Listen −75.2; the sines' own
  −78.8. On a 330 Hz sine Split's band cut is almost invisible (0.01 dB there), so for Split the
  gate checks the mechanisms, not the cut.
- **Clicks, Live:** every case under −60 dB but Wide with Detect Low and High automated every block
  (−59.2 dB): without look-ahead a target that jumps lands within two hops (*Open*).
- **Latency:** reported equals measured, every shape and rate 44.1–192 kHz, both settings.
- **Blocks:** 1, 32, 33, 4096 and mixed sizes give the 512-sample render bit for bit (Split, Wide,
  Spectral, Normal, Live, Harsh on, Unlinked).
- **Allocation:** none in `processBlock` with every parameter and the latency setting changing,
  nor in the chain with every cue, shape, Listen, bypass, block length 1–4096 and a transport that
  starts, stops and jumps.
- **Spectral** (`spectral/NOTES.md`, *Measured*): identity, latency, blocks, collateral, clicks and
  the Warm-up gate pass; accuracy as Wide's up to 12 dB, short of the deepest cuts.
- **CPU** (`taskset -c 2 HaliteTests_reduction "[.perf]"`, 512-sample blocks, load average 4.8;
  detector included; the matched Split filter): 48 kHz stereo Split Linked 0.338 %, with Harsh
  0.542 %; Wide 0.227 / 0.428 %; Unlinked about the same; Mid 0.192 / 0.292 %; a Shape crossfade
  running all the time 0.612 % (Harsh on). Split's worst cases: an ess all the time 0.370 %, Detect
  swept every block with it 0.416 % (`split/NOTES.md`, *CPU*). 96 kHz: Split 0.626 / 0.983 %,
  crossfading 1.126 %, worst 0.758 %. Budget (≤ 0.5 %, Harsh ≤ +0.3 %, fade ≤ 2 %, doubled at
  96 kHz): within.
- **Mutations:** eight single-line mutations of the chain, lanes, track, fades and filter (Live's
  hop offset, the hop index, the side's decode sign, the Unlinked index, the output's exact
  comparison, the raised cosine, the depth snap, the bell's mix) each fail at least one test; the
  exact comparison survived until the identity test through crossfades with denormals was added.
  The matched filter: 13 of 14 caught (`split/NOTES.md`).

## Measured (M2 gates, 2026-11-14)

The gates M2 still owed after its three builds: the reduction gates on real material, the golden
renders, the family gates through the processor and the CPU budget at every rate. No DSP changed in
this round (the budget holds everywhere, so nothing was optimised).

### Real material (`HaliteMeasure --reduction`)

Every event the detector finds (on the input, with its plugin constants and the default settings,
Voice, Speed Auto), run through each shape; per event, on the energy of the detector's own band
filter (`tools/measure/Reduction.cpp`):

- *asked*: what the shaped reduction takes off that energy over the event; *lost*: what the output
  lost. Lost − asked is the chain's **fidelity**.
- *landing*: over the event's hops whose target is over 0.5 dB, the energy the output kept against
  the energy cut hop by hop by exactly the target. 0 puts the ess at the threshold, Range permitting:
  the accuracy gate's reading on material whose esses do not hold still. It includes the detector's
  ballistics (the shaped reduction against the target), as the synthetic gate does.
- *below* / *above*: of the third octaves from 200 Hz to a third of an octave under the band, and
  from a third over it to 0.45 fs, the one that changed most during the event (Hann spectra of about
  43 ms): the collateral gate's reading.
- *reach*: the share of the band filter's energy in bins outside the band (the filter's 12 dB/oct
  skirts count it, no in-band cut touches it), and so the most a cut inside the band, at most Range
  per bin, can take off that energy.
- The Harsh band: the same per episode (hops it cuts by more than 0.5 dB), leaving out episodes with
  any Ess depth the chain applies within 60 ms (first built with 20 ms and Ess over 0.01 dB: Spectral's
  Harsh then read up to −4.5 dB *above* its band, all of it 23–106 ms from an Ess release tail, which
  in Spectral still cuts the Ess band's loudest bins; with the wider rule that reading is 0.000 dB).
- Listen Removed: two renders, Output and Removed, Harsh on, against the aligned input.

The m1 tune split, each speaker's recordings back to back (`--stream --jobs 2`, 74 s, 0.55 GB at
most); the gate wants every event within ±0.5 dB (accuracy) and 0.1 dB (collateral). Median [p5,
p95], share within the gate:

| VCTK tune (2409 events, 2925 s) | Lost − asked | Landing | Below / above the band |
|---|---|---|---|
| Wide | −0.07 [−0.32, +0.01], 97.9 % | −0.26 [−1.12, +0.07], 72.5 % | (Wide cuts everything) |
| Split | −0.93 [−3.01, −0.17], 26.5 % | +0.64 [−0.09, +3.25], 42.6 % | −0.45 / −0.64 dB median, worst −1.90 / −1.81; 5.7 / 5.2 % |
| Spectral | −0.46 [−3.92, −0.02], 52.3 % | +0.18 [−0.55, +4.32], 56.5 % | 0.000 on every event |
| Spectral within its reach (1301) | −0.22 [−0.80, −0.01], 83.2 % | −0.05 [−0.62, +0.67], 81.4 % | 0.000 |

- **Reach:** during VCTK's esses a median 20.1 % of the band filter's energy lies outside the band
  (p90 74.2 %, /ʃ/-like and low events nearly all of it); 46 % of the events ask more than an in-band
  cut can take (reach median 4.8 dB, p10 1.1 dB). That is *Open* 4's "deepest cuts", and on real
  speech it is not a corner case: it is most of Spectral's shortfall. Within its reach Spectral
  loses what is asked within 0.5 dB on 83 % of events (synthetic: within 0.07 dB); what holds the
  rest back (the Voice floor, the frame's depth at its centre) was not separated.
- **Split** loses about 70 % of the ask in dB (the bell's shape, *Open* 3), and its skirts reach
  outside the band during 94 % of the events.
- **Wide** applies what is asked within 0.5 dB on 97.9 % of events (worst −1.04 dB, not analysed
  further); it lands 0.26 dB under the threshold at the median, Speed Auto's ballistics.
- **VocalSet tune** (18 events in 1431 s of belted and sung vowels): Wide −0.10 / −0.06, Split −0.41 /
  +0.26, Spectral −0.28 / +0.15 dB (lost − asked / landing medians); Spectral's collateral 0.000.
- **Harsh band** (VCTK 669 episodes, 1037 left out near esses; VocalSet 666, 8 left out): Split and
  Wide (the same bell) lose 0.69 / 0.58 dB less than asked at the median and land +0.51 / +0.42 dB
  over; their skirts move the outside by −0.19 / −0.23 dB at the median. Spectral −0.40 / −0.27 and
  +0.31 / +0.15, collateral 0.000; 60.9 % (VCTK) of the Harsh band filter's energy lies outside its
  1-octave band, so 70.6 % of episodes ask more than an in-band cut can take; within its reach, lost −
  asked −0.06 dB (99.0 % within 0.5 dB).
- **Listen Removed: pass.** out + removed = dry within 2.98·10⁻⁸ (−150.5 dBFS, half an ulp of the
  loudest sample) on 140 M samples per shape (VCTK) and 63 M (VocalSet); 0.2–2.3 % of samples not
  bit-exact (out = dry − removed is rounded once).
- **Committed tier** (40 events, 34.5 s, cold starts): Wide −0.05 / −0.21 dB (100 % / 87.5 %), Split
  −0.95 / +0.72, Spectral −0.32 / +0.11 (within its reach, 19 events: −0.15 / −0.07, 94.7 %); 52.5 %
  ask beyond Spectral's reach. Live (Split, Wide): Wide −0.13 / +0.02 dB, 95 % / 82.5 %. Allround
  (−36 dBFS): Wide −0.04 / −0.31 dB. Null test pass in all three.

### Golden renders (`tests/reduction/GoldenTests.cpp`, `[golden]`)

Two committed excerpts back to back (VCTK p251 251, then p225 033; 6.06 s, 48 kHz mono) through the
chain in every Shape × Detection × band (Ess only, Ess and Harsh): 12 files in `tests/golden`, each
two half-second windows of the output (2.0 s: the Harsh band acting, Spectral's target still
learning; 5.0 s: the second speaker's strongest esses), 192 KB each, 2.3 MB in all, as Mulberry's.
Fixed settings, not the defaults (Voice −17.6 dB, Allround −36 dBFS, Range 8, Harsh −10 dB / −30
dBFS, Range 4, Speed Auto), so M3's defaults do not move them. **Recorded once, 2026-11-14, for the
sound M2 intends** (the matched Split filter, Spectral with its −8 dB/oct neutral curve).
The error is measured against what the golden render removes (the removed part is 20–40 dB under
the voice), gate −60 dB; the whole render runs every time. Each Ess-and-Harsh file differs from its Ess-only sibling
by −46 to −51 dBFS RMS. Changing Spectral's gain smoothing from 2.5 to 3.0 ms, the one mutation
of M2 Spectral no gate caught, fails it at −40 dB. A missing file fails (after the review: it only
warned). The files adapt CC BY 4.0 recordings and say so (`tests/golden/ATTRIBUTION.md`). Bit for bit on this machine; on Windows and macOS
(other compilers, FMA contraction, libm) not verified.

### Family gates (`HaliteTests "[family]"`, through the processor, reducing)

- **Channel layouts: pass.** Mono and stereo main, key off, mono or stereo, every shape: the voice
  is cut in its esses and untouched before them; with Key internal, white noise on the key bus
  changes nothing (bit for bit against a silent key); with Key external an esses-free main bus is
  cut where the key has its esses, and with no key bus it falls back and removes nothing.
- A stereo bus carrying one signal twice gives the mono bus's output on both channels **bit for
  bit**, Linked and Unlinked, every shape (Spectral Linked judges both channels' summed power).
- **Rates: pass.** Latency reported equals measured through the processor, every shape, 44.1–192
  kHz, Normal and Live; accuracy across rates (`HaliteTests_reduction "[rates]"`, 6 dB over, Range 8):

  | Rate (kHz) | Wide: asked / lost / landing | Split | Spectral |
  |---|---|---|---|
  | 44.1 | 6.56 / 6.54 / −0.57 | 6.56 / 5.10 / +0.91 | 6.56 / 6.56 / −0.56 |
  | 48 | 6.55 / 6.52 / −0.56 | 6.55 / 5.09 / +0.93 | 6.55 / 6.52 / −0.57 |
  | 88.2 | 6.66 / 6.63 / −0.64 | 6.66 / 5.15 / +0.83 | 6.66 / 6.60 / −0.59 |
  | 96 | 6.63 / 6.58 / −0.56 | 6.63 / 5.10 / +0.87 | 6.63 / 6.59 / −0.52 |
  | 176.4 | 6.56 / 6.55 / −0.51 | 6.56 / 5.05 / +0.98 | 6.56 / 6.48 / −0.47 |
  | 192 | 6.45 / 6.44 / −0.45 | 6.45 / 4.97 / +1.02 | 6.45 / 6.44 / −0.46 |

  (dB; "asked" is the detector's mean reduction, "lost" what B lost, "landing" S over the threshold
  out against the gate's expectation.) The gate: Wide and Spectral lose the ask within 0.1 dB, every
  shape's lost − asked within 0.1 dB and its landing within 0.15 dB of 48 kHz's.
- **Block sizes: pass.** 1, 2, 3, 64, 333, 4096 and a mixed run give the 512-sample render bit for
  bit through the processor, every shape, Normal and Live, Harsh on, Unlinked, stereo key.
- **State: pass.** A restored state (a non-default setting, every shape, Normal and Live) renders bit
  for bit what the saved instance rendered.
- **Bit-identical offline renders: pass.** A second instance, a second prepareToPlay and a reset()
  each render the first render bit for bit, every shape, Normal and Live, 44.1 and 96 kHz.
- **Every parameter is heard: pass** (new): each of the 25 parameters, with its mode on (Allround for
  the absolute thresholds, a fixed release for the releases, Harsh on for Harsh's), changes the
  output; the test also checks that it names every parameter. Without it, a parameter the processor
  never read passed every test (measured: look-ahead fixed at 5 ms survived the whole of
  `HaliteTests`).
- **Mutations:** 6 single-line mutations against these gates (reset() keeping the detector, the
  processor dropping the key, the latency mode not saved, look-ahead, Harsh release and Key HPF not
  read) are each caught; the look-ahead one only once the parameter gate existed.

### CPU (`taskset -c 2 HaliteTests_reduction "[.perf]"`)

% of one core, stereo, detector included, 512-sample blocks, fastest of 5 passes over 10 s; budget at
48 kHz (PLAN.md, Performance budget), ×2 at 88.2/96 and ×4 at 176.4/192 kHz; the crossfade rows ask
for a new Shape every 30 ms (two shapes running all the time: a lane fading or waiting to); "Worst"
rows run an ess, harshness, or both bands at once (an ess 0.4 s of every 0.5 s over a swelling
resonance: Harsh holds its cut through each ess, both cutting in 96 % of the blocks) all the time.
Re-measured after the review's fixes (load average 3.4–5.2): **all 168 readings within budget**; the
closest, Split with Detect swept every block over an ess that never stops, 84 % at 48 kHz (0.421 %);
both bands at once 0.564 % (Split, budget 0.8) and 0.919 % (Spectral Linked, 1.8).

| Case | Budget | 44.1 kHz | 48.0 kHz | 88.2 kHz | 96.0 kHz | 176.4 kHz | 192.0 kHz |
|---|---|---|---|---|---|---|---|
| Split, Linked | 0.5 | 0.327 | 0.343 | 0.595 | 0.631 | 1.127 | 1.209 |
| Split, Unlinked | 0.5 | 0.329 | 0.346 | 0.592 | 0.641 | 1.152 | 1.237 |
| Split, Mid | 0.5 | 0.188 | 0.197 | 0.341 | 0.367 | 0.659 | 0.705 |
| Split, Linked, Live | 0.5 | 0.325 | 0.340 | 0.582 | 0.627 | 1.110 | 1.187 |
| Wide, Linked | 0.5 | 0.227 | 0.233 | 0.388 | 0.417 | 0.730 | 0.776 |
| Wide, Unlinked | 0.5 | 0.229 | 0.236 | 0.394 | 0.426 | 0.755 | 0.806 |
| Spectral, Linked | 1.5 | 0.603 | 0.638 | 1.083 | 1.171 | 2.086 | 2.262 |
| Spectral, Mid | 1.5 | 0.352 | 0.370 | 0.609 | 0.654 | 1.144 | 1.235 |
| Spectral, Unlinked (two Stfts) | 2.5 | 0.706 | 0.741 | 1.208 | 1.306 | 2.279 | 2.466 |
| Harsh's share: Split, Linked | 0.3 | 0.193 | 0.201 | 0.327 | 0.352 | 0.630 | 0.662 |
| Harsh's share: Wide, Linked | 0.3 | 0.193 | 0.205 | 0.327 | 0.353 | 0.634 | 0.664 |
| Harsh's share: Spectral, Linked | 0.3 | 0.156 | 0.159 | 0.271 | 0.268 | 0.505 | 0.500 |
| Harsh's share: Spectral, Unlinked | 0.3 | 0.155 | 0.159 | 0.252 | 0.274 | 0.500 | 0.488 |
| Split, Linked, Harsh on | 0.8 | 0.521 | 0.544 | 0.914 | 0.986 | 1.758 | 1.868 |
| Spectral, Linked, Harsh on | 1.8 | 0.760 | 0.795 | 1.334 | 1.441 | 2.588 | 2.759 |
| Spectral, Unlinked, Harsh on | 2.8 | 0.862 | 0.901 | 1.461 | 1.575 | 2.775 | 2.968 |
| Crossfade all the time: Split <-> Wide, Harsh on | 2.0 | 0.599 | 0.649 | 1.101 | 1.195 | 2.183 | 2.320 |
| Crossfade all the time: Spectral <-> Split, Linked, Harsh on | 2.0 | 0.831 | 0.903 | 1.542 | 1.650 | 3.045 | 3.245 |
| Crossfade all the time: Spectral <-> Split, Unlinked, Harsh on | 2.5 | 0.910 | 1.000 | 1.659 | 1.774 | 3.220 | 3.436 |
| Worst: Split, an ess all the time, Harsh on | 0.8 | 0.549 | 0.574 | 0.956 | 1.021 | 1.773 | 1.917 |
| Worst: Split, harshness all the time | 0.8 | 0.457 | 0.478 | 0.794 | 0.848 | 1.492 | 1.586 |
| Worst: Split, both bands cutting | 0.8 | 0.539 | 0.564 | 0.933 | 1.007 | 1.767 | 1.884 |
| Worst: Split, Detect swept every block, an ess all the time | 0.5 | 0.401 | 0.421 | 0.715 | 0.771 | 1.291 | 1.364 |
| Worst: Wide, Detect swept every block, an ess all the time | 0.5 | 0.257 | 0.265 | 0.424 | 0.455 | 0.777 | 0.823 |
| Worst: Spectral, Linked, an ess all the time, Harsh on | 1.8 | 0.853 | 0.894 | 1.442 | 1.554 | 2.697 | 2.905 |
| Worst: Spectral, Unlinked, an ess all the time, Harsh on | 2.8 | 1.004 | 1.047 | 1.610 | 1.731 | 2.920 | 3.157 |
| Worst: Spectral, Linked, both bands cutting | 1.8 | 0.872 | 0.919 | 1.584 | 1.713 | 3.094 | 3.349 |
| Worst: Spectral, Unlinked, both bands cutting | 2.8 | 0.944 | 0.994 | 1.684 | 1.817 | 3.261 | 3.539 |

The crossfade rows fell from 1.143 / 1.287 % (48 kHz, before the review) to 0.903 / 1.000 %: a
Spectral lane no longer replays three frames when it starts. The same run reports each case's
costliest 512-sample block, as a share of the block's duration (in wall time, the smallest of the
five passes' largest): at most 1.44 % at 48 kHz, 3.39 % at 96 kHz and 10.06 % at 192 kHz (Spectral
Unlinked, whose every block runs a frame there); as first built, a crossfade row's block that started
Spectral ran 12 frames at once.

# Spectral: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured (M2 Spectral, 2026-11-14)

`HaliteTests_reduction`, 48 kHz unless stated.

- **Identity: pass.** Every idle signal of `../NOTES.md`'s identity gate, now through the real
  Spectral, every stereo mode and block size: the aligned input bit for bit. Outside events,
  exactly unchanged: with one ess at 1.0 … 1.15 s (fixed 40 ms release) the output differs from the
  aligned input only between 0.992 and 1.715 s of input (the look-ahead's ramp less half a frame,
  the release's tail to its −120 dB snap and half a frame), bit for bit elsewhere, Harsh off or on.
- **Latency:** reported = measured at 44.1, 48, 88.2, 96, 176.4 and 192 kHz (one frame).
- **Blocks:** 1, 32, 33, 4096 and mixed sizes give the 512-sample render bit for bit (44.1 kHz,
  Harsh on, Unlinked).
- **The band loses what is asked** (noise inside the band, so its skirts hold nothing): 2.97, 7.96
  and 19.99 dB of `B` for 3, 8 and 20 dB; sines at 2 and 15 kHz move by under 0.004 dB.
- **Accuracy** (the gate: the ess at the threshold ± 0.5 dB, Range permitting; as the detector
  reads the output), and what `B` lost against the detector's mean reduction:

  | Over (Range) | Spectral out | B lost / reduction | Wide out | Split out |
  |---|---|---|---|---|
  | 3 (8) | −0.52 | 3.48 / 3.55 | −0.56 | +0.19 |
  | 6 (8) | −0.57 | 6.52 / 6.55 | −0.56 | +0.93 |
  | 12 (8) | +4.74 (gate +4) | 7.26 / 8.00 | +4.00 | +5.82 |
  | 6 (24) | −0.51 | 6.48 / 6.55 | −0.56 | +0.93 |
  | 12 (24) | −0.63 | 12.61 / 12.56 | −0.57 | +2.63 |
  | 18 (24) | +3.95 | 14.01 / 18.55 | −0.57 | +4.76 |

  Up to 12 dB the band loses the detector's reduction within 0.07 dB (gate, `"[accuracy]"`), and
  the ess ends where Wide's does: under the threshold by the detector's ballistics at Speed Auto
  (0.54 dB, `../NOTES.md`), **fail by 0.01–0.13 dB**, for M3. Range 8 at 12 over and 18 over
  **fail**: 3.55 % of the test ess's `B` lies in bins outside the band (its own skirts past the
  edges, through the detector's 12 dB/oct filter), so no in-band cut takes more than 14.5 dB off it
  (14.1 dB at Range 24).
- **Harsh accuracy** (the detector's `H`; in brackets what the band's power lost against the
  reduction): +0.13 → −0.36 dB at 3 over (3.21 / 3.17 dB), +0.01 at 6 over (Range 4), −0.51 at 9 over
  (9.25 / 9.17), +0.01 at 15 over (Range 12): the power is within 0.08 dB of the ask, but `H`, fast
  to rise and slow to fall, reads 0.15–0.25 dB more loss once the resonance is cut more than the
  band's edges (its crest changes). The gate as read **fails at 9 over by 0.01 dB**; Split and Wide
  +0.77.
- **Collateral: pass.** Ess at 8 dB: at most 0.002 dB anywhere outside the band (250 Hz … 3572 Hz,
  13 … 19 kHz; −6.05 dB at both edge bins, −8.00 at 7348 Hz); Harsh at 4 dB: at most 0.001 dB outside
  (−0.82 dB at its low edge, −4.00 at 3.2 kHz). Split: −0.99 dB at 2.25 kHz. Those sines sit outside
  the band, which held nothing on the main input to cut; the gate now puts noise in the band too
  (after the review: the band loses 6.2 dB of it as the detector's band filter weighs it; 7.0 as
  first written here, corrected when M2b re-ran the report) and reads
  15119 and 19000 Hz: at most 0.007 dB outside either band (3572 Hz; the Harsh band 0.006). The
  report, with its noise: at most 0.007 dB at 3572 Hz and below and at 13 kHz and above (−0.003 dB at 13 kHz, +0.001 at 15.1 kHz);
  −0.05 and −0.06 dB at 4350 and 12150 Hz, a twentieth of an octave and less out, where the window
  lobe of the sine reaches the first cut bin; the Harsh band at most 0.006 dB outside.
- **Clicks: pass**, Normal, every scenario of `../NOTES.md`'s gate with Spectral (and Shape changes
  into and out of it): worst −75.3 dB (Listen), the sines' own −78.8. On the gate's 330 Hz sines
  Spectral's band is untouched, so this checks the mechanisms. In the band, the envelope of a
  6 kHz sine (`"Clicks: report"`, 3rd-difference crest of the demodulated envelope, not the
  plan's gate): Spectral −64.4 dB with nothing changing (Split −47.5, Wide −46.9: the detector's
  hop-to-hop ripple on their per-sample gain), −47.2 at Shape changes, −48.7 at Stereo changes
  (Split −45.6, Wide −45.0; −44.8 and −28 before each lane read its own mode's reductions,
  `../NOTES.md`, *After the review*), −47.7 with Detect swept every block (Split −42.4, Wide
  −40.6), −48.3 with the Harsh band swept across 6 kHz (Split −65.5).
- **Warm-up: pass.** A singer with an ess every 0.55 s, Harsh on, Linked; renders started at
  2.0 s + 7, 2.6 s + 129 and 3.1 s + 300 samples: once the late render has learned 2 s of frames
  and a block (2.66–2.71 s after its start), its output is the full render's within −94.8 dB,
  −121.8 dB and bit for bit (gate −60); before that −32 to −35 dB. **Split and Wide** (after the
  review, `"[warmup]"`), Harsh on, on this singer and on the two committed VCTK excerpts of the golden
  renders (8 starts from 0.5 to 4.7 s): they learn nothing, but the detector they follow rebuilds its
  body level, holds and cues from silence. No 50 ms window differs from the full render by more
  than −60 dB of what it removes after 0.50 / 0.55 s (singer, Split / Wide) and 0.85 / 0.90 s (VCTK);
  bit for bit after 0.51 s (singer) and 1.11 s (VCTK); from 1 s on every start is within −159 dB or
  bit for bit (gate −60).
- **Timeline:** anchored, a late detector decides every hop as the full one (0 dB apart, 0.92 dB
  unanchored); playing from stop equals a render started there bit for bit; after a jump inside an
  ess the frame in flight is within −37.8 dB of the uninterrupted render (−34.7 dB as first built;
  Split −58.1 dB, bit for bit but its last look-ahead) and the render from the new position follows
  bit for bit (Spectral after 3.5 s).
- **Target:** learns −5.87 and −11.88 dB/oct on −6 and −12 dB/oct vowels (−8 before: the neutral
  curve), within 0.4 dB of a straight line on a steady vowel's harmonic comb; −11.89 dB/oct with
  an ess every 0.3 s (764 frames learned in 4 s); −11.19 dB/oct with a pause every other half
  second over a hiss 60 dB down (950 frames: the pauses are not learned). A detector that turns
  sibilant at a sample leaves exactly the frames ending 8 ms or more before it learned (297 of 297).
- **Side chain, floor, Linked, carry-over:** *Stereo and the side chain*, *The gains*, *The target*.
  Linked with an ess on the right only: the right's ess loses 8.6 dB, the left's vowel 12.7 dB at
  the ess's bins and 0.23 at 5.55 kHz (one set of gains, judged on both). Where the bands overlap,
  a bin with Harsh's smaller gain loses to the Harsh band only (Ess removes 0.004 of it).
- **Allocation:** none in the chain with every shape, Listen, cue and a transport that starts,
  stops and jumps (`HaliteTests`, `"[realtime]"`).
- **CPU** (`taskset -c 2 HaliteTests_reduction "[.perf]"`, % of one core, stereo, detector
  included, 512-sample blocks, load average 3.2–4.2): within budget.

  | | 48 kHz | 96 kHz | budget at 48 kHz |
  |---|---|---|---|
  | Spectral Linked | 0.639 | 1.175 | 1.5 |
  | the same, Harsh on | 0.801 | 1.442 | Harsh +0.3 |
  | Spectral Unlinked (two Stfts), Harsh off / on | 0.751 / 0.912 | 1.323 / 1.593 | 2.5 |
  | Spectral Mid | 0.370 | 0.652 | |
  | an ess all the time (every frame synthesised), Linked / Unlinked, Harsh on | 0.885 / 1.049 | 1.540 / 1.731 | |
  | Spectral ↔ Split, a crossfade all the time (each start replays 3 frames), Linked / Unlinked | 1.086 / 1.193 | 2.035 / 2.183 | 2 |

  (Split Linked in the same run: 0.340 %, 0.630 % at 96 kHz.) Re-measured after the review, every
  rate: `../NOTES.md`, *CPU*; the crossfade rows, a start now costing no replay, 0.903 / 1.000 % at
  48 kHz (Harsh on).
- **Mutations:** 26 single-line mutations of the new code (the `Stft`, the inverse FFT, the
  water-fill, the depth's clamp, the learning's guard, delay, voiced rule and ERB smoothing, the
  floor, Linked and Unlinked, the Harsh line, the overlap's attribution, the replay, the carry-over,
  the anchoring of hops and of the cue's decimation, the clock, the restart, Live's fallback, the
  targets on the clock): 14 were caught by the first tests; the 12 that survived each showed a gap,
  and with the tests added for them 25 are caught. The one left is the gains' 2.5 ms one-pole, a
  constant the musical-noise report measures (0.41 against 0.47 dB) and no gate pins. Among the
  gaps: Catch2 runs a section once per run, so the transport test's sections had never run for
  Split; rewritten without sections, Split's frame in flight measured −58.1 dB, not exact (the last
  look-ahead), which *The timeline* now says.

## Measured (M2 gates, 2026-11-14)

`../NOTES.md`, *Measured (M2 gates)*, has the tables; for Spectral:

- **Across rates:** at 44.1–192 kHz the band loses the detector's reduction within 0.08 dB (6 dB
  over, Range 8), and the ess lands within 0.11 dB of where it lands at 48 kHz (`"[rates]"`).
- **Real material** (`HaliteMeasure --reduction`, m1 tune split, 2409 VCTK events): collateral
  0.000 dB on every event and every Harsh episode. Fidelity falls short where the detector's band
  holds energy outside the band: during VCTK's esses a median 20 % of the band filter's energy lies
  in bins outside it (p90 74 %), and 46 % of the events ask more than an in-band cut can take (*Open*,
  the deepest cuts). Within its reach the band loses what is asked within 0.5 dB on 83 % of events
  (median −0.22 dB); the ess lands at −0.05 dB median.
- **Golden renders:** Spectral in Voice and Allround, with and without Harsh, frozen with the neutral
  curve (`tests/golden`); they catch the 2.5 ms gain smoothing (3.0 ms fails at −40 dB against −60),
  which no gate pinned before.

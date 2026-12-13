# Split: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## Measured (M2b, 2026-11-14)

### Split near Nyquist: pass

The gate: the bell and the shelf within 0.5 dB of their analog responses up to 0.45 · fs at
44.1 kHz. Measured on the real filter as in M2 (impulse responses at frozen depths, now 16384 samples
at 44.1/48 kHz and doubled per octave of rate, for the ringing of the narrowest Harsh band; the last eighth under 10⁻¹²; every FFT bin from 20 Hz to
0.45 · fs and 0.45 · fs itself) against the analog prototype computed from the low-pass's poles and
zeros (not the design's polynomials or roots), over every pair of Detect handles on a
sixth-of-an-octave grid and every Harsh band, 0.25 … 24 dB (Harsh 12):

| Rate | Bell | Shelf | Harsh |
|---|---|---|---|
| 44.1 kHz | **−0.425 dB** (19845 Hz; 13470 … 16971 Hz band, 24 dB) | −0.067 dB (13986 Hz; 15751 Hz corner, 24 dB) | +0.025 dB (13375 Hz; 3000 … 12000 Hz, 12 dB) |
| 48 kHz | −0.460 dB (21600 Hz; 14271 … 17980 Hz, 24 dB) | −0.067 dB (15223 Hz; 17144 Hz, 24 dB) | +0.016 dB |
| 88.2 kHz | −0.041 dB | (none: 0.4 fs is past Detect) | +0.005 dB |
| 96 kHz | +0.033 dB | | −0.005 dB |
| 176.4 kHz | −0.012 dB | | −0.004 dB |
| 192 kHz | −0.009 dB | | −0.004 dB |

The worst case is always at the deepest cut, at 0.45 · fs, for a band whose boost corner lies near or
past Nyquist (the base's first order cannot follow the analog shelf there). M2's bell: +0.283 dB at
44.1 kHz. The default band at 44.1 kHz, measured / analog: at 8 dB −7.994 / −7.993 dB at 4.5 kHz,
−7.981 at 7348 Hz, −7.988 / −7.986 at 12 kHz, −0.013 at 3572 Hz, −0.008 / −0.005 at 15119 Hz; at 24 dB
−23.95 … −23.86 dB in the band, −0.097 / −0.100 at 3572 Hz, +0.082 at 1 kHz.

The study predicted −0.463 dB at worst (a fine scan of Detect High at 44.1 and 48 kHz) and −0.425 dB
on M2's grid at 44.1 kHz: 0.04 dB of margin to the gate. The test gates 44.1 kHz on sixths, 48 and
96 kHz on thirds.

**Test vectors:** the study's 23 cases (Ess and Harsh, 44.1–192 kHz, 0–30 dB, swapped and widened
handles, shelves, a depth past the deepest) pass: the band, both bases (10⁻¹²), every section's
coefficients (10⁻⁹), the shelf's level (10⁻⁶: the study interpolated it), the analog prototype at nine
frequencies (10⁻⁹ dB), the real filter's response against the study's design (10⁻⁴ dB) and within the
gate, and the default band's removed impulse (10⁻⁶: the depth reaches the filter as a float).

### Accuracy (Settled 38–40)

Settled 39 reads Spectral's accuracy on the band's own power; **M2b reads Split's the same way**, for
the user to confirm (*Options* 1): the power in the band's own bins (Detect Low … High, each weighted
by the detector's band filter, as Spectral weighs them) loses the reduction within ±0.5 dB, against
what it loses under the detector's reduction applied exactly (Wide's render of the same input, the same
window and averaging; read against the mean of the detector's hop reductions in dB, Wide itself sits
0.10 dB off). The landing on B is reported beside it (Settled 41). *Measured* (the tests' ess, 4.5 … 12 kHz noise with 8th-order edges over a vowel; dB):

| Over / Range | detector | own band: lost − asked | B lost | landing (out − expected) | M2 bell: landing |
|---|---|---|---|---|---|
| 3 / 8 | 3.55 | −0.00 | 3.49 | −0.53 | +0.19 |
| 6 / 8 | 6.55 | −0.01 | 6.45 | −0.51 | +0.93 |
| 12 / 8 | 8.00 | −0.01 | 7.92 | +0.08 | +5.82 (gate +4: +1.82) |
| 6 / 24 | 6.55 | −0.01 | 6.45 | −0.51 | +0.93 |
| 12 / 24 | 12.56 | −0.02 | 12.33 | −0.39 | +2.63 |
| 18 / 24 | 18.55 | −0.04 | 18.02 | −0.07 | +4.76 |
| 24 / 24 | 23.98 | −0.08 | 22.78 | +1.22 | |

The study predicted −0.00 … −0.08 own and −0.53, −0.50, +0.07, −0.50, −0.38, −0.07 landing: as
measured. Where the landing misses (3 and 6 dB over) it is Speed Auto's overshoot, as Wide's −0.56
(`../NOTES.md`): Split joins Wide's M3 item under the written reading. B loses less than the band at
depth because the test ess's skirts past the edges (3.55 % of B) are not cut.

**Across rates** (6 dB over, Range 8): the own band loses the ask within −0.01 dB at 44.1, 48, 88.2,
96, 176.4 and 192 kHz. Split's landing on B moves with the rate (−0.51 at 44.1 and 48 kHz, −0.43 at
96, −0.35 at 176.4, −0.29 at 192): the test ess's skirts, whose share of B changes with the rate, are
past the band; M2's consistency check (within 0.15 dB of 48 kHz's) misses at 176.4 (0.151) and 192 kHz
(0.218), and the landing is reported, not gated (Settled 41; its `[!mayfail]` case was deleted,
#56). Every shape's B lost − asked stays within 0.1 dB of 48 kHz's.

**Harsh** (Settled 40: the band's power through the detector's Harsh band filter against the
detector's mean reduction, H reported), the bell in Split and Wide alike, 3 / 6 / 9 / 15 dB over (Range
4, 4, 12, 12): power −0.04, −0.03, −0.08, −0.06 dB (the M2 bell −0.31 … −1.48); H lands −0.14, +0.02,
−0.12, +0.05 dB (M2 +0.13, +0.37, +0.77, +1.36).

### Collateral

At 8 dB of Ess reduction, outside the band (a third of an octave and more from either edge), dB:

| Hz | 250 | 500 | 1000 | 1500 | 2250 | 3000 | 3572 | 15119 | 19000 |
|---|---|---|---|---|---|---|---|---|---|
| M2b | +0.001 | +0.005 | +0.012 | +0.007 | −0.007 | −0.003 | −0.012 | −0.006 | −0.000 |
| M2 bell | −0.012 | −0.047 | −0.190 | −0.432 | −0.985 | −1.777 | −2.541 | −2.380 | −1.478 |

The Harsh bell at 4 dB (3.2 kHz, 1 octave): −0.006 dB at 250 Hz, −0.015 at 500, +0.016 at 1131,
+0.003 at 1600, +0.002 at 1796, −0.000 at 5701, +0.006 at 9051, −0.006 at 16 kHz (M2 −1.03 at
1796 Hz). The chain's cut equals the design's response within 0.05 dB (500 Hz … 20 kHz, 8 dB). All
gated now (`"[collateral]"`). **At the deepest cuts** the reading fails near Nyquist: −0.146 / −0.190 dB
a third of an octave above a top-octave band at 44.1 / 48 kHz and 24 dB (*The edges*; within 0.066 dB
to 16 dB of cut at every rate).

### Real material (`HaliteMeasure --reduction`, m1 tune split, `../NOTES.md`)

Every ess the detector finds, through the chain; median [p5, p95], share of events within the gate:

| | VCTK, 2409 events | VocalSet, 18 |
|---|---|---|
| own band: lost − asked | −0.00 [−0.01, +0.02], 100 % (pass) | +0.00 [−0.00, +0.02], 100 % (pass) |
| B: lost − asked | −0.34 [−2.56, −0.05], 64.1 % (M2 −0.93, 26.5 %) | −0.34, 61.1 % |
| landing on B | +0.01 [−0.66, +2.74], 65.5 % (M2 +0.64, 42.6 %) | +0.11, 77.8 % |
| below / above the band (the third octave that moved most) | +0.006 [−0.032, +0.041] / −0.000; 99.3 / 100 % (M2 −0.45 / −0.64, 5.7 / 5.2 %) | 100 % |

Harsh episodes (VCTK 669, VocalSet 666): own band −0.00 / −0.01 dB median, 100 % within (against the
reduction applied hop by hop; Wide's Harsh path is a bell too); below the band 98.7 / 94.3 % within
0.1 dB, above 100 %. Read against the collateral gate (every event within 0.1 dB), **Split fails** on
VCTK (99.3 % of esses; within its reach 99.8 %) and **the Harsh bell fails** on both corpora (98.7 /
94.3 %); `HaliteMeasure` prints **fail** in its gate column. **The collateral outliers** (worst +0.35 dB below the Ess band, −0.64 dB below the
Harsh band on a sung tone) lie in third octaves 18–79 dB under the event's power. The mechanism, on a
synthetic sung tone through the Harsh bell (a probe): at a fixed depth a third octave below the band
moves by at most 0.06 dB (4 dB of cut) per 46 ms frame, with episodes of a moving depth up to 1.9 dB
(6.2 dB with vibrato) in the quietest third octaves, while over the whole tone none moves by more than
0.05 dB: a steep cut that moves rotates the phase below its band and rings, which puts a little energy
where there was almost none. No longer a magnitude change of the band's skirts (M2's −0.45 dB median),
but not zero on every event either (*Options* 4).

### Clicks

The click gate (`"[clicks]"`, 330 Hz sines, 3rd-difference crest): every Split case under −60 dB in
Normal and Live, worst −71.1 dB (Output automated every block, as in M2; the mechanisms' cases read as
M2's within 1.2 dB); Detect automated every block in Live −76.6 dB and Harsh on and off −77.1 (with the
study's straight lines −49.1 and −58.2). In the band (the 6 kHz envelope, not the plan's gate): nothing
changing −46.7 dB (M2 −47.5: the detector's own ripple), Detect swept every block −42.5 (M2 −42.4),
Stereo −44.8, Harsh on and off −55.2; `../NOTES.md`, *M2b*.

### CPU

`taskset -c 5 HaliteTests_reduction "[.perf]"` (after the review; core 5, as the before-run), % of one
core, stereo, 512-sample blocks, detector included, fastest of five passes over 10 s; load average
3.1 … 4.8. **All 198 readings within budget.** The review found an ess that never stops in Unlinked
missing from the table, and over budget there; the before-column is the code as M2b first shipped, on
the same core in the same session (the review's extra rows, 48 kHz):

| 48 kHz (96 kHz) | after the review | M2b as shipped | M2 | budget |
|---|---|---|---|---|
| Split, Linked | 0.368 (0.683) | 0.399 | 0.343 | 0.5 (1.0) |
| Split, Unlinked | 0.401 (0.754) | 0.469 | 0.346 | 0.5 |
| Split, Mid | 0.284 (0.545) | 0.270 (M2b's table) | 0.197 | 0.5 |
| Worst: Unlinked, an ess all the time | 0.432 (0.787) | **0.501 over** | | 0.5 |
| Worst: Unlinked, Detect swept every block, an ess all the time | **0.438** (0.812) | **0.507 over** | | 0.5 |
| Worst: Unlinked, an ess all the time, Harsh on | 0.696 (1.262) | 0.779 | | 0.8 |
| Worst: Unlinked, both bands cutting | 0.684 (1.247) | 0.770 | | 0.8 |
| Worst: Unlinked, Detect swept, an ess all the time, Harsh on | 0.700 (1.284) | 0.785 | | 0.8 |
| Harsh's share: Split / Wide, Linked | 0.252 / 0.256 (0.453 / 0.460) | 0.271 / 0.276 | 0.201 / 0.205 | 0.3 (0.6) |
| Split, Linked, Harsh on | 0.619 (1.136) | 0.670 | 0.544 | 0.8 |
| Worst: Linked, an ess all the time, Harsh on | 0.653 (1.173) | 0.699 | 0.574 | 0.8 |
| Worst: Linked, both bands cutting | 0.643 (1.159) | 0.689 | 0.564 | 0.8 |
| Worst: Linked, Detect swept every block, an ess all the time | 0.406 (0.743) | 0.435 | 0.421 | 0.5 |

The closest now: Split Unlinked, Detect swept over an ess that never stops, 88 % of its budget at
48 kHz (Harsh's share 84–85 %); 192 kHz Split 1.315 / Unlinked 1.466 % of 2.0. The costliest 512-sample
block of a Split case: at most 0.97 % of its duration at 48 kHz, 3.92 % at 192 kHz.

The filter alone (a probe, scratch: `-O3`, core 5; ns per channel-sample, the depth moving on the
chain's spline, before / after the two-lane kernel, bit for bit the same output): Linked 18.9 / 13.4,
Unlinked 23.7 / 16.5, Unlinked with the band swept 24.4 / 17.1, one signal 24.5 / 28.7. Unlinked had run
at two monos' cost: scalar code is throughput-bound there (two cubics and two recurrences per section
and sample), and the compiler did not pair them; in one register's two lanes they cost what Linked did.
One signal pays a little for the lane it leaves empty (Mid 0.284 % against 0.270), within its headroom.
Earlier: the first build (the study's straight lines every 16 samples, two mono filters per stereo
pair, coefficients stepped sample by sample in memory) read Split Unlinked 0.559 % and the worst case
0.501 % (at load average 11–16); one design pair per hop, a stereo pair in one filter and the
section-by-section kernel brought them to the M2b column.

### Golden renders

Re-recorded once (2026-11-14) for the intended sound change, exactly the six files that run Split's
filter: `split-voice-ess`, `split-voice-ess-harsh`, `split-allround-ess`, `split-allround-ess-harsh`
(the Ess cut, with the Harsh bell in the second of each) and `wide-voice-ess-harsh`,
`wide-allround-ess-harsh` (Wide carries the Harsh bell). Against the M2 files they differed by −9.2 to
−12.9 dB (Split) and −12.9 / −21.7 dB (Wide with Harsh) of what each removes. The other six (Spectral,
`wide-*-ess`) passed untouched before the re-recording and came out byte-identical; they were left as
they were.

### Tests and mutations

`"[split]"`, 14 cases: the prototypes (their polynomials against the study, every root row a root, the
analog response from the polynomials equal to the one from the poles), the study's vectors, the
near-Nyquist gate and its sine cross-check, the collateral reading on the same grids (within 0.1 dB to 16 dB of
cut at every rate, the deepest held to 0.2 dB at 44.1/48 kHz), depth 0 exactly 0 after cuts and through a band change,
smoothness of the design over depth, each segment's last sample running its own design exactly at any
chunk size, the coefficients between designs following the cubic (rebuilt from independent designs,
within 10⁻¹⁰, on a smooth depth and on the chain's steepest spline), two signals on one design or a design each equal to one filter per signal bit for bit, a
restart ending the segment without reading past it, stability on the chain's spline of a random depth
every hop with 0 ↔ deepest jumps and a new band every four hops or every hop at 44.1, 48 and 192 kHz
(finite, every section's frozen spectral radius under 1 at every sample, at most 0.997; the removed
part under 1.5 × the input's peak, at most 0.89 of it), a step on a segment's last sample and a random depth
every sample (*A step is not a slope*), the glide, the clamp past the deepest cut. (The M2b stability
test held one depth per hop on the segment grid, so its end slope was always 0: it could not see the
overshoot.) **Mutations:** 12 single-line mutations of the new code (the cubic made
quadratic, no slope from the depth, the restart limit ignored, no snap at the segment's end, a glide
twice as fast, the boost shelf's roots not swapped, the shelf's level dropped, the base table read off
its nodes, the grid's phase ignored, the grid not kept across a restart, no lookahead rendered by the
chain, Unlinked sharing one design), each built alone against a binary that passes: **all 12 caught**.
After the review, 5 more, each caught, among them the step guard removed, the guard at half its
threshold (it then acts on the chain's spline) and a still path's cubic steps left stale beside a
moving one.

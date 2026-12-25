# Console: Measured

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records moved out of NOTES.md, verbatim and in their order there: what was measured,
how, and the figures. NOTES.md holds the design and the implementation as built; read this for a
past number, or before changing what a section measured.

## ngspice results

All from `python3 netlist/check.py` (ngspice 42; the nodal solver where marked), last run
2026-11-12 after the later card's re-read (3.5 min): every figure below as printed. ngspice and the
nodal solver agree to 2.0×10⁻⁵ dB and 5.8×10⁻⁵ ° over 72 random settings, 10 Hz–40 kHz; front ×
back equals one netlist of the whole card to 6.9×10⁻¹¹ dB over 80; `check.py --calibrate` solves
every trimmer to the value its netlist holds (RV1 2110.88 Ω against 2110.87 Ω; at the held value
ngspice puts the calibration level on +18.000 dB).

**Stability.** The least-damped pole over a grid of every control, filters included (front 23 746
settings, back 6 250): damping ratio 0.142 (early front), 0.143 (early back), 0.089 (later
front), 0.086 (later back), all at highest Q with the neighbouring band boosted. Every setting is
stable.

**Mid bands** (full boost / full cut; Q at −3 dB from the peak):

| Card | Band | Freq pot | Nominal Hz | Q pot | Peak Hz | Boost | Q | Cut | Q |
|---|---|---|---|---|---|---|---|---|---|
| early | HMF | 0 | 7231 | 0 | 6478 | +15.86 | 0.51 | −15.93 | 0.50 |
| early | HMF | 0 | 7231 | 1 | 6768 | +15.30 | 2.92 | −15.41 | 2.93 |
| early | HMF | 0.5 | 1140 | 0 | 1180 | +15.81 | 0.51 | −15.80 | 0.51 |
| early | HMF | 0.5 | 1140 | 1 | 1138 | +14.68 | 2.69 | −14.67 | 2.69 |
| early | HMF | 1 | 619 | 0 | 644 | +15.61 | 0.49 | −15.60 | 0.49 |
| early | HMF | 1 | 619 | 1 | 623 | +14.44 | 2.65 | −14.43 | 2.65 |
| early | LMF | 0 | 2266 | 0 | 2118 | +15.57 | 0.49 | −15.57 | 0.49 |
| early | LMF | 0 | 2266 | 1 | 2130 | +15.49 | 3.06 | −15.50 | 3.07 |
| early | LMF | 0.5 | 357 | 0 | 348 | +15.49 | 0.48 | −15.49 | 0.48 |
| early | LMF | 0.5 | 357 | 1 | 359 | +14.77 | 2.83 | −14.77 | 2.83 |
| early | LMF | 1 | 194 | 0 | 186 | +15.57 | 0.49 | −15.58 | 0.49 |
| early | LMF | 1 | 194 | 1 | 198 | +14.76 | 2.84 | −14.76 | 2.84 |
| later | HMF | 0 | 10304 | 0 | 9039 | +15.66 | 0.50 | −15.73 | 0.49 |
| later | HMF | 0 | 10304 | 1 | 9412 | +17.64 | 3.99 | −17.77 | 4.01 |
| later | HMF | 0.5 | 1197 | 0 | 1263 | +15.82 | 0.51 | −15.81 | 0.51 |
| later | HMF | 0.5 | 1197 | 1 | 1194 | +17.75 | 4.00 | −17.75 | 4.00 |
| later | HMF | 1 | 635 | 0 | 658 | +15.59 | 0.48 | −15.59 | 0.48 |
| later | HMF | 1 | 635 | 1 | 640 | +17.50 | 3.96 | −17.49 | 3.96 |
| later | LMF | 0 | 2201 | 0 | 2006 | +15.47 | 0.49 | −15.48 | 0.49 |
| later | LMF | 0 | 2201 | 1 | 2019 | +18.05 | 4.28 | −18.07 | 4.29 |
| later | LMF | 0.5 | 256 | 0 | 250 | +15.50 | 0.48 | −15.50 | 0.48 |
| later | LMF | 0.5 | 256 | 1 | 259 | +17.95 | 4.30 | −17.95 | 4.30 |
| later | LMF | 1 | 136 | 0 | 128 | +15.61 | 0.50 | −15.61 | 0.50 |
| later | LMF | 1 | 136 | 1 | 141 | +17.94 | 4.35 | −17.94 | 4.35 |

`check.py` also prints the Q-pot midpoint rows.

**HF and LF** (bell: full boost / cut and Q; shelf: level at 20 kHz (HF) or 20 Hz (LF), the
extreme inside 20 Hz–20 kHz, the steepest slope):

| Card | Band | Freq pot | Nominal Hz | Bell Hz | Bell | Q | Shelf at the edge | Shelf extreme | Slope dB/oct |
|---|---|---|---|---|---|---|---|---|---|
| early | HF | 0 | 14729 | 13387 | +16.19 / −16.28 | 0.63 | +15.36 / −15.23 | +15.36 / −15.23 | 4.4 |
| early | HF | 0.5 | 2323 | 2199 | +16.13 / −16.14 | 0.60 | +15.50 / −15.82 | +16.23 / −16.35 | 4.6 |
| early | HF | 1 | 1261 | 1232 | +16.19 / −16.19 | 0.62 | +14.22 / −14.57 | +16.07 / −16.16 | 4.5 |
| early | LF | 0 | 425 | 398 | +15.86 / −15.86 | 0.96 | +15.16 / −15.16 | +15.16 / −15.16 | 4.5 |
| early | LF | 0.5 | 67 | 68 | +15.22 / −15.22 | 0.91 | +14.22 / −14.22 | +14.22 / −14.22 | 4.1 |
| early | LF | 1 | 36 | 37 | +15.12 / −15.12 | 0.92 | +13.03 / −13.03 | +13.03 / −13.03 | 4.1 |
| later | HF | 0 | 20989 | 18898 | +18.06 / −18.17 | 0.96 | +14.24 / −14.13 | +14.24 / −14.13 | 4.4 |
| later | HF | 0.5 | 2437 | 2374 | +17.97 / −17.98 | 0.90 | +14.76 / −14.84 | +15.78 / −15.79 | 4.7 |
| later | HF | 1 | 1294 | 1289 | +18.05 / −18.05 | 0.91 | +14.46 / −14.53 | +15.99 / −16.01 | 4.7 |
| later | LF | 0 | 443 | 414 | +17.74 / −17.74 | 2.05 | +16.49 / −16.49 | +16.58 / −16.58 | 4.6 |
| later | LF | 0.5 | 67 | 68 | +17.97 / −17.97 | 2.12 | +16.41 / −16.41 | +16.41 / −16.41 | 4.6 |
| later | LF | 1 | 37 | 37 | +17.89 / −17.89 | 2.13 | +15.75 / −15.75 | +15.75 / −15.75 | 4.4 |

The shelves are first order (4.1–4.7 dB/oct at most over a 15 dB step). Neither card overshoots:
on the far side of the corner a boost dips, or a cut rises, by 0.05 dB at most (`check.py`'s
"opposite excursion"). At the bottom of its travel the HF shelf peaks at +16.1 dB near 10 kHz and
falls back to +14.2 dB at 20 kHz, the card's own HF roll-off.

**Gain law** at the calibration points (nodal solver; the band's deviation in dB against the
wiper):

| Card | Band | 0 | 0.05 | 0.1 | 0.2 | 0.3 | 0.4 | 0.45 | 0.55 | 0.6 | 0.7 | 0.8 | 0.9 | 0.95 | 1 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| early | HF | −16.24 | −12.57 | −10.19 | −7.04 | −4.75 | −2.64 | −1.45 | +1.46 | +2.65 | +4.77 | +7.05 | +10.18 | +12.54 | +16.16 |
| early | HMF | −15.02 | −11.34 | −9.05 | −6.13 | −4.11 | −2.28 | −1.26 | +1.26 | +2.28 | +4.11 | +6.14 | +9.05 | +11.33 | +15.00 |
| early | LMF | −15.00 | −11.23 | −8.93 | −6.02 | −4.03 | −2.23 | −1.23 | +1.23 | +2.24 | +4.03 | +6.02 | +8.93 | +11.23 | +15.00 |
| early | LF | −15.26 | −11.85 | −9.61 | −6.63 | −4.48 | −2.48 | −1.36 | +1.36 | +2.48 | +4.48 | +6.63 | +9.61 | +11.85 | +15.26 |
| later | HF | −18.06 | −14.05 | −11.46 | −7.98 | −5.42 | −3.02 | −1.66 | +1.67 | +3.04 | +5.44 | +8.00 | +11.45 | +14.03 | +18.00 |
| later | HMF | −18.02 | −13.75 | −11.10 | −7.65 | −5.18 | −2.89 | −1.60 | +1.60 | +2.90 | +5.19 | +7.66 | +11.10 | +13.75 | +18.00 |
| later | LMF | −18.01 | −13.30 | −10.56 | −7.15 | −4.81 | −2.69 | −1.49 | +1.49 | +2.69 | +4.81 | +7.15 | +10.56 | +13.30 | +18.00 |
| later | LF | −18.00 | −14.14 | −11.60 | −8.13 | −5.54 | −3.09 | −1.69 | +1.69 | +3.09 | +5.54 | +8.13 | +11.60 | +14.14 | +18.00 |

**Q law** at the calibration points (−3 dB-from-peak Q at full boost against gang a's wiper):

| Card | Band | 0 | 0.1 | 0.2 | 0.3 | 0.4 | 0.5 | 0.6 | 0.7 | 0.8 | 0.9 | 1 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| early | HMF | 0.53 | 0.54 | 0.57 | 0.60 | 0.63 | 0.68 | 0.75 | 0.86 | 1.03 | 1.41 | 2.78 |
| early | LMF | 0.49 | 0.51 | 0.53 | 0.56 | 0.60 | 0.65 | 0.72 | 0.82 | 1.01 | 1.40 | 2.89 |
| later | HMF | 0.54 | 0.56 | 0.58 | 0.61 | 0.65 | 0.71 | 0.78 | 0.90 | 1.11 | 1.60 | 4.07 |
| later | LMF | 0.49 | 0.51 | 0.54 | 0.57 | 0.60 | 0.66 | 0.73 | 0.85 | 1.06 | 1.57 | 4.27 |

**Q against gain** (bandwidth at half the peak in dB, so it stays defined at small boosts): within
10 % of its small-boost value up to about 7 dB of boost, 34–37 % lower at full boost, on both
cards and at every Q. Neither card has proportional Q; on the 242 it is
the gain that follows Q (±15.5 dB at lowest, ±18 at highest), as the fax documents.

**Filters** (re the front with both filters out, EQ flat; slope over fc/8–fc/4 or 4fc–8fc):

| Card | Filter | Pot | −3 dB Hz | Law Hz | Passband dB | Slope dB/oct | Peak over passband dB |
|---|---|---|---|---|---|---|---|
| early | HPF | 0 | 313.5 | 309.0 | −0.366 | 12.0 | +0.010 |
| early | HPF | 0.5 | 20.7 | 20.8 | −0.025 | 12.1 | +0.066 |
| early | HPF | 1 | 10.7 | 10.7 | −0.013 | 12.1 | +0.069 |
| early | LPF | 0 | 72463 | 72462 | 0.000 | 12.0 | +0.004 |
| early | LPF | 0.5 | 6226 | 6226 | 0.000 | 12.0 | +0.004 |
| early | LPF | 1 | 3253 | 3253 | 0.000 | 12.0 | +0.004 |
| later | HPF | 0 | 397.6 | 409.6 | −0.684 | 18.5 | +0.039 |
| later | HPF | 0.5 | 29.2 | 29.1 | −0.025 | 18.8 | +0.030 |
| later | HPF | 1 | 15.4 | 15.1 | 0.000 | 19.3 | +0.080 |
| later | LPF | 0 | 50085 | 50084 | −0.033 | 12.0 | +0.004 |
| later | LPF | 0.5 | 5996 | 5996 | −0.033 | 12.0 | +0.004 |
| later | LPF | 1 | 3189 | 3189 | −0.033 | 12.0 | +0.004 |

The passband loss at the top of the high-pass travel is the input pad loaded by the filter (its
first resistor falls to 1K8); the later low-pass's −0.033 dB is R75 (10 Ω) into the EQ input. The
later high-pass at its top position has a −109 dB notch near 13 Hz (leakage through its output
coupling network), immaterial.

**Flat** (filters out, every gain at its centre tap; whole card):

| Card | 20 Hz | 100 Hz | 1 kHz | 5 kHz | 10 kHz | 15 kHz | 20 kHz |
|---|---|---|---|---|---|---|---|
| early | −0.004 | −0.001 | −0.014 | +0.156 | +0.195 | +0.161 | +0.093 |
| later | −0.003 | −0.001 | −0.007 | +0.121 | +0.136 | +0.102 | +0.047 |

With the other controls anywhere (gains at centre): early front up to +0.613 dB at 20 kHz (HF
shelf at its bottom, HMF at its top, lowest Q), early back +0.078 dB, later front +0.380 dB, later
back +0.102 dB. The cause is C8 (330p / 220p across T3's feedback): T3 rolls off, so its output
is not quite the inverse of its input, the centre-tapped wipers sit slightly off 0 V and the
bands (HF's post gain is 10) add a lift; with C8 removed the stage is flat to 0.0000 dB, and the
12K cross-feed doubles the effect. This is the drawn circuit, and it fits the forum account that
switching the 02 in changed the sound even with every gain flat.

**Headroom** (largest op-amp output re its part's input, 20 Hz–20 kHz, nodal solver): the summing
amps carry the most, T3 +20.8 dB (early) / +22.7 dB (later) with HF and HMF boosted together, T8
+15.9 / +18.3 dB; the band-pass and post amps stay at or below their band's boost (later LF
band-pass +10.1 dB, early HF band-pass −5.1 dB); the filter amps at unity (later T11 −6 dB after
its pad). `check.py` prints the per-amp table.

### Against the published figures

The later card against the fax (tolerances as given):

| Item | Published | ngspice | Verdict |
|---|---|---|---|
| HF bell | ±18 dB ±1 | +17.97 … +18.06 / −17.98 … −18.17 | meets |
| HF shelf | ±15 dB ±1 | in-band extremes ±14.13 … ±16.01 | meets, 0.01 dB over at the bottom of the travel (cut) |
| HF frequency | 1.5–20 kHz ±10 % | bell peaks 1.29–18.9 kHz | top meets; **bottom 1.29 kHz, 4.5 % below the tolerance**: drawn so |
| HF bell Q | 1.0 ±10 % | 0.90–0.96 | meets |
| HMF amplitude | ±15 lowest Q, ±18 highest Q, ±1 | ±15.59 … ±15.82; ±17.49 … ±17.77 | meets |
| HMF frequency | 600 Hz–10 kHz ±10 % | 640–9412 Hz (top 9039 Hz at lowest Q) | meets |
| HMF Q | 0.5–4.5 ±15 % | 0.48–4.01 | meets |
| LMF amplitude | as HMF | ±15.47 … ±15.61; ±17.94 … ±18.07 | meets |
| LMF frequency | 160 Hz–2.2 kHz ±10 % | 128–2019 Hz | top meets; **bottom 128–141 Hz, 2–11 % below the tolerance**: drawn so |
| LMF Q | 0.5–4.5 ±15 % | 0.48–4.35 | meets |
| LF bell | ±18 dB ±1 | ±17.74 … ±17.97 | meets |
| LF shelf | ±15 dB ±1 | ±15.75 … ±16.58 | **0.58 dB over at the top of the travel**: drawn so |
| LF frequency | 40–450 Hz ±10 % | bell peaks 37–414 Hz | meets |
| LF bell Q | 1.7 ±10 % | 2.05–2.13 | **21–25 % high**: drawn so |
| High-pass | 18 dB/oct (SSL) | 18.5–19.3 dB/oct over fc/8–fc/4, corners 15.4–398 Hz | meets |

PLAN.md Settled 20 rules: where the drawing and the fax disagree the drawing is read again, and a
reading that stands wins. Every part behind the four misses was read again (*Sources*) and
reads as the netlists have it; no value changed. Per figure:

- **HF bottom end.** Set by R4 3K0, R5 3K6, C3 2n2, C4 220p, C5 2n2 and the 50K anti-log gangs;
  all legible. Rev. 4's 220p across gang a postdates the fax but does not move the bottom: without
  it (RV1 recalibrated to 2154 Ω) the bell peaks at 1283 Hz instead of 1289 Hz.
- **LMF bottom end.** Set by R28 3K0, R29 3K6, C12 22n, C13 22n and the 50K gangs; all legible.
  The top, set by the fixed parts alone, meets the fax (nominal 2201 Hz against 2.2 kHz).
- **Why both bottoms miss.** HF, HMF and LMF share one topology, the same fixed resistors and the
  same 50K gang, so each travel spans √((3K0 + 50k)(3K6 + 50k) / (3K0 · 3K6)) = 16.2. The fax's
  HMF range (16.7) fits; its HF (13.3) and LMF (13.75) ranges do not. A misread fixed part would
  move the top as well; only the gang moves the bottom alone, and a gang of 47.8k (HF) or 46.9k
  (LMF) puts the nominal bottom on the tolerance's edge: 4–6 % under 50K, inside a carbon pot's
  ±20 %. The drawing gives 50K for all three gangs.
- **LF bell Q.** Set by R42 4K3, R43 4K7, C16 33n ‖ C17 47n, C18 33n ‖ C19 47n, the divider R44
  5K1, R45 2K4, RV4, and the post amp R47 3K0, R48 43K (*Readings*), R87 7K5; the values are
  legible, and R44, R45 and R87 are also the fax's own rev. 3 values. Not a matter of definition:
  the band-pass's pole Q equals the −3 dB Q (2.07–2.16 LF, 0.92–0.96 HF), so the drawn LF's Q is
  2.2–2.3 times the HF's where the fax's is 1.7 times. R87 is what sets it at the +18 dB
  calibration: 10K would give 1.70–1.74 (RV4 1013 Ω), 33K (the HF's R81) 0.91–0.93. RV4 reads
  5K, the fax says 10K: the calibrated 811 Ω lies inside both.
- **LF shelf level.** The same parts, with R85 and R88 100K on shelf; all legible. R87 does not
  bring it down (10K: +16.63 dB at the top of the travel).

The variant figures come from one-off runs of `check.py`'s solver on copies of the netlists
(a part changed or removed, the trimmer recalibrated as *Calibration* describes).

The early card against the fax's HF bell Q of about 0.6: 0.60–0.63, met. Against X-Rack's Brown
figures (the re-implementation): HMF 623 Hz–6.8 kHz (0.6–7 kHz), LMF 186 Hz–2.1 kHz (0.2–2.5
kHz), HF 1.2–13.4 kHz (1.5–16 kHz), LF 37–398 Hz (30–450 Hz); gain ±14.4 … ±16.3 dB (±15); mid Q
0.48–3.07 (0.5–2.5); bell Q HF 0.6, LF 0.9 (0.8). The 02 high-pass is 12 dB/oct (the drawing
settles what SSL's guide implied).

## Measured

2026-11-12. `tools/measure` (`ViridianMeasure`, `compare.py`; the shared measurements in
`tests/support/ChainGates.h`) renders through the real chain; `ViridianTests` (`[gates]`,
`[chain]`, `[golden]`) and `ViridianTests_console` hold the gates as tests.

**Curves against ngspice, through the chain** (`compare.py`). 650 settings, 325 per card: Init;
each band's frequency at eleven positions at full boost and full cut (mids at highest and lowest Q,
HF and LF as bell and shelf); each gain and Q at eleven positions; each filter from Off over its
travel; the four shape combinations with every band at work; interactions (the high-pass in with
the low-pass out and every band at work, every band at full boost or cut at once, the mids cut over
Q, overlapping bands, every frequency at one end of its travel, the filters just past their Off
zones); flat settings away from Init; 24 seeded random settings. Each is the chain's response with
EQ In over the same chain with EQ In off (an impulse at -60 dBFS, 4 s, DFT at 121 points from 20 Hz
to 20 kHz: the amps, oversamplers and DC block divide out), against ngspice AC on
`<card>_front.cir` times `<card>_back.cir` for the pots the chain ran. Stop bands below -80 dB of
the setting's peak are compared in absolute terms (what 0.1 dB is at -80 dB, 1.2e-6 of the peak):

| Rate | Magnitude to 20 kHz (gate 0.1 dB) | Worst setting | Stop bands | Display = audio (gate 0.05 dB) |
|---|---|---|---|---|
| 44.1 kHz | 0.0031 dB | later HMF cut, highest Q, knob 80 % (6.3 kHz) | 2.7e-7 | 0.0023 dB |
| 48 kHz | 0.0005 dB | later HMF boost, highest Q, knob 80 % | 2.5e-7 | 0.0009 dB |
| 96 kHz | 0.0005 dB | later LF bell cut at its bottom, at 36 Hz | 1.4e-7 | 0.0009 dB |
| 192 kHz | 0.0022 dB | later high-pass at 100 %, at 21 Hz | 9.1e-8 | 0.0033 dB |

(Measured 2026-11-13, M1c, with the band-limits in the path; review round 2 had 0.0012 dB at
192 kHz and display = audio 0.0005 ... 0.0012 dB: the curve window draws the network, and the three
band-limits' ripple, 0.001 dB each, is the rest.)

At 96 and 192 kHz these are the measurement's floor, not the networks' (the card-level figures
below are under 0.0001 dB there): the bottom of the band, where the 4 s window cuts the coupling
capacitors' tails (2 s left 0.004 dB), and the deepest levels of the float output. Display =
audio: the curve window's `response()` against the measured response, the same grid.
The card-level comparison (`tests/models/console/reference/`, 56 settings with pots set directly,
the realised filter's own `response()`) gives 0.0026 dB at 44.1 kHz, 0.0005 at 48 and below
0.0001 at 96 and 192; the generated H(s) is within 2e-5 dB of ngspice (its op-amps' 1e9 gain) and
reproduces the netlists' exact responses to 3e-13 (`ConsoleGeneratedTests.cpp`).

**Phase** (PLAN.md Settled 13: reported, not gated; `compare.py` prints it per rate). The bands'
phase is the setting's response over its flat twin (the same knobs, every gain centred and the
filters Off), against ngspice's, to 10 kHz; the flat twin's own phase is the network's (C8 and C2's
poles at 100 ... 220 kHz). Worst cases over the grid, not bounds (a one-off run with 144 random
settings per card found 64.9 / 63.1 / 31.2 / 17.0 deg in the first column), measured 2026-11-13:

| Rate | Bands' phase, every band below fs/8 | A band above fs/8 | Highest band below 250 Hz / 0.5-1 kHz / 1-2 kHz / 4-8 kHz / above 8 kHz (low-pass out) | Low-pass in | The network at flat | Whole response |
|---|---|---|---|---|---|---|
| 44.1 kHz | 57.1 deg | 69.2 deg | 2.2 / 6.9 / 11.6 / 16.9 / 15.6 deg | 57.1 ... 69.2 deg | 7.0 deg | 75.5 deg |
| 48 kHz | 53.1 deg | 63.3 deg | 1.8 / 5.9 / 10.4 / 15.2 / 14.7 deg | 52.5 ... 63.3 deg | 6.9 deg | 69.6 deg |
| 96 kHz | 30.1 deg | 28.7 deg | 0.5 / 1.6 / 6.6 / 7.9 / 8.6 deg | 26.5 ... 30.1 deg | 6.5 deg | 36.2 deg |
| 192 kHz | 15.5 deg | (none) | 0.1 / 0.4 / 3.8 / 4.7 / 5.2 deg | 14.2 ... 15.5 deg | 5.7 deg | 21.1 deg |

The matched sections are minimum phase over 0 ... fs/2; the analog bands carry their magnitude
above Nyquist (the low-pass's 12 dB/oct, the HF band's shelf up to the C8 roll-off) into their
phase below it. The error grows with the band's frequency, not at a threshold: at 44.1 kHz a band
below 250 Hz already shows 2.2 deg at 10 kHz. At 192 kHz the bands above 1 kHz miss by 4 ... 5
deg because the frequency map is fitted to 32 kHz and the magnitude above it departs by design
(tools/netlist/README.md). An all-pass excess-phase correction per network, or at 96 and 192 kHz a
map fitted closer to Nyquist, would reduce it; neither is built (Settled 13).

**Flat** (PLAN.md Settled 12: gated against the netlists' own flat). At Init the chain equals the
netlists' flat within 0.0001 dB at every rate; the circuit itself lifts by 0.107 dB at 20 kHz
(early) and dips by 0.024 dB at 2 kHz (later). Over the grid's flat settings (every gain
centred, filters Off, 18 per card) the cards lift by up to 0.592 dB (early: HF shelf at its
bottom, HMF at its top, lowest Q) and 0.205 dB (later), and the chain follows ngspice within the
magnitude gate above; the one-off run with 144 random settings per card found 0.665 dB.

**Drive compensation.** The level of a 1 kHz tone at -60 dBFS over Drive -12 ... +24 dB in 3 dB
steps, every band and both filters at work: within 5.2e-6 dB of Drive 0 at 44.1 and 192 kHz,
under 0.0001 dB at 96 (gate +-0.1 dB).

**THD** (H2 ... H9, dB re the fundamental, 96 kHz, Init, 2026-11-13, M1c; both cards alike within
0.4 dB):

| Drive, level | 50 Hz | 1 kHz | 10 kHz |
|---|---|---|---|
| 0 dB, -40 dBFS | -161.3 | -166.3 | -157.7 |
| 0 dB, -20 dBFS | -121.5 | -121.5 | -123.7 |
| 0 dB, -12 dBFS | -105.4 | -105.4 | -107.5 |
| 0 dB, -6 dBFS | -92.9 | -92.9 | -95.1 |
| 0 dB, -1 dBFS | -81.4 | -81.4 | -83.6 |
| +12 dB, -40 dBFS | -137.5 | -138.1 | -139.4 |
| +12 dB, -20 dBFS | -97.1 | -97.2 | -99.3 |
| +12 dB, -12 dBFS | -78.8 | -78.8 | -80.9 |
| +24 dB, -40 dBFS | -113.5 | -113.5 | -115.6 |
| +24 dB, -20 dBFS | -63.7 | -63.8 | -66.0 |
| +24 dB, -12 dBFS | -12.0 | -12.0 | -15.1 |

Below the rails this is the loop's residue, T8's (loop gain 550) above the input amp's (2200): odd
harmonics, 12 dB more level giving about 24 dB more THD, -81.4 dB at -1 dBFS and Drive 0 (it was
-62.6 dB with LineAmp at loop gain 100). The same at every frequency, because the loop is
memoryless; the chip's rises with frequency (*Amplifier*). At 10 kHz the figures read about 1 dB
lower than before M1c: the band-limit between the two amps is dispersive near the top of the band,
so the input amp's third harmonic (30 kHz, inside the band at 96 kHz) reaches T8 at another phase
against T8's own (M1c's design step: without the band-limits the same within 0.04 dB). At Drive +24 dB and -12 dBFS the tone is 15.7 dB over the rails.

**Aliasing** (PLAN.md Settled 16 and *Provisional* 4 and 11: a tone at -1 dBFS, 44.1 kHz, the
strongest non-harmonic component, read at each harmonic folded about fs against the tone at the
stage that clips it, -80 dBc at every Drive and every setting), 2026-11-14, M1c review round 2 (the
knee sampled where nearly linear; round 1's figures where they differ in brackets).
`ViridianMeasure` runs the full grid on every core (`aliasGrid()`: 1, 3, 7, 11 and 15 kHz; Init,
every band at work, each band at full boost and at full cut at 0, 50, 75, 90 and 100 % of its
frequency's travel with both shapes, or the mids' lowest and highest Q, every band boosted and
every band cut as shelves and as bells, the high-pass at its top, the low-pass at its bottom and
both, and 20 random settings per card; both cards; Drive -12 ... +24 dB in 3 dB steps: 14 170
renders), a
tone scan from 2 to 15 kHz in 100 Hz steps at Init (Drive +12 and +24 dB, both cards, 524) and
input from 18 to 21.8 kHz against the input tone's level (Drive 0 ... +24 dB in 6 dB steps, 390;
above 20.3 kHz the band-limit removes the tone itself). `ViridianTests "[aliasing]"` gates a subset
in ctest: per card and tone Init, every band at work and three of the worst settings at every
Drive, the known case below, at 15 kHz the later card's random 4, the scan, and the input from
19 kHz.

| Tone | Worst, early card | Worst, later card | Init / every band at work, worst of both cards |
|---|---|---|---|
| 1 kHz | -104.0 dBc (HF shelf at 50 %, Drive +24) | -101.1 dBc (HF bell at 90 %, +24) | -123.8 / -122.0 dBc |
| 3 kHz | -93.5 dBc (HF shelf at 90 %, +24) | -94.6 dBc (HF shelf at 75 %, +24) | -107.8 / -110.4 dBc |
| 7 kHz | -97.5 dBc (HMF at its highest Q at 100 %, -9; round 1 -102.5, every band boosted as shelves, +24) | -100.7 dBc (HMF at its highest Q at 100 %, +24) | -102.8 / -110.6 dBc |
| 11 kHz | -92.4 dBc (LF bell at 100 %, +6) | -92.2 dBc (random 19, +6) | -94.1 / -110.4 dBc |
| 15 kHz | -85.1 dBc (HMF at its lowest Q at 90 %, -6; round 1 -85.6, HMF at its highest Q at 90 %, +3) | -85.5 dBc (LMF at its lowest Q at 100 %, 0) | -88.8 / -107.3 dBc |

Every band at work cuts the top three tones; against the output's tone it reads -121.8, -110.4,
-107.8, -105.7 and -100.1 dBc at the five. No render of the 14 170 over -80 dBc; the cut and random
settings come no closer than the boosts (the later high-pass at its top -85.6 dBc at 15 kHz, Drive
+6 dB). Against the output's tone instead (*Provisional* 11), 8 of their 390 renders at 15 kHz and
Drive 0, +12 and +24 dB read over -80 dBc, the worst -71.2 dBc (the later card's random 4, +24 dB;
-96.6 dBc against the tone the input amp clipped, which the network then cuts) and the later
low-pass at its bottom -79.8 dBc (-107.0; round 1). On settings no step had used (review round 2:
each band at 0, 0.8 and full gain at five frequencies with both shapes or three Q, the filters at
their ends, every band cut or at work, 20 random settings per card from other seeds; 1 ... 15 kHz,
Drive -12 ... +24 dB, 23 140 renders) none reads over -80 dBc against the stage that clips it, the
worst -83.6 dBc (the early card's random 18, Drive +24 dB, 15 kHz), and 14 do against the output's
tone, all at 15 kHz, the worst -64.2 dBc (the later card's random 0, Drive +24 dB). The tone scan -94.3 dBc at worst (later card, 15 kHz, +12);
input near Nyquist -82.0 dB re the input at worst (20 kHz, Drive +6 dB; at 21.4 kHz and Drive +12
dB it was -68.9 dB before the input band-limit). The case that had aliased most, the later card's
HF bell at full boost at 90 % of its travel with 7 kHz, -103.1 dBc at worst over Drive (+24),
-106.7 dBc at +12 dB, where it measured -63.6 dBc before M1c. On the code before M1c (M1c's
design step) 710 of the 5720 renders were over -80 dBc, and the tone scan found 12 of 131 tones
over -80 dBc (-26.2 dBc at 7.4 kHz). At Init and with every band at work the 7 kHz tone of
Settled 16 measures -146 dBc up to Drive 0, -130 at +3, -102.8 at +6 and -106.8 ... -108.3 dBc from +9 to +24
(M1c, against the output's tone).

**Automation** (330 Hz sine, 3rd-difference crest, gate -60 dB; a clean sine alone measures
-76.6 dB at 44.1 kHz). Through the chain in 32-sample blocks, every band and both filters at
work: each of the twelve knobs swept end to end and back in 2 s at 44.1 kHz, -72.4 dB (early)
and -70.2 dB (later); the filters and band frequencies at 48 and 192 kHz too. Each knob jumped
in one block between both ends of its travel and the middle (a filter's ends just inside its Off
zone; -40 dBFS, the amps linear):

| Card | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz | Peak in 30 ms over the steady one |
|---|---|---|---|---|---|
| early | -73.7 dB | -74.7 dB | -85.5 dB | -96.2 dB | +0.43 dB (the high-pass, top to bottom) |
| later | -73.4 dB | -72.2 dB | -88.5 dB | -93.9 dB | +1.5 dB (the same: it moves off the tone) |

The jumps rely on each block being designed normalised (*Implementation*, *Pots*); since review
round 1 they are measured at the tone's worst phase (below) and every one stays within -60 dB. Drive
jumping -12 ↔ +24 dB every 50 ms: -76.3 dB at 44.1 kHz, -96.2 dB at 96 kHz; Output jumping
-24 ↔ +24 dB every 50 ms: -68.6 dB and -89.1 dB. Shape keys, a filter to Off, EQ In and Stereo,
-76.0 / -75.8 dB; Alt to the other card, -76.5 dB or lower both ways, at 44.1 and 48 kHz in
blocks of 32 and 256; a model change to and from each other model, -76.2 dB. The cards alone,
each pot swept with the others at work (bells and shelves, the later card's low-pass in and
out): -68.0 dB at 44.1 kHz, -70.3 at 48, -88.3 at 96 and -106.4 at 192 (shelves at 44.1 and
96 kHz), the worst the early LMF gain swept from full cut to full boost at every rate.

Knobs moved together (`ViridianTests "[groups]"`, -40 dBFS so that bands boosting together leave
the amps linear): each band's frequency and gain, the mids' frequency, gain and Q, and every
knob, each group also with its gain (every other knob) moving against the rest, swept end to end
and back in 2 s and jumped in one block between each pair of travel points; and every knob
jumped between 30 seeded pairs of random settings. Worst crest per rate, from the first base alone
(the close-out's first step; the review rounds' bases and figures follow):

| Card | | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|---|
| early | swept together | -67.4 dB | -69.6 dB | -87.6 dB | -93.1 dB |
| | jumped together | -66.8 dB | -66.6 dB | -78.1 dB | -77.3 dB |
| | every knob, random settings | -68.1 dB | -71.5 dB | -80.7 dB | -83.5 dB |
| later | swept together | -67.2 dB | -69.4 dB | -87.1 dB | -89.2 dB |
| | jumped together | -62.2 dB | -62.2 dB | -67.4 dB | -76.5 dB |
| | every knob, random settings | -63.1 dB | -63.8 dB | -62.1 dB | -64.6 dB |

Three causes, all fixed: the cascades' root tracking compared angles across the negative real
axis unwrapped, so a pair turning real in the same design as two real roots met went to the
wrong labels and the stages re-grouped (every knob of the early card jumped together, -50.3 dB);
the network's gain ramped linearly while the cascades follow a spline about a block behind it,
so a cascade's scale moved ahead of its roots (every knob between random settings, -56.6 dB at
44.1 kHz; tools/netlist/README.md, *Network*); and a switch's new networks entered with the
transient of starting from rest (*Switches*). The later card's worst, about -62 dB, is two real
poles in different stages meeting and turning complex in a fast glide (a square-root corner in
each, which the spline rounds but cannot remove); a fresh search over 400 more random pairs per
rate found nothing above -62.5 dB.

Review round 1 widened the gate: the groups and the random jumps start from four bases (LF shelf
with HF bell and both filters in, as above; LF bell with HF shelf and both filters in; both shelves
with the high-pass in and the low-pass Off, the later card's run-time join; both bells with both
filters Off, the bands alone; a filter held Off stays out of the groups and the random settings),
and the jumps are measured at the tone's worst phase (a sine into the left channel and a cosine
into the right, one network carrying both at Tolerance 0: the crest at any phase is bounded by the
two channels' 3rd differences and levels, so a fixed jump instant no longer decides where the
click falls on the tone). Review round 2 added the fourth front state (LF bell, HF shelf, the
high-pass Off and the low-pass in) and 100 random pairs per base instead of 30, which had missed
the worst cases. Worst crest per rate over the five bases, `ViridianMeasure`, 2026-11-13:

| Card | | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|---|
| early | swept together | -65.3 dB | -67.5 dB | -85.6 dB | -103.5 dB |
| | jumped together | -52.7 dB | -54.9 dB | -77.2 dB | -74.4 dB |
| | every knob, random settings | -49.4 dB | -38.8 dB | -68.5 dB | -59.7 dB |
| later | swept together | -66.0 dB | -68.2 dB | -86.2 dB | -98.8 dB |
| | jumped together | -58.5 dB | -59.3 dB | -80.2 dB | -80.6 dB |
| | every knob, random settings | -47.7 dB | -48.7 dB | -55.5 dB | -37.7 dB |

Eight of the 30 test cases fail (`ViridianTests "[groups]"`):

| Card, base | Case | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|---|
| early, both bells, both filters Off | every knob, random pair 45 | -49.4 dB | -38.8 dB | | -59.7 dB |
| early, both bells, both filters Off | HMF frequency, gain and Q jumped (and against) | -52.7 / -59.7 dB | -54.9 / -58.7 dB | | |
| later, both bells, both filters Off | every knob, random pair 11 | -47.7 dB | -48.7 dB | -55.5 dB | -57.9 dB |
| later, both bells, both filters Off | HMF frequency and gain jumped | -58.5 dB | -59.3 dB | | |
| later, both shelves, high-pass in, low-pass Off | every knob, random pair 44 | -53.0 dB | -50.9 dB | -56.7 dB | -37.7 dB |
| later, LF shelf, HF bell, filters in | every knob, random pairs 11 and 58 | -59.1 dB | -58.7 dB | | |
| later, LF bell, HF shelf, filters in | HMF frequency and gain jumped | -59.2 dB | | | |
| later, LF bell, HF shelf, high-pass Off, low-pass in | HMF frequency and gain jumped | -59.1 dB | | | |

(Blank: within -60 dB.) The two worst, -37.7 and -38.8 dB, measure the same on the sources before
round 2. Round 2's root-finder fix (a pair that had met within a design bounced on the real axis
from real warm starts; tools/netlist/README.md, *Interacting blocks*) took the early card's pair 45
at 44.1 kHz from -42.6 to -49.4 dB. The cause of the rest is the one named above, not the bases:
on the later card's bands alone (`ConsoleLaterFrontDirect`, the pots of random pair 11, the 330 Hz
tone in quadrature) the crest is -57.8 dB, its peak 43.5 ms after the jump, where two real poles
held in different stages (-21.3 and -17.4, sigma) meet and turn complex (-18.6 ± 4.7i), each stage
taking one of them and the square-root corner of its path. Logged on the cards alone with the
cascades' roots at 44.1 kHz, the three traced (early pair 45, later pairs 11 and 44) each peak at
such a meeting, between stages 0 and 2, 1 and 5, and 1 and 10 of the front's cascade. The back
network alone stays at the clean sine's floor. A re-pairing at run time was built in round 2 and
dropped (PLAN.md *Open* 14).

M1c found two mechanisms and fixed both (tools/netlist/README.md, *Interacting blocks*). Most
cases are the meetings above, but the corner is carried into the audio by the coefficients'
spline: a quadratic B-spline is only C1, so its second derivative jumps at each design near the
corner (designing more often made it worse, a higher order better). The coefficients, the
matched sections and each network's gain now follow a quartic B-spline (C3) through the last
five designs. The worst case, the later card's pair 44 at 192 kHz, is a root the root finder
dropped: the high-pass front's leading coefficient falls below 1e-14 of the largest in the glide,
a finite real root at -292.6 kHz went to infinity and a pair moved from -141.8 ± 17.1i to -69.3 ±
63.2i kHz; the degree is now decided by the roots' size against a thousand times the sample rate.
The three traced jumps as the cards' pots, the cards alone (`ViridianTests_console "Console: every
pot jumped at once*"`, gate -60 dB), before and after:

| Jump | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|
| early, both filters Off, pair 45 | -49.1 → -76.2 dB | -38.0 → -78.4 | -68.1 → -96.5 | -59.4 → -111.8 |
| later, both filters Off, pair 11 | -45.6 → -70.5 | -47.8 → -72.3 | -54.6 → -90.9 | -58.3 → -107.4 |
| later, high-pass in, low-pass Off, pair 44 | -52.7 → -73.4 | -50.7 → -75.5 | -55.8 → -93.7 | -36.7 → -111.3 |

The gate grew with the fix (`ViridianTests "[groups]"`, 77 test cases): every knob jumped between
200 seeded random settings per base (the first 100 are round 2's), one test case per card, base
and rate; a preset change, every parameter at once (the knobs, both shape keys, each filter Off a
quarter of the time, the card, EQ In, Drive -12 ... +6 dB, Output -24 ... +24 dB) between 200
seeded pairs per card and rate; and A/B, 100 such pairs toggled every 50 and every 200 ms, often
before a glide or a switch change has finished. A whole setting's change moves the tone's level
by tens of dB, and each control glides at its own pace (Output in two stages of 10 ms, the pots
in two of 20 ms in their own coordinate): with Output raised while the bands cut the tone, the
level overshoots both settings in between, by up to 26 dB in 1000 pairs, and the crest against
the whole render's level reads the tone's own curvature in that swell (the clean sine's -76.6 dB
plus the swell over the mean: every one of 2000 pairs at 44.1 kHz over -63 dB swells by 12 ...
26 dB, every pair swelling under 1 dB measures -70 dB or below). Preset changes and A/B are
therefore measured against the tone's level within ±5 ms of each sample (`worstPhaseLocalCrestDb()`:
a clean tone reads the same at any level, a click where the tone is quiet reads larger; on the
old code it reads round 2's clicks at -33.3, -40.7 and -53.4 dB) and the swell is reported
(PLAN.md *Provisional* 8). Worst crest per rate, 2026-11-13 (200 pairs per base, or per card for
presets; before → after the fix):

| Card | | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|---|
| early | swept together | -65.3 → -65.3 dB | -67.5 → -67.5 | -85.6 → -85.5 | -103.5 → -103.5 |
| | jumped together | -52.7 → -69.6 | -54.9 → -71.8 | -77.2 → -89.8 | -74.4 → -105.4 |
| | every knob, random settings | -49.4 → -67.1 | -38.8 → -69.6 | -68.5 → -87.3 | -59.7 → -104.0 |
| | preset changes | -67.3 → -72.5 | -68.5 → -74.2 | -87.4 → -87.5 | -94.7 → -99.2 |
| | A/B every 50 and 200 ms | -62.7 → -72.7 | -63.6 → -74.7 | -83.4 → -89.7 | -87.7 → -103.0 |
| later | swept together | -66.0 → -66.0 | -68.2 → -68.2 | -86.2 → -86.2 | -98.8 → -104.1 |
| | jumped together | -58.5 → -68.1 | -59.3 → -70.3 | -80.2 → -88.2 | -80.6 → -105.2 |
| | every knob, random settings | -47.7 → -64.8 | -48.7 → -67.0 | -55.5 → -84.9 | -57.9 → -101.5 |
| | preset changes | -59.7 → -72.9 | -64.8 → -74.8 | -85.5 → -87.4 | -92.1 → -92.8 |
| | A/B every 50 and 200 ms | -56.9 → -67.9 | -58.9 → -70.1 | -80.9 → -80.9 | -87.6 → -92.7 |

On the old code 26 of the 77 test cases fail, on the new none. The cards' pot sweeps
(`ViridianTests_console`, 210 sweeps) moved by 0.001 dB at most; renders whose settings do not
change are the same to the byte (44 settings, both cards, Stereo, Mid, Side, Tolerance and Noise,
four rates, 16.7 million samples, built against the code before and after); after a jump has
settled the outputs differ by -124 dB, the states' different paths decaying. `ViridianMeasure`
runs 1000 random pairs per base, 1000 preset changes and 500 A/B pairs per card and rate, all
within the gate: every knob between random settings -64.5 / -66.4 / -85.3 / -94.4 dB (early, 44.1
... 192 kHz) and -62.5 / -64.7 / -82.7 / -91.6 dB (later; pair 292, the LMF at full boost and Q
about 4.2 gliding past the tone, the same with any spline order or control block; first read as
the LF bell); preset changes -71.0 /
-66.3 dB and A/B -71.0 / -67.9 dB at 44.1 kHz (early / later); the swell after a preset change up
to 26.4 dB. Re-run after M1c's antialiasing (the band-limits in the path, the latency 30): every knob
between random settings the same to 0.1 dB (-92.1 dB at 192 kHz on the later card, was -91.6),
preset changes -71.0 / -67.5 dB and A/B -71.0 / -68.0 dB at 44.1 kHz, the swell up to 26.4 dB.

M1c's control-block step. The quartic spline smooths a meeting of roots in different stages; it
does not remove it. Settings the gate had not sampled found a third case: the early card's back,
both filters Off, pair 719 of `ViridianMeasure`'s seeds (`measureSeeds`), the cards' pots of a
jump that clicked at -51.2 dB at 44.1 kHz and -53.4 dB at 48 (1 of the card's 1000 knob draws, at
one of their five filter and shape states). Its real poles at -578 Hz (stage 1) and -825 Hz (stage 3) meet and turn complex
(-737 ± 80i Hz), the two stages' coefficient steps rise to 2.7e-2 and 4.0e-2 in one design
(1.1e-2 ... 2.5e-2 in the designs either side), and the crest grows with the design rate as pair 45's did: 16-sample control
blocks -31.3 dB, 32 -51.2, 64 -70.4, 128 -73.1 (the card alone, 44.1 kHz). The networks design
every 64 samples up to 72 kHz since (*Pots*; tools/netlist/README.md, *Network*). The card jumps,
before → after (`ViridianTests_console "Console: every pot jumped at once*"`; at 96 and 192 kHz
the control block was already 128):

| Jump | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|
| early, both filters Off, pair 45 | -76.2 → -76.2 dB | -78.4 → -78.4 | -96.5 | -111.8 |
| later, both filters Off, pair 11 | -70.5 → -70.8 | -72.3 → -73.0 | -90.9 | -107.4 |
| later, high-pass in, low-pass Off, pair 44 | -73.4 → -73.4 | -75.5 → -75.6 | -93.7 | -111.3 |
| early, both filters Off, pair 719 (`measureSeeds`) | -51.2 → -70.4 | -53.4 → -73.5 | -91.6 | -88.9 |

Through the chain, worst crest per rate (44.1 / 48 / 96 / 192 kHz). `ViridianTests "[groups]"`
(77 test cases, all pass): every knob between 200 random settings per base -67.4 / -69.3 / -87.3 /
-104.0 dB (early) and -64.7 / -66.9 / -84.9 / -101.7 dB (later), within 0.3 dB of before; groups
swept together -65.3 / -67.5 / -85.5 / -103.5 (early) and -65.9 / -68.2 / -86.2 / -104.1 (later),
jumped together -69.6 / -71.8 / -89.8 / -105.7 and -68.1 / -70.3 / -88.3 / -105.4; preset changes
-72.5 / -72.8 dB, A/B -72.5 / -68.0 dB at 44.1 kHz (early / later). `ViridianMeasure` (its long
runs on `measureSeeds` now, settings the ctest's do not sample, though not held out: the control
block was chosen on them; they had been the ctest's 200 pairs and 800 more): every knob between random settings -62.6 / -64.8 / -82.8 / -88.5 dB (early)
and -62.9 / -65.1 / -83.0 / -97.6 dB (later), preset changes -69.4 / -68.4 dB and A/B -72.3 /
-70.4 dB at 44.1 kHz, the swell after a preset change up to 25.5 dB. `ViridianMeasure all` on the gate rows
(issue #68, 2026-12-15, every gated row passes) reads the same random, preset and swept figures;
groups jumped together -69.6 / -71.8 / -89.8 / -105.7 (early) and -67.7 / -69.9 / -87.8 / -104.9 dB
(later), A/B toggled at 44.1 kHz -72.3 / -70.4 dB. The worst random pairs (early
842 and later 557 at 44.1 kHz; the ctest's early 112 and later 111) are the LMF boosted gliding
past the tone, which swells 8 ... 13 dB over the render's level: the same at control blocks of 32
and 64 within 0.3 dB, and read against the tone's level within ±5 ms -73.7 ... -76.1 dB. So is the earlier report's pair 292
(-62.5 dB, the LMF at full boost and Q about 4.2; the LMF alone -64.0 dB, every band but it
-73.6 dB). A third seed set (offset 104729, later card) has one such pair over the gate, -59.4 ...
-59.7 dB at 44.1 kHz, the same at control blocks of 1 to 64 samples, -73.0 dB against the local
level (PLAN.md *Provisional* 9). Two sets M1c had not used (offsets 31337 and 999983, both cards,
44.1 and 48 kHz, each card's 1000 knob draws at the five bases' filter and shape states; M1c review
round 1) read -62.75 and -61.56 dB at worst, none of their 20 000 renders each over -60 dB. A fourth
(offset 271828, review round 2) reads -57.1 dB at 44.1 kHz and -59.3 dB at 48 (the later card's
pair 113, the LMF at full boost gliding across the tone; -71.8 dB against the local level), 4 of
its 20 000 renders over -60 dB, the early card's worst -64.2 dB.

Unchanged by the step: renders whose settings do not change, and the golden renders, are the same
to the byte (the steady set above, against a build of the code before); after a jump has settled
the outputs differ by -126.8 dB at worst; the cards' pot sweeps; every figure of the curves,
display = audio, flat, Drive, aliasing and single-knob tables above.

**Real time.** Nothing allocates in `process()` while every parameter is automated at random,
model, Alt, filters into and out of Off and Tolerance on and off included (44.1 and 192 kHz,
`AllocationTests.cpp`). The longest callback, stereo, best of five runs, after each of 48
changes (every switch each way on both cards, Stereo's three modes, Alt, the model to and from
each other model, each also at Drive +24 dB, where the amps' 8x path runs on every sample), and
with every knob moving every block while a switch changes every 50 ms (Alt, either shape, either
filter to Off; Tolerance 0 and 50 %, Drive 0 and +24 dB; `ViridianTests "Gates: no callback*"`,
gate three quarters of the period at 96 kHz in blocks of 32 and 48 kHz in blocks of 64, and at
192 kHz in blocks of 64), 2026-11-13, M1c:

| | 48 kHz, blocks of 64 (1.33 ms) | 96 kHz, blocks of 32 (0.33 ms) | 192 kHz, blocks of 64 (0.33 ms) |
|---|---|---|---|
| worst change: the later card's low-pass Off, Drive 0 / +24 dB | 0.125 / 0.247 ms (19 %) | 0.068 / 0.131 ms (39 %) | 0.072 / 0.209 ms (63 %) |
| the high-pass to Off, later card, Drive 0 / +24 dB | 0.052 / 0.155 ms | 0.031 / 0.082 ms | 0.036 / 0.136 ms |
| Tolerance 0 -> 50 %, later card, Drive 0 / +24 dB | 0.045 / 0.159 ms | 0.032 / 0.081 ms | 0.040 / 0.141 ms |
| a placeholder -> Console (later card), Drive 0 / +24 dB | 0.051 / 0.173 ms | 0.039 / 0.100 ms | 0.042 / 0.186 ms; 0.217 ms (65 %) from Inductor, the worst |
| first callback after prepare / reset, later card, Tolerance 50 % | 0.022 / 0.096 ms | 0.012 / 0.037 ms | 0.018 / 0.092 ms |
| every knob moving, switches changing: worst (later card, Tolerance 50 %, Drive +24 dB) | 0.447 ms (34 %) | 0.184 ms (55 %) | |
| the same at Drive 0 / Tolerance 0 and Drive +24 dB | 0.311 / 0.310 ms | 0.130 / 0.182 ms | |

The two "every knob moving" rows are from M1c's control-block step (64-sample control blocks up to
72 kHz, *Pots*): at 48 kHz in blocks of 64 such a callback held two designs of each network and
holds one now (0.647 ms, 49 %, and 0.501 / 0.405 ms before; interleaved runs of both builds 0.65
... 0.67 against 0.44 ... 0.46 ms); re-measured then, the single changes are as in the table
within 0.04 ms (the worst 0.129 / 0.208 / 0.216 ms). M1c's close-out (the same output to the bit,
fewer instructions into the rails), at a load of 3 ... 5: the worst single change 0.213 / 0.150 /
0.221 ms (16 / 45 / 66 %), every knob moving 0.455 / 0.215 ms (34 / 65 %; 0.189 ms in another
run). Callbacks this short move by 0.02 ... 0.03 ms between runs on a quiet machine; under other
sessions' load (averages of 30 ... 59 on 24 threads) they read up to 0.238 ms (71 %) at 96 kHz.

At Drive +24 dB the amps' residual runs on every sample and costs about twice what it did before
M1c (*CPU*): review round 2 measured 0.173 / 0.093 / 0.128 ms for the worst change at Drive +24 dB
and 0.517 / 0.138 ms with every knob moving; the 192 kHz column is the closest to the gate.

Each step designs about 40 µs of a network (*Switches*); a callback at 48 kHz in blocks of 64
takes two steps. Before the steps a change designed a whole network per callback (the later
card's high-pass joined to its bands, 0.37 ms) and `prepare()` and `reset()` left the designs to
the first callback (0.88 ms with Tolerance): 161 % and 242 % of the 96 kHz period. With every knob
automated a switch change measured 0.54 ms (162 %) before review round 1: the set being built
followed the knobs, every network designed in the same callback, and the root finder spent most
of its time in the library's complex division and hypot (*Switches*, *Pots*). Round 1 left
0.270 ms (81 %), one warm tracking of the later card's coupled front in one callback (175 µs):
its matching recomputed every distance per round, and a pair that had met within a design bounced
on the real axis from real warm starts until the cold restart. Both fixed in round 2
(tools/netlist/README.md, *Interacting blocks*).

**Denormals.** The chain relies on FTZ/DAZ, which the processor and the tools set: with it, a 1 s
noise burst then silence costs 0.73 % from 5 to 10 s (early card), as at rest; without it the
amps' and oversamplers' states (`common/dsp`) decay through subnormals and the same costs
14.9 % (measured in M1, with the 2x clip; an idle 8x residual holds no state, and restarts from
zero). The networks flush their own states every control block.

**Tolerance, Noise, determinism.** Tolerance 0 keeps L and R bit-identical (Drive +18 dB, every
band at work); Noise 0 gives exact silence for silence at Drive +24 dB; Noise 100 % is -109.7 dB
RMS against sample 1.0 (48 kHz). Block sizes 1 ... 4096 and variable give the same output, model
changes included, and renders are bit-identical across reset and prepare (`ViridianTests`,
`[chain]`). Latency: 30 samples (33 since Inductor's coil is resampled, *Deviations* 14), the same for every model and rate: two 2x pairs of 3.32 samples,
three band-limits of 0.43 and each amp's linear-phase path to its 8x clip, 11 samples (29.92,
rounded; a model not built yet runs through the same two pairs and band-limits and a 22-sample
pad, so a model crossfade stays in phase; the dry path for Bypass is a plain 30-sample delay,
PLAN.md *Provisional* 5).

**Laws.** At the calibration points the gain read-out is the band's deviation within
0.0004 dB (every band, both cards, -range ... +range in seven steps) and the Q read-out the
band's Q within 0.66 %; the frequency law inverts its nominal frequency to 1e-9. The gain tables
end exactly on the travel's ends (1.0, 0.0): a knob at its end puts the wiper on the end, where
the segment is a short. A wiper 1e-16 short of it would be a 3e-12 ohm segment, which ngspice
solves 0.4 dB wrong (later HMF at full boost), so `laws.py` pins the ends.

**CPU** (48 kHz stereo, one core, the chain with both amps, both oversampler pairs and the three
band-limits; PLAN.md *Performance budget*, Settled 22 and *Provisional* 10: 3 % worst case with the
controls at rest up to the amps' rails at Drive 0, Noise and Tolerance included; driven into the
rails, by Drive, the input's level or a boost, the provisional 10 % ceiling; medians of seven 3 s
runs of `consoleCpuCases()`, `ViridianTests "Gates: CPU*"` and `ViridianMeasure`, which fail over
them), 2026-11-14, M1c review round 2 (the knee sampled where nearly linear, *Amplifier*), two
`[.perf]` runs at a load of 3 ... 11, the first shown (the second within 0.08 points); round 1's
figures in brackets:

| Up to the rails, Drive 0 (budget 3 %), early / later card | Noise and Tolerance 0 | 100 % |
|---|---|---|
| Init, noise peaking at -12 dBFS | 0.68 / 0.75 % | 0.76 / 0.81 % |
| Init, noise peaking at -1 dBFS (sparse peaks: 1.07 of the swing in the input amp, 1.15 in T8) | 2.24 / 2.31 % | 2.31 / 2.36 % |
| Init, 1 kHz sine peaking at +5 dBFS (0.97 of the swing in both) | **3.19 / 3.23 %** (4.11 / 4.22) | **3.24 / 3.29 %** (4.22 / 4.34) |
| Init, 15 kHz sine peaking at +5 dBFS (0.97 of the swing in both) | **4.01 / 3.95 %** (5.04 / 5.05) | **4.00 / 4.10 %** |
| every band at work, noise peaking at -12 dBFS | 0.77 / 0.86 % | 0.83 / 0.93 % |
| every band at work, noise peaking at -1 dBFS | 1.97 / 2.09 % | 2.04 / 2.19 % |
| every band at work, 1 kHz sine peaking at +4 dBFS (T8 0.88 / 0.96 of the swing) | **3.09 / 3.34 %** (3.51 / 4.05) | **3.21 / 3.33 %** (3.74 / 3.93) |
| HF bell at full boost at 100 %, noise up to T8's rails (-13 / -14 dBFS) | | 1.51 / 1.55 % |
| HF shelf at full boost at 90 %, noise up to T8's rails (-12 / -11 dBFS) | | 1.49 / 1.57 % |
| every band boosted as shelves, noise up to T8's rails (-17 dBFS) | | 1.44 / 1.48 % |

| Into the rails (ceiling 10 %), Noise and Tolerance 100 %, early / later card | Drive +24 dB, noise peaking at -12 dBFS | -6 dBFS | -1 dBFS | Drive 0, noise peaking at -1 dBFS | +4 dBFS |
|---|---|---|---|---|---|
| Init | 8.51 / 8.60 % | 9.74 / 9.74 % (10.29 / 10.42) | 9.86 / 9.95 % (10.37 / 10.49) | | 4.47 / 4.53 % |
| every band at work | 7.33 / 7.55 % | 8.35 / 8.55 % | 8.45 / 8.69 % | | 3.76 / 4.03 % |
| HF bell at full boost at 100 % | **10.53 / 10.95 %** (11.16 / 11.53) | **10.88 / 11.20 %** (11.52 / 11.92) | **10.80 / 11.02 %** (11.46 / 11.62) | 5.92 / 6.23 % | 7.89 / 8.15 % |
| HF shelf at full boost at 90 % | **10.70 / 10.69 %** (11.43 / 11.43) | **11.04 / 11.07 %** (11.74 / 11.77) | **10.93 / 11.02 %** (11.56 / 11.64) | 5.74 / 5.52 % | 7.85 / 7.84 % |
| every band boosted as shelves | 9.95 / 9.88 % (10.58 / 10.61) | **10.22 / 10.34 %** (10.84 / 11.09) | **10.03 / 10.21 %** (10.65 / 10.76) | 5.96 / 5.96 % | 7.45 / 7.37 % |

Bold: over the limit (PLAN.md *Open* 17): 12 of the 34 cases up to the rails and 16 of the 50
into them, the same 28 in both runs. Before M1c's review round 1 the gates timed only the noise
rows and Drive +24 dB at -12 dBFS on Init and every band at work. Noise spends little time near
its peaks (1.1 % of the input amp's samples above the knee's 0.65 at -1 dBFS); a sine 54 %, and
the residual runs on each of those segments. A 1 kHz sine at Init cost (round 1) 1.49 / 1.56 %
peaking at -1 dBFS, 1.83 / 1.90 % at +1, 2.70 / 2.77 % at +2, 3.17 / 3.24 % at +3, 3.37 / 3.48 %
at +4 and 4.10 / 4.21 % at +5 dBFS. A 15 kHz sine costs more: near its peak the segments are too
fast for the knee to be sampled (*Amplifier*), and a stage costs 1.60 % of a core with it at 0.97 of
the swing, 1.28 % with a 1 kHz one (one stereo stage at 96 kHz, scratch harness; 2.25 and 1.78 %
in round 1). Where the rest goes, the 1 kHz sine at +5 dBFS timed with parts of the stage left out
(one stage, scratch builds): of its 1.24 % the residual's segment steps take 0.58 points (the
knee's lookups and pieces, the compensation FIRs 0.14 of them), the FIRs to and from 8x and the
prefilter about 0.4, the main path's triangle 0.17; without the knee at all the stage costs
0.91 %, so the knee is no longer what the budget needs, the residual's machinery near the rails
is. At Drive +24 dB (the later HF bell at full boost at 90 %, -6 dBFS) round 1 timed 2.0 % without
the residual's segment steps, 7.4 % without the knee, 8.0 % without the exact clip and slew, 9.4 %
without the knee's splits, of 11.6 %; the exact clip and slew and the residual's per-segment work
(about seven mispredicted branches per segment in cachegrind, decisions on the signal) are most of
what is left. M1c's close-out had measured Drive +24 dB at 7.87 ... 9.22 % on the quiet rows
alone.

Reported: every band at work with Noise and Tolerance at 100 %, noise at -6 dBFS 1.57 / 1.68 %,
Drive +6 dB 1.57 / 1.68 %, the four band frequencies moving 5.2 / 7.5 % (2.9 / 4.1 % without
Noise and Tolerance; 8.2 / 12.4 % and 4.5 / 6.3 % with 32-sample control blocks, before M1c's
control-block step); while a model change to a placeholder and back runs both models 1.30 ...
1.42 % against the two budgets' sum (6 ... 8 %). The three band-limits cost 0.10 % together. Before
M1c (review round 2) the figures were 0.65 / 0.75 % at rest, 2.11 ... 2.62 % at -1 dBFS and 4.53
... 4.77 % at Drive +24 dB: the residual now runs on the cubic spline and solves each segment with
its slope's and its rail crossings' roots, about twice the work per clipped sample, and the main
path's triangle runs near the rails. Where it goes at Drive +24 dB (callgrind instruction counts,
early card, Init, the designs at prepare left out): the residual's per-segment step 41 %, the exact
segment solver with its pieces and limiter 18 %, the knee's pieces 10 %, the band-limits 2 %. M1c's design step timed the alternatives (*Amplifier*): the
window from 0.5 of the swing costs 3.1 % at -1 dBFS, from 0.7 2.2 %; the residual always on 1.5
... 1.7 % at rest. At rest every cascade stage is real and runs a block at a time, two channels in
one loop (or, with Tolerance, the two channels' networks side by side): the later card at 100 %
Tolerance and Noise measured 1.04 % run one channel after the other.

**Golden files.** `tests/golden/console.f32` and `console-alt.f32`: 1 s at 48 kHz through the
chain on each card (a sweep, low bursts into the rails at Drive +9 dB, noise; every band and both
filters at work, Tolerance 30 %, Noise 20 %), re-recorded 2026-11-13 in M1c (PLAN.md Settled 16,
*Provisional* 4: an intended change of sound). The previous files through the three band-limits
match the new ones to -98 ... -114 dB on the sweep, where the amps are linear; the bursts into the
rails differ by -71 ... -80 dB and the noise by -86 ... -102 dB (the amps' antialiasing near the
rails). `[golden]` fails a change above -100 dB. The knee sampled where nearly linear (M1c review
round 2) moves the renders by -134.4 / -132.8 dB against the files (early / later): not re-recorded.

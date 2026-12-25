# Mastering: clean discrete parametric

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A transformerless, all-discrete, fully parametric equaliser with continuous controls and symmetric
boost and cut: the reference for transparency. Behaviour reference: the **GML Model 8200**
parametric equaliser (George Massenburg Labs); the **Sontec MES-432** is the same class but was not
sourced. Hardware names appear only here and in `PLAN.md`.

Status: built in M2 (*Circuit*, *Amplifier*, *Measured*); the sources and step tables are M0's.
**No schematic was obtained**; the 8200's is not public, so the circuit is ours. **unsourced: plan
value** marks numbers with no primary source.

## Sources

| Source | What it gives | Trust |
|---|---|---|
| George Massenburg Labs, *Model 8200 Parametric Equalizer Series II* owner's manual | features, controls, band table, specifications with test notes, gain/Q/phase plots | manufacturer |
| G. Massenburg, "Parametric Equalization", AES 42nd Convention, 1972, paper K-2 | the parametric EQ's original description (all-active RC, no inductors) | seen only as an AES E-Library listing in search results; full text not read |
| GroupDIY thread "Massenburg EQ schematic?" (search-result text only) | a builder's remark that the Massenburg and Sontec EQs share a topology | secondary, unverified |

Not obtained: any 8200 or MES-432 schematic, the MES-432 manual.

## Step tables

All controls continuous (8200 manual):

| Band | Frequency | Q | Gain |
|---|---|---|---|
| 1 (Low) | 15 Hz–800 Hz | 0.4–4.0, or shelf (counter-clockwise detent) | ±15 dB |
| 2 | 15 Hz–800 Hz | 0.4–4.0 | ±15 dB |
| 3 | 120 Hz–8 kHz | 0.4–4.0 | ±15 dB |
| 4 | 400 Hz–26 kHz | 0.4–4.0 | ±15 dB |
| 5 (High) | 400 Hz–26 kHz | 0.4–4.0, or shelf (counter-clockwise detent) | ±15 dB |

- The manual defines Q as the centre frequency of the alteration over its bandwidth. Which
  bandwidth is not stated. Ours: between the points at half the gain in dB (DECISIONS.md,
  *Provisional* 12).
- Gain: continuous from −15 to +15 dB, with an accurate 0 dB position and no detent. The
  manual's gain-step and Q-step plots show symmetric boost and cut families.
- The frequency legends are approximate and vary slightly between units (manual).
- No high- or low-pass filter on the 8200.

## Circuit

What the manual states: an all-discrete class-A design with no integrated circuits and no
interstage or coupling capacitors; transformerless, with an electronically balanced input buffer
and a direct-coupled output held by a DC servo; the GML 9202 discrete op-amp (low noise, wide
bandwidth); carbon-film pots; no tantalum, ceramic or electrolytic capacitors in the signal path;
±28 V supply with board-level regulation to ±18 V. The pots sit where their noise is attenuated,
and noise rises in proportion to gain, frequency and Q.

The band topology is **unsourced**. Massenburg's 1972 paper describes an all-active RC design
(per its listing); the forum remark ties the 8200 and the MES-432 to one topology but names none.

### As built (`MasteringTopology.h`)

Our own circuit: six buffered second-order sections in series, high-pass, Low, Low-Mid, High-Mid,
High, low-pass; no netlist file, the polynomials are written out. With A = 10^(dB / 40),
w the band's frequency and Q the knob's:

- **Bell:** H = (s² + A w/Q s + w²) / (s² + w/(A Q) s + w²). Gain A² at w; between the half-gain
  (dB) points the bandwidth is w / Q at every gain. Cut swaps numerator and denominator, so it is
  boost undone to the last bit of the arithmetic.
- **Filters:** second-order Butterworth.
- 26 kHz (High-Mid, High) stays at every rate: the frequency map realises roots above Nyquist, and
  what is left of the band below it is the circuit's (DECISIONS.md, *Provisional* 13).

### Shelves

H = (A w² + r k s + s²) / (w²/A + k/r s + s²) for the low shelf, r = √A, k = w / (Q · 0.559); the high
shelf mirrored. The gain is A² on the shelf's side and exactly half of it (dB) at w. The factor
0.559 (√½ over the middle of the Q travel, 1.265) puts the steepest slope without a bump at the
knob's middle: below it the shelf gets gentler, above it it overshoots at both ends of its slope,
more than 1 dB at Q 4 and +15 dB. The 8200's shelf is a detent of the Q knob and has no Q of its
own; giving it one is ours.

## Amplifier

| Item | Value (8200 manual) |
|---|---|
| Op-amp | GML 9202 discrete, 30 V/µs slew |
| Clipping | +26.8 dBu, input and output (THD+N above 0.1 %) |
| THD | < 0.001 % EQ out (1 kHz at +20 dBu, includes the analyser's 0.0007 % residual); 0.0015 % EQ in; 20 Hz–20 kHz |
| IMD | 0.0015 % SMPTE at +20 dBu, EQ in or out: equal to the analyser's stated residual |
| Response | ±0.01 dB 20 Hz–20 kHz; ±0.1 dB 10 Hz–80 kHz; −3 dB at 260 kHz and well below 10 Hz |
| Noise | EQ out −118 dBu spot, −98 dBu broadband; EQ in −100 dBu spot, −80 dBu broadband |
| Input | 20 kΩ balanced bridging, 52–60 dB CMRR |

0.0015 % is −96.5 dB. The manual states the test level (+20 dBu, 6.8 dB under clipping) for the
EQ-out figure only. `PLAN.md`'s gate (THD below −100 dB at Drive 0) is ours and is measured at the
plug-in's nominal level, which M2 maps to dBu.

As built: two `OpAmpStage`s (`common/dsp/OpAmpClip.h`, the Console's), in and out, clipping at
+26.8 dBu with 30 V/µs; loop gain 5000 (ours: puts THD at 0 dBFS near the published 0.0015 %); no
transformers. Hiss at Noise 100 %: the EQ-in figure, −80 dBu; no hum (sourced nowhere).

## Measured

2026-12-25, through the chain (`ViridianTests "[models]"`, `VIRIDIAN_MODEL=mastering … "[.models]"`):

| What | Result | Gate |
|---|---|---|
| Curve heard against the circuit, 44.1 … 192 kHz | 0.003 dB at worst | 0.05 |
| THD at 0 dBFS (+18 dBu), Drive 0: 50 Hz, 1 kHz, 10 kHz | −102.5, −102.5, −106.7 dB | −100 |
| THD at −20 dBFS, 1 kHz | −143.3 dB | |
| Aliasing at worst over Drive (15 kHz, +24 dB, flat, 44.1 kHz) | −105.3 dBc | −80 |
| Level over Drive −12 … +24 dB | 0.000 dB | 0.1 |

## Published digital models

None in the literature searched.

## What the gates must reproduce

1. **Prototype accuracy.** Curves match the analog prototype within 0.05 dB (`PLAN.md`).
2. **Symmetry.** Cut is the exact inverse of boost at every frequency, gain and Q.
3. **Ranges.** ±15 dB, Q 0.4–4, the band frequency limits above, shelf on the outer bands.
4. **Flat is flat.** At 0 dB gain the band is exactly transparent, whatever its frequency and Q.
5. **Transparency.** THD below −100 dB at Drive 0 (`PLAN.md`), against the 0.0015 % spec.

## Differences from `PLAN.md`'s slot mapping

The slot-mapping rows below are applied in M0: `PLAN.md`'s table and `src/dsp/ModelInfo.cpp` carry
them.

The 8200 has five bands and no filters; Viridian has four band slots plus HPF and LPF.

| Slot | PLAN | Sourced | Action |
|---|---|---|---|
| HPF | 10–500 Hz, 12 dB/oct | none on the 8200 | **unsourced: plan value** |
| Low | 10 Hz–1 kHz, Q 0.4–4, shelf/bell | band 1: 15–800 Hz, Q 0.4–4 or shelf | 15–800 Hz |
| Low-Mid | 30 Hz–3 kHz, Q 0.4–4 | band 2: 15–800 Hz, or band 3: 120 Hz–8 kHz | band 3 (120 Hz–8 kHz) covers the most ground between Low and High; band 2 would duplicate Low |
| High-Mid | 300 Hz–20 kHz, Q 0.4–4 | band 4: 400 Hz–26 kHz | 400 Hz–26 kHz |
| High | 1–25 kHz, shelf/bell | band 5: 400 Hz–26 kHz, Q 0.4–4 or shelf | 400 Hz–26 kHz |
| LPF | 2–40 kHz, 12 dB/oct | none on the 8200 | **unsourced: plan value** |
| Gain, Q | ±15 dB, 0.4–4 | same | none |

At 44.1 and 48 kHz the 26 kHz top of bands 4 and 5 lies above Nyquist; how the frequency range
behaves there is a decision for M2, recorded here when made.

## Unsourced

- Every schematic; the band topology is ours.
- The Q definition's bandwidth convention.
- Rails and open-loop gain of the 9202.
- HPF and LPF (plan values).
- The MES-432 entirely.

## References

- George Massenburg Labs, *Model 8200 Parametric Equalizer Series II*, owner's manual: features,
  operation, specifications and notes, Appendix A plots.
- G. Massenburg, "Parametric Equalization", 42nd AES Convention, Los Angeles, 1972, paper K-2
  (listing only).

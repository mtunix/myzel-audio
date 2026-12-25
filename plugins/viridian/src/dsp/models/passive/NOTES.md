# Passive: tube program EQ with a mid dip

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A passive LCR equaliser in front of a two-stage push-pull valve amplifier that makes up its
insertion loss. Behaviour reference: the Pulse Techniques **Pultec EQP-1A** program equaliser for
the low shelf boost/attenuate, the resonant high boost and the high shelf attenuator, plus the
**Pultec MEQ-5** midrange equaliser for the dip (Low-Mid slot). Hardware names appear only here and
in `PLAN.md`.

Status: built in M3 (*As built*, *Dip section*, *Amplifier and transformers*, *Measured*); the
sources, step tables and drawings are M0's. Every value is marked with where it comes from;
**unsourced: plan value** means no primary source was found and the number is `PLAN.md`'s.

## Sources

What was actually read, and how far each can be trusted:

| Source | What it gives | Trust |
|---|---|---|
| Pulse Techniques, *Pultec Program Equalizer Model EQP-1A* (8 pages: spec sheet, EQP-1A3 sheet, response curves, operating instructions, pot list, EQP-1R network drawing, EQP-1A amplifier drawing DWG E-72,658-2, EQP-1R amplifier DWG E-112,353-7) | step tables, ranges, pot values and tapers, the amplifier schematic, the curve families | primary; the network drawing in this document is the **EQP-1R**, not the EQP-1A |
| J. Erland (Gyraf Audio), *Do-A-Pultec* page: `pultech.gif` (PE-1A filter and amp, Nov 2001), `meq5.gif` (MEQ-5 filter sections, Feb 2002) | an EQP-1A-type network with per-position capacitors and inductances; the MEQ-5 dip network | reverse-engineered; the author notes the transformer data are guesswork |
| A. Barrera Herrero, *Pultec EQP-1A Modeling with Wave Digital Filters*, MSc thesis, Universitat Pompeu Fabra 2023 (Zenodo 8382764) | a published digital model and its errors; insertion loss; how they sourced the circuit | secondary |

Not obtained: the original EQP-1A equaliser-network drawing (the manual carries the EQP-1R network
instead), the MEQ-5 manual. The SMC 2024 paper by the same group (Barrera, Lizarraga-Seijas,
Font, *Modeling the Pultec EQP-1A with Wave Digital Filters*) was found in a search but could not
be downloaded (host unreachable); it is not cited for any value here.

## Step tables

From the EQP-1A spec sheet and operating instructions unless marked.

| Control | Positions | Range | Part (manual p. 5) |
|---|---|---|---|
| Low Frequency (switch, shared by boost and atten) | 20, 30, 60, 100 Hz | | |
| Low Boost (shelf) | continuous, panel 0–10 | 0 to 13.5 dB | 10 kΩ, audio (log) taper |
| Low Atten (shelf) | continuous, panel 0–10 | 0 to 17.5 dB | 100 kΩ, audio (log) taper |
| High Frequency (boost, switch) | 3, 4, 5, 8, 10, 12, 16 kHz | | |
| High Boost (peak) | continuous, panel 0–10 | 0 to 18 dB | 10 kΩ, linear |
| Bandwidth (high boost) | continuous, sharp … broad | | 2.5 kΩ, linear |
| Atten Sel (switch) | 5, 10, 20 kHz | | |
| High Atten (shelf) | continuous, panel 0–10 | 0 to 16 dB | 1 kΩ, linear |
| Dip frequency (MEQ-5) | 0.2, 0.3, 0.5, 0.7, 1, 1.5, 2, 3, 4, 5, 7 kHz | | (Gyraf MEQ-5 drawing legend) |
| Dip depth (MEQ-5) | continuous | 0 to 10 dB: **secondary** (retailer listings only) | 2.5 kΩ, counter-clockwise log taper (manual p. 5, MEQ-5 entry) |

What the manual says about the controls, which the model must keep:

- The low boost and atten work on the same Low Frequency curve. The manual says not to boost and
  attenuate together on the low frequencies; doing it anyway is the well-known "trick" (below).
- High boost and high atten have separate frequency switches and may be used together.
- The IN-OUT key moved off IN equals every boost and attenuate control at zero; **the amplifier
  stays in the circuit**. This is exactly Viridian's EQ In key.
- Boost, attenuate and bandwidth are continuous controls: the manual's curve families are
  typical settings, not steps.

Filter slopes: the shelves are first-order RC/RL sections (6 dB/oct asymptotes); the high boost is
a second-order series resonance. No HPF or LPF (the HPF and LPF slots dim, as `PLAN.md` says).

## Circuit

### Network: EQP-1A type, as drawn by Gyraf

The equaliser sits between the input transformer's terminated secondary and the interstage
transformer. Read from `pultech.gif` at its resolution; the netlist built from it reaches the manual's ranges
and shapes (*Measured*):

```
 IN (600:600 secondary, 570 Ω termination)
  ├─ Boost Hi 10 kΩ (lin), IN → A; wiper ─[C_hb]─[L_hb tap]─[Bandwidth 2.2 kΩ rheostat]─► OUT
  A ─[R_cut 100 kΩ (log) rheostat ∥ C_cut]─ C ─[1 kΩ]─ OUT
  A ─[1 MΩ]─ OUT
  A ─[Cut Hi 1 kΩ]─ F ;  Cut Hi wiper ─[75 Ω]─[C_hc]─ F
  OUT ─[10 kΩ]─ E ;  E = F ;  E ─[C_lb ∥ Boost Lo 10 kΩ (log) rheostat]─ ground
 OUT ─► interstage transformer 10k:10k+10k (primary DCR 637 Ω, secondary 2 × 513 Ω)
```

Per-position parts on the Gyraf drawing:

| Low Frequency | C_lb (boost leg) | C_cut (atten leg) |
|---|---|---|
| 20 Hz | 2.2 µF | 100 nF |
| 30 Hz | 1 µF | 47 nF |
| 60 Hz | 470 nF | 22 nF |
| 100 Hz | 330 nF | 15 nF |

| High boost | C_hb | L_hb | √(LC) resonance (computed here) |
|---|---|---|---|
| 3 kHz | 15 nF | 175 mH | 3.1 kHz |
| 4 kHz | 15 nF | 100 mH | 4.1 kHz |
| 5 kHz | 10 nF | 90 mH | 5.3 kHz |
| 6 kHz on the drawing (8 kHz on the hardware) | 10 nF | 65 mH | 6.2 kHz |
| 10 kHz | 6.8 nF | 35 mH | 10.3 kHz |
| 12 kHz | 6.8 nF | 23 mH | 12.7 kHz |
| 16 kHz | 3.3 nF | 19 mH | 20.1 kHz |

The drawing lists a second column of 175 / 100 / 50 / 22 mH beside the inductances; it reads as the
winding's tap values but is not labelled. Two entries disagree with the hardware: the 6 kHz
position (the EQP-1A panel and spec sheet say 8 kHz) and the 16 kHz values, whose bare LC
resonance is 20 kHz. The source and load impedances pull the peak, so the netlist decides: with those
parts the 16 kHz peak lands high, so its inductance and the 8 kHz position's are **unsourced** and
ours (*As built*).

High atten: C_hc 47 nF, 47 nF, 150 nF for 20, 10, 5 kHz. Whether the switch selects them singly or
in parallel is not readable at the drawing's resolution: resolve it in ngspice against the manual's
5/10/20 kHz attenuate curves.

Indicative check of the "trick" geometry (computed here from the table, not a source): at full
setting the boost leg's corner 1/(2π · 10 kΩ · C_lb) is 7.2 / 15.9 / 33.9 / 48.2 Hz and the cut
leg's 1/(2π · 100 kΩ · C_cut) is 15.9 / 33.9 / 72.3 / 106 Hz. The cut sits about an octave above the
boost on every position, consistent with the bump-below-a-dip that boost plus cut gives.

### Network: EQP-1R, as drawn in the manual

The manual's only network drawing is the EQP-1R, a sibling with fewer frequencies. Same
family: 620 Ω input shunt, 10 kΩ linear high boost, 2.5 kΩ linear bandwidth with a 1 MΩ, a
tapped 50 mH + 100 mH inductor, 1 kΩ linear high atten with an 82 Ω and a 0.13 µF capacitor
(legibility uncertain), 100 kΩ log low atten with capacitors read as 0.0362 / 0.02 / 0.01 µF,
a 12 kΩ, and the low boost pot with capacitors read as 1 / 0.5 / 0.28 µF on 30 / 60 / 100 Hz.
Several values are only partly legible in the copy read. Barrera (2023) built his LTspice
circuit from this drawing plus Gyraf's and then adjusted values to a measured reissue; Viridian
does not copy his adjusted values (`PLAN.md`: no curve fitting to measurements).

### As built (`netlist/program.cir`, `PassiveTopology.h`)

One interacting network of degree 5 between a 300 Ω source (600 Ω matched, seen from the
terminated secondary) and the interstage transformer's load (43 kΩ through 1:2, 10.75 kΩ). The
pots are the manual's: 10 kΩ and 100 kΩ audio taper for the lows (15 % of the track at half turn), linear
10 kΩ, 2.5 kΩ and 1 kΩ for the highs, 2 Ω left at every pot's end.

- **H(s)** is written as Kirchhoff's sum over the network's spanning trees: every term is
  positive, so nothing cancels however far apart the pots' halves are. (tools/netlist's symbolic
  elimination of this network did not finish.) Against ngspice: 1e-4 dB over the test's grid.
- **High atten:** the switch puts its capacitors in parallel: 47 nF for 20 kHz, 94 nF for 10,
  197 nF for 5. That reading spaces the three curves an octave apart, as the manual's are.
- **High boost:** Gyraf's parts, but for two positions that miss their legend: 8 kHz takes 10 nF
  with 40 mH (his drawing has a 6 kHz position there) and 16 kHz 3.3 nF with 30 mH (his 19 mH
  resonates at 20 kHz). Both inductances are ours, computed from the legend. The coil's winding: 100 Ω, ours.
- **Make-up:** the network and the dip lose 27 dB at DC when flat; the amplifier gives it back.
- **Flat is the circuit's** (Settled 12): the bandwidth leg bridges the high boost pot even at 0, so
  the flat setting lifts the band at the High-Mid frequency by 0.54 dB with Bandwidth in the middle
  and 1.2 dB with it at Sharp. The manual says so.

### Dip section (MEQ-5)

From `meq5.gif`: a series 510 Ω in the line, then the Dip pot (2.5 kΩ, CCW log) from the line to
ground; its wiper feeds an optional 270 Ω "Q" resistor, a tapped inductor (taps 34, 61, 108, 145,
277, 420 mH) and a capacitor bank (1.5 µF + 15 nF, 1 µF, 680 nF, 330 nF, 220 nF, 170 nF, 68 nF,
30 nF, 16 nF, 10 nF) to ground: a series-resonant notch whose depth the pot sets.
The pairing of tap and capacitor per position is not readable at the drawing's resolution. One
pair checks exactly (computed here): 420 mH with 1.515 µF resonates at 200 Hz. For
the rest the inductor is a tap from the drawing and the capacitor the one that resonates with it at
the legend's frequency (`dipFarads`), ours; the leg's resistance is 300 Ω (the drawn 270 Ω and the
winding).

The MEQ-5's own low and high peak sections (2.5 kΩ / 10 kΩ pots, 120–520 mH and 477/625 mH
inductors on the drawing) are not modelled in v1 (`PLAN.md`, M6).

In the hardware the MEQ-5 is a separate box with its own amplifier. Viridian puts the dip network in series with the EQP network inside one
make-up amp, driven from its own 300 Ω, so the two do not load each other
and its insertion loss adds to the make-up gain (DECISIONS.md, *Provisional* 17).

## Amplifier and transformers

From DWG E-72,658-2 (EQP-1A, original drawing):

```
 in ─ Triad HS-56 (600 Ω, strappable 250/150/60) ─ 620 Ω ─ passive EQ ─ Triad HS-29 interstage
   ─ (secondary: 270 pF ∥ 43 kΩ) ─ ECC83/12AX7 push-pull, common cathode 820 Ω (+1.3 V),
     plate loads 200 kΩ 1 W from +250 V, 20 pF across the plates
   ─ 0.25 µF ─ ECC82/12AU7 push-pull, grids 1 MΩ to a 62 kΩ / 470 kΩ bias divider (+31 V),
     cathodes 4.7 kΩ 1 W (selected alike) bypassed by 50 µF
   ─ Peerless S-217-D output transformer, B+ +290 V at the centre tap,
     a 620 Ω and a 3 nF across the secondary windings, feeds 600 Ω (strappable 300/150/75)
   feedback: a tertiary winding with a 1 kΩ to ground drives both 12AX7 cathodes through 360 Ω
 supply: 6X4 rectifier, 470 Ω, 1 kΩ and 2.2 kΩ RC filtering, B+ 345 / 325 V
```

With the input and output transformers strapped for the same impedance, the overall gain is
0 dB. Spec sheet: amplifier flat 20 Hz–20 kHz +0/−1 dB, distortion 0.15 % at +10 dBm into 600 Ω,
maximum peak output +21 dBm, noise 92 dB below +10 dBm. Barrera (2023) gives the passive
network's insertion loss as 16 dB, which the amplifier restores.

Gyraf's PE-1A amplifier is the same push-pull topology (ECC83 then ECC82, tertiary feedback)
with its own values; the original drawing above is the authority.

Mapping to Umber's circuits:

| Stage | Umber circuit | Fit |
|---|---|---|
| 12AX7 and 12AU7 triodes | Valve's Koren triode and nodal DK solver | the device model and solver carry over; the **topology does not**: Umber's Valve is one single-ended common-cathode 12AX7 without feedback, the EQP-1A is two push-pull stages in a global feedback loop. A new netlist on the same solver |
| 12AU7 parameters | none in Umber | Koren publishes a 12AU7 set; take it from his paper (not checked in M0) |
| Input, interstage and output transformers | Desk's Jiles–Atherton transformer stage | carries over; core and winding values are **unsourced** (the drawing names the parts, Triad HS-56, HS-29, Peerless S-217-D, but gives no inductances) |

As built (`ValveCurve`, `ValveAmpStage`): both push-pull stages are solved from the drawing's
values, the output pair into the secondary's 620 Ω beside the 600 Ω line (305 Ω; the 2:1 ratio is ours), with Koren's 12AX7 and 12AU7 (μ 21.5, x 1.3, kG1 1180, kP 84, kVB 300) and grid conduction, the
feedback loop is closed around them to the gain the networks need behind the interstage's 1:2 (26.2 − 6.0 dB,
10.2; loop gain 3.3), and the result is one static curve, solved once per process.
The valves of each pair differ by 3 and 4 % (ours), so a little second harmonic is left of what the
push-pull cancels. The signal passes as a pure delay and only the curve's distance from it is
computed: read off directly up to 4 V, above that at 8x under a triangle of one sample there
(first-order antiderivative antialiasing twice). Left out: the memory of the cathode and coupling
capacitors (the bias shift after a loud passage), the interstage transformer's core, and the output transformer inside the loop: its core
follows the amplifier as an `IronStage` whose source resistance is the plates' divided by the
feedback (83 Ω, 0.35 V s, 12 H). The input transformer is another (nickel, 0.35 V s, 80 H). All
core values are ours. Solving the eight valve ports and the core every sample was not tried,
for the CPU budget's sake (DECISIONS.md, *Provisional* 17). Noise at 100 %: hiss −82 dBu (the spec sheet's), hum
−88 and −96 dBu (50 and 150 Hz, ours).

## Published digital models

- **Barrera Herrero (2023).** WDF model of the passive section only (no amplifier), built with
  pywdf/chowdsp_wdf from the EQP-1R drawing plus Gyraf's, values adjusted to the 2019 reissue's
  published measurements. Input and output resistors were removed to avoid an R-type adaptor.
  RMS magnitude error against LTspice: low boost 3.65e-2 / 1.86e-2 / 9.37e-3, low cut 2.07e-3 /
  5.43e-4 / 1.39e-4, **high boost 1.40 / 0.644 / 0.220**, high cut 3.60e-2 / 1.28e-2 / 3.96e-3 at
  48 / 96 / 192 kHz. The high-boost error at 48 kHz is the bilinear transform cramping the
  resonance, which is the reason `PLAN.md` maps each section with a magnitude-matched design
  instead of a plain WDF at the host rate.
- He cites a Faust WDF library paper (Roosenburg, Stine, Michon, Chowdhury, SMC 2021) with an
  EQP-1A example using R-type adaptors; not read here.

No published model of the EQP-1A amplifier or the MEQ-5 dip was found.

## What the gates must reproduce

At small signal, against ngspice of the netlist (`PLAN.md`'s 0.1 dB gate). Qualitative targets from
the manual's curves, to check the netlist before any gate:

1. **The boost/cut interaction.** Low Boost and Low Atten together on one frequency: a shelf
   boost below a dip, the dip above the boost corner (about an octave higher, see the RC check).
   It must come out of the shared network, never a curve.
2. **Ranges at the manual's settings.** Max low boost ≈ 13.5 dB, max low atten ≈ 17.5 dB, max high
   boost ≈ 18 dB (sharp), max high atten ≈ 16 dB. These are the spec sheet's numbers; the netlist
   is right when ngspice lands near them, not when we force them.
3. **Bandwidth.** Sharp and broad families at each high-boost frequency, as on the manual's curve
   page (its sharp charts are scaled to 20 dB, its broad charts to 12 dB).
4. **EQ In.** EQ out equals every control at zero, amplifier still in.
5. **Make-up.** Flat at all-zero settings within the amp's own response (+0/−1 dB 20 Hz–20 kHz);
   the ≈ 16 dB insertion loss restored by the amplifier, then removed again by Viridian's
   inverse small-signal gain.
6. **Distortion.** THD vs level reported against the 0.15 % at +10 dBm spec (the dBm ↔ dBFS
   mapping: 0 dBFS = +18 dBu).

## Measured

2026-12-25. The network's ranges, recomputed from the netlist apart from the code (each against
the same setting with that knob at 0, the High Boost against the flat setting's DC):

| Control at 10 | Here | Spec sheet |
|---|---|---|
| Low Boost, at DC | 13.7 … 14.0 dB | 13.5 dB |
| Low Atten, at DC | −22.2 … −22.6 dB | −17.5 dB |
| High Boost, Bandwidth Sharp / Broad | 21.6 / 14.9 dB, the peak within 7 % of every legend | 18 dB (sharp) |
| High Atten at 20 kHz: 5, 10, 20 kHz | −19.8, −17.5, −13.5 dB | −16 dB |
| Dip, every position | −9.6 dB | 10 dB (secondary) |

The dip's width is not even: its half-gain Q is 0.81 at 2 kHz, 1.22 at 3, 2.93 at 4, 2.05 at 5 and 2.87 at 7 kHz. The
taps are ours, picked so that the capacitors they imply sit near the drawn ones; the manual says the upper
positions are narrower.

The drawn values give more range than the sheet at three ends; the drawing stands (Settled 20). Boost and Atten
both at 5 on 60 Hz lift the bottom by 2.5 dB and dip 2.7 dB at 660 Hz: the "trick", out of the
network alone.

Through the chain (`ViridianTests "[models]"`, `VIRIDIAN_MODEL=passive … "[.models]"`):

| What | Result | Gate |
|---|---|---|
| Curve heard against the circuit, 44.1 … 192 kHz | within 0.003 dB | 0.1 |
| Flat against the circuit's own flat, 48 kHz | 0.00001 dB | 0.01 |
| THD at +10 dBu, Drive 0: 50 Hz, 1 kHz, 10 kHz | −62.1, −67.3, −66.9 dB | 0.15 % (−56.5 dB) at +10 dBm |
| THD at 0 dBFS (+18 dBu): 50 Hz, 1 kHz, 10 kHz | −57.8, −60.1, −59.8 dB | |
| THD at 1 kHz, +20 and +22 dBu | −58.1, −37.2 dB (1.4 %) | the sheet ends at +21 dBm |
| THD at 1 kHz, −20 dBFS | −79.2 dB | |
| Aliasing at worst, 429 renders: every control over its travel, random settings, 3, 7 and 15 kHz, Drive 0, +12, +24 dB, 44.1 kHz (High boosted, Bandwidth sharp, 7 kHz, +24 dB) | −81.3 dBc | −80 |
| Every knob, a preset, an A/B change at worst | −62.2 dB | −60 |
| Level over Drive −12 … +24 dB | 0.000 dB | 0.1 |

## Differences from `PLAN.md`'s slot mapping

The slot-mapping rows below are applied in M0: `PLAN.md`'s table and `src/dsp/ModelInfo.cpp` carry
the sourced values.

| Slot | PLAN | Sourced | Action for the scaffold |
|---|---|---|---|
| Low: Freq | 20/30/60/100 Hz | same | none |
| Low: Gain (Boost) | 0–10 | panel 0–10 = 0 to 13.5 dB | keep 0–10 legend; dB range is the network's |
| Low: Q (Atten) | 0–10 | panel 0–10 = 0 to 17.5 dB | as above |
| Low-Mid (Dip) | 0.2–7 kHz, Dip 0–10 | 11 positions 0.2, 0.3, 0.5, 0.7, 1, 1.5, 2, 3, 4, 5, 7 kHz; depth 0–10 dB (secondary) | use the 11 positions |
| High-Mid | 3–16 kHz, Boost 0–10, Bandwidth | 7 positions 3, 4, 5, 8, 10, 12, 16 kHz; 0 to 18 dB; Bandwidth sharp … broad | use the 7 positions |
| High: Freq | 5/10/20 kHz | same | none |
| High: Gain | Atten 0–10 | panel 0–10 = 0 to 16 dB | none |
| Amp stages | two-stage valve make-up amp from Umber's Valve | push-pull 12AX7 → push-pull 12AU7 with global feedback from an output-transformer tertiary | solved as a static curve with the drawing's feedback closed (*Amplifier and transformers*) |

## Unsourced

- The EQP-1A network's own drawing (Gyraf's reverse-engineering stands in for it).
- Inductor DCR (ours) and self-capacitance (left out) for L_hb and the dip inductor; the 8 and 16 kHz inductances.
- Transformer magnetising inductance, leakage, winding capacitance and core material for the
  HS-56, HS-29 and S-217-D.
- The dip's tap/capacitor pairing per position (resolved by resonance) and the dip depth's
  primary source.
- The high-atten capacitor switching (read as parallel, by the manual's curves).

## References

- Pulse Techniques, *Pultec Program Equalizer Model EQP-1A*: specifications, installation and
  operating instructions, "Tubes & potentiometers in Pultec equalizers", EQP-1R equaliser drawing,
  DWG E-72,658-2 (EQP-1A amplifier), DWG E-112,353-7 (EQP-1R amplifier).
- J. Erland, Gyraf Audio, *Do-A-Pultec*: `pultech.gif`
  (PE-1A program equaliser, November 2001) and `meq5.gif` (MEQ-5 filter sections, rev. 1,
  15-02-2002).
- A. Barrera Herrero, *Pultec EQP-1A Modeling with Wave Digital Filters*, MSc thesis, Universitat
  Pompeu Fabra, 2023. Zenodo record 8382764.
- N. Koren, *Improved vacuum tube models for SPICE simulations*, Glass Audio 8(5), 1996 (via
  Umber's Valve NOTES), the 12AX7 and 12AU7 parameter sets.
- Umber `src/dsp/models/valve/NOTES.md` and `desk/NOTES.md`: the triode solver and the
  transformer core reused here.

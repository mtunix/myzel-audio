# Console: British console channel EQ, two curve families

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

The measurement records are in `MEASURED.md` beside this file; each section moved there keeps a stub
heading here.

A transformerless four-band channel equaliser with high- and low-pass filters, built from IC
op-amp active filters; Alt switches between two generations of the same EQ. Behaviour reference:
the **SSL SL 4000 E** channel EQ in its two documented versions, the **'02' ("Brown Knob", card
82E02)** and the **'242' ("Black Knob", card 82E242)**. Hardware names appear only here and in
`PLAN.md`; the netlists call the two cards *early* (Alt off) and *later* (Alt on).

Status: M1 built and measured. Both cards are netlisted from SSL's own drawings (`netlist/`), every
trimmer calibrated as SSL's set-up note prescribes, and `netlist/check.py` sweeps them in ngspice
against the manufacturer's figures. Four of the later card's figures miss the fax; the parts behind
them were read again and stand, so the drawings rule (PLAN.md Settled 20, *Against the published
figures*). The model runs both cards' networks generated from those netlists, the control laws
below and the op-amp stages (*Implementation*); `tools/measure` checks it through the real chain
against ngspice (*Measured*). Every gate is met; the phase is reported, not gated (PLAN.md
Settled 13; *Measured*).

| File | Contents |
|---|---|
| `netlist/early_front.cir`, `netlist/later_front.cir` | high-pass, low-pass, HF and HMF bands into the first summing amp |
| `netlist/early_back.cir`, `netlist/later_back.cir` | LMF and LF bands into the second summing amp, the card's output |
| `netlist/opamp.lib` | the ideal op-amp the netlists use (`*@ nullor` for tools/netlist), and a rail-clip model for transients |
| `netlist/check.py` | ngspice sweeps, a nodal solver for poles and cross-checks, calibration, every table below |
| `netlist/networks/*.cir` | the tools/netlist view of each netlist: the netlist unchanged, the source and the directives |
| `netlist/laws.py` | the gain and Q laws from the nodal solver → `ConsoleLaws.h` |
| `generated/*.h` | the ten generated networks (*Implementation* lists them; tools/netlist, never edited by hand) |
| `ConsoleControls` | the control laws: knob values to pot fractions |
| `ConsoleCard`, `Console{Early,Later}Card.cpp` | one card for one channel: front network into back |
| `ConsoleModel` | the stages: input amp, network (switch crossfades, M/S, Tolerance, Noise), summing amp |

## Sources

| Source | What it gives | Trust |
|---|---|---|
| Solid State Logic, *Equaliser + Filters*, drawing T82002·71, issue 5 (redrawn 3.84), card 82E02, 2 sheets | the early card: every part value of the EQ and filters, op-amp type, rails | primary |
| Solid State Logic, *Equaliser Filters*, drawing T82242·70, revisions 0–4, assembly rev. 5, card 82E242, 2 sheets. Rev. 1 (Mar 1985) and 2 (Apr 1985, filter part values, which filters unstated) precede the fax; rev. 3 (Nov 1985) sets R6, R7, R44, R45, R69, R71, R81, R87, RV1 and RV4; rev. 4 (Jan 1986) adds a capacitor beside R3, which we read as the undesignated 220p across the HF frequency gang a (`CHFp` in the netlist; the early card's C2) | the later card, same | primary |
| Solid State Logic, fax *The 82E242 Rev. 4*, 15 Nov 1985, page 1 of 2 | the later card's published figures with tolerances, the rev. 3 part values, the set-up procedure; the 02's HF bell Q | primary |
| Solid State Logic, *X-Rack E Series EQ User's Guide* (82S6XR0K0A, module XR425) | both curve families' ranges and Q values, the calibration frequencies | manufacturer; describes SSL's 2000s re-implementation, not the cards |
| Solid State Logic, *E Series EQ module for 500 format, User Guide* | the Brown/Black history in words | manufacturer |
| Waves, *SSL E-Channel & G-Channel User Manual* | filter ranges and slopes | secondary |
| GroupDIY forum, thread "SSL 4000 EQ" | pot types (dual 50k anti-log frequency pots, centre-tapped 25k boost/cut, dual log Q pots); a post's account that the 242 followed complaints that switching the 02 in changed the sound even with every gain flat | secondary, forum posts |
| Texas Instruments, *NE5534 … Low-Noise Operational Amplifiers*, SLOS070D (rev. Nov 2014), *Electrical Characteristics* and *Operating Characteristics* | output swing, open-loop gain (DC and at 10 kHz), unity-gain bandwidth, slew rate | manufacturer |
| onsemi, *J111, J112 JFET chopper transistors* (J111/D) | rDS(on) ≤ 50 Ω (J112) | manufacturer (a mirrored copy) |

The drawings are 100 dpi scans, the only resolution found. Every value was read magnified 3–5×;
the parts behind the four figures the later card misses (*Against the published figures*) were
read again on 2026-11-12, at 3× (Lanczos), with the same values. The fax's second page was not
obtained.

## Published figures

The original 242 card (SSL's fax, Rev. 4; tolerances as given):

| Band | Amplitude (±1 dB) | Frequency (±10 %) | Q |
|---|---|---|---|
| HF | ±15 dB shelf, ±18 dB bell | 1.5–20 kHz | bell 1.0 (±10 %) |
| HMF | ±15 dB at lowest Q, ±18 dB at highest Q | 600 Hz–10 kHz | 0.5–4.5 (±15 %) |
| LMF | ±15 dB at lowest Q, ±18 dB at highest Q | 160 Hz–2.2 kHz | 0.5–4.5 (±15 %) |
| LF | ±15 dB shelf, ±18 dB bell | 40–450 Hz | bell 1.7 (±10 %) |

The fax adds that the HF bell's Q went down from about 1.7 to 1.0 on Rev. 4 and that the 02's is
about 0.6. Its set-up: each band at full boost with its frequency pot in the middle of its
travel, the mids at highest Q and the HF and LF on bell, its Q trimmer set for +18 dB.

SSL's re-implementation (X-Rack guide), both families, all controls continuous:

| Band | Frequency | Gain, 02 / 242 | Q, 02 / 242 |
|---|---|---|---|
| HF | 1.5–16 kHz, shelf or bell | ±15 / ±18 dB | bell 0.8 / 1.3 |
| HMF | 600 Hz–7 kHz | ±15 / ±18 dB | 0.5–2.5 / 0.5–4 |
| LMF | 200 Hz–2.5 kHz | ±15 / ±18 dB | 0.5–2.5 / 0.5–4 |
| LF | 30–450 Hz, shelf or bell | ±15 / ±18 dB | bell 0.8 / 1.3 |

X-Rack calibration: maximum gain trimmed to +15 dB (Brown) and +18 dB (Black) at HF 12 kHz bell,
HMF 3 kHz, LMF 1 kHz, LF 80 Hz bell. Filters (Waves, secondary): high-pass 16–350 Hz, low-pass
3–22 kHz, 12 dB/oct; SSL's guide credits the 242 with a steeper, 18 dB/oct high-pass.

The X-Rack figures describe the re-implementation and disagree with the fax on the original
242 (HF top, LMF range, bell and mid Q); the fax and the drawings rule for the cards.

## Circuit

Both cards share one architecture (drawings; NE5534 throughout, ±18 V rails):

```
 in ─► HPF ─► LPF ─► EQ in ─┬─[R10 4K75]─┬─► T3 (inverting, R12 || C8) ─┬─[R38 4K75]─► T8 (inverting) ─► EQ out
                            │            ├─[R14]◄─ HF band ◄─ wiper ┐   │              ├─[R37]◄─ LF band
                            │            └─[R13]◄─ HMF band ◄─ wiper│   │              └─[R36]◄─ LMF band
                            └── each band's boost/cut pot from T3's input to its output ┘   (LMF, LF: T8's)
```

- **Two inverting summing stages**, T3 (HF, HMF) and T8 (LMF, LF), unity gain at flat; the card
  is non-inverting overall.
- **Boost/cut:** a 25k linear pot bridged from the stage's input (through 1K0) to its output
  (through 1K0), its centre tap to ground through 4K7 on the motherboard, the wiper loaded by
  1K8. The wiper drives the band filter, whose output returns into the stage's virtual earth
  through 4K75: wiper at the input end boosts, at the output end cuts (the band sits in the
  feedback path). Cut mirrors boost: bells and mids within 0.13 dB, shelves within 0.35 dB.
- **Band filter:** an inverting RC band-pass (series R + C in, parallel R ‖ C feedback; both R
  include one gang of the dual 50k anti-log frequency pot, as rheostats) whose non-inverting input
  takes a fraction of its own output: positive feedback that sets Q. A post amp (inverting) sets
  the band's gain.
- **Mid-band Q:** a dual 10k log pot. Gang a taps the positive-feedback divider (trimmer 500R,
  910, [1K8 ‖ gang a], 470 to ground); gang b is a rheostat in the post amp's feedback, so its
  gain falls as Q rises. The gangs pair as b = 1 − a: at the early HMF's calibration point the
  other pairing gives +2.9 dB at lowest Q and +31.8 dB at highest, this one +16.0 and +15.0 dB,
  SSL's constant-gain mid band.
- **Cross-feed:** each stage's two bands feed each other's wiper through 12K (early R63–R66,
  later R94–R97).
- **Bell/Shelf:** early card: a 2-pole switch. HF: bell takes C5 and the Q divider to T1's output
  (through C7); shelf hangs them on C6 330p instead. LF: bell feeds the divider through C20; shelf
  shorts C16 ‖ C17 (switch a: the input becomes resistive, a first-order low shelf) and feeds the
  divider through R46 2K2. Later card: J112 switches do the same (driven from the panel switch
  on the motherboard), with LF switch a still mechanical; on shelf the divider reaches the
  band-pass output through 100K (R79, R85) only, and the post amp's feedback loses its R81 / R87
  branch (bell: post gain 6.2 HF, 2.1 LF; shelf: 10.8, 10.2).
- **Filters:** early: R58/R59 pad (0.63) into a Sallen-Key high-pass with gain 1 + 3K/5K1 (1.59,
  so 1.00 overall), 12 dB/oct; unity-gain Sallen-Key low-pass, 12 dB/oct. Later: RV5/R56 pad, a
  first-order section (C34, R55 + gang c) and a Sallen-Key with gain 1 + 7K5/(RV6 + 5K6): with
  equal R and C, gain 2 makes the cascade a third-order Butterworth, 18 dB/oct; the low-pass as
  the early card's. Each later filter is switched out at its pot's end.

### Values

Signal-path parts per band, early / later (designators as drawn; * = 0.5 %):

| Part | HF | HMF | LMF | LF |
|---|---|---|---|---|
| Input R (+ gang a, 50k) | 4K3 / 3K0 | 4K3 / 3K0 | 4K3 / 3K0 | 4K3 |
| Input C | C3 2n2 (gang a ‖ 220p) | C9 4n7 | C12 15n / 22n | C16 33n ‖ C17 47n |
| Feedback R (+ gang b) | 5K1 / 3K6 | 5K1 / 3K6 | 5K1 / 3K6 | 5K1 / 4K7 |
| Feedback C | C4 220p, + C5 2n2 on bell | C10 4n7 | C13 15n / 22n | C18 33n ‖ C19 47n |
| Q divider | R6 1K0 / 5K1, R7 1K8 / 2K4, link / RV1 | trim 500R, 910, 1K8 ‖ 10k, 470; 100K | as HMF | R44 1K0 / 5K1, R45 1K0 / 2K4, link / RV4 |
| Post amp in / feedback | 750 / 7K5; 3K0 / 43K ‖ (33K + 2µ2) | 750 / 750 + gang b | 750 / 750 + gang b | 750 / 3K3; 3K0 / 43K ‖ (7K5 + 100µ) |
| Coupling | C7 100µ | C11 100µ | C14 100µ | C21 100µ, C20 100µ |

Summing stages: R10, R12–R14, R35–R38 4K75*; C8 330p / 220p, C15 150p / 220p. Boost/cut ends
1K0*, wiper loads 1K8. Inputs: early C1 100µ (R1 100K); later C22, C1 220µ (R1 100K, R50 1M).
Outputs: early C29 100µ, R60 100K; later C23 220µ ‖ R51 100K, R52 1M, C24 220µ, R53 10K.

### Readings and choices

- **C43, the later low-pass capacitor, reads 68n**; **6n8** is used, as on the early card
  (C24). With 68n the low-pass would span 1.0–16 kHz at Q 2.3, against every published range
  (3–22 kHz) and the drawing's own 12 dB/oct legend; with 6n8 it spans 3.19–50 kHz at Q 0.72.
- **RV4 reads 5K** on the drawing; the fax says RV1 and RV4 became 10K. Moot: the calibrated
  value (811 Ω) lies inside both.
- **Duplicate designators** on the drawings: R38/R39 (page 2 of both) and R79 (later). The
  netlists use R38b, R39b and R79b for the second ones.
- **The later LF post amp's 43K** reads R48 or R49: the value is legible, the designator's last
  digit is not. The rev. 1 change list (R7, R9, R45, R48, pairing HF and LF) and the early card's
  R48 in that place point to R48, and `later_back.cir` names it R48. A designator only: the
  regenerated `ConsoleLaterBack.h`, its test vectors and `ConsoleLaws.h` differ from the ones
  before only in their stamps.
- **Links:** where the later card has its HF and LF Q trimmers (RV1, RV4), the early card has
  wire links, as drawn. The 02's HF bell Q then comes out at 0.60–0.63, the fax's figure of
  about 0.6.
- **J112 switches** are ideal: closed 0 Ω, open infinite. A J112 at its 50 Ω maximum moves the
  later LF bell by up to 0.41 dB at the same trim (HF 0.13 dB); recalibrating RV4 (765 Ω instead
  of 811 Ω) absorbs most of it.
- **Op-amp compensation** capacitors (22p, later 10p on T2, T3, T8, T10) belong to the NE5534's
  frequency compensation (pins 5–8), not to the network, and are left out with the ideal
  op-amps. Supply decoupling and the J112 gate drive (R80, R83, R84, R86, R89–R93) are left out.
- **Rails are AC ground:** bias resistors to ±18 V are in the netlists, to ground.
- **Which gang end is which** (boost direction, Q pairing) is not legible from the drawings;
  both were settled by simulation against the fax and the 02's documented behaviour (above).
- The J112, gang-pairing, coupling-capacitor and cascade figures in these notes come from one-off
  runs of `check.py`'s solver on variant netlists (a part changed or removed), not from the
  report.

## Calibration

Each trimmer is set the way SSL's fax prescribes for the 242: full boost, mids at highest Q, HF
and LF on bell, the level trimmed to +18 dB; the early card's mid trimmers to +15 dB (X-Rack's
Brown target). The frequency is X-Rack's calibration frequency (the fax puts the frequency pot in
the middle of its travel and defines that no further). The level is the band's own deviation:
the response divided by the same setting with the gain at its centre tap.

| Card | Trimmer | Point | Value | Stable above |
|---|---|---|---|---|
| early | HMF Q trim (500R) | HMF 3 kHz, highest Q | 273.23 Ω | 66.2 Ω |
| early | LMF Q trim (500R) | LMF 1 kHz, highest Q | 260.24 Ω | 63.6 Ω |
| later | RV1, HF bell Q (10K) | HF 12 kHz, bell | 2110.87 Ω | all |
| later | RV2, HMF Q (500R) | HMF 3 kHz, highest Q | 192.47 Ω | 58.3 Ω |
| later | RV3, LMF Q (500R) | LMF 1 kHz, highest Q | 181.47 Ω | 55.1 Ω |
| later | RV4, LF bell Q (10K) | LF 80 Hz, bell | 810.91 Ω | 69.9 Ω |
| later | RV5, the high-pass's level (500R) | no level step at 1 kHz when the high-pass switches in at its lowest corner | 294.56 Ω | |
| later | RV6, the high-pass's Sallen-Key gain (5K) | gain 2 (Butterworth) | 1.9 kΩ | |

- Below the "stable above" value the band-pass oscillates at highest Q: an AC sweep there shows
  a plausible but meaningless peak, so the calibration searches the stable branch only (poles
  from the nodal solver).
- Calibrating at the fax's middle position instead (frequency pot at 10 % of its resistance) moves
  the trimmers by up to 30 Ω (RV1; the 500R trimmers by 1.7 Ω) and the level at the X-Rack points
  by at most 0.13 dB, inside the fax's ±1 dB.
- RV5 and RV6 are our reading: the drawing gives no set-up. The switch for the high-pass sits at
  the pot's lowest end, so level continuity there is what a unity-gain trim is for; gain 2 is the
  condition that makes the equal-component cascade Butterworth, and the RV5/R56 pad (0.5)
  complements exactly that gain.

## Netlists

The convention `tools/netlist` reads; `check.py`'s nodal solver reads the same subset.

- **Files:** `<card>_<part>.cir`, card `early` (Alt off) or `later` (Alt on), part `front` (HPF,
  LPF, HF, HMF; out = T3's output) or `back` (LMF, LF; out = the card's output). The channel is
  H = H_front · H_back, exactly: the back is driven by an op-amp output and loads nothing behind
  it (`check.py` compares against one netlist of the whole card: under 10⁻¹⁰ dB). The filters
  stay in the front because their output drives the EQ input, whose impedance moves with the EQ
  (down to 815 Ω early and 690 Ω later at full boost), and the later high-pass takes its feedback
  from that output: cascading them as ideal sections errs by up to 0.09 dB (early) and 0.28 dB
  (later).
- **Signal:** input node `in`, driven by an ideal source the caller adds (`Vin in 0 AC 1`);
  output node `out`, unloaded; ground `0`.
- **Elements:** R, C, V (0 V only: switch contacts, closed J112s, bypasses) and op-amps as
  `X<name> <non-inverting> <inverting> <output> opamp`. Include `opamp.lib` first. `opamp` is a
  nullor for `tools/netlist` (ngspice runs it as a 1e9 VCVS); `opamp_rail` is the rail clip for
  transients. No L, E, G or B elements in the netlists.
- **Values:** numbers with SPICE suffixes, or `{expression}` of parameters, each affine in one
  control (`{25k*(1-hf_gain)}`).
- **Parameters:** `.param` lines give the defaults (flat, filters out). Controls are pot
  fractions 0 … 1 or switches 0/1 (table below); trimmers are calibrated constants in ohms. In
  ngspice a `.param` after the `.include` overrides the file's default.
- **Topology:** `.if (condition)` / `.else` / `.endif`, never nested; conditions are switch tests
  (`hf_bell == 1`), the boost/cut half (`hf_gain >= 0.5`, which side of the centre tap the wiper
  is on) and `hpf_in + lpf_in >= 1`. Every combination is its own network: front 2⁵ = 32, back
  2³ = 8. A filter section that cannot reach the output is left out when bypassed.
- **Pot ends:** a segment reaches 0 Ω at the end of its travel; treat it as a short (ngspice
  substitutes 1 mΩ; `check.py` stamps a 0 V branch).
- **Order:** poles per network: early front 9–15 (filters out, bell: 9), early back 7–9; later
  front 12–24 (filters out, bell: 12), later back 10–11. The electrolytic coupling
  capacitors (corners 0.004–4 Hz) are part of it: inside the Q loops they move a highest-Q mid
  by up to 2.0 dB at its bottom frequency (later LMF at 121 Hz; early 0.9 dB), so they stay.

Controls (`front`: hpf_*, lpf_*, hf_*, hmf_*; `back`: lmf_*, lf_*):

| Parameter | Range | Meaning |
|---|---|---|
| `*_gain` | 0 … 1 | boost/cut wiper: 0 full cut, 0.5 centre tap (flat), 1 full boost |
| `hf_freq`, `hmf_freq`, `lmf_freq`, `lf_freq` | 0 … 1 | both frequency gangs, fraction of 50k in circuit: 0 top frequency, 1 bottom |
| `hmf_q`, `lmf_q` | 0 … 1 | Q gang a wiper: 0 lowest Q, 1 highest; gang b is 1 − q |
| `hf_bell`, `lf_bell` | 0, 1 | 0 shelf, 1 bell |
| `hpf_freq` | 0 … 1 | high-pass gangs (early 50k ×2, later 47k ×3): 0 top corner, 1 bottom |
| `lpf_freq` | 0 … 1 | low-pass gangs (10k lin ×2): 0 top corner, 1 bottom |
| `hpf_in`, `lpf_in` | 0, 1 | 1 in, 0 bypassed (the panel's Off) |

## Control laws

ModelInfo's knob positions map to pot fractions so that each read-out is the circuit's own value
(at the calibration points where the value depends on other controls). `t` is ModelInfo's
normalised position inside the control's range.

- **Band frequency:** ModelInfo's log mapping gives f = f_lo · (f_hi / f_lo)^t; the gangs take
  x = r / 50k with r the positive root of (Ri + r)(Rf + r) = 1 / ((2πf)² Ci Cf), the nominal
  frequency of the band-pass's time constants. f_lo = f(x = 1), f_hi = f(x = 0):

  | Card | HF | HMF | LMF | LF |
  |---|---|---|---|---|
  | Ri, Ci, Rf, Cf | 4K3, 2n2, 5K1, 2n42 | 4K3, 4n7, 5K1, 4n7 | 4K3, 15n, 5K1, 15n | 4K3, 80n, 5K1, 80n |
  | early range | 1261.03–14729.29 Hz | 619.08–7231.08 Hz | 193.98–2265.74 Hz | 36.37–424.83 Hz |
  | Ri, Ci, Rf, Cf | 3K0, 2n2, 3K6, 2n42 | 3K0, 4n7, 3K6, 4n7 | 3K0, 22n, 3K6, 22n | 4K3, 80n, 4K7, 80n |
  | later range | 1294.14–20988.88 Hz | 635.33–10304.11 Hz | 135.73–2201.33 Hz | 36.50–442.53 Hz |

  (HF: Cf is C4 + C5, the bell's.) The bell's actual peak moves with gain and Q: within
  −12 … +5 % of the nominal frequency, furthest at the top of the travel (later HMF: nominal
  10.3 kHz, peaks 9.04–9.41 kHz).
- **Filter frequency:** f = A / (R0 + x · Rpot), so x = (A / f − R0) / Rpot, with A fitted to the
  −3 dB corners (log least squares over 21 positions): early HPF A = 556 122 Ω·Hz (R0 1K8, 50k;
  within 1.46 %), early LPF 3.40573×10⁷ (470, 10k; within 0.01 %), later HPF 737 359 (1K8, 47k;
  within 2.94 %), later LPF 3.40573×10⁷ (680, 10k; within 0.01 %).
- **Gain:** ModelInfo's linear dB value G = range · (2t − 1); the wiper g is the inverse of the
  band's deviation at its calibration point, G_cal(g), tabulated below and monotonic.
  `tools/netlist` tabulates it exactly from H(s); the table is the reference. Away from the
  calibration point the circuit gives what it gives (the 242's mids: ±15.5 dB at lowest Q, ±18
  at highest, as the fax says).
- **Q:** ModelInfo's log value Q = Q_min · (Q_max / Q_min)^t; gang a's wiper is the inverse of
  Q_cal(q), the −3 dB-from-peak Q at full boost at the calibration point (table below).
- **Shape:** `hf_bell`, `lf_bell` = the toggle's index (Shelf 0, Bell 1).
- **Off:** `hpf_in` = 0 in the high-pass knob's Off zone, `lpf_in` = 0 in the low-pass's.

## ngspice results

Moved to `MEASURED.md` (*ngspice results*): the figures as measured. Read it for a past number, or
before changing what it measured.

## Amplifier

The drawings specify 5534-type op-amps throughout, on ±18 V rails (early through 10 Ω, later
22 Ω decoupling), compensated with 22 pF (the later card 10 pF on T2, T3, T8 and T10). The model
has two op-amp stages (*Implementation*), each `common/dsp/OpAmpClip.h`: LineAmp's loop (an
output stage S (u) = u / √(1 + u²) inside a loop of gain L) at the chip's figures, so it clips
like the op-amp (PLAN.md Settled 18). From the datasheet (SLOS070D; VCC ±15 V unless noted):

| Figure | Datasheet | Model |
|---|---|---|
| Output swing | VO(PP) 32 V typical (30 V minimum) at ±18 V, RL ≥ 600 Ω | rails ±16 V, symmetric (the class-AB output) |
| Open-loop gain | AVD 100 V/mV typical (DC, VO = ±10 V, RL ≥ 600 Ω); Avd 2.2 V/mV at 10 kHz with CC = 22 pF; unity-gain bandwidth 10 MHz (CC = 22 pF) | loop gain 2.2 V/mV times the feedback fraction: the input amp, a follower, 2200; T8, inverting with four 4K75 at its virtual earth (R35 from its output, R36, R37, R38 from op-amp outputs), a quarter of it, 550 |
| Slew rate | 6 V/µs with CC = 22 pF (13 V/µs with none) | 6 V/µs |

- **Which open-loop gain.** The gain falls 20 dB per decade from about 200 Hz with 22 pF, and the
  model's loop is memoryless, so it takes one value: the datasheet's audio-band figure for the
  cards' compensation, at 10 kHz, the top of the band where an op-amp's distortion is highest. At
  1 kHz the chip's loop gain is about ten times this, so below the rails the model's THD is a
  ceiling there (about 20 dB above the chip's), and right at 10 kHz. PLAN.md *Provisional* 2.
- **The later card's 10 pF** on T8: the datasheet gives figures for 0 and 22 pF only; both cards
  use the 22 pF ones.
- **The closed loop** in units of the swing is the rails' hard clip plus a small correction d
  (`OpAmpLoop`, tabulated in the output's own units, within 7.7e-9 of the swing of the exact loop;
  LineAmp's table, uniform in the loop's input, could not resolve a knee at these loop gains, which
  is why the M1 model ran at loop gain 100). Below the rails d is the loop's residue (-1.3e-4 of
  the swing at -1 dBFS in T8); at the rail it is the knee, the output 0.44 % (input amp) and 1.06 %
  (T8) below the swing; beyond it the output approaches the rail as (1 / (1 + L))² / (2 (q - 1)²).
  Umber's `LineAmp` is unchanged (its golden renders byte-identical).
- **The slew** is a hard limit of 6 V/µs on the clipped output, solved in continuous time with
  the clip (*Antialiasing*): the chip's output moves at its rate until it meets the signal again,
  its corners far sharper than an 8x sample, so the kernel, not a knee, band-limits them. Within
  the band an unclipped signal never reaches it (16 V at 20 kHz moves 2.0 V/µs); a clipped one
  does, at its edges.

**Antialiasing** (PLAN.md Settled 16 and *Provisional* 4: -80 dBc at every Drive and every EQ
setting). Each stage runs in the chain's 2x run as a main path at 2x, the linear output delayed
plus the loop's smooth residue d_in (d below 0.65 of the swing, faded out by 90 % of it), and a
residual at 8x through linear-phase half-band FIRs (Kaiser, 95 dB, as Mulberry's Clean, their
symmetric taps folded; K = 8 from 2x to 4x, K = 3 from 4x to 8x; 22 samples at 2x in all): the
rails' clip and the slew, plus the knee's part of d (d_k), less what the main path holds.

- *The input as a cubic spline.* The 8x samples are taken as an interpolating uniform cubic
  B-spline (a 7-tap prefilter gives its coefficients: the inverse of (1 4 1) / 6 to the third
  power in 1 - cos w), whose images lie sinc⁴ down where a linear interpolation's lie sinc² down.
- *Clip and slew, exactly.* On each segment of the spline (a cubic in t) the clip and the slew are
  one continuous-time problem: the segment splits where its slope is 0 or ±6 V/µs and where it
  crosses a rail (Newton with bisection on each monotone stretch), so that on each piece the
  clipped input is one rail or the cubic, its slope on one side of the limit; a hard rate limiter
  follows it piece by piece, and the output, piecewise polynomial, is integrated exactly under a
  cubic B-spline kernel, less the spline's own part (antiderivative antialiasing of the third
  order: Bilbao, Esqueda, Parker, Välimäki 2017, after Parker, Zavalishin, Le Bihan 2016; aliases
  attenuated by sinc⁴ of their frequency over the 8x rate). Against a 20 000-step simulation of
  the clamp and the limiter, 4000 random segments per rate, the moments agree within 2.8e-5 of
  the swing at 88.2 kHz (the simulation's own step is 5.3e-5) and 1.2e-5 at 192 kHz; a segment
  that neither clips nor slews takes closed-form shares, equal to the exact ones within 1e-13
  (`ConsoleAmpTests.cpp`).
- *The knee*, d_k, smooth, under a triangle through its exact antiderivatives (each table cell a
  cubic and its own integrals) on lines through the segment's knots, and across or on a rail
  through its crossings and the pieces' midpoints, so that d_k's kink falls where the clip's does.
  Where d_k is nearly linear over a segment the triangle runs on the line through its values at the
  knots instead (M1c review round 2): a segment on one side that stays below 0.95 of the swing or
  beyond 1.05, or whose span is within a quarter of its distance from the rail. Near the rails the
  two agree within 1.3e-5 of the swing (T8; 5.4e-6 in the input amp) on lines that rule samples
  (`ConsoleAmpTests.cpp`); further from them the sampled knee is where the integral's antialiasing
  is not needed, which the aliasing grid measures (*Measured*). It was the knee's cost near the
  rails: with a sine just under them a stage costs about 28 % less (1 and 15 kHz), the chain at
  Drive +24 dB 6 ... 7 % less (*Measured*, CPU).
- *The main path near the rails.* While every sample its kernel reaches stays below 0.6 of the
  swing d_in is sampled: there it is c q³ (c = -1 / (2 (1 + L))), which puts nothing above three
  times the input's band, plus a remainder below 7e-7 of the swing. Above, c q³ is sampled and the
  remainder runs under a triangle through its antiderivatives, centred on the delayed sample (no
  added delay), its droop undone, for 32 samples after the last such sample. Sampled there, d_in
  held one stage at -80.4 ... -86.1 dBc; under the triangle -89.3 ... -93.1 dBc (M1c's design
  step). Its table is finer than d_k's (2048 cells per unit of the swing against 1024): within
  2.1e-13 of the swing of the exact loop up to the window.
- *Droop.* Two 7-tap FIRs undo the kernels' droop on the spline: within 5e-6 dB to 20 kHz at
  44.1 kHz.
- *Only near the rails.* The residual is exactly zero while the input stays below the window's
  start over the FIRs' and the prefilter's largest overshoot (0.315 of the swing: -4.75 dBFS at
  Drive 0; at 192 kHz the slew's bound, 0.25 of the swing, -6.7 dBFS) and slower than the slew
  rate. It is computed only then, its FIRs restarted from the input's history, and while it runs
  every segment that stays inside both, and every FIR whose history is all zeros, is skipped: the
  output is the same to the bit as computing it on every sample (`ConsoleAmpTests.cpp`). Stereo
  runs as two lanes in one loop, the residual for both while either needs it, each lane the same
  to the bit as a stage of its own.
- *Band-limits.* The chain's 2x pairs are half-bands with half Oversampler2x's transition (PLAN.md
  *Deviations* 10): with Oversampler2x the image of the clipped tone's third harmonic (21 kHz at
  44.1 kHz) entered T8 43 dB down and T8's clip mixed it into the band (-72.7 dBc at Drive +9).
  Their transition band, 0.48 ... 0.52 fs, still passes half of what lies near Nyquist: a clipped
  harmonic just above it folds at the decimation, one just below comes back from T8's interpolator
  barely attenuated and T8's clip mixes it into the band (tones from 2 to 15 kHz at Init, Drive +12
  and +24 dB: 12 of 131 over -80 dBc, the worst -26.2 dBc at 7.4 kHz, in M1c's design step), and input near Nyquist
  reaches the input amp's clip the same way (-68.9 dB re a 21.4 kHz tone at Drive +12 dB). An
  elliptic low-pass of order 10 at the host rate (`ChainBandLimit` in `EqChain.h`; scipy
  `ellip (10, 0.001, 100, 0.907)`: flat to 0.4535 fs within 0.001 dB, below -100 dB from
  0.4702 fs, one set of coefficients for every rate) in front of the first pair and behind each
  takes it out. M1c's design had order 8 with 0.01 dB of ripple: it ripples ten times more and
  attenuates less between 0.455 and 0.48 fs (-11 against -16 dB at 0.46 fs, -51 against -95 dB at
  0.47 fs) for one section less. Each band-limit delays the band's top: group delay 0.43 samples
  at DC, 1.9 at 15 kHz and 6.7 at 20 kHz (44.1 kHz). The pass band now ends at 20 kHz at
  44.1 kHz (0.4535 fs), where the pairs alone passed to 21.2 kHz.

How the combination was chosen (one stage, then the chain; from the M1 close-out's first review
on, the strongest alias read exactly at the folded harmonics; from M1c every setting, tone and
Drive of the gate, *Measured*):

| Combination | Worst alias | |
|---|---|---|
| 2x, the clip as drawn in M1 (loop gain 100, no antialiasing) | -24.8 dBc | M1; 7 kHz at Init |
| 2x, second-order ADAA | -58 dBc | estimated: the clipped tone's harmonics times sinc² at 88.2 kHz |
| 4x, second-order ADAA, the clamp alone | -81 … -83 dBc | the kernel's linear interpolation of the input, coarse at 4x |
| 8x, second-order ADAA, the clamp alone | -102 … -104 dBc | |
| 8x, as above with the knee not antialiased | -86 dBc (L 2200), -76 dBc (L 550) | so d_k is antialiased too |
| 8x, the slew after the droop's compensation | -64 dBc at +24 | the compensation steepens the edges into the slew |
| 8x, the slew on the kernel's output, LineAmp's knee / its smooth onset | -74 / -86 dBc at +24 | at Init; with the HF shelf boosted -48 dBc, with the HMF boosted at the tone -76 dBc: the slew was not antialiased |
| 8x, clip and slew in continuous time on the input's linear interpolation, cubic B-spline (M1 close-out) | -88.9 dBc at Init, -63.5 dBc with a band boosted | the HF bell near the top of its travel boosting the clipped tone's 21 kHz harmonic into T8: the linear interpolation's images, sinc² down, mixed into the band |
| 4x, the input as a cubic spline | -70 … -78 dBc (stages, a band boosted) | the spline's own images at 4x (M1c's design step) |
| 16x, linear interpolation | -74 dBc | the boosted case (M1 close-out) |
| 8x, cubic spline, d_in sampled, window from 0.5 / 0.65 of the swing | -78.8 / -81.0 dBc over every setting | d_in's sampling at 2x left (M1c's design step) |
| 8x, cubic spline, d_in antialiased near the rails, window from 0.5 / 0.65 / 0.7 | -93.2 / -85.5 / -82.9 dBc | at -1 dBFS 3.1 / 2.3 / 2.2 % (48 kHz stereo; M1c's design step); from 0.65 as built |
| the chain, both stages, Oversampler2x around them | -72.7 dBc at +9 | the image above |
| the chain as built | -85.1 dBc, every setting, tone and Drive | *Measured* (-85.5 before the knee was sampled where nearly linear) |

The worst left is a 15 kHz tone at -85.1 ... -85.8 dBc on many settings and Drives alike, from
Drive -12 dB up (-88.8 dBc at Init); every other tone stays below -92 dBc.

Cost: below the window's start each stage is a delay and one table lookup; the residual costs more
the more often the signal comes near the rails (*Measured*, CPU). The stages at 8x on every sample
(IIR cascades, both stages, both channels) cost 1.6 % at 48 kHz alone.

Where it clips: in the circuit, at the summing amps' outputs first (*Headroom* above), T3 before
T8 when the front's bands boost and the back's cut. The model has rails at two places only, the
channel's input amp and one amp at the card's output (*Implementation*); T3, T8 and the bands'
op-amps are ideal inside the generated networks. A front boost that the back cuts again
therefore clips nowhere in the model, where the card would clip at T3: a known limit, reached
only with a band boosted by more than the 5.3 dB of headroom above 0 dBFS (*Level*) and cut
again behind it.

## Implementation

The model is three stages (`ConsoleModel`, PLAN.md *Open for a channel strip*):

| Stage | Rate | What |
|---|---|---|
| Input amp | 2x, its clip 8x | the channel's line amp, an NE5534 follower into its rails (`OpAmpClip`, loop gain 2200; *Amplifier*) |
| Network | host | the card: front network into back network, per channel |
| Summing amp | 2x, its clip 8x | T8's rail clip at the card's output: an NE5534 at unity gain into its rails (`OpAmpClip`, loop gain 550), the only clip inside the card (T3 and the bands' op-amps have none: they are ideal inside the network, *Amplifier*) |

The chain runs each 2x stage inside a 2x pair and band-limits in front of the first pair and
behind each (`ChainBandLimit`, *Amplifier*): input band-limit, input amp, band-limit, network,
summing amp, band-limit.

**Networks.** `netlist/networks/<card>_<part>.cir` include the card netlists unchanged and add the
source and tools/netlist's directives; `tools/netlist` generates `generated/*.h` from them. The
tool cuts each network at op-amp outputs that alone join the input to the output (exact: an ideal
source is not loaded by what follows), so a buffered filter is a block of its own:

| Network | `networks/` | States | Blocks (largest degree) | `generated/` | Analysis |
|---|---|---|---|---|---|
| early front | `early_front.cir` | 32: filters in/out, shape, two boost/cut halves each | high-pass, low-pass (cut at their op-amps), bands 11 | `ConsoleEarlyFront.h`, 4.6 MB | 54 min |
| early back | `early_back.cir` | 8 | bands 8, output coupling 1 | `ConsoleEarlyBack.h`, 0.9 MB | 5 min |
| later filters | `later_filters.cir` (out at the low-pass's op-amp) | 2 | first-order high-pass 1, the rest of the filters 8 | `ConsoleLaterFilters.h`, 7 kB | 1 s |
| later output coupling | `later_coupling.cir`, `later_coupling_z.cir` | 1 | 2 | `ConsoleLaterCoupling.h`, `ConsoleLaterCouplingZ.h`, 2 kB each | 1 s |
| later high-pass, open circuit | `later_source.cir`, `later_source_z.cir` | 1 | 1, 8 | `ConsoleLaterSource.h`, `ConsoleLaterSourceZ.h`, 7 kB each | 1 s |
| later bands | `later_front_direct.cir` (both filters out) | 8 | 13 | `ConsoleLaterFrontDirect.h`, 1.5 MB | 29 min |
| later EQ input impedance | `later_core_z.cir` | 8 | 13 | `ConsoleLaterCoreZ.h`, 1.7 MB | 60 min |
| later back | `later_back.cir` | 8 | bands 9, output coupling 2 | `ConsoleLaterBack.h`, 1.1 MB | 23 min |

(Analysis: wall time of `netlist.py generate` with a process per state, 24 cores.) Each header
evaluates a state in a function of its own, in parts of at most 32 statements or 16 kB
(tools/netlist/README.md, *How it works*): the early front's translation unit builds in 16.6 s
and 0.53 GB with GCC (-O3), against 38.8 s and 2.1 GB as one evaluate(); the headers were
re-emitted from the one-function ones, statement for statement, and give the same polynomials to
the bit (200 000 settings per network, every state). The later
card's front is one of three, after its filter switches: both out, the bands alone; the
low-pass in, the filters to its op-amp (an exact cut) and then the output coupling joined to the
bands; the high-pass in and the low-pass out, the high-pass joined to the bands. The coupling
(C46, R72, R74, C47, R76, R75) is copied into its own two small netlists because the EQ is always
attached to it in `later_front.cir`; the ngspice comparison runs on `later_front.cir` itself.

With the high-pass in and the low-pass out, the later card's high-pass drives the EQ input
through R64 (10 ohm) and takes its own feedback there, so the two interact and no op-amp output
separates them; solved as one network the analysis ran 50 CPU minutes per state without
finishing. Each side is generated alone instead and `PortComposition` joins them exactly at
control rate (`ConsoleLaterCard.cpp`): the high-pass's open-circuit output h1 = n1 / d1 (the
low-pass's input network loads it in both cases; with the low-pass in, what follows hangs behind
its op-amp and drops out), its output impedance and the EQ input's impedance through a 1k sense
resistor, h2 = n2 / d2 = Zs / (Zs + R) and h3 = n3 / d3 = Ze / (Ze + R), and the bands from the
EQ input, hc = nc / dc:

    H = h1 Ze / (Ze + Zs) hc = h1 n3 (d2 - n2) / (n2 (d3 - n3) + n3 (d2 - n2)) hc

n3 is dc times a constant and d1 is (d2 - n2) times what the source buffers off (the high-pass's
first-order section; a constant for the coupling), each pair the same determinant, so both cancel
exactly and the block is kappa n1 nc / (q (n2 (d3 - n3) + n3 (d2 - n2))): degree 22 with the
high-pass, 15 with the coupling. The low-pass-in case joins the coupling the same way.

Blocks above second order (the bands around one summing amp) run as a `RootCascade`
(tools/netlist/README.md, *Interacting blocks*): roots tracked from design to design, paired
once (a band's two poles together, coupling capacitors' roots together), one stage per pair with
coefficients that follow a quartic B-spline through the designs (roots of different stages meet in
fast glides; *Measured*, *Automation*), roots beyond a thousand times the sample rate at infinity;
the zeros fill the stages in
order of size, so each stage keeps its zeros on its poles' scale. Every pot sweeps without a
click (*Measured*). Order of size matters for the later card's high-pass joined to its bands
(degree 22, the high-pass's three zeros at DC): placed by nearness, its DC zeros land with the
200 kHz poles, the stages' gains at 0.01 Hz span -242 ... +78 dB and the rounding between them
comes out as a sub-audio swell (at 192 kHz 0.4 of an impulse after 1 s, +108 dB over
`response()` at 20 Hz; at 44.1 kHz +44 dB). In order of size the stages span -65 ... +24 dB and
the tail settles like the circuit's (`ConsoleTests.cpp`).

**Controls.** `ConsoleControls` maps ModelInfo's physical values to the netlists' pots with the
laws in *Control laws*: the band frequency in closed form, the filters by their fitted constant,
gain and Q through `ConsoleLaws.h` (generated by `netlist/laws.py` from check.py's nodal solver:
G_cal and Q_cal sampled at 241 positions, denser at the ends, inverted with a monotone cubic and
stored as 129 points per half, uniform in dB and in ln Q; 0 dB is the centre tap exactly). The
gain ranges in ModelInfo sit inside the tables' ends (+-15.0001 ... +-18.0000 dB); where a table
ends 0.0001 dB short of the knob's range (later HMF, LMF boost; later LF cut) the wiper stops at
its end.

**Switches.** Shelf/bell, a filter in or out (its knob's Off zone), the card (Alt), EQ In, Stereo
and Tolerance off/on change the networks' topology. There are two sets of networks. A change
builds the idle set at the new switches, designed from scratch and from rest, one bounded step
per 32 host samples (`ConsoleModel::stepSamples`; `Network::resetStep()`: an evaluation, the
sections, or about 40 µs of a cascade's cold roots and maps), runs it unheard on the input for
10 ms, then crossfades to it over 10 ms along a raised cosine. The new networks start from rest,
and starting is a transient (the bands ringing up, a boosted high band the most): run unheard
first, it has died away before they are heard, and the fade itself has no step. Without the
10 ms, every knob swept together (the low-pass passing through Off at the top) clicked at
-61.9 dB (early card, 44.1 kHz) and -60.7 dB (later, 48 kHz), the 3rd difference at the switch
-71 / -69 dB under its envelope against the clean sine's -80 / -82 dB; with it the switch is at
the clean sine's floor. A change is heard 10 ... 35 ms after it at 48 kHz (the build, 0 ... 25 ms,
then 10 ms unheard; Tolerance switched on with the later card's low-pass in is the longest) and
complete 10 ms later. The set being built and warmed keeps the pots of its own design steps and
follows the knobs only once it fades in, gliding on from them: following them throughout, its
designs doubled the active set's while every knob was automated (0.52 ms in the 0.33 ms period at
96 kHz in blocks of 32, Tolerance 50 %, a switch every 50 ms). Only the networks the switches
use are designed: the later card's other fronts wait for a change that selects them. The set
fading out keeps its own switches, its pots and its Tolerance spread (a filter switched Off fades
out at its last frequency; after Alt the current pots follow the other card's laws, which would
click; Tolerance switched off would glide the outgoing pair's pots to the unspread ones while the
incoming set builds, two networks' designs per control block). A change that arrives during a
build or a fade waits for it, or restarts the build if it changes the switches again. The
switches are read on the same 32-sample grid, so the output does not depend on the host's block
sizes. With Tolerance at 0 both channels run through one set of networks; above 0 the two
channels' networks run side by side (`processPair()`, the same output as one by one). A model
change builds the Console's networks the same way while the chain warms it up unheard
(`EqChain`).

**Prepare and reset** (PLAN.md Settled 19). `prepareToPlay` designs the active model for the
settings it is given, at once; a host's `reset()` clears every state and keeps the designs (a
running crossfade completes, a change being built starts again with the next block), so neither
the first block after `prepareToPlay` nor the first after `reset()` designs anything. A setting
changed in between arrives as automation does (PLAN.md, *Provisional* 1).

**Pots** glide inside the networks (tools/netlist/README.md, *Network*): two one-pole stages of
20 ms in the log ratio of each pot's two segments, so a wiper near the end of its travel, where a
segment is a few ohms, moves the circuit by a bounded factor per control block, and the path has
no corner when it starts. A jump is within 10 % of its way at 80 ms and within 1 % at 0.13 s.
The control block is 64 samples up to 72 kHz and 128 above (tools/netlist/README.md,
*Network*; 32 up to 72 kHz before M1c's last step, *Measured*), and above 72 kHz each network
designs in a quarter of it of its own on the model's
sample clock: the first channel's front, then the second's, then the first's back, then the
second's (the later card's low-pass filters with the back), so at 96 kHz in blocks of 32 a
callback holds one network's design. With every knob automated a callback held all four
(0.45 ms of a 0.33 ms period).
Each block is designed normalised, its scale in the network's gain, so the generated code's
split between a block and the gain (the early high-pass block grows against its gain as the
corner moves; the joined later front scales by its largest coefficient) never clicks; the gain
follows the same spline through the designs as the cascades' coefficients, so a cascade's scale
moves with its roots when several of its pots move at once (tools/netlist/README.md, *Network*).

**Stereo.** Mid or Side: the network runs on (L + R) / 2 or (L - R) / 2 alone (channel 0's
networks); the amps stay L/R. Mono runs channel 0.

**Tolerance.** A fixed spread per channel and pot (uniform -1 ... 1, from a fixed seed), times
Tolerance times +-20 % (carbon pots): frequency, Q and filter pots scale their resistance, the
boost/cut wipers scale their distance from the centre tap (a centred knob stays flat). At 0 both
channels get the same pots and are bit-identical.

**Noise.** Hiss and hum added in front of the network (the EQ shapes them): hiss -90 dBu over
20 Hz ... 20 kHz, hum -100 dBu at 50 Hz and -106 dBu at 150 Hz, at Noise 100 %. Our figures for
a quiet NE5534 channel (not sourced: the card drawings and the fax give none); seeded per channel,
reset with the model.

**Level.** A 0 dBFS sine is +18 dBu (EBU R68): sample 1.0 is 8.70 V. The rails' +-16 V sit 5.3 dB
above 0 dBFS at unity, so the summing amp clips at -12.7 dBFS with a band at full boost, and
Drive (up to +24 dB) reaches the input amp's rails. Both amps are `OpAmpClip` with gain 1, rails
+-16 V, 6 V/us slew and loop gains 2200 and 550 (*Amplifier*). The chain divides by Drive times
the stages' small-signal gain (exactly 1 here) and, with Auto Gain, of Drive: it changes the colour, not the level.

## Measured

Moved to `MEASURED.md` (*Measured*): the figures as measured. Read it for a past number, or before
changing what it measured.

## Published digital models

None in the literature searched. Commercial models (Waves E/G-Channel, UA 4000 E) document ranges
but not circuits.

## What the gates must reproduce

1. **The netlists**, every control and switch combination, within PLAN's 0.1 dB / 2°: H_front ·
   H_back with the laws above.
2. **The calibration points:** +15 dB (early mids), +18 dB (every later band) at the X-Rack
   frequencies; the gain and Q tables above as the inverse laws' references.
3. **The 242's amplitude following Q** (±15.5 → ±18 dB) and the 02's constant gain over Q, from
   the circuit.
4. **First-order shelves without overshoot; 12 dB/oct high-pass (early), 18 dB/oct (later);
   12 dB/oct low-pass.**
5. **Flat is the circuit's flat** (PLAN.md Settled 12): 0.107 dB (early) and 0.024 dB (later) at
   the Init positions, up to +0.61 dB (early) and +0.38 dB (later) at 20 kHz with the frequency
   knobs elsewhere and every gain centred.
6. **The least colour:** only the rail clips, at the input amp and at T8, the card's output
   (*Amplifier*), as the op-amp does: the loop gain and swing from its datasheet, THD below the
   rails the loop's residue (-81.4 dB at -1 dBFS), aliasing at -80 dBc or below at every Drive.

## Slot mapping

ModelInfo's Console mapping (`src/dsp/ModelInfo.cpp`, `console (bool later)`; `PLAN.md`'s slot
table carries the same values, `tests/ModelInfoTests.cpp` checks them) so the read-outs are the
circuit's; each range lies inside the circuit's travel (min rounded up, max down), so the laws
never leave it:

| Slot | Early (Alt off) | Later (Alt on) |
|---|---|---|
| HPF | 10.74–308.96 Hz, Off at start | 15.11–409.64 Hz, Off at start |
| LF freq | 36.37–424.83 Hz | 36.50–442.53 Hz |
| LF gain | ±15.2 dB | ±18 dB |
| LF Q (fixed) | 0.91 | 2.12 |
| LMF freq | 193.98–2265.74 Hz | 135.73–2201.33 Hz |
| LMF gain | ±15 dB | ±18 dB |
| LMF Q | 0.49–2.89 | 0.50–4.26 |
| HMF freq | 619.08–7231.08 Hz | 635.33–10304.11 Hz |
| HMF gain | ±15 dB | ±18 dB |
| HMF Q | 0.53–2.78 | 0.54–4.06 |
| HF freq | 1261.03–14729.29 Hz | 1294.14–20988.88 Hz |
| HF gain | ±16.1 dB | ±18 dB |
| HF Q (fixed) | 0.62 | 0.94 |
| LPF | 3252.85 Hz–22 kHz, Off at end | 3188.89 Hz–22 kHz, Off at end |

- The low-pass stops at 22 kHz, the published top: the pot goes on to 72 kHz (early) and 50 kHz
  (later), on the hardware's linear taper in its last 10 % of rotation; on a log knob that would
  be the last 39 % of the travel, all above the audio band. Our decision; Off still follows.
- The fixed bell Q needs its own value per band (the circuit gives HF and LF different Q), as
  does the mid Q range and the gain range. Alt's meaning text stays true (wider gain, higher Q,
  steeper high-pass).
- The re-implementation's published ranges (*Published figures*) are not the drawn cards'
  travel; the cards against the fax: *Against the published figures* (`PLAN.md` Settled 20).
- **Flat is flat** (PLAN's gate: "every model at flat settings within 0.1 dB of its amps-only
  response"): the drawn network departs by itself, 0.107 dB at the Init positions (early) and up
  to +0.61 dB (early) and +0.38 dB (later) at 20 kHz with the gains centred elsewhere (ngspice
  results). PLAN.md Settled 12 decides it: the Console is modelled as drawn and gated against its
  netlists' own flat (*Measured*); MANUAL.md is to say so when it is written (M5).

## Unsourced

- The orientation of the pot gangs (settled by simulation, see Readings).
- RV5 and RV6's set-up (our reading, see Calibration).
- C43's value (read as 6n8, see Readings).
- J112 on-resistance in circuit (ideal; datasheet maximum 50 Ω).

## References

- Solid State Logic, drawings T82002·71 issue 5 (82E02) and T82242·70 revision 4, assembly rev. 5
  (82E242); fax "The 82E242 Rev. 4", 15 Nov 1985.
- Solid State Logic, *X-Rack E Series EQ User's Guide*, 82S6XR0K0A (XR425), sections K.2–K.4.
- Solid State Logic, *E Series EQ for 500 format, User Guide*.
- Waves, *SSL E-Channel & G-Channel User Manual*.
- Texas Instruments, NE5534 datasheet, SLOS070D; onsemi, J111/J112 datasheet, J111/D.
- GroupDIY forum, thread "SSL 4000 EQ".

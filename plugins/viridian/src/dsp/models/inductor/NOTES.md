# Inductor: British class-A console module

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A transformer-coupled discrete class-A channel amplifier with an active shelving EQ, an
inductor-tuned presence (mid) band and a passive third-order inductor high-pass. Behaviour
reference: the **Neve 1073** channel amplifier (EQ, filters, amplifiers, transformers) and the
**Neve 1084** for the low-pass filter, the switchable high shelf and the High-Q mid. Hardware
names appear only here and in `PLAN.md`.

Status: built in M3 (*Netlists*, *Coils*, *Amplifier and transformers*, *Measured*); the sources,
step tables and drawings are M0's. **unsourced: plan value** marks numbers with no primary source.

## Sources

| Source | What it gives | Trust |
|---|---|---|
| Rupert Neve & Co., *1073 Channel Amp*, drawing EH10023 (1973, issues to 17-5-74); Neve, B182 C & D high-pass filter D/10,019 (1970/71); B205 circuit diagram D/10,042 (1971); B211 D/10,048 (1970); BA283 AM & AV EX/10,283 (1971/72) with the BA283AV parts list, as collected in the service pack "Neve 1073 channel amplifier documentation" v0.1a | module wiring, step tables, every EQ and filter part value, the amplifier boards | primary; the pack lacks the switch drawings EK20065 (LF), EK20066 (HPF), EK20105 (presence) and the module parts list |
| AMS Neve, *1073 & 1084 Channel Amplifiers User Guide*, issue 5.2 | the published control specs of both modules, the HPF termination note, module specs | manufacturer (current reissues) |
| AMS Neve 1084 product page (ams-neve.com/1084-2) | 1084 specs | manufacturer; disagrees with the user guide on the filters |
| D. Berners, "How is the Neve 1073 different from the Pultec or from other EQs UA has modeled?", *UA WebZine* 4(4), May 2006 (Ask the Doctors) | what a published model of this EQ found | secondary, by the modeller |
| Retailer listings for replacement inductors (don-audio.com): T1280 taps 200/160/100/80/50 mH, T1530 taps 2 H / 1.1 H / 450 mH | inductor taps | secondary; used only as a consistency check below |

Not obtained: a 1084 schematic (the High-Q and low-pass circuits), the presence switch drawing
EK20105, inductor self-capacitance and core data.

## Step tables

1073, from EH10023's switch table and the AMS Neve user guide (they agree):

| Control | Positions | Range |
|---|---|---|
| High pass (S4, B182) | Off, 50, 80, 160, 300 Hz | 18 dB/oct |
| Low frequency (S3, RV2 50 kΩ, B205) | Off, 35, 60, 110, 220 Hz | ±16 dB shelf |
| High frequency (RV1 10 kΩ, B205) | fixed 12 kHz | ±16 dB shelf |
| Presence (S5, RV3 10 kΩ, B211) | Off, 0.36, 0.7, 1.6, 3.2, 4.8, 7.2 kHz | ±18 dB peak, fixed Q |

1084, from the AMS Neve user guide issue 5.2:

| Control | Positions | Range |
|---|---|---|
| High pass | 45, 70, 160, 360 Hz | 18 dB/oct |
| Low pass | 6, 8, 10, 14, 18 kHz | 18 dB/oct |
| Low frequency | 35, 60, 110, 220 Hz | ±16 dB shelf |
| Mid frequency | 0.36, 0.7, 1.6, 3.2, 4.8, 7.2 kHz | ±12 dB or ±18 dB peak, switchable High Q |
| High frequency | 10, 12, 16 kHz (the guide prints "0kHz, 12kHz and 16kHz") | ±16 dB shelf |

The AMS Neve 1084 web page gives the high pass as 50, 80, 160, 300 Hz and the low pass as 6, 8,
10, 18 kHz instead. Without a 1084 schematic the user guide is taken, as the longer document.

## Circuit

### Where the EQ sits

UA's Berners (2006), consistent with the drawings: the high and low shelves are **active**,
"incorporated in feedback around a single amplification stage"; the presence band is feedback
around an active stage with **an inductor and capacitor** setting the resonance; the high-pass is
**passive**, "uses magnetics to generate a third-order low-cut response", and is sensitive to its
load. The AMS Neve guide says the same of the HPF and gives its termination: a 5k1 from the fader
send to 0 V (R70 on EH10023), replaced by a 4k7–5k fader when one is fitted; without it the
levels and the frequency response are wrong.

**The low shelf has no inductor.** B205 is resistors and capacitors only. The inductors in the
module are the presence coils T1280 and T1530 (B211) and the HPF coil T1295 (B182).

Module chain on EH10023: line input transformer T2 (31267) or mic transformer T1 (10468) →
BA284 (gain, with the sensitivity switch EK20033) → BA283AV pre-amp section with the B205 shelves
and the B211 presence band around it → B182 high-pass (passive, into R70 5k1) → BA283 output stage
→ output transformer T3 (LO1166, 1k5 + 10 nF across the secondary) → phase switch → output. The
pin-level wiring of the EQ boards into the amplifiers (R37 1k2, R39 39 kΩ, R45 12 kΩ, R71 39 kΩ,
R72 39 kΩ, R58 2k7 …) is on EH10023; it is not modelled (the amplifiers around the networks are
ideal, *Netlists*).

### High-pass (B182 version C, the 1073's)

A switched C–L–C T-section: series capacitor, shunt tap of T1295 to ground, series capacitor.

| Position | Series capacitors (each) | T1295 tap | √(LC) (computed here) |
|---|---|---|---|
| 50 Hz | 1.0 µF | 10 H | 50.3 Hz |
| 80 Hz | 0.47 µF | 7 H | 87.7 Hz |
| 160 Hz | 0.22 µF | 3 H | 196 Hz |
| 300 Hz | 0.1 µF ∥ 0.022 µF | 1.3 H | 400 Hz |

A 10 kΩ is drawn between the 10 H and 7 H tap nodes. Off routes around the network. The
position order follows the switch letters on the drawing (T/B, D/C, U/A, V/S); the switch drawing
EK20066 is missing, but the √(LC) column confirms the order.
Load: 5k1 (R70). Source: the BA283AV stage's output impedance (unsourced until traced).

### Shelves (B205, RV1, RV2)

| Low frequency | Boost-side capacitor | Cut-side capacitor |
|---|---|---|
| 35 Hz | 100 nF ∥ 100 nF | 100 nF ∥ 100 nF |
| 60 Hz | 100 nF | 100 nF |
| 110 Hz | 47 nF | 47 nF |
| 220 Hz | 15 nF | 15 nF |

The frequency assignment follows the capacitance order (the switch drawing EK20065 is missing).
The two banks are mirror images on S3a/S3b (pins B–E and R–U), each with a 6k8 (pins A and V),
around RV2 50 kΩ: the same parts reorganised for boost and cut. High shelf: 620 Ω + 22 nF on
each side (F–P and N–H) to RV1 10 kΩ, and a 15 nF to a 12 kΩ ∥ 10 nF (J–L). 1/(2π · 620 Ω · 22 nF)
= 11.7 kHz (computed here), the fixed 12 kHz.

### Presence (B211, RV3)

Around the amplifier: IN ─ 6k8 ─ X ─ 6k8 ─ OUT; X ─ 8k2 ─ the amplifier input E; E ─ 2k7 ─ the
inductor tops. A series LC (inductor tap and switched capacitor) runs from the inductors to the
wiper of RV3 (10 kΩ), whose ends sit on IN and OUT: boost on one side, cut on the other, the same
LC either way.

Capacitors on the drawing: T1530 with 22 nF, 47 nF, 100 nF (pins J, M, H); T1280 with 10 nF + 2n2
(S), 4n7 (V), 2n2 + 220 pF (T), 1n2 (U). The switch EK20105 that assigns them is missing from the
pack, and the inductor taps are not on the drawing. A consistency check with the retailer tap
values (computed here, not a source):

| Legend | Pairing | √(LC) |
|---|---|---|
| 0.36 kHz | T1530 2 H, 100 nF | 356 Hz |
| 0.7 kHz | T1530 1.1 H, 47 nF | 700 Hz |
| 1.6 kHz | T1530 0.45 H, 22 nF | 1600 Hz |
| 3.2 kHz | T1280 200 mH, 12.2 nF | 3222 Hz |
| 4.8 kHz | T1280 200 mH, 4.7 nF | 5191 Hz (8 % high: tap or pairing uncertain) |
| 7.2 kHz | T1280 200 mH, 2.42 nF | 7234 Hz |

The 1n2 position does not fit a 1073 legend frequency; it may serve another module that shares the
board. The 4.8 kHz pairing and every inductance stay **unsourced** until EK20105 or a coil
datasheet is found; the netlist starts from this table.

### Netlists

`netlist/{shelves,presence,highpass,lowpass}.cir`; `generated/InductorShelves.h` comes from the
first (tools/netlist), the others are small enough to be written out in `InductorTopology.h` and are
checked against ngspice (1e-3 dB, `ViridianTests_inductor`). The amplifiers are ideal in all four.

- **Shelves** as drawn, both pots in one network around one inverting amplifier; the wipers centred
  give exactly −1. The panel's dB run through laws solved from the network: the low shelf's gain at
  DC, the high shelf's at 12 kHz.
- **Presence** as drawn. The pot's two halves mirror the leg, so a cut is the boost upside down.
- **High-pass** as drawn, T1295 with its winding resistance, into 5k1. What drives it is not drawn:
  300 Ω, ours.
- **Low-pass:** the 1084's circuit is unsourced; an 18 dB/oct Butterworth stands in (an RC and a
  second-order section of Q 1), ours.
- **Hi-Q:** the 1084's circuit is unsourced; ours is a tap of twice the inductance and half the
  capacitor behind the same resistors, which doubles the Q and keeps the frequency.
- The coils' self-capacitance is left out: no value was found. The curves are therefore "what
  might be calculated from the schematic alone" (Berners).
- The network runs at the host's rate, where its fit to the drawing is best; the presence coil alone
  runs at 2x inside it (*Coils*). The section is three samples late for it, and so is every model
  (the plugin reports 33 samples).

### Coils

The presence coils and the high-pass coil saturate (Settled 10). `SaturatingCoil` is a core
without memory against a resistive port: the current rises with the flux as Cohen's inverse Langevin
function. `SeriesCoilLeg` and
`ShuntCoil` return only what the real core adds over the ideal coil (the *excess* flux), which the
linear network behind them plays. The excess vanishes with the square of the level, so at low level
the network is the drawn one whatever the coil's own discretisation bends. The saturation flux is
0.03 V s · √L (the turns grow with the root of the inductance), ours, as are the winding
resistances, from the coils' size.

- **Why no hysteresis.** The first build used `MagneticCore.h`'s Jiles–Atherton core with one step a
  sample. Where the shelves hand the leg far over 20 V the core crosses into saturation within a
  sample, the step misses, and the resonant leg feeds the error back: up to +55 dBFS out (48 kHz,
  Hi-Q, 7.2 kHz and High boosted, Drive +12 dB). The memoryless core has exactly one solution a
  sample, found to rounding, and its flux cannot pass saturation. A pot core's loop is thin; what
  is lost is a trace of third harmonic at low level.
- **Why 2x.** At the host's rate the driven coil folds its harmonics: −37.7 dBc with every gain up
  and Drive at +24 dB. `PresenceCoil` resamples the coil's input and its excess only, with a pair that
  rejects 100 dB, and hands the straight signal on as late. The high-pass coil works in the lows and
  stays at the host's rate (its aliases lie under −150 dB of the input at 150 V).

What the coils do to a tone's level, as the test reads it from −1.5 to +1 octaves round
each resonance: at −40 dBFS under 0.0001 dB (gate 0.01), at 0 dBFS 0.13 … 0.35 dB on the high-pass
and 0.004 … 0.05 dB on the presence band. So the coils are a colour of loud, boosted signals only.
The model's heavier lows are its transformers'.

## Amplifier and transformers

| Stage | Drawing | Umber circuit |
|---|---|---|
| Line input transformer T2 (31267), 10 kΩ bridging (user guide) | EH10023 | Desk's JA transformer stage; core values unsourced |
| BA284 gain amplifier | EH10023 (board drawing not in the pack) | Class A |
| BA283AV pre-amp section: TR4, TR5, TR6 (BC184C) | EX/10,283 | Class A |
| BA283 output stage: TR1, TR2 (BC184C), TR3 (2N3055 on the drawing; BDY61 in the parts list), C6/C7 80 µF to T3 | EX/10,283 | Class A: Umber's stage is the same school (degenerated common-emitter into a class-A emitter follower, cap-coupled to the output transformer); BA283's has a third transistor |
| Output transformer T3 (LO1166), 1k5 + 10 nF across the secondary | EH10023, EX/10,283 | Desk's JA transformer stage; core values unsourced |

As built: `IronStage` (0.35 V s, 180 H) → `OpAmpStage` → the network → `OpAmpStage` → `IronStage`
(0.45 V s, 28 H, set by the sheet's distortion at 50 Hz). The class-A amplifiers are op-amp stages (`OpAmpClip`) with a low loop gain (600),
10 V/µs and uneven rails: +26 dBu on the pull-up half, 0.93 of it on the pull-down, which an
emitter follower into a load gives first. The clip itself is even and the stage rests off its middle:
a clip with two different halves folds more (−57 dBc against −96 at full boosts, 15 kHz). Umber's Class A circuit would solve the transistors
themselves; it was not tried here, for the CPU budget's sake (its cost beside this one is not
measured), and because the published amplifiers "are highly linear" (Berners). Core values, loop gain, slew and the unevenness are ours
(DECISIONS.md, *Provisional* 16). Noise at 100 %: hiss −83 dBu, hum −92 and −98 dBu (50 and 150 Hz), ours.

Module specs (AMS Neve user guide): output > +26 dBu into 600 Ω, output impedance 75 Ω at 1 kHz;
distortion not more than 0.07 % from 50 Hz to 10 kHz at +20 dBu into 600 Ω (80 kHz bandwidth);
frequency response ±0.5 dB 20 Hz–20 kHz, −3 dB at 40 kHz, EQ out. Berners: the discrete
amplifiers "are highly linear"; "most of the subtlety probably comes from the magnetics".

## Published digital models

- **Berners (2006)** describes the linear behaviour of a commercial model of this EQ:
  - the low shelves "have varying degrees of resonance as different capacitors are switched in";
  - the high shelf has "a very gradual slope for both boost and cut, because its poles and zeros
    are interpolated";
  - both shelves "feature a small 'divot', a region of inverse gain slightly before the shelving
    frequency";
  - in the presence band "at higher center frequencies, the Q goes up", and the bandwidth depends
    on gain;
  - the HPF "is tuned to have a square roll-off without having excessive resonance";
  - the inductors' self-resonances "change the filter responses measurably from what might be
    calculated from the schematic alone".
- **Moro, McPherson (DAFx-15)** model a saturating-core inductor (Fröhlich–Kennelly, no
  hysteresis) as a time-variant linear filter whose inductance is updated every sample, applied to
  a wah pedal's inductor. A cheaper alternative to the WDF `PLAN.md` chose; the reference here for
  how the band moves as the core saturates.

No academic paper modelling the 1073 or 1084 EQ was found.

## What the gates must reproduce

1. **Low shelf divot and resonance.** The small inverse-gain region before the corner and the
   per-position resonance, from the RC network (not an inductor).
2. **High shelf.** Gentle slope, the divot, fixed 12 kHz.
3. **Presence.** ±18 dB, Q rising with centre frequency, bandwidth narrowing with gain, response
   drawn back towards unity above the peak (inductor self-capacitance).
4. **HPF.** Third-order, square knee without excessive resonance, correct only with the 5k1 load.
5. **Iron.** At level, the presence and HPF inductors soften and shift the band; at −40 dBFS the
   nonlinear sections equal the linear ones within 0.01 dB (`PLAN.md`).
6. **Amplifier.** THD vs level against the 0.07 % at +20 dBu spec, LF of the transformers
   saturating first.

## Measured

2026-12-25. The networks (`ViridianTests_inductor`; the shelves and the high-pass recomputed apart
from the code):

| Low shelf at +16 dB | 35 Hz | 60 Hz | 110 Hz | 220 Hz |
|---|---|---|---|---|
| Resonance over the shelf | 2.5 dB | 2.0 dB | 1.2 dB | 0 |
| "Divot" above it | −1.2 dB at 590 Hz | −1.4 dB at 790 Hz | −1.4 dB at 1.1 kHz | −0.9 dB at 2.2 kHz |

| High-pass | 50 Hz | 80 Hz | 160 Hz | 300 Hz |
|---|---|---|---|---|
| −3 dB at | 38.6 Hz | 64.9 Hz | 136.9 Hz | 271.1 Hz |
| Bump above the corner | 0.56 dB | 0 | 0.88 dB | 2.05 dB |
| Slope from half to a quarter of the legend | 15.3 dB/oct | 17.3 | 17.9 | 18.0 |

| Presence Q (half-gain points), the knob's +18 dB | 0.36 kHz | 0.7 | 1.6 | 3.2 | 4.8 | 7.2 |
|---|---|---|---|---|---|---|
| Normal | 0.49 | 0.53 | 0.50 | 0.44 | 0.72 | 1.00 |
| Hi-Q | 0.98 | 1.06 | 1.00 | 0.88 | 1.44 | 2.00 |

The shelves' divots and per-position resonance and the rising Q of the upper presence positions are
Berners' findings, out of the drawing alone. The high-pass's winding resistance flattens the 50 Hz
position's slope; the 300 Hz position's 2 dB bump is the drawn parts' (√(LC) at 400 Hz into 5k1),
more than "without excessive resonance" suggests: a source under 300 Ω raises it, the missing
self-capacitance would lower it. The drawing stands (Settled 20). The high shelf reads its legend at
12 kHz and goes on rising: 18.4 dB there with the wiper at its end, 20.6 dB at 20 kHz.

Through the chain (`ViridianTests "[models]"`, `VIRIDIAN_MODEL=inductor … "[.models]"`):

| What | Result | Gate |
|---|---|---|
| Curve heard against the circuit, Hi-Q too, 44.1 … 192 kHz | within 0.004 dB | 0.1 |
| THD at +20 dBu, Drive 0: 50 Hz, 1 kHz, 10 kHz | −63.2, −77.4, −80.4 dB | 0.07 % (−63.1 dB) |
| THD at 0 dBFS (+18 dBu): 50 Hz, 1 kHz, 10 kHz | −64.3, −81.8, −84.4 dB | |
| THD at 50 Hz, −20 dBFS | −78.9 dB (the iron) | |
| Aliasing at worst, 630 renders: every control over its travel with every gain up or down, random settings, 3, 7 and 15 kHz, Drive 0, +12, +24 dB, 44.1 kHz | −87.9 dBc | −80 |
| The same, 7.2 kHz and High at full boost, 11 kHz, +24 dB | −83.2 dBc | −80 |
| Level over Drive −12 … +24 dB | 0.000 dB | 0.1 |

## Differences from `PLAN.md`'s slot mapping and model text

The slot-mapping rows below are applied in M0: `PLAN.md`'s table and `src/dsp/ModelInfo.cpp` carry
the sourced values. The nonlinear-inductor row is built as sourced (Settled 10).

| Item | PLAN | Sourced | Action |
|---|---|---|---|
| HPF | 50/80/160/300 Hz, 18 dB/oct | same (1073); 1084: 45/70/160/360 Hz | keep the 1073 set |
| Low | 35/60/110/220 Hz, ±16 dB | same | none |
| Low-Mid | 0.36–7.2 kHz, ±18 dB, Hi-Q on Alt | six positions 0.36, 0.7, 1.6, 3.2, 4.8, 7.2 kHz, ±18 dB; the 1084's High Q comes with a ±12 dB range option, its circuit unsourced | six positions; Hi-Q circuit unsourced |
| High | 12 kHz fixed, ±16 dB | same (1073); 1084: 10/12/16 kHz | none |
| LPF | 18/10/6.5 kHz (1084), 18 dB/oct | 6/8/10/14/18 kHz, 18 dB/oct (user guide); 6/8/10/18 kHz (web page) | use 6/8/10/14/18 kHz |
| Nonlinear inductors | "Inductor model's low and mid band"; "low shelf … LC networks with real inductors"; "the low shelf has its characteristic resonant bump" | the low shelf is an active RC network; the inductors are in the presence band and the HPF | saturating cores on the presence and HPF inductors; the low shelf's bump is the RC network's resonance and divot |

## Unsourced

- The 1084 schematic: High-Q mid, low-pass filter, switched high shelf.
- Presence switch EK20105 (capacitor-to-tap assignment) and the coils' inductances (retailer taps
  used as a starting point).
- Inductor DCR and core material for T1280, T1530, T1295 (ours) and their self-capacitance (left out).
- Transformer data for T2 (31267) and T3 (LO1166).
- The BA284 board drawing.

## References

- Rupert Neve & Co., *1073 Channel Amp*, EH10023, 1973; Neve Group, *B182 C & D*, D/10,019;
  *B205 circuit diagram*, D/10,042; *B211*, D/10,048; *BA283 AM & AV*, EX/10,283 and parts list.
  Service pack "Neve 1073 channel amplifier documentation", v0.1a.
- AMS Neve, *1073 & 1084 Channel Amplifiers User Guide*, issue 5.2.
- D. Berners, "Ask the Doctors: How is the Neve 1073 different from the Pultec …", *Universal
  Audio WebZine* 4(4), May 2006.
- G. Moro, A. P. McPherson, "Approximating non-linear inductors using time-variant linear
  filters", DAFx-15, Trondheim 2015.
- Umber `src/dsp/models/classa/NOTES.md` and `desk/NOTES.md`: the class-A stage and the
  transformer core reused here.

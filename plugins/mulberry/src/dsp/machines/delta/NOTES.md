# Delta: an adaptive delta modulation delay

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A 1-bit adaptive delta modulator (ADM / CVSD) around a bit memory, as the 1980s "ADM" rack delays
(DeltaLab's Effectron) and the CVSD speech chips: an op-amp front end, an 18 kHz pre-filter, the
encoder at the clock, a bit memory of fixed size, the decoder and an 18 kHz output filter. Every
repeat is encoded again, so grain and slope overload build down the trail. Not the PT2399, whose
converter is undocumented (PLAN.md, Delta).

| File | Contents |
|---|---|
| `DeltaMachine.{h,cpp}` | the codec, the clocked line (filters, ticks, bit store, reads), clock, taps, wobble, Memory refill |
| `src/dsp/common/OpAmpFrontEnd.h` | the op-amp front end (Rack's) |
| `src/dsp/common/ClockedLoop.h` | the filter pair's delay and the image normalisation (Bucket's) |
| `tests/machines/delta/` | gates, the Python dump, the 64x brute force, codec, Memory, silence, Clear, tap moves |
| `tests/machines/delta/validation/delta_reference.py` | an independent reference in the hardware order (encoder, bit memory, second decoder) |

## Signal flow

```
rec ─► op-amp (rails at 2, ADAA residual) ─► pre-filter (4-pole Butterworth 18 kHz, modal)
    ─► sampled at each clock tick ─► comparator (+ σ noise at Noise > 0) ─► 1 bit
    ─► step generators (syllabic CVSD ‖ instant Jayant, blended by ADAPT) ─► leaky integrator
    ─► decoded value and output modes stored per bit ─► taps (fixed bits) ─► ZOH ─► output filter
```

## The model

- **Codec, per bit** (the same constants at every memory and clock), `DeltaMachine.h`, `Codec`:

  ```
  b    = +1 if x − y > θ,  −1 if x − y < −θ,  else −b₁        (a tie continues the idle pattern)
  v_c ← β_s·v_c + (charge if b = b₁ = b₂ else 0);   v_c ← 0 if v_c < θ
  v_j ← clamp(P·v_j, θ, V_MAX) if b = b₁,  else Q·v_j;   v_j ← 0 if v_j < θ
  step = δ_min + (1 − a)·v_c + a·v_j
  y   ← clamp(β_i·y + b·step, ±2);   y ← 0 if step = 0 and |β_i·y + b·step| < 1e-6
  ```

  β_s = e^(−1/N_SYL), charge = (1 − β_s)·V_MAX, θ = charge (3.05e-5, −90.3 dBFS: the comparator's
  dead band, both step registers' LSB and Jayant's start), β_i = e^(−1/N_INT), V_MAX = 1/16,
  δ_min = noiseGain × 1.7e-4. Both generators run whole on every bit: the syllabic one takes the
  full charge on a run of three equal bits and its θ guard sees the unscaled v_c; ADAPT `a`
  weights only their currents into the step. `a = 0` is a CVSD (syllabic, run detector), `a = 1`
  Jayant's ADM (P 1.5, Q 0.66). The guards are per tick, so the codec comes to rest and silence
  gives exact zeros at Noise 0.
- **The constants against the chips.** The run length is the MC3417's 3 bits (the MC3418 uses 4
  and its sheet recommends 4 from 32 kHz up); the MC3418 sheet gives syllabic time constants of
  6–50 ms in voice codecs, CML's CMX639 5 ms syllabic and 1 ms principal integrator. Delta's are
  per bit instead, as in an all-digital CVSD whose clock is swept with Time: N_SYL 2048 bits is
  1 ms at 2 MHz, 2.9 ms at the default 699 kHz and 125 ms at 16.4 kHz (64k at 4 s); N_INT 8000
  bits is 4 ms at 2 MHz to 490 ms at 16.4 kHz (the CMX639's 1 ms is the fast end). Voicing
  choices, not chip values: per-bit constants keep the codec the same device at every memory and
  Time. The prototype shortened N_SYL from 5000 bits because a lone click's echo came back 1.3 ms
  late at 64k / 2 s; the echo-time gate now uses a burst (PLAN.md Deviations 45), so that reason
  no longer binds. The leak keeps DC from accumulating and lets the codec come to rest. Kept by
  ear (owner, 2026-12-09); the sheet's values (run length 4, syllabic 6–50 ms) were not tried.
- **Noise** is the codec's own: the idle step δ_min = σ = noiseGain × 1.7e-4 and comparator noise
  σ (triangular, unit RMS, one draw per tick, computed only at Noise > 0). −83.9 dBFS at 50 %
  (375 ms, 256k).
- **Decode at write.** The decoder depends on the bits alone, so the value is decoded as the bit
  is written; a decoder fed the stored bits rebuilds the encoder's integrator exactly (tested,
  with noise, at every ADAPT). The store holds per bit the decoded value (float) and, every
  fourth bit, the output filter's two modes (four floats). A read steps the modes over at most
  three bits from the checkpoint and evaluates them at the host instant with e^(pδ).
- **Clocked domain.** Holters–Parker at every tick, at every clock (no crossover, no CIC; PLAN.md
  Deviations 41): the host impulses u·T at the period ends; the pre-filter's modes sampled at each
  tick; the output modes stepped per tick over the staircase. At a steady clock the tick phasors
  follow from the last period's without an exp; a clock that moves a little per sample (wobble, a
  glide) turns the tick factors, the phasors and the period's advance by e^(p·Δt) from its series
  to the fourth power (|p·Δt| < 0.01, error below 1e-12), exact exps once a block and for larger
  moves (tested against exact factors under a fast wobble and a glide: −232 dB). Real arithmetic
  and no complex division in the hot path. The two lines' ticks run interleaved in one loop, so the
  two codecs' serial chains (comparator → step → integrator) overlap: −11 % CPU. The codec keeps
  its branches: a branchless form (0 / 1 factors) measured 60 % slower at the cap, the bits'
  serial dependency costing more than the mispredictions.
- **Clock** = (bits + 0.5) / (Time − lead − τ), τ = 46.21 µs the filters' delay, the 0.5 the
  decoder's hold; capped at 2 MHz. Below a memory's shortest time (64k 32.8 ms, 128k 65.6 ms,
  256k 131 ms, 512k 262 ms) fewer bits are used. A Time change glides the clock (60 ms one-pole
  in log f), so the echoes bend in pitch; taps are fixed bits from the target clock (Bucket's
  convention: the output taps take the Drive stage's lead off, the feedback taps keep it; Pattern
  steps scale the shortened span). The feedback taps' share of the loop's other delays (the lead,
  the diffuser's 3.7 ms) is seconds, converted at the gliding clock per sample: from the target
  clock it jumped with a Time change (843 bits on 256k, 300 → 450 ms: a −11.9 dB click at
  Feedback 50 %). Halving the clock costs about 9 dB of grain SNR and halves the steepest slope it
  follows.
- **Taps that move.** At the cap a Time change moves the taps: they crossfade over 10 ms (sin/cos
  on a smoothstep), as Rack's jumps. A Memory change steps the clock to the new memory's rate (no
  glide) and the taps refill: w new bits cover w / f_new of Time, the rest is old bits read at
  their own clock and tick factors, `D = w + D_old (1 − w / D_new)`, until the new bits fill the
  tap. The echo stays at Time without a glide or a jump. A Time change at the cap during a refill
  moves the target taps without a crossfade. The old clock's e^(p·u/f_old) over one tick is
  tabulated per line at the change (1025 points, linear between them: within 6e-6 at 16 kHz), so a
  refill read costs no exp: Pattern 16 with Memory toggled every 400 ms costs 4.95 % against
  3.63 / 4.49 % steady on 256k / 512k (6.65 % against 4.1 % with two exps per read).
- **Loop normalisation** E(f) = imageExcess(f) × 10^(c(f)/20), the codec trim
  c(f) = 0.5 / (1 + (f / 400 kHz)²) + 0.05 + 0.75 / (1 + (f / 100 kHz)⁴) dB: re-encoding adds
  grain power on every pass, the more the lower the clock (Deviations 42). The third term came
  from the C++ stability case (64k at 1 s, 65.5 kHz, ADAPT 0, a 0.02 burst at 100 %): with the
  prototype's two terms the trail rose 0.84 dB over 28 passes; 0.25 left it flat; 0.75 decays
  4 dB over 28 passes (1.5 decays to zero). 1.17 dB at 65.5 kHz, 0.33 at 131 kHz, 0.17 at the
  default 699 kHz (+0.003). E is tabulated over log f in `prepare` (1024 points, 8 kHz – 2 MHz,
  within 0.0013 dB of the formula; a computation costs 22 µs) and follows the gliding clock per
  block.
- **At exactly 100 %** a trail does not always reach zero: it settles where the grain the codec
  adds per pass meets the trim, and holds there. −90 dBFS (the resolution) from about 200 kHz up.
  At 40–65 kHz (64k at 1–1.6 s; 128k and 256k at twice and four times that), after 80 passes from
  a 0.5 burst: ADAPT 0 about −60 dBFS; ADAPT 0.5 −63…−67 dBFS at 57–65 kHz, −40 at 41–50 kHz;
  ADAPT 1 −34…−40 dBFS (a slope-overload limit cycle; with 0.75 dB more trim it stays at −40),
  while a quiet trail at ADAPT 1 decays to zero. Every gate trail falls over its eight windows.
- **ADAPT** glides over 20 ms; its ends are exact (the read-out snaps at 0.5 % / 99.5 %): 0 is a
  textbook CVSD, 1 Jayant's ADM (tested against both written out alone).
- **Wobble**: a 0.6 Hz sine on the clock (× Wobble Rate) and SmoothRandom drift at 1.7× the rate,
  0.8 / 0.2, 0.15 % peak at nominal. Taps stay fixed, so it is a pitch modulation. Dual's second
  line crossfades its own LFO in over 100 ms (Bucket's).
- **Memory** borrows the slot's: `SlotMemory::bitCapacity` (2 × 524288 + 70000 bits per line) for
  the values and the checkpoints; `capacity` stays the audio machines' (Deviations 43). Clear's
  restart resets the counts without touching the memory: reads reach only bits written since.

## Validation

- **Python reference** (`delta_reference.py`, the hardware order: encoder, bit memory, a second
  codec decoding D ticks later, the output filter at read): 250 kHz, D 2000, ADAPT 0.3, front end
  on, 7200 samples. Run `MULBERRY_DUMP_DIR=<dir> MulberryTests_delta "*Python*"` then
  `python3 delta_reference.py <dir>`: error energy −151.5 dB (gate −100 dB; the float store).
  ctest runs both, and `--selftest`, where Python 3 has NumPy (`run_reference.cmake`; skipped
  otherwise).
- **Brute force at 64x** (in C++, the same chain on a 64x grid with clock ticks on grid instants):
  32 / 256 / 768 kHz, 3 kHz at −12 dBFS, ADAPT 0.5: error energy −148.2 / −147.5 / −146.6 dB,
  tone, images and aliases identical to 1e-4 dB (gate 1 dB above −80 dB).

## Measured (48 kHz, 256k, ADAPT 0.5; `MulberryMeasure delta`, `MulberryTests_delta -s`)

| Gate | Result |
|---|---|
| Mean echo time vs Time, 44.1–192 kHz (burst) | ≤ 0.001 % |
| Per-repeat loss vs prediction / across 44.1–192 kHz | 0.015 dB / 0.026 dB |
| Drive loudness, worst over 0–10, pink / hit | Desk 3.03 / 2.08, Class A 1.41 / 1.97, Valve 0.66 / 1.68 dB |
| Flutter, Wobble 0 / nominal | 0.00025 % (the codec's grain; the core at a fixed clock 0.00026 %; Deviations 44) / 0.060 % (report only) |
| 300 → 450 ms glide crest (steady crest) | −26.5 (−26.3) dB |
| The same at Feedback 50 % | −22.9 (−25.8) dB; −11.9 with the feedback taps' loop delays at the target clock |
| 512k, 50 → 80 ms at the cap (steady crest) | −40.2 (−40.2) dB |
| Memory changes at 300 and 1000 ms (64k ↔ 512k, 256k ↔ 512k) | within 0.35 dB of the steady crest |
| THD 1 kHz at −24 / −12 / −6 / 0 dBFS | 0.025 / 0.12 / 0.46 / 1.8 % |
| Aliasing 7 kHz −1 dBFS, 44.1 kHz | the device's own (−58.4 dBc; the 64x brute force above) |
| 120 %, Drive 10, square 60 s | +9.5 dBFS peak |
| Runaway | −21.7 dBFS at 8–10 s, peak steady (0.08 dB); −80.7 dB 10 s after 90 % |
| Hold 60 s | 0.000 dB drift, seam −35.0 dB (its grain: −33.0 steady) |
| 100 %, 64k at 1 s (65.5 kHz), 0.5 / 0.02 burst, highest window / last: ADAPT 0 | −5.1 / −24.1, −0.6 / −4.0 dB |
| The same, ADAPT 0.5 | −4.1 / −14.8, −2.4 / −3.9 dB |
| The same at 4 s (16.4 kHz), ADAPT 0 / 0.5 | highest −17.1 / −4.5, −17.1 / −5.4 dB; exact zeros by the last |
| Silence, Noise 0, every ADAPT | exact zeros within 5 s |
| Noise 50 % | −83.9 dBFS RMS |
| CPU, Single / Pattern 16 steps added | 2.21 % (budget 3 %) / +1.38 % |
| CPU at the 2 MHz cap (100 ms, 256k and 512k) | 3.76 % (Delta's bound 4 %) / +1.63 % |

Every trail decays over the 12 corners × 4 modes at 100 %. The glide and Hold seams are against
the machine's own steady crest: the grain dominates an absolute 3rd-difference crest. CPU best
of three, load average 2.2–3.0 (other sessions on the machine); before the series, the tables
and the interleaved lines: 2.66 % / +1.39 %, at the cap 4.25 % / +1.68 %.

## References

- N. S. Jayant, *Adaptive Delta Modulation with a One-Bit Memory*, Bell Syst. Tech. J. 49(3),
  321–342, March 1970 (bibliographic data checked; the P 1.5, Q 0.66 multipliers from memory).
- Motorola MC3417/MC3418 data sheet (checked): MC3417 3-bit, MC3418 4-bit algorithm; the idle
  one-zero alternation and leaky integrators; coincidence charging the syllabic filter; syllabic
  time constants 6–50 ms in voice codecs; the 4-bit algorithm for 32 kHz and up.
- CML CMX639 (MC3418-compatible CVSD) FAQ (checked): syllabic 5 ms, principal integrator 1 ms.
- From memory, not re-checked: J. A. Greefkes, K. Riemens, *Code Modulation with Digitally
  Controlled Companding for Speech Transmission*, Philips Tech. Rev. 31, 1970 (CVSD); N. S.
  Jayant, P. Noll, *Digital Coding of Waveforms*, Prentice-Hall 1984, ch. 8 (9 dB per octave,
  the slope-overload onset); R. Steele, *Delta Modulation Systems*, Pentech 1975; the HC-55516
  data sheet (an all-digital syllabic filter).
- The Effectron reviews (Electronics & Music Maker 1983; Home & Studio Recording 1984) and
  catalogue (PLAN.md, Delta, for the links).
- M. Holters, J. D. Parker, DAFx-18 (the clocked domain).

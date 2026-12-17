# Mulberry: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Kept local beside PLAN.md (.gitignore). Read it when PLAN.md or a
NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Measured status

`MulberryMeasure` (tools/measure) prints every gate per machine; the gates also run as tests
(`tests/support/GateCases.h`, instantiated by each machine's tests). Details per machine in its
`NOTES.md`.

### Clean (M1, 2026-11-11)

| Gate | Result |
|---|---|
| First echo vs Time, 44.1–192 kHz | ≤ 0.008 samples (gate 0.1) |
| Per-pass loss, any fraction, 48 kHz | 0.003 dB to 10 kHz, 0.14 dB at 16 kHz (gate 0.1 / 0.5) |
| Per-repeat loss vs prediction | 0.000 dB |
| Drive compensation, −12 … +24 dB | 0.005 dB spread |
| Flutter, Wobble 0 / nominal | 0.000 % / 0.047 % |
| Glide crest, 300 → 450 ms | −74 … −79 dB over Glide 0 … 1 |
| Aliasing, 7 kHz −1 dBFS, 44.1 kHz | −130 dBc at Drive 0, −106 dBc at Drive max (was −27: the limiting now runs at 8x, Deviations 9) |
| Stability ≤ 100 %, 12 corners × 4 modes | every trail decays |
| 120 %, Drive max, square 60 s | +1.7 dBFS peak, finite |
| Runaway | at the ceiling in 2.5 s, peak steady; −69 dB 20 s after pulling back to 90 % |
| Hold 60 s | 0.000 dB drift, seam −88 dB |
| Silence | exact zeros once the trail ends |
| Sample-rate invariance | 0.000 dB |
| CPU (48 kHz stereo) | 1.64 % Single; Pattern 16 steps adds 1.35 % (budget 1.5 %) |

pluginval (strictness 10) passes with the generic editor.

### Drive stage (2026-12-07, issue #25, `MulberryMeasure --quick`, `MulberryFit report`, 48 kHz stereo)

Loudness of the first echo against Drive 0 (gate ±1 dB to Drive 5, ±3.5 dB at 10, Rack ±4 dB,
Deviations 38), pink noise / the −6 dBFS hit, at each machine's gate settings (the refitted
circuits, Deviations 35):

| Machine (circuit) | Drive 2.5 | 5 | 7.5 | 10 | Drive 0 → 10 jump | Aliasing Drive 5 / 10 |
|---|---|---|---|---|---|---|
| Clean (Desk) | +0.05 / −0.04 | +0.21 / −0.15 | −0.13 / +0.21 | −1.32 / +1.40 dB | −76.2 dB | −82.1 / −62.2 dBc |
| Rack (Desk) | +0.07 / +0.02 | +0.10 / −0.27 | −0.80 / −0.54 | −3.50 / −2.05 | −38.4 (device) | device |
| Bucket (Class A) | +0.13 / −0.00 | +0.49 / −0.35 | −0.28 / −0.78 | −2.57 / −1.76 | −58.3 (compander) | device |
| Oil Can (Valve) | +0.06 / +0.05 | +0.17 / −0.05 | +0.71 / −0.88 | +0.35 / −2.03 | −76.4 | −90.9 / −73.6 |
| Loop (Class A) | +0.13 / +0.01 | +0.60 / −0.43 | +0.42 / −0.78 | −1.57 / −1.62 | −76.4 | −80.9 / −73.2 |
| Reel (Desk) | +0.07 / −0.01 | +0.23 / −0.18 | −0.33 / −0.29 | −2.56 / −0.87 | −76.2 | **−74.6** / −64.2 |
| Drum (Valve) | +0.08 / +0.06 | +0.19 / +0.01 | +0.69 / −0.60 | +0.12 / −1.70 | −76.5 | −82.3 / −77.7 |

- Drive 0 is a pure 39-sample delay, bit for bit; the circuit lines up with it (residual
  −66 dB against one delayed copy at 5 kHz, Drive 0.5); the stage matches the fitted model at
  192 kHz within 0.01 dB in H1–H3 (`MulberryTests_drive`).
- The loop does not depend on Drive: per-repeat step at Drive 10 against 0 within 0.02 dB on
  every machine. A circuit change crossfades at −75 dB crest.
- Every echo time gate holds (Time 1 ms at 44.1 kHz excepted, Deviations 29); per-repeat loss
  unchanged.
- CPU of the stage: 1.0–1.3 % added at Drive 5, three measurements running at once (Deviations 34).
- Fits against Umber's circuits: Deviations 35.
- 120 % square stress: +14.0 dBFS on Clean (Deviations 30).

### Drive circuits (2026-12-07, issue #40, `MulberryMeasure` full run, 48 kHz stereo)

Every machine on every circuit, at the machine's gate settings (the machine's own circuit first,
its rows as above). Loudness of the first echo against Drive 0, pink noise / the −6 dBFS hit
(gate ±1 dB to Drive 5, ±3.5 dB at 10; Rack ±4 dB, Deviations 38; Bucket on Desk ±4.5 dB,
Deviations 39); aliasing of 7 kHz at −1 dBFS, 44.1 kHz (gate −80 dBc at Drive 5; Deviations 31,
40). In bold: past the general gate.

| Machine | Circuit | Drive 2.5 | 5 | 7.5 | 10 | Aliasing Drive 5 / 10 (dBc) |
|---|---|---|---|---|---|---|
| Clean | Desk (own) | +0.05 / −0.04 | +0.21 / −0.15 | −0.13 / +0.21 | −1.32 / +1.40 | −82.1 / −62.2 |
| | Class A | +0.08 / −0.08 | +0.59 / −0.56 | +0.68 / −0.61 | −0.44 / +0.51 | −83.5 / −60.7 |
| | Valve | +0.02 / −0.02 | +0.12 / −0.12 | +0.72 / −0.68 | +0.59 / −0.61 | **−77.1** / −71.5 |
| Rack | Desk (own) | +0.07 / +0.02 | +0.10 / −0.27 | −0.80 / −0.54 | −3.50 / −2.05 | device |
| | Class A | +0.11 / −0.01 | +0.55 / −0.54 | +0.18 / −1.03 | −1.87 / −1.93 | device |
| | Valve | +0.05 / +0.06 | +0.15 / −0.03 | +0.56 / −0.70 | −0.09 / −1.47 | device |
| Bucket | Class A (own) | +0.13 / −0.00 | +0.49 / −0.35 | −0.28 / −0.78 | −2.57 / −1.76 | device |
| | Valve | +0.07 / +0.10 | +0.16 / +0.10 | +0.40 / −0.34 | −0.60 / −0.55 | device |
| | Desk | +0.09 / +0.04 | −0.02 / −0.29 | −1.31 / −0.58 | **−4.22** / −2.13 | device |
| Oil Can | Valve (own) | +0.06 / +0.05 | +0.17 / −0.05 | +0.71 / −0.88 | +0.35 / −2.03 | −90.9 / −73.6 |
| | Desk | +0.08 / +0.01 | +0.23 / −0.25 | −0.29 / −0.53 | −2.54 / −2.04 | −91.2 / −65.1 |
| | Class A | +0.11 / −0.02 | +0.59 / −0.67 | +0.59 / −1.17 | −1.12 / −2.03 | −91.7 / −62.8 |
| Loop | Class A (own) | +0.13 / +0.01 | +0.60 / −0.43 | +0.42 / −0.78 | −1.57 / −1.62 | −80.9 / −73.2 |
| | Valve | +0.07 / +0.06 | +0.18 / +0.02 | +0.70 / −0.59 | +0.13 / −1.70 | −86.2 / −76.9 |
| | Desk | +0.11 / +0.06 | +0.22 / +0.00 | −0.53 / −0.15 | −3.19 / −1.65 | −91.8 / −68.9 |
| Reel | Desk (own) | +0.07 / −0.01 | +0.23 / −0.18 | −0.33 / −0.29 | −2.56 / −0.87 | **−74.6** / −64.2 |
| | Class A | +0.11 / −0.05 | +0.61 / −0.60 | +0.57 / −0.98 | −1.14 / −1.19 | **−76.7** / −61.8 |
| | Valve | +0.04 / +0.01 | +0.15 / −0.09 | +0.72 / −0.81 | +0.36 / −1.61 | −80.6 / −73.6 |
| Drum | Valve (own) | +0.08 / +0.06 | +0.19 / +0.01 | +0.69 / −0.60 | +0.12 / −1.70 | −82.3 / −77.7 |
| | Desk | +0.11 / +0.05 | +0.22 / −0.02 | −0.53 / −0.18 | −3.16 / −1.66 | −81.2 / −68.5 |
| | Class A | +0.13 / +0.00 | +0.60 / −0.46 | +0.41 / −0.80 | −1.55 / −1.63 | −81.6 / −67.8 |

Circuit changed by automation mid-echo (own → a → b → own → b → a → own, a second apart: all six
ordered pairs of circuits; `circuitSwitch`), third-difference crest against its reference (the
steady renders on each circuit and the make-up steps as gain crossfades, gate: no worse than −60
dB or reference + 3 dB), and at a playing level as a report:

| Machine | Drive 5, −60 dBFS | Drive 10, −60 dBFS | Drive 10, −18 dBFS: change / steady (report) |
|---|---|---|---|
| Clean | −70.2 (−77.5) dB | −69.5 (−76.9) dB | −14.7 / −14.9 dB |
| Rack | −37.5 (−37.5) | −38.9 (−39.0) | −16.9 / −16.0 |
| Bucket | −59.2 (−59.2) | −58.6 (−58.6) | −37.4 / −36.5 |
| Oil Can | −77.0 (−77.2) | −76.3 (−76.5) | −22.4 / −21.4 |
| Loop | −77.3 (−77.3) | −76.7 (−76.8) | −22.7 / −21.8 |
| Reel | −74.7 (−77.4) | −74.7 (−76.9) | −16.1 / −16.1 |
| Drum | −76.7 (−77.2) | −76.1 (−76.6) | −22.7 / −21.7 |

- Rack and Bucket pass on their reference, as in the Drive jump gate: at −60 dBFS their steady
  renders and gain steps already measure −38 and −59 dB, and the change measures the same.
- At −18 dBFS the circuits saturate and the harmonics set the crest; a change measures at most
  0.2 dB over the steady renders (Clean, Reel), so it adds nothing audible.

The M3 rows below for Drive compensation, Drive max and the square stress were measured with
Drive in the loop; they no longer apply.

### Every machine (M3, gates closed 2026-11-11, `MulberryMeasure`, 48 kHz stereo)

Gate parameters: Clean A/B 50 %, Rack 16 bits / Rate 50 %, Bucket 8192 stages / Compander 0,
Oil Can one pickup / Oil 50 %, Loop one head / new tape, Reel 15 ips / nominal bias. CPU at
each machine's defaults (A/B 50 %).

| Gate | Clean | Rack | Bucket | Oil Can | Loop | Reel |
|---|---|---|---|---|---|---|
| Echo time error (worst, 44.1–192 kHz) | 0.008 smp | 0.037 % | 0.027 % | 0.045 % | 0.059 % | 0.048 % |
| Per-repeat loss vs prediction | 0.000 dB | 0.043 dB | 0.003 dB | 0.001 dB | 0.002 dB | 0.001 dB |
| Per-repeat loss across rates | 0.000 dB | 0.017 dB | 0.000 dB | 0.002 dB | 0.084 dB | 0.040 dB |
| Drive compensation spread | 0.006 dB | 0.012 dB | 0.021 dB | 0.018 dB | 0.113 dB | 0.062 dB |
| AES6 flutter, nominal Wobble | 0.047 % | 0.019 % | 0.062 % | 1.00 % | 0.250 % (target 0.25) | 0.050 % (target 0.05) |
| 300 → 450 ms glide crest (steady crest) | −77.7 (−78.7) dB | −41.0 (−41.0) dB | −52.2 (−52.2) dB | −72.9 (−78.3) dB | −65.0 (−77.2) dB | −73.8 (−78.2) dB |
| THD 1 kHz at −12 / 0 dBFS | 0.06 / 0.90 % | 0.11 / 1.7 % | 0.59 / 3.0 % | 0.88 / 4.0 % | 0.84 / 5.6 % | 0.40 / 3.3 % |
| Aliasing 7 kHz −1 dBFS, Drive 0 / max (gate −80 dBc) | −130 / −106 | device | device | −130 / −92 | −94 / −100 | −91 / −98 |
| 120 %, Drive max, square 60 s, peak | +1.7 dBFS | +0.5 | +0.9 | +0.4 | +0.6 | +0.7 |
| Runaway level at 10 s / peak change 6–8 → 8–10 s | −14.7 dBFS / 0.49 dB | −16.1 / 0.03 | −22.6 / 1.01 | −27.7 / 1.17 | −24.0 / 1.45 | −14.0 / 0.28 |
| 20 s after pulling back to 90 % | −69 dB | −71 dB | −92 dB | −111 dB | −100 dB | −84 dB |
| Hold 60 s: drift / seam | 0.000 dB / −88 dB | 0.14 / −44 (grain) | 0.000 / −47 (images) | 0.000 / −87 | 0.000 / −82 | 0.000 / −86 |
| CPU Single (budget) | 1.64 % (2) | 0.91 % (3) | 1.41 % (4) | 2.14 % (4) | 4.06 % (5) | 3.72 % (6) |
| CPU Pattern 16 steps added (budget +1.5) | +1.35 % | +0.53 % | +0.09 % | +1.25 % | +1.31 % | +1.33 % |

Before the gates were closed (same tool, same settings): aliasing Drive 0 / max −113 / −27
(Clean), −130 / −29 (Oil Can), −71 / −17 (Loop), −65 / −22 (Reel); Pattern added +1.66 / +2.64 /
+3.70 / +2.89 %; Loop's runaway peak change 1.75 dB (test relaxed to 2 dB); CPU Single Clean
0.67, Oil Can 2.58, Loop 4.87, Reel 3.54 %.

"device": Bucket and Rack alias as the circuits do; Bucket's clocked domain matches a 64x brute
force within 0.05 dB and an independent Python Holters–Parker implementation to −273 dB (Rack
uses the same domain). Stability (every trail decays at ≤ 100 % over every corner × mode),
silence (exact zeros) and the sample-rate gates pass on every machine; the Doppler check
(2.1e-6 vs the analytic f₀ v(t)/v(t′), gate 1e-5) passes.

**Every gate passes**, except the tape loss fits against the closed forms (0.55 dB, 1.03 dB in
the blend zone; gate 0.3 dB; Deviations 11). Outside the gates' settings, Reel at 7.5 ips fully
under-biased aliases at −75 dBc at Drive 0 (Deviations 18).

### Drum (M5, 2026-11-14, `MulberryMeasure drum`, 48 kHz stereo)

Gate parameters: head 4 alone, Swell 0. Details in `machines/drum/NOTES.md`.

| Gate | Drum |
|---|---|
| Echo time error (worst, 44.1–192 kHz) | 0.056 % |
| Per-repeat loss vs prediction / across rates | 0.001 dB / 0.063 dB |
| Drive compensation spread | 0.089 dB |
| AES6 flutter, nominal Wobble | 0.149 % (target 0.15) |
| 300 → 450 ms glide crest (steady crest) | −68.2 (−77.0) dB |
| THD 1 kHz at −12 / 0 dBFS | 0.99 / 6.4 % |
| Aliasing 7 kHz −1 dBFS, Drive 0 / max | −101 / −90 dBc |
| 120 %, Drive max, square 60 s, peak | +0.6 dBFS |
| Runaway level at 10 s / peak change 6–8 → 8–10 s | −24.1 dBFS / 0.76 dB |
| 20 s after pulling back to 90 % | −99 dB |
| Hold 60 s: drift / seam | 0.000 dB / −68 dB |
| CPU Single (budget) / Pattern 16 steps added | 4.16 % (5) / +1.19 % |

Every gate passes. The six machines' golden files are unchanged by the Drum and the
generalised tap plan (bit-identical files).

### Delta (2026-12-09, issue #34, `MulberryMeasure delta`, `MulberryTests_delta -s`, 48 kHz stereo)

Gate parameters: the defaults, 256k bits, ADAPT 0.5 (Hold too). Details in
`machines/delta/NOTES.md`.

| Gate | Delta |
|---|---|
| Echo time error (worst, 44.1–192 kHz; burst, Deviations 45) | 0.001 % |
| Per-repeat loss vs prediction / across rates | 0.015 dB / 0.026 dB |
| Drive loudness, worst over 0–10 (pink / hit): Desk (own), Class A, Valve | 3.03 / 2.08, 1.41 / 1.97, 0.66 / 1.68 dB |
| AES6 flutter, Wobble 0 / nominal | 0.00025 % (grain, Deviations 44) / 0.060 % (report only; proposed 0.06) |
| 300 → 450 ms glide crest (steady crest) | −26.5 (−26.3) dB |
| The same at Feedback 50 % (Bucket's, report: −49.8 (−51.4) dB) | −22.9 (−25.8) dB |
| 512k, 50 → 80 ms at the clock cap (steady crest) | −40.2 (−40.2) dB |
| Memory change at 300 / 1000 ms, 64k ↔ 512k and 256k ↔ 512k | within 0.35 dB of the steady crest |
| THD 1 kHz at −24 / −12 / −6 / 0 dBFS | 0.025 / 0.12 / 0.46 / 1.8 % |
| Aliasing 7 kHz −1 dBFS, 44.1 kHz | device (−58.4 dBc; 64x brute force identical) |
| 120 %, Drive 10, square 60 s, peak | +9.5 dBFS |
| Runaway level at 10 s / peak change 6–8 → 8–10 s | −21.7 dBFS / 0.08 dB |
| 10 s after pulling back to 90 % | −80.7 dB |
| Hold 60 s: drift / seam | 0.000 dB / −35.0 dB (grain; −33.0 steady) |
| 100 %, 64k at 1 s and 4 s, ADAPT 0 and 0.5, 0.5 and 0.02 bursts: highest window over the first | ≤ −0.6 dB (64k, 1 s, ADAPT 0, 0.02) |
| Python reference (ctest with NumPy) / 64x brute force | −151.5 dB / −146.6 to −148.2 dB error energy |
| CPU Single (budget) / Pattern 16 steps added | 2.21 % (3) / +1.38 % |
| CPU at the 2 MHz cap (100 ms; 256k and 512k; bound 4 %) | 3.76 % / +1.63 % |

Every gate passes as written except the two Deviations (44, 45). Stability: every trail decays
over 12 corners × 4 modes at ≤ 100 %; silence gives exact zeros at Noise 0 at every ADAPT;
Clear restarts bit-identically to a fresh machine. CPU best of three at load average 2.2–3.0.
At exactly 100 % a trail at low clocks settles at a grain floor and holds (40–65 kHz: about
−60 dBFS at ADAPT 0, up to −34 dBFS at ADAPT 1 from a loud trail; `machines/delta/NOTES.md`).
The seven other machines' golden files are bit-identical after Delta and the moves into
`src/dsp/common/` (`ClockedLoop.h`, `OpAmpFrontEnd.h`) and the larger slot memory.

### Clean Reverse (2026-12-06, issue #10, `MulberryTests_clean "[reverse]"`, 48 kHz stereo)

Details in `machines/clean/NOTES.md`. The forward gates (`MulberryMeasure clean`) run at B 0.

| Gate | Result |
|---|---|
| B 0 vs the forward Clean (17 renders) | bit-identical |
| Every repeat reversed, energy step vs Feedback² (5 repeats, 375 / 1000 ms, 44.1 / 48 / 96 kHz; gate 0.1 dB) | ≤ 0.026 dB |
| Loop gain at 100 %, B 1 vs B 0 (gate 0.01 dB/s) | −0.0561 vs −0.0564 dB/s at 500 ms, equal at 1000 ms |
| 3rd-difference crest, steady B 1 / B 0.5 / Time change at B 1 / B 0 → 1 → 0 (gate −60 dB) | −75.8 / −75.7 / −75.8 / −73.6 dB (forward −78.7) |
| 1 ms Time at B 1, Single and Pattern 16 (gate −30 dB) | −38.4 dB |
| Window ends vs the host grid, steady / after a jump / one seam after a jump / free running (gate 1 sample) | 0.0001 / 0.0001 / 0.0001 / 0 samples |
| Host loop of whole windows vs no jump (gate 1e-6) / a 0.37-beat jump | identical / seams, −75.8 dB crest |
| Tempo 120 → 100 BPM, SYNC: window ends vs the beat / crest | 0.01 samples / −75.7 dB |
| Tempo 60 → 30 BPM under a 4-beat window (past the memory): reversed attack vs due (gate 3 ms) / crest | 0.6 ms / −74.7 dB |
| Seam level swing on steady tones, 10 ms RMS (gate +3.2 / −9 dB) | +2.7 / −7.5 dB |
| Unusable host grid (NaN ppq, infinite or 0 BPM; processor: mono chunks, broken position, 1000 BPM) | finite, free running; mono chunks on the beat |
| B 0.4 % / 99.6 % vs Off / Reverse | bit-equal |
| Hold 60 s at B 1: drift / seam | 0.000 dB / −86 dB |
| CPU Single (budget 2 %): B 0 / B 1 / B 0.5 | 1.51 / 1.53 / 1.63 % |
| CPU Pattern 16 steps added (budget +1.5, part way +2): B 0 / B 1 / B 0.5 | +1.00 / +1.03 / +1.48 % |

### Clear (2026-12-09, issue #32, `MulberryTests "[clear]"`, 48 kHz stereo)

Every machine at its starting A and B (`MachineInfo`), wet only. Runaway: 120 % from a 0.5 click,
Time 250 ms, Clear at 10 s. Tone: 330 Hz at 0.25 held, Feedback 50 %, Time 300 ms, Clear at 2 s;
3rd-difference crest from 1 s to the end, against the same render without Clear (gate: −60 dB or
the steady crest + 3 dB).

| Machine | Runaway: wet 50 ms after Clear | Tone: crest through Clear (steady) |
|---|---|---|
| Clean | < −120 dBFS | −76.7 (−77.7) dB |
| Rack | < −120 dBFS | −40.1 (−41.1) dB |
| Bucket | < −120 dBFS | −59.1 (−60.0) dB |
| Oil Can | < −120 dBFS | −76.0 (−76.7) dB |
| Loop | < −120 dBFS | −70.5 (−71.4) dB |
| Reel | < −120 dBFS | −73.6 (−74.4) dB |
| Drum | < −120 dBFS | −70.0 (−70.8) dB |

- The fade adds under 1 dB to every machine's steady crest. Bucket's compander part way
  (A/B 50 %) answers the level change itself, at −25 dB against −40 dB steady, as it answers a
  Drive jump (Deviations 32); the gate runs at its starting point, compander off.
- Through the runaway itself the crest stays within 0.2 dB of the runaway's own (its saturated
  wave sets it). Until the input that followed Clear returns one Time later the output is the dry
  signal exactly. Held and ringing out alike are below −120 dBFS within 50 ms, and no slot is busy
  after it. No allocation on the audio thread.

### F1 grows the Tip into its manual section (2026-12-16, issue #75)

Built, awaiting the maintainer's look at the cards and the host check (REAPER, Ardour). Every tip names its
`ManualMap.tsv` entry (46 IDs: the parameters, Ⓜ by mode, TAP, the echo map, the meters, ADVANCED, the kit header's
keys) and ends in its Manual line; F1 or the right-click entry grows it into the 340 px card in Mulberry's Tip
palette, beside the control in both views (Settled 6). The loop's, the colour's and the deck's controls show their
*Controls* rows, the mode rows the Mode table with their row marked. `MulberryUiSnapshot --selftest`: the kit's
`checkTipManual` on the panel, the panel with the deck open and the studio, at 75 and 100 % (38, 53 and 58 cards,
none over its control, the lowest 136 px); 0 failures. Scenes 40–45; `manual-05` is 15 px shorter with JetBrains
Mono, the kit's bundled code face, in place of the system's.

### UI and presets (M4)

`MulberryUiSnapshot --selftest` passes (0 failures), including the shared editor checks; 33
snapshots in `docs/screenshots/` (Delta's two added 2026-12-09). 52 factory presets: each loads exactly and renders a −18 dBFS
programme finite, within +6 dB of the input peak (+12 dB for the runaway presets)
(`tests/PresetTests.cpp`). pluginval (strictness 10) passes with the Mulberry editor.

### M5 (partial)

Done: the Drum (the seventh machine, with five presets), the manual, the plugin README, the root
README entry, `tools/package.sh mulberry` (`dist/Mulberry-0.1.0-linux-x86_64.tar.gz`), Mulberry in
the CI matrix (Linux, Windows, macOS). Not done: the listening pass, a Windows/macOS build (never
run), the first release.

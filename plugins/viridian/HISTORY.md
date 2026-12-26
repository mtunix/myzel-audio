# Viridian: History

The full status entries PLAN.md summarises in one line each: what each step built, measured and
decided, in the order it happened. Kept local beside PLAN.md (.gitignore). Read it when PLAN.md or
a NOTES.md points here, or for a past measurement; PLAN.md holds the decisions and where things stand.

## Milestones

**M0 status (2026-11-12): done.** Literature notes for all five models (`src/dsp/models/*/NOTES.md`);
Umber's and Mulberry's amp stages in `common/dsp/` with every golden render byte-identical (see
*Shared DSP building blocks*); `plugins/viridian` via `myzel_add_plugin()` with `GENERIC_EDITOR`
(no kit UI until the panel exists), in the root CMake, the CI matrices and `CLAUDE.md`. The
frozen parameter set and the slot mapping (`src/dsp/ModelInfo`, `src/dsp/EqParams`), a scaffold
chain (`src/dsp/chain/EqChain`: Output glide, Bypass crossfade, latency 0 through the chain's
report) and the generic editor. Measured: `ViridianTests` 38 test cases, 654 278 assertions, all
pass: parameters and host read-outs (every read-out parses back, text that does not parse moves
no knob), state round-trip at minimum, maximum and random positions, sessions from other
versions and damaged sessions, the slot mapping per model (`ModelInfoTests`), and the scaffold
chain's bit-exact pass-through at block sizes 1 … 4096 and variable, mono and stereo,
44.1 … 192 kHz (it ignores the slots: evidence for the chain, not the mapping; tagged
`[scaffold]`, replaced in M1 by the flat-is-flat gate). pluginval at strictness 10 passes; the
full gate passes 504/504 (Cerulean 227, Mulberry 123, Umber 116, Viridian 38).
**M1 status (2026-11-13; M1c review rounds 1 and 2, 2026-11-14): every gate met but the CPU at
its worst.** Red (*Open* 17): with the controls at rest the Console costs up to 3.35 % with a 1 kHz
sine just under the rails at Drive 0 and up to 4.10 % with a 15 kHz one, against Settled 22's 3 %
budget, and up to 11.25 % driven into the rails boosted, against the orchestrator's provisional
10 % ceiling (4.34 / 5.05 / 11.92 % before review round 2 sampled the knee where it is nearly
linear). Every automation gate is met on its seed sets and on two held-out ones; two other
held-out sets have every-knob jumps over -60 dB against the whole render's level, -57.1 dB at worst
(44.1 kHz; -59.3 dB at 48 kHz), the LMF boosted gliding past the tone, pending the user's answer
to *Provisional* 9 (*Open* 13 resolved in review round 2, *Open* 14 and *Open* 12 in M1c; phase
reported, not gated: Settled 13; *Open* 15 in M1c's close-out). Open after M1: the CPU at its worst
(*Open* 17) and the first build with MSVC and Apple Clang (*Open* 16).

- **Chain** (`src/dsp/chain/EqChain`, `Stage.h`): Drive → each model's stages in order (an
  oversampled run of them inside one 2x pair: the input amp, then the network at the host rate,
  then the make-up amp and transformer) → the inverse of Drive times the stages' small-signal
  gain (by the Drive that went in the model's own delay earlier; Drive glides in two one-pole
  stages of 10 ms in dB, so the level holds and the gain path has no corner) → model crossfade
  (20 ms, amplitude-complementary along a raised cosine, Settled 17; the incoming model first
  runs unheard beside the active one until it is ready and has run 20 ms of input, following the
  Model knob until the fade, *Deviations* 8) → DC block (1 Hz) → Output (the same two-stage glide in dB as Drive) →
  Bypass (dry delayed by the latency). Each oversampled run sits inside a 2x pair, with a
  band-limit in front of the first pair and behind each (*Deviations* 10). Every model exists
  from `prepare()`; a model's path is padded to the slowest model's delay, so the latency (30
  samples: two 2x pairs of 3.32, three band-limits of 0.43 and the Console's two amps' 8x paths
  of 11, 29.92 rounded, *Deviations* 9 and 10; 29 before M1c) is the same for all and reported
  through the generic path. Stages take a `StageContext` with an empty
  key and gain-reduction slot (*Open for a channel strip*); a model is an `EqModel` with its list
  of stages.
- **Console** end to end (console `NOTES.md`, *Implementation*, *Measured*): ten generated
  networks for the two cards, the run-time join for the later card's front, the control laws
  (`ConsoleLaws.h` from the netlists), two NE5534 stages on `OpAmpClip` (*M1 close-out: the
  amps*), switch crossfades (10 ms,
  the incoming networks built first in bounded steps, one per 32 samples, then run unheard for
  10 ms, *Deviations* 8), M/S, Tolerance (a seeded
  pot spread, ±20 % at 100 %), Noise (seeded hiss and 50 Hz hum, -90/-100 dBu at 100 %).
  ModelInfo's Console mapping is the circuit's (*Slot mapping*). Pots glide in two one-pole
  stages of 20 ms in the log ratio of their segments (tools/netlist/README.md, *Network*): a jump
  is within 1 % of its way at 0.13 s.
- **Placeholders:** Passive, Inductor, Proportional and Mastering (*Deviations* 6).
- **`tools/measure`:** `ViridianMeasure` renders through the real chain and prints every gate
  below (`tests/support/ChainGates.h`, shared with the tests); `compare.py` runs ngspice AC on
  the card netlists for the pots each setting ran and compares (650 settings over both cards,
  44.1 … 192 kHz). ctest gates its magnitude and prints the phase per rate (Settled 13).
  `ViridianTests` `[gates]` and `[golden]` hold the gates as tests; golden files for Console on
  both cards (`tests/golden/`). Generated headers carry
  the hash of their netlist and every file it includes or names with `*@ depends`, and
  `ConsoleLaws.h` the hash of the sources it names; ctest checks every stamp
  (`tools/netlist/sources.py`), and every Console header was regenerated and found identical to
  the checked-in one apart from the stamp.
- **Gates, measured** (console `NOTES.md`, *Measured*; worst cases over the grids measured, not
  bounds; 2026-11-13; the automation, CPU, callback and aliasing figures here are superseded by
  the review rounds below): curves against ngspice through the chain within 0.0031 dB to 20 kHz
  at 44.1 kHz, 0.0005 at 48 and 96, 0.0012 at 192 (0.1 dB; review round 2); display = audio within
  0.0012 dB (0.05);
  flat at Init equal to the netlists' own flat within 0.0001 dB (Settled 12; the circuit departs
  0.107 dB early, 0.024 dB later; up to 0.59 dB over the grid's flat settings, 0.67 dB in a
  larger random run); Drive compensation within 1e-5 dB (±0.1 dB); automation (-60 dB): every
  knob swept -72.4 / -70.2 dB, every knob jumped in one block between both ends of its travel
  and its middle -73.1 dB at worst (later card, 48 kHz), knobs moved together -61.0 dB at worst
  (later card, HMF frequency and gain jumped, 44.1 kHz: -62.2 dB with M1's amps; M1's amps with
  the new 22-sample delay give -60.4 dB, so the crest moved with where the click falls on the
  tone, not with the amps), Drive jumping -12 ↔ +24 dB -76.3 dB, Output jumping -24 ↔ +24 dB
  -68.8 dB, shape keys, filter Off, EQ In and Stereo -75.8 dB, Alt -76.5 dB both ways, model
  changes -76.1 dB; Tolerance 0 gives L = R bit for bit; Noise 0 gives exact silence; nothing
  allocates while every parameter is automated (`AllocationTests.cpp`); CPU at rest at 48 kHz
  stereo, medians of seven runs, 0.67 % (early) and 0.75 % (later), with Noise and Tolerance at
  100 % 0.74 % and 0.84 % (1 %, Settled 14; the `[.perf]` test and `ViridianMeasure` fail over it;
  moving: 5.4 / 8.3 %; while a model change to a placeholder and back runs both models 0.92 ...
  1.58 %, against the two budgets' sum of 2 ... 4 %; with the amps' 8x clip running, Drive +6 /
  +24 dB: 2.6 ... 4.3 %, reported, *Provisional* 3); the longest callback around any switch or
  model change 0.108 ms of the 0.33 ms period at 96 kHz in blocks of 32 and 0.194 ms of 1.33 ms at
  48 kHz in blocks of 64, at Drive +24 dB 0.139 and 0.251 ms (Settled 19, gate three quarters);
  aliasing, 7 kHz at -1 dBFS, 44.1 kHz, -84.6 dBc at worst over Drive -12 ... +24 dB in 3 dB steps
  (at +24; -91.4 dBc at worst below it; -80, Settled 16); THD against level at 50 Hz, 1 kHz and
  10 kHz reported (-81.4 dB at -1 dBFS, Drive 0; Settled 18); phase reported (Settled 13): the
  bands' own phase with every band below fs/8 up to 57.1° (44.1 kHz), 53.1° (48), 30.1° (96) and
  15.5° (192) to 10 kHz on the 650-setting grid.
- **Fixed while measuring:** the later card's high-pass joined to its bands swelled at sub-audio
  frequencies (up to +108 dB over its curve at 20 Hz at 192 kHz): the root cascade now fills its
  stages' zeros in order of size (tools/netlist/README.md, *Interacting blocks*). Alt from the
  later card to the early clicked at -56.7 dB: the fading card took the other card's pots, now it
  keeps its own. Two gain tables ended 1e-16 short of the wiper's end, which ngspice solves 0.4 dB
  wrong; `laws.py` pins the ends.
- **Fixed after review (round 1):** a fresh root-cascade design sorted with `std::stable_sort`,
  which allocates: every switch or model change allocated on the audio thread (1340 allocations
  in 2 s of random automation at 44.1 kHz); now an insertion sort, and a test counts the
  allocations of `process()` under every parameter's automation (0). A knob jumped in one block
  clicked or thumped (the high-pass +11 dB early, +32 dB later; the later card's bands -33 dB):
  the pots glided 3 ms in their own units; now the glide above. A switch change designed every
  network of both channels in one callback (2.4 ms at 48 kHz in the review, 1.8 times a
  64-sample period): now only the networks in use, channel 0's alone without Tolerance, one
  network per 64 samples before the crossfade; a model change warmed the incoming model on 20 ms of past input in one
  callback, now it runs beside the active one (*Deviations* 8). Drive's compensation ran a model
  latency early and its glide had corners (Drive jumps -49 dB): both fixed above. The hum's two
  `sin()` per sample made the CPU budget fail with Noise on (1.05 ... 1.10 %): a rotating phasor
  now, both channels' generators in one loop. The Settled 15 quotations in the console notes and
  netlists are paraphrased. FTZ is what keeps the amps and oversamplers (`common/dsp`) free of
  denormals after silence: the processor and the tools set it, and the networks flush their own
  states; without it a 1 s burst then silence costs 15 % (console `NOTES.md`, *Measured*).
- **Fixed after review (round 2):** a knob jumped from one end of its travel to the other
  clicked: the early high-pass end to end at -56.9 dB, the later HF frequency from its top at
  -58.2 dB (48 kHz); the gate had jumped only between 5 % and 95 %. Cause: the generated
  polynomials scale a block against the network's gain (the early high-pass block grows 14 % per
  control block against its gain; the joined later front scales by its largest coefficient,
  whose index changes), and the gain's ramp and the block's do not cancel inside a block. The
  networks now design each block normalised, its scale in the gain (tools/netlist/README.md,
  *Network*); the jump gate covers the travel's ends. A model change taken back before its fade
  still faded the abandoned model in and out (about 80 ms): it now follows the Model knob until
  the fade (*Deviations* 8). A model change counted its warm-up per host block (the fade started
  up to a block late, 93 ms in blocks of 4096): its steps now fall on the chain's own sample
  count, and the output is the same at every block size, model changes included. The first
  callback designed every model: now the active one only. Output's glide had corners (*Open*
  11). The CPU during a model change is measured (*Performance budget*). Two derived headers
  escaped the stamp check: the later card's coupling networks copy parts of `later_front.cir`
  (now `*@ depends`) and `ConsoleLaws.h` had its own stamp (now a `// Sources` line that
  `sources.py` checks).
- **M1 close-out (2026-11-12): click-free automation and real time.**
  - *Knobs moved together.* Every band's frequency and gain together, the mids' with Q, every knob
    (each group also with the gains against the rest), swept and jumped between their travel
    points, and every knob jumped between 30 seeded random pairs of settings, both cards, 44.1 ...
    192 kHz: -62.1 dB at worst (gate -60; the early card's every-knob jump measured -50.3 dB and
    the random jumps -56.6 dB before). Three causes, no glide slowed: the cascades' root tracking
    compared angles across the negative real axis unwrapped and re-grouped stages when a pair
    turned real while two real roots met; the network's gain ramped linearly while the cascades
    follow a spline a block behind, so a cascade's scale moved ahead of its roots (now every
    block's coefficients, sections too, and the gain follow one spline); and a switch's new
    networks entered with the transient of starting from rest (now they run unheard for 10 ms
    first). The later card's remaining -62 dB is two real poles in different stages meeting in a
    fast glide (console `NOTES.md`, *Measured*). `ViridianTests "[groups]"` fails on the old
    tracking and gain (four of its checks, -54.3 ... -57.2 dB).
  - *Stepped controls* (*Signal flow*): `Network` takes a stepped control's detent position and
    glides its component value in two stages of 1.25 ms in ln of the value, within 1 % of the step
    in 10 ms; `tools/netlist` reads `*@ step` (a component value on a rotary switch, one topology).
    On the stepped reference netlist (`stepped_bell`, closed form exact, ngspice within 5e-14 dB)
    a detent a time every 50 ms measures -71.8 dB at 44.1 kHz ... -105.3 at 192, end-to-end jumps
    every 100 ms -65.7 ... -100.1 dB.
  - *Model crossfade* (Settled 17): amplitude-complementary along the raised cosine; a 1 kHz tone
    from the Console to a placeholder and back stays within 0.002 dB of the two levels through
    the fade (test 0.1 dB; equal power swelled it by 3.0 dB).
  - *Prepare, reset, switch changes* (Settled 19): `prepare()` designs the active model for the
    settings it is given, `reset()` clears the states and keeps the designs, and switch and model
    changes design in bounded steps, one per 32 samples (`Network::resetStep()`, about 40 µs of a
    cascade's cold roots and maps by fixed estimates, never timings). The longest callback over
    48 changes on both cards, best of five: 0.107 ms at 96 kHz in blocks of 32 (32 % of the
    period), 0.192 ms at 48 kHz in blocks of 64 (14 %); the first callback after `prepare()` or
    `reset()` 0.015 / 0.008 ms (it designed the active model: 0.89 / 0.81 ms with Tolerance, 242 %
    of that period; a switch change 0.54 ms, 161 %). A switch change
    is heard 10 ... 35 ms after it at 48 kHz. The set fading out keeps its own Tolerance spread
    (switching Tolerance off had glided its pots while the new set built: 0.204 ms). The
    `[.perf]` test fails over three quarters of the period; `ViridianMeasure` too. Every change
    is independent of the host's block sizes (`[chain]`, switch changes added).
  - *CPU*: the gates take medians of seven runs and Noise and Tolerance at 100 %; one channel after
    the other the later card measured 1.04 % there, over its 1 %: at rest a cascade's real stages
    now run a block at a time with both channels (or, with Tolerance, both channels' networks) in
    one loop, the same output to the bit: 0.88 %.
  - *Generated headers*: one function per state, parts of at most 32 statements or 16 kB
    (`codegen.py`); the Console's headers re-emitted from the one-function ones statement for
    statement, the same polynomials to the bit (200 000 settings per network, every state), the
    goldens byte-identical; GCC builds the early front in 16.6 s and 0.53 GB instead of 38.8 s and
    2.1 GB (*Open* 5).
  - Narration comments from M1 rewritten as reasons (CLAUDE.md). Every golden render is
    byte-identical before and after this step (the stored files differ from both at -178 dB,
    within `[golden]`'s -100 dB: they were recorded before the M1 review rounds).
- **M1 close-out (2026-11-13): the amps, aliasing, phase reporting.**
  - *The amps* (Settled 18; console `NOTES.md`, *Amplifier*): both NE5534 stages on
    `common/dsp/OpAmpClip.h`, LineAmp's loop at the datasheet's figures (SLOS070D): output swing
    ±16 V (32 V p-p at ±18 V into 600 Ω or more), open-loop gain 2.2 V/mV at 10 kHz with the cards'
    22 pF times the feedback fraction (the input amp, a follower, 2200; T8, four 4K75 at its
    virtual earth, 550; *Provisional* 2), slew 6 V/µs. LineAmp's table resolved loop gains up to
    about 100; the new loop is tabulated in the output's units (within 7.7e-9 of the swing). THD at
    -1 dBFS and Drive 0: -81.4 dB (was -62.6). Umber's goldens byte-identical, its tests and
    pluginval pass.
  - *Aliasing* (Settled 16): the clip and the loop's knee at 8x with second-order antiderivative
    antialiasing, on a linear-phase residual path that runs only while the input exceeds a
    quarter of the swing (*Deviations* 9), and the chain's 2x
    pairs with half Oversampler2x's transition (*Deviations* 10): -84.6 dBc at Drive +24, -91.4
    dBc at worst below (gate -80; `ViridianTests "[aliasing]"` at Drive 0, +6, +12, +18, +24,
    `ViridianMeasure` every 3 dB). The combinations tried, cheapest first, are in console
    `NOTES.md` (*Amplifier*): 4x stops at -81 dBc, 8x on every sample costs 1.6 %. Latency 29
    samples (was 6).
  - *Phase* (Settled 13): reported, not gated. `compare.py` prints it per rate; the known-red
    phase ctest is gone and the magnitude test prints the report.
  - Golden files re-recorded for the Console on both cards: an intended change of sound and
    latency (Settled 16 and 18).
- **M1 close-out, review round 1 (2026-11-13).** Two reviews of the close-out; each finding
  checked against the code first.
  - *Aliasing read where the aliases are.* A periodic tone through the chain gives lines only at
    its harmonics folded about fs (every rate in the chain is a multiple of it); the measurement
    read every second bin and missed a line between them by up to 3.3 dB. It now reads the DFT at
    each folded harmonic exactly.
  - *The slew antialiased* (Settled 16). With a band boosted at the tone the review measured
    -76 dBc; the cause was the slew limit acting on the kernel's output, not the loop's smooth
    residue it suspected (with the slew off every boosted case measured -89.7 dBc or lower, with the
    residue off nothing changed; the HF shelf boosted had measured -48 dBc). The clip and the slew
    are one continuous-time problem now, the output integrated under a cubic B-spline (*Deviations*
    9; console `NOTES.md`, *Amplifier*): at Init -88.9 dBc at worst over Drive -12 ... +24 dB (at
    +12; -91.9 at +24), every band at work -91.5 dBc, the review's case -80.3 dBc. A band boosting
    the clipped tone's top harmonics into T8's rails still aliases more, to -63.5 dBc, from the
    input's interpolation between 8x samples (*Provisional* 4). Umber's renders are untouched
    (`LineAmp` is back as it was; `LinearPhaseHalfBand` gained a read-only accessor).
  - *CPU near full scale* (Settled 16): gated now with noise peaking at -1 dBFS at Drive 0, red at
    2.2 ... 2.7 % (*Open* 12); the residual now skips what is exactly zero while it runs, folds its
    FIRs' taps and steps over quiet 8x stretches in one test (at -6 dBFS 1.3 ... 1.5 % from 2.3 ...
    2.8 %). At rest 0.70 / 0.81 % (0.80 / 0.88 % with Noise and Tolerance at 100 %), moving 4.0 /
    6.1 %, a model crossfade 0.99 ... 1.37 %, the 8x path at Drive +6 / +24 dB 1.3 ... 1.5 / 4.7 ...
    5.0 % (reported).
  - *Switch changes under automation* (Settled 19): every knob moving every block and a switch
    every 50 ms measured 0.54 ms (162 % of the 0.33 ms period at 96 kHz in blocks of 32, later card,
    Tolerance 50 %, Drive +24 dB). The set being built no longer follows the knobs (*Deviations* 8),
    the networks take turns above 72 kHz (*Deviations* 11), and the root finder lost the library's
    complex division and hypot: 0.270 ms (81 %, gate three quarters, *Open* 13); 0.239 ms at
    Drive 0; at 48 kHz in blocks of 64 0.569 ms (43 %). A `[.perf]` test and `ViridianMeasure`
    gate it. Isolated changes: 0.113 ms (34 %) and 0.176 ms (13 %) at worst, the first callback
    after `prepare()` / `reset()` 0.024 / 0.071 ms.
  - *Knobs moved together* from four bases (every shape combination; both filters in, the
    high-pass in with the low-pass Off, both Off) and at the tone's worst phase: the jump gates feed
    a sine to the left channel and a cosine to the right (one network carries both at Tolerance 0)
    and bound the crest over every phase from the two. Six of the 24 test cases fail, the worst
    -47.7 dB (*Open* 14); the review's -60.65 dB at a scanned jump instant is now inside what the
    gate measures.
  - *Model crossfades in phase*: a placeholder's path runs through the chain's two 2x pairs, as a
    built model's (*Deviations* 6): faded against the Console a 15 kHz tone dipped 17.3 dB (44.1
    kHz), now 0.01 dB, 0.07 dB at 18 kHz (1.2 dB at 20 kHz, the network's own phase). The Settled 17
    test covers 1, 10, 15 and 18 kHz at 44.1 and 48 kHz. The Bypass glide still fades against a
    plain delay (*Provisional* 5).
  - M1 status's crossfade and switch-change lines corrected (amplitude-complementary; 32-sample
    steps and the 10 ms warm-up), the T3 limit recorded (*Deviations* 12), and Open lists what is
    open.
- **M1 close-out, review round 2 (2026-11-13).** Two reviews of round 1; each finding checked
  against the code first.
  - *Callbacks with every knob automated* (Settled 19, *Open* 13, resolved). The worst callback
    held one warm root tracking of the later card's coupled front (degree 21): 175 µs of 0.27 ms.
    Two causes in the tracking, both fixed. When the warm roots came back out of their labels'
    order, the matching recomputed every log-polar distance in each of its rounds (n³ logarithms,
    0.12 ms at degree 21); it takes them once now, an n x n table, the same picks to the bit. And
    two real roots that met within a design came back with real warm starts, from which every
    Aberth iterate of a real polynomial stays real: the pair bounced on the axis until the
    200-sweep cold restart and was polished where it stood. Each real warm start now begins 1e-6
    of its size off the axis (`ViridianTests_network "RootFinder: two real roots*"`, which takes
    207 sweeps on the old finder). Every knob moving and a switch every 50 ms: 0.138 ms at 96 kHz
    in blocks of 32 (41.5 % of the period, was 0.270 ms, 81 %), 0.517 ms at 48 kHz in blocks of 64
    (38.7 %); around single changes, at Drive 0 and +24 dB, 0.093 / 0.173 / 0.128 ms at 96 kHz/32,
    48 kHz/64 and 192 kHz/64 (28 / 13 / 39 %). The stuck pair was a click too: the early card's
    random pair 45 at 44.1 kHz went from -42.6 to -49.4 dB. `ViridianMeasure`'s callback gate runs
    every change at Drive +24 dB as well, as the `[.perf]` test does.
  - *Knobs moved together* (*Open* 14, still red). The gate gained the fourth front state (the
    high-pass Off with the low-pass in) and 100 random pairs per base instead of 30 (30 missed the
    worst cases): eight of the 30 test cases fail, worst -37.7 dB (later card, high-pass in and
    low-pass Off, pair 44, 192 kHz) and -38.8 dB (early card, both filters Off, pair 45, 48 kHz),
    the same to the hundredth on the sources before this round. A re-pairing at run time was built
    and measured, and dropped (*Open* 14 records why).
  - *CPU near full scale* (*Open* 12, still red): 2.11 ... 2.62 %. One op-amp stage-channel costs
    0.15 % at rest (its main path) and 0.50 % with noise peaking at -1 dBFS (48 kHz); the Console's
    four make 2.0 % of it. Within 1 % the residual would have to cost about a seventh of what it does,
    more than the optimisations named in *Open* 12 can give: the user's call (*Open* 12).
  - Figures refreshed (*Open* 6; console `NOTES.md`, *Measured*: the curves' 192 kHz row, the
    callbacks, CPU, the automation table); *Provisional* 4 leads with its figures; the README's
    threshold for the 8x path reads "about 12 dB below the rails".
- **M1c (2026-11-13): many knobs at once** (*Open* 14 resolved, *Provisional* 7 resolved). Two
  mechanisms, both traced with the cascades' roots logged on the cards alone (console `NOTES.md`,
  *Measured*; tools/netlist/README.md, *Interacting blocks*):
  - *Roots of different stages meeting* (most cases): two roots held in different cascade stages
    meet in a fast glide (two real poles turning complex, or a pair splitting and one half meeting
    another stage's real pole), each stage's path taking a square-root corner. The quadratic
    B-spline the coefficients followed is only C1: its second derivative jumps at each design near
    the corner and the 3rd difference shows it. Designing more often made it worse (early card,
    pair 45, 48 kHz: -53.0 dB with designs every 64 samples, -38.0 at 32, -0.2 every sample), a
    higher spline order better (quadratic -38.0, cubic -62.6, quartic -78.4 dB). Every coefficient
    (cascades, matched sections) and each network's gain now follows a uniform quartic B-spline
    through the last five designs (`BSpline.h`): continuous to the third derivative, about two
    control blocks behind the controls (one more than before). Three segments after the last design
    the network runs that design itself, so a network at rest is what it was
    (`ViridianTests_network "Network: at rest after a glide*"`, which a blend of copies fails by an ulp).
  - *A root dropped* (the worst, the later card's pair 44 at 192 kHz, -37.7 dB): the root finder
    took a leading coefficient below 1e-14 of the largest for zero; the later high-pass front
    (degree 22, roots from 4 mHz to 293 kHz) reaches 9.3e-15 in the glide, its real root at
    -292.6 kHz went to infinity and a pair moved from -141.8 ± 17.1i to -69.3 ± 63.2i kHz. The
    degree is now decided by a bound on the largest root against a radius the cascade gives, a
    thousand times the sample rate (`ViridianTests_network "RootFinder: a finite root*"`, from the
    design itself, against mpmath).
  - *Gates* (`ViridianTests "[groups]"`, 77 test cases, 26 fail on the code before and none
    after): every knob jumped between 200 random settings per card, base and rate (was 100 per card
    and base); preset changes, every parameter at once (knobs, shape keys, filters in or Off, the
    card, EQ In, Drive -12 ... +6 dB, Output ±24 dB), 200 per card and rate; A/B, 100 such pairs
    toggled every 50 and 200 ms; the three traced jumps as card pots in `ViridianTests_console`.
    Worst over the bases (before → after): every knob between random settings -49.4 → -67.1 /
    -38.8 → -69.6 / -68.5 → -87.3 / -59.7 → -104.0 dB (early card, 44.1 / 48 / 96 / 192 kHz) and
    -47.7 → -64.8 / -48.7 → -67.0 / -55.5 → -84.9 / -57.9 → -101.5 dB (later); groups jumped
    together -52.7 → -69.6 dB (early) and -58.5 → -68.1 dB (later) at 44.1 kHz; preset changes
    -72.5 / -72.9 dB and A/B -72.7 / -67.9 dB at 44.1 kHz (early / later; -59.7 and -56.9 dB on the
    later card before). Preset changes and A/B are read against the tone's level around each click,
    their level swell reported (*Provisional* 8). `ViridianMeasure` runs 1000 random pairs per base,
    1000 preset changes and 500 A/B pairs per card and rate: every knob between random settings
    -64.5 / -62.5 dB at worst (early / later, 44.1 kHz; the later card's pair 292, the LMF at full
    boost and Q about 4.2 gliding past the tone, which no spline order or control block changes;
    first read as the LF bell, attributed band by band in M1c's last step), preset
    changes -71.0 / -66.3 dB, A/B -71.0 / -67.9 dB; the swell up to 26.4 dB (reported). Its eleven
    automation figures that failed in round 2 all pass; it fails the four CPU figures near full
    scale (*Open* 12), as before.
  - *Unchanged:* renders whose settings do not change are the same to the byte (44 settings, both
    cards, every stereo mode, Tolerance and Noise, four rates, against a build of the code before);
    the golden files pass unchanged; the cards' 210 pot sweeps within 0.001 dB; the glides, control
    blocks and stagger. Stepped detents jumped end to end every 100 ms: -65.7 / -67.7 / -82.6 /
    -94.0 → -72.0 / -74.2 / -91.5 / -110.3 dB. CPU at rest 0.65 / 0.75 % (0.72 / 0.84 % with Noise
    and Tolerance at 100 %, `ViridianMeasure`); the four band frequencies moving 4.3 / 6.4 % (3.9 /
    6.0 % in round 2: five spline points instead of three, reported); every knob moving with a switch
    every 50 ms 0.159 ms of 0.333 ms at 96 kHz in blocks of 32 and 0.562 ms of 1.333 ms at 48 kHz in
    blocks of 64 (48 / 42 %, gate three quarters; 0.138 / 0.517 ms in round 2).
  - `RootCascade.cpp` lost its narration comments (CLAUDE.md).
- **M1c (2026-11-13): antialiasing at every setting** (*Open* 12 resolved, *Provisional* 4
  resolved to (b); console `NOTES.md`, *Amplifier*, *Measured*):
  - *The amps* (`common/dsp/OpAmpClip.h`, *Deviations* 9): the 8x samples as an interpolating cubic
    spline (a 7-tap prefilter), the clip and the slew solved exactly on each segment (breakpoints
    where the slope is 0 or the limit and at the rail crossings) and integrated under a cubic
    B-spline, the knee under a triangle on lines through the segment's knots and crossings; the
    window moved from [0.5, 0.9] to [0.65, 0.9] of the swing; the inner half-bands K = 3 at 95 dB
    (were K = 4 at 90 dB; the stage's latency stays 22 samples at 2x); the main path's smooth residue
    under a triangle while its kernel's samples reach 0.6 of the swing (sampled below, as before);
    its table at twice the resolution (2048 cells per unit), so the existing check of it against the
    exact loop holds (5.4e-14 / 2.1e-13 of the swing up to the window, gate 1e-12). Stereo runs as
    two lanes in one loop (`OpAmpClipLanes<2>`), each the same to the bit as a stage of its own. The
    port equals M1c's design-step prototype to the bit at that prototype's table resolution (mono and
    two lanes, both loop gains, 88.2 ... 192 kHz, 4.5 million samples); the knot cache equals no cache
    to the bit.
  - *Band-limits* (`ChainBandLimit`, *Deviations* 10): order 10, flat to 0.4535 fs within 0.001 dB,
    below -100 dB from 0.4702 fs, in front of every model's first 2x pair and behind each; 0.10 % for
    the three at 48 kHz stereo.
  - *Gates* (all pass): every setting the grid measures at every Drive, 5720 renders (1, 3, 7, 11 and
    15 kHz; Init, every band at work, each band at full boost at five positions with both shapes or
    Q, every band boosted; both cards; Drive -12 ... +24 dB in 3 dB steps): -85.5 dBc at worst (a
    15 kHz tone, the later card's LMF at its lowest Q at the top, Drive 0; 710 of the renders over
    -80 dBc before, measured in M1c's design step); tones from 2 to 15 kHz at Init, Drive +12 and
    +24 dB: -94.3 dBc; input from 18 to 21.8 kHz against its level: -82.0 dB; the case of
    *Provisional* 4 (the later HF bell at full boost at 90 %, 7 kHz) -106.7 dBc at Drive +12 dB
    (was -63.6) and -103.1 at worst (+24). `ViridianMeasure` runs the grid on every core
    (`--aliasing`, 2 min on 22 threads); `ViridianTests "[aliasing]"` 19 ctest cases: per card and
    tone Init, every band at work and three of the worst boosted settings at every Drive, the
    known case, the tone scan, the input from 19 kHz. CPU at 48 kHz stereo, medians of seven
    (Settled 22; `[.perf]` and `ViridianMeasure`): at rest 0.67 ... 0.94 % (Noise and Tolerance at
    100 % included), noise peaking at -1 dBFS at Drive 0 1.97 ... 2.39 %, Drive +24 dB 8.13 ...
    9.46 % (ceiling 10 %), a model crossfade 1.30 ... 1.47 %; within Settled 14's 1 % at rest and
    *Provisional* 6's 2.5 % near full scale as well. Callbacks (gate three quarters): the worst
    change at Drive +24 dB 0.131 ms at 96 kHz in blocks of 32 (39 %), 0.217 ms at 192 kHz in blocks
    of 64 (65 %); every knob moving 0.194 ms (58 %) and 0.647 ms at 48 kHz in blocks of 64 (49 %).
    Latency 30 samples at every rate (was 29).
  - *Re-run, all pass:* curves against ngspice within 0.0031 dB at 44.1 kHz, 0.0005 at 48 and 96,
    0.0022 at 192 (was 0.0012: the band-limits' ripple); display = audio 0.0033 dB at worst; flat,
    Drive compensation, Tolerance 0, Noise 0; every automation figure as in M1c's click step to
    0.1 dB or better (every knob between random settings -64.5 / -62.5 dB at 44.1 kHz, preset
    changes -71.0 / -67.5 dB, A/B -71.0 / -68.0 dB); THD unchanged at 50 Hz and 1 kHz, about 1 dB lower at 10 kHz
    (the band-limit between the amps is dispersive there).
  - Golden files re-recorded for the Console on both cards: an intended change of sound. The old
    files through the three band-limits match the new ones to -98 ... -114 dB where the amps are
    linear; the bursts into the rails differ by -71 ... -80 dB. Umber's golden renders byte-identical
    (rendered into a scratch directory with `UMBER_TEST_DATA_DIR` and compared with the committed
    files), its 116 tests and Mulberry's 123 pass, pluginval at strictness 10 passes for Viridian and
    Umber.
- **M1c (2026-11-13): the control block** (*Open* 14, *Deviations* 11; tools/netlist/README.md,
  *Interacting blocks*).
  - *A meeting the spline left.* The quartic spline smooths a meeting of roots held in different
    cascade stages; it does not remove it. Settings the gate had not sampled (`ViridianMeasure`'s
    seeds, below) found the early card's back, both filters Off, pair 719, at -51.2 dB at 44.1 kHz
    and -53.4 dB at 48 (the card alone; 1 of the card's 1000 knob draws, at one of their five
    filter and shape states): two real poles
    (-578 Hz in stage 1, -825 Hz in stage 3) meet and turn complex, and the crest grows with the
    design rate as pair 45's did (control blocks of 16 / 32 / 64 / 128 samples: -31.3 / -51.2 /
    -70.4 / -73.1 dB). The networks now design every 64 samples up
    to 72 kHz (128 above, unchanged), the 1.33 ms 96 kHz already had: -70.4 / -73.5 / -91.6 /
    -88.9 dB at 44.1 ... 192 kHz. `ViridianTests_console "Console: every pot jumped at once*"`
    holds the jump as the card's pots and fails at 32 samples (-51.2 / -53.4 dB). The three
    jumps traced before measure the same or better (the later pair 11 -70.5 → -70.8 dB at 44.1 kHz,
    -72.3 → -73.0 at 48).
  - *Gates* (all pass): `ViridianTests "[groups]"` 77 of 77, every knob between 200 random settings
    per base -67.4 / -69.3 / -87.3 / -104.0 dB (early, 44.1 ... 192 kHz) and -64.7 / -66.9 /
    -84.9 / -101.7 dB (later), within 0.3 dB of before (the worst pairs do not depend on the
    design rate); groups swept together -65.3 / -65.9 dB and jumped together -69.6 / -68.1 dB,
    preset changes -72.5 / -72.8 dB, A/B -72.5 / -68.0 dB (44.1 kHz, early / later).
    `ViridianMeasure`'s and the `[.report]` run's long runs take seeds of their own now
    (`measureSeeds` in `ChainGates.h`; the ctest's 200 pairs were the first 200 of their 1000):
    every knob between random settings -62.6 / -64.8 / -82.8 / -88.5 dB (early) and -62.9 /
    -65.1 / -83.0 / -97.6 dB (later), preset changes -69.4 / -68.4 dB and A/B -72.3 / -70.4 dB at
    44.1 kHz (early / later), the swell after a preset change up to 25.5 dB. The worst random
    pairs (early 842, later 557, 44.1 kHz) are the LMF boosted gliding past the tone, which swells
    by 12 ... 13 dB over the render's level, the same at control blocks of 32 and 64 samples
    (*Provisional* 9). The worst of the ctest's and of the earlier report (pair 292, -62.5 dB) are
    the same: the LMF at full boost and Q about 4.2, not the LF bell as first recorded.
  - *Unchanged:* renders whose settings do not change are the same to the byte (44 settings, both
    cards, every stereo mode, Tolerance and Noise, four rates, 16.7 million samples, against a
    build of the code before), and so are the golden renders (the files pass unchanged); after a
    jump has settled the outputs differ by -126.8 dB at worst (the glide's path differs at 44.1
    and 48 kHz). Curves against ngspice (`compare.py`) 0.0031 / 0.0005 / 0.0005 / 0.0022 dB;
    display = audio 0.0033 dB at worst; flat, Drive compensation, Tolerance 0, Noise 0; aliasing
    -85.5 dBc at worst over the 5720 renders, the tone scan -94.3 dBc, input near Nyquist
    -82.0 dB; single knobs swept -72.4 / -70.2 dB and jumped -73.3 dB at worst (44.1 kHz); the
    cards' pot sweeps (-68.0 / -70.3 / -88.3 / -106.4 dB). The pots' glide keeps its time
    constants (10 % of the way at 78 ms, 1 % at 0.13 s); a detent step is within 0.25 % at 10 ms,
    detents and end-to-end jumps -71.8 / -71.1 dB at 44.1 kHz (-71.9 / -72.0 before).
  - *Real time:* every knob moving with a switch every 50 ms, 0.447 ms of 1.333 ms at 48 kHz in
    blocks of 64 (34 %; 0.647 ms, 49 %, before: such a callback held two designs of each network,
    now one; interleaved runs of both builds 0.65 ... 0.67 against 0.44 ... 0.46 ms) and 0.184 ms
    of 0.333 ms at 96 kHz in blocks of 32 (55 %); the worst single change 0.129 / 0.208 /
    0.216 ms at 96 kHz/32, 48 kHz/64 and 192 kHz/64 (39 / 16 / 65 %). CPU at 48 kHz stereo,
    medians of seven: at rest 0.67 ... 0.94 %, noise peaking at -1 dBFS 1.99 ... 2.37 %, Drive
    +24 dB 8.12 ... 9.46 %, a model crossfade 1.28 ... 1.47 % (unchanged); the four band
    frequencies moving 2.96 / 4.10 % (4.3 / 6.4 % before); the cards' networks alone moving 5.0 /
    7.3 % (8.3 ... 9.6 / 12.3 % before, `ViridianTests_console "[.perf]"`, both builds on the same
    machine).
- **M1c close-out (2026-11-13): the antialiasing finished** (*Open* 12 and 15 resolved).
  - *The design kept.* M1c's antialiasing design step was re-run against the tree and found no
    cheaper design that meets -80 dBc at every setting: every 4x, 16x and linear-interpolation
    variant fails the grid, the window from 0.7 of the swing keeps 2.9 dB of margin for about 0.1 %
    of a core, and the residual always on gives the same output as gated (*Deviations* 9).
  - *Cheaper at Drive +24 dB, the same to the bit* (`common/dsp/OpAmpClip.h`): the knee table
    stores its antiderivatives' quotients (three divisions fewer per lookup), the asymptote case of
    the knee's two halves runs inline, a segment's breakpoints sort by insertion. The chain's
    output is unchanged to the bit (13.7 million samples: both cards, 44.1 ... 192 kHz, Init,
    every band at work and the later HF bell at full boost, Drive -12 ... +24 dB, tones at -1 dBFS
    and full-scale noise with Noise and Tolerance at 100 %, against a build of the code before);
    `ViridianTests_console "[amp]"` and the golden files pass unchanged.
  - *The designator* (*Open* 15): `later_back.cir` names the later LF post-amp's 43K R48;
    `ConsoleLaterBack.h`, its test vectors and `ConsoleLaws.h` regenerated, the same apart from
    their stamps.
  - *Gates, all pass* (`ViridianMeasure` exits 0, Viridian's ctest 238 of 238): aliasing -85.5 dBc
    at worst over the 5720 renders (none over -80 dBc), the tone scan -94.3 dBc, input near
    Nyquist -82.0 dB; latency 30 samples at every rate; every automation figure as in M1c's
    control-block step (every knob between random settings -62.6 / -62.9 dB at 44.1 kHz on
    `measureSeeds`). CPU at 48 kHz stereo, medians of seven (`[.perf]` and `ViridianMeasure`,
    two runs): at rest 0.68 ... 0.93 % (Noise and Tolerance at 100 % included), noise peaking at
    -1 dBFS at Drive 0 1.97 ... 2.41 % (budget 3 %), Drive +24 dB 7.87 ... 9.22 % (ceiling 10 %;
    8.13 ... 9.46 % before), a model crossfade 1.28 ... 1.45 % (budget the two models' sum, 6 ...
    8 %). Callbacks (gate three quarters, best of five, at a load
    of 3 ... 5): the worst single change at Drive +24 dB 0.150 ms at 96 kHz in blocks of 32 (45 %),
    0.213 ms at 48 kHz in blocks of 64 (16 %), 0.221 ms at 192 kHz in blocks of 64 (66 %); every
    knob moving with a switch every 50 ms 0.215 ms at 96 kHz/32 (65 %; 0.189 ms in another run) and
    0.455 ms at 48 kHz/64 (34 %). Under other sessions' load (averages of 30 ... 59 on 24 threads)
    the same tests read up to 0.238 ms (71 %) for a single change at 96 kHz/32 and 0.86 ms (64 %)
    for every knob at 48 kHz/64, and once several periods: those runs are not figures, and the gate
    has less margin on a busy machine than these numbers suggest.
  - *Shared code:* `LineAmp.h` and `Oversampler2x.h` unchanged by this step; Umber's golden renders
    byte-identical (rendered into a scratch directory and compared with the committed files), its
    116 tests and Mulberry's 123 pass; pluginval at strictness 10 passes for Viridian and Umber;
    the full gate passes (731 of 731 with the other plugins in the tree).
- **M1c, review round 1 (2026-11-14).** Two reviews of M1c; each finding checked against the code
  first.
  - *CPU at its worst* (*Provisional* 10, *Open* 17). The gates timed Drive 0 only with noise
    peaking at -12 and -1 dBFS and Drive +24 dB only at -12 dBFS, on Init and every band at work.
    The -1 dBFS noise already reaches the rails (the chain's band-limits make the uniform noise
    nearly Gaussian: its peaks reach 1.07 of the swing in the input amp and 1.15 in T8), so the
    review's reading that it stays near half the swing does not hold; but noise spends little time
    near its peaks (1.1 % of the input amp's samples above the knee's 0.65). `consoleCpuCases()`
    adds a sine just under the rails (at Init 0.97 of the swing in both amps, 54 % of the samples
    above 0.65), the boosted
    settings that cost most with noise up to T8's rails, and into the rails Drive +24 dB at -12,
    -6 and -1 dBFS on those settings and Drive 0 at +4 dBFS and, boosted, -1 dBFS (48 kHz stereo,
    medians of seven, at a load of 2 ... 3). Up to the rails: noise 0.67 ... 2.41 %, the boosted
    settings with noise up to T8's rails 1.49 ... 1.63 %, the sine 3.51 ... 4.34 %, over the 3 %
    budget (a sine at Init costs 2.70 % peaking at +2 dBFS, 0.69 of the swing, and 3.17 % at
    +3 dBFS). Into them: Drive +24 dB at -12 dBFS on Init and every band at work 7.88 ... 9.13 %
    as before, louder 8.94 ... 10.49 %, the boosted settings 10.58 ... 11.92 % (the later HF bell at
    full boost at the top of its travel, -6 dBFS), over the 10 % ceiling; Drive 0 into the rails
    3.88 ... 8.66 %. A model crossfade 1.31 ... 1.43 %. Both reds are *Open* 17.
  - *Aliasing where the EQ cuts* (*Provisional* 11). The grid adds each band cut, the filters at
    their ends and 20 random settings per card (14 170 renders), read against the tone at the
    stage that clips it: none of the renders over -80 dBc, -85.5 dBc at worst as before (the cut
    and random settings -85.6 dBc at worst); the tone scan -94.3 dBc and input near Nyquist
    -82.0 dB unchanged. Against the output's tone, 8 of the cut settings' 390 renders at 15 kHz
    would read over -80 dBc (-71.2 dBc at worst; console `NOTES.md`, *Measured*). `ViridianTests
    "[aliasing]"` adds the later card's worst cut and random settings at 11 and 15 kHz.
  - *Held-out seeds.* `measureSeeds` is where pair 719 was found and the control block chosen, so
    it is no held-out evidence for that fix (its comment and the docs now say so). Two sets no step
    of M1c had used (the review ran the first), every knob jumped between 1000 random settings per
    card, each at the five bases' filter and shape states (the bases share the knob draws), 44.1 and
    48 kHz, the gate's measure: offset 31337 -62.75 dB at worst (later card, pair 325, 44.1 kHz),
    offset 999983 -61.56 dB (early card, pair 246, 44.1 kHz); none of their 20 000 renders each
    over -60 dB (a fourth set over it: review round 2).
  - *Provisional* 9's pair glides from 4 % of the LMF's travel to 84 % (it read 90 % to 4 %); the
    console test's comment no longer counts pairs.
- **M1c, review round 2 (2026-11-14).** Two reviews of round 1; each finding checked against the
  code first.
  - *The knee sampled where nearly linear* (*Open* 17, *Deviations* 9; `common/dsp/OpAmpClip.h`,
    console `NOTES.md`, *Amplifier*). A segment on one side of the swing that stays below 0.95 of
    it or beyond 1.05, or whose span is within a quarter of its distance from the rail, takes the
    knee's triangle on the line through its values at the knots instead of integrating the knee
    along it; across a rail the lines through the crossings and the pieces' midpoints stay (without
    the midpoints the 15 kHz tone aliased at -81.4 dBc). Near the rails the two agree within
    1.3e-5 of the swing on lines the rule samples (`ViridianTests_console "Console amps: near a rail
    the knee is sampled*"`, which a span of the whole distance fails at 1.2e-4). The limiter's rails
    and ramps take a path of their own (`linearPiece()`, the same to the bit). A stage near the
    rails costs about 28 % less (one stereo stage at 96 kHz: a 1 kHz sine at 0.97 of the swing
    1.78 → 1.28 %, a 15 kHz one 2.25 → 1.60 %), the chain at Drive +24 dB 6 ... 7 % less.
  - *CPU at its worst* (*Open* 17, still red; console `NOTES.md`, *Measured*, CPU): the gates add a
    15 kHz sine just under the rails at Init (0.97 of the swing in both amps), which costs more than
    the 1 kHz one; the CPU cases' comment and the budget give the T8 peaks the gate's sine reaches
    with every band at work (0.88 / 0.96, read as 0.95 ... 0.99 before, from a 1 kHz tone on both
    channels). Two `[.perf]` runs at a load of 3 ... 11, medians of seven: up to the rails noise
    0.68 ... 2.38 %, the boosted settings with noise up to T8's rails 1.43 ... 1.59 %, the 1 kHz sine
    3.09 ... 3.35 % (4.34 % before), the 15 kHz sine 3.93 ... 4.10 %, over the 3 % budget; into them
    Init and every band at work at Drive +24 dB 7.33 ... 9.96 % (10.49 % before), the boosted
    settings 9.88 ... 11.25 % (11.92 % before), over the 10 % ceiling, Drive 0 3.76 ... 8.15 %; a
    model crossfade 1.30 ... 1.42 %. 28 of the 88 cases fail, as `ViridianMeasure` does. Callbacks
    (gate three quarters): the worst single change 0.126 ms at 96 kHz in blocks of 32 (38 %),
    0.199 ms at 48 kHz in blocks of 64 (15 %), 0.220 ms at 192 kHz in blocks of 64 (66 %); every
    knob moving 0.181 ms at 96 kHz/32 (54 %) and 0.437 ms at 48 kHz/64 (33 %).
  - *Noise at -1 dBFS under the budget* (*Provisional* 10, *Performance budget*): its sparse peaks
    touch the rails, so it sits under the budget as an exception stricter than (a), now written
    there.
  - *Aliasing* (console `NOTES.md`, *Measured*): the grid's 14 170 renders -85.1 dBc at worst (the
    early card's HMF at its lowest Q at 90 %, 15 kHz, Drive -6 dB; -85.5 before), none over -80 dBc;
    7 kHz -97.5 dBc at worst (-102.5 before); the tone scan -94.3 dBc, input near Nyquist -82.0 dB,
    unchanged. The ctest subset takes the early card's new worst 15 kHz setting. On settings no step
    had used (23 140 renders, *Provisional* 11): none over -80 dBc against the stage that clips it,
    -83.6 dBc at worst; against the output's tone 14 over, -64.2 dBc at worst, which *Provisional*
    11 now quotes, and its option (a) says it reads every alias against the tone before the
    network's cut (`AliasReference` likewise).
  - *Held-out seeds* (*Provisional* 9, *Open* 14): a fourth seed set (offset 271828) has 4 of its
    20 000 renders at 44.1 and 48 kHz over -60 dB against the whole render's level, -57.1 dB at
    worst (the later card's pair 113, the LMF at full boost gliding across the tone; -71.8 dB
    against the local level). The counts of the earlier sets now say what they sample: each card's
    1000 knob draws at the five bases' filter and shape states, which share the draws
    (`randomJumpPairs()`'s comment says so); the ctest's seeds are unchanged.
  - *Provisional* 6 and *Open* 12 point at *Open* 17 for the CPU at its worst; the aliasing ctest's
    comment no longer recites old figures.
  - *Unchanged:* every render whose amps stay below 0.315 of the swing is the same to the bit (the
    residual is not computed there); the golden renders move by -134.4 / -132.8 dB against their
    files (`[golden]` passes, not re-recorded); Viridian's ctest 239 of 239; `ViridianMeasure`
    passes every gate but CPU (curves, display = audio, flat, Drive compensation, Tolerance 0,
    Noise 0, the automation figures as before: every knob between random settings -62.6 dB at worst
    at 44.1 kHz, preset changes -69.4 dB, A/B -72.3 dB; callbacks), and fails 32 CPU figures: the
    early card's within 0.2 points of the `[.perf]` runs, the later card's run while
    other sessions loaded the machine (averages near 28) and read up to 17.1 % (not figures).
    `LineAmp.h` and `Oversampler2x.h` untouched, no other plugin includes `OpAmpClip.h`; the full
    gate passes (790 of 790 with the other plugins in the tree).
- The M0 scaffold test (`[scaffold]`, bit-exact pass-through) is replaced by the flat-is-flat
  gate (`ChainTests.cpp`, Settled 12 for Console); the processor tests check block-size
  independence and Bypass's delayed dry signal. `ViridianTests` 157 test cases (+ 6 hidden
  reports and gates), `ViridianTests_console` 30 (+ 2), `ViridianTests_network` 49 (+ 3),
  `validate.py` (seven netlists), `sources.py` and `compare.py` (magnitude gated, phase
  reported): Viridian's ctest 239 of 239 after M1c's review round 2 (238 of 238 after review round 1
  and the close-out, 217 of 217
  after its click step, 158 of 166 after review round 2); `ViridianMeasure` and the `[.perf]` CPU
  test fail the CPU cases of *Open* 17 and pass every other gate (CPU and callback figures on a
  quiet machine: runs under other sessions' load read up to twice what the same cases measure
  alone). pluginval at strictness 10 passes.
- **M2 status (2026-12-25): Mastering and Proportional built, every gate met but the CPU, not measured on a quiet machine.**
  Mastering is six buffered second-order sections between two op-amp stages; Proportional four L-C legs behind gain
  ladders, a switched band-pass, two op-amp stages and an output transformer (*Provisional* 12 ... 14). Drawn
  against circuit 0.003 and 0.011 dB, THD at 0 dBFS and 1 kHz -102.5 and -94.3 dB, aliasing at worst -105.3 and
  -84.9 dBc, Drive's level 0.000 dB; the figures are in each model's `NOTES.md`. The Console moved onto the shared
  `SwitchedNetworkStage` and still passes its committed goldens; its output is no longer the same to the bit.
- **M3 status (2026-12-25): Inductor and Passive built, the CPU and the coil's ngspice transient open
  (*Open* 18, 19).** Inductor: the drawing's shelves, presence and high-pass, saturating coils (0.0060 dB at -40 dBFS,
  gate 0.01), two transformers. Passive: the drawing's network with the dip, a push-pull valve amplifier solved as a
  static curve, two transformers. Networks within 1e-3 dB (Inductor) and 1e-4 dB (Passive) of ngspice; aliasing
  -89.1 and -92.8 dBc at the flat and one working setting the test read then. Boosted, Inductor missed the gate by
  far (review round, below). Decisions: *Deviations* 14 ... 16, *Provisional* 15 ... 17.
  - Three of Inductor's test expectations were wrong against the drawing (recomputed apart from the code) and were
    corrected; the coil's limit is unchanged. The "Flat is flat" chain test applied Settled 12 to the Console alone; it now
    holds every model to its own circuit's flat within 0.01 dB, and to 0.1 dB of the amps where the circuit is flat.
  - Inductor's coils read the presence pot at the start of every piece they were handed, so a host block that does not
    divide the 32-sample grid heard a moving gain up to 32 samples early. They read it on the grid now; the block-size test
    moves that gain (it had moved one Inductor lacks) and the silence test asks for exact zeros.
  - Goldens recorded for the four models (six files); the Console's are as committed.
- **M4 status (2026-12-25): panel, curve window with analyser, Advanced deck, studio view, 40 presets.** `src/ui/DESIGN.md`.
  - The curve window crashed the editor on the Console: its model was never prepared. It is prepared as the chain does now.
  - The first curve of a model took 0.1 ... 0.9 s, the frequency map's fit; one fit per rate and process now
    (*Deviations* 17): 2 ... 11 ms, 37 ms for the first (busy machine).
  - Factory presets put the switches they do not name on a mark (the pointer stood between two); the sound is the same.
  - The self-test passes; it covers the analyser with a tone since the snapshot tool had left the sample rate at 0.
- **M5 preparation (2026-12-25): manual and release notes written, pluginval and clap-validator pass; listening, hosts and the release are open.**
  `docs/MANUAL.md`, `ManualMap.tsv`, `docs/RELEASE_NOTES.md`, two screenshots. *Open* 18 ... 20 say what is left.
  pluginval 1.0.4 at strictness 10 passes on VST3 and LV2; clap-validator 0.4.1: 32 passed, 0 failed, 11 skipped, one
  warning (the JUCE wrapper accepts random bytes as a state). Viridian's ctest: 272 of 274, the other two for the
  tool versions (*Open* 21). `[.perf]` and `ViridianMeasure` were not run (a loaded machine).
- **Review round (2026-12-25): five independent reviews of M2 ... M5, their findings worked in; every gate met but the
  CPU, which is not measured.** Models, engine, tests and docs, editor, look and manual. Every finding was reproduced
  before it was acted on.
  - *Inductor's coil* (three findings, one cause): the Jiles-Atherton step ran away at some boosts (+55 dBFS at
    48 kHz) and folded at others (-37.7 dBc with every gain up and Drive at +24 dB, gate -80; the M3 entry's figure was
    read flat). A memoryless core with an exact solution, at 2x for the presence band, and even clip halves behind
    an off-centre rest: -87.9 dBc at worst over 630 renders, -83.2 in a scan of the top boosts, at most 2.4 out in the
    settings that ran away. Latency 33 samples (was 30) for every model; Console and Mastering are their old goldens
    three samples later, within -132 dB.
  - *Bad samples:* a NaN crashed Passive and silenced every model until a reset. The chain takes them out.
  - *Published figures:* Proportional's shelves stand at half their gain on the legend; its transformer, Inductor's and
    Passive's output stage are set at the levels and frequencies the sheets name, and tested there.
  - *Curve window:* it left out the transformers (up to 0.33 dB at 20 kHz). It draws them; the whole plugin is within
    0.015 dB of it.
  - *Editor:* a drag opens gestures only on what it moves, a filter beyond the window keeps its place, the scale
    holds still under a drag, a model change ends one, dimmed controls take no mouse (in the shared kit), a
    double-click resets every dial of a band, missing slots' titles dim, the analyser follows Side.
  - *Presets:* levelled to within 1.5 LU of their input; three reworked.
  - *Tests added:* the aliasing gate at every gain up and down and at the top boosts; whole-panel, preset, A/B, Drive,
    Output and switch changes; legends against the response; bad samples; the coil far into saturation; Inductor's shelf
    vectors (they were committed and unused); two more ngspice references for Passive, so that every switch position has one.
  - *Checks:* ctest 280 of 282, the other two for the tool versions (*Open* 21); pluginval at strictness 10 passes on VST3
    and LV2, clap-validator 32 passed, 0 failed; the self-tests of Viridian and, for the shared kit, Cerulean, Mulberry and
    Umber. Not run: `[.perf]`, `ViridianMeasure`, a listening pass, real hosts.
  - Left as they are: numerals at 75 % are the kit's own scaling, as in the sibling plugins; the coils' colour is small
    below full scale (inductor `NOTES.md`); a rare sample differs by a rounding step between block sizes (the cascades choose
    their arithmetic once a call; the test allows 1e-6).
- **Auto Gain (2026-12-25): a key under Drive, on by default; off, the level follows Drive.**
  From the user's first listening: a Drive that never gets louder reads as broken (Settled 23). A second glide holds
  the part of Drive the chain keeps. Goldens unchanged, not re-recorded: on is what it was, to the bit.
  - Off, a tone at -80 dBFS follows Drive within 0.1 dB on every model at -12, 0, +12 and +24 dB; driven into the amps,
    on and off differ by exactly Drive. Switching it at Drive +24 dB glides at -75.6 dB (gate -60), alike at every block size.
  - A session without the parameter opens with it on. Drive moved up 16 px on the panel for the key.
  - *Checks:* ctest 283 of 285, the other two for the tool versions (*Open* 21); pluginval at strictness 10 passes on VST3
    and LV2, clap-validator 32 passed, 0 failed; the editor's self-test.
- **Model changes and bad samples (2026-12-26, #105, #106): a preset on another model no longer dips, one bad sample no longer freezes the displays.**
  Each model keeps its own settings, gains and DC block through a change (*Deviations* 19); the displays count what is no
  signal as silence (*Deviations* 20). Goldens untouched; 40 renders with random settings on every model, the knobs
  jumping but not the Model, are the same to the bit as before, latency included.
  - 10 ms RMS between the flat presets on different models, 100 Hz, 1, 4 and 12 kHz: at most 0.03 dB outside both
    steady levels (before: 13.7 dB under, 2.3 over). Factory presets: the figures in *Deviations* 19.
  - One infinite, NaN or 1e25 sample: meters, spectrum and caption as without it four seconds later, bypassed too.

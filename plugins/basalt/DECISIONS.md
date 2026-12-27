# Basalt: Decisions

The decision log moved out of PLAN.md (*Settled*): each entry with its date and reason, numbered as
PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where an entry
and a PLAN.md section disagree, the entry rules. Search it for the area a task touches (`grep -n`)
rather than reading it whole; new entries are appended here.

## Settled

1. **A compressor in the tools lane**, after Halite (2026-11-16).
2. **Models are behaviours, colour is separate** ("the Pro-C way"): clean models named by topology,
   a Character section off by default.
3. **Name: Basalt** (screened in M0, 2026-11-17; the choice is *Open* 1).
4. **All-round use:** tracks and buses equally.
5. **Six models in v1** (Clean, VCA, FET, Opto, Vari-mu, Upward); Diode bridge, PWM, Pumping in 1.1.
6. **Validation by published behaviour:** each model specified in NOTES from manuals, datasheets and
   literature (*The reference behaviour*), gated in tests, voiced by ear within bounds.
7. **v1 scope:** Mix and Auto Gain, side chain with key EQ, look-ahead with Normal/Live latency,
   Stereo with Mid/Side.
8. **Main view: Timeline plus transfer curve**; the key spectrum with the key EQ.
9. **The model list is frozen with all nine from M0** *(decided 2026-11-17 under the user's delegation;
   rejected: a six-entry list that 1.1 extends, which moves every saved Model automation)*. The M0
   scaffold implements it.
10. **Auto Gain is static** (from the curve), no loudness-matched bypass in v1 *(recommended, to
    confirm; Giannoulis et al. 2013 found loudness-based make-up closer to listeners overall, *Auto
    Gain*)*.
11. **Basalt is built before Fluorite** (started 2026-11-17 at the user's request), so Basalt does M4a.
12. **Learn is the feature beyond the package:** Target reduction, solved per model *(the solve is
    recommended, to confirm)*.
13. **Character modes Warm, Iron, Edge**, Post by default, Drive linkable to Threshold *(recommended,
    to confirm)*.
14. **Feedback models:** Giannoulis §3.1.1's previous-gain loop, a capped ratio, ballistics defined
    as measured times; look-ahead kept if the gates hold, else dimmed *(recommended)*. M0 specified
    the loop and kept look-ahead (Settled 29, 30).
15. **Upward has a Floor parameter** so it never lifts silence *(recommended, to confirm)*.
16. **Two latency settings as Halite**, Character's oversampler inside the constant Normal latency.
17. **The kit moves to `common/` in M4a**, Halite pixel-identical *(recommended)*.
18. **The dynamics core starts in Basalt** and moves to `common/dsp/` for Viridian's channel strip or
    Fluorite.
19. **Accent: olivine green** *(recommended, to confirm on the M4 mock)*.
20. **Openly licensed test material only**, as Halite.
21. **Character antialiasing by host rate** (4×/2×/1× to 176–192 kHz, first-order ADAA, smooth curves
    only), the matched dry path, and a two-part aliasing gate (≤ −80 dBc to 5 kHz, ANMR above)
    *(recommended 2026-11-16 after the planning simulation; confirmed 2026-11-17)*. M0 moved to
    second-order ADAA (Settled 46).
22. **Release text claims only what the survey supports** (*the pitch*): no "first" or "only"; unit
    names never in the product; "Vari-mu", never "Variable Mu".
23. **The VCA model switches its detector** between Peak (the console bus type, default) and RMS
    (the dbx/THAT type), a parameter frozen in M0 (*VCA detector*; 2026-11-17).

M0, 2026-11-17 (each *to confirm*; the NOTES hold the evidence):

24. **Ratio's encoding:** the ratio stored as 1 … 20 and ∞ as 21; log over 90 % of the travel, the
    ∞ step over the last 10 %, meeting at 0.95 *(M0, to confirm)*. Rejected: a far sentinel or +∞
    (a useless LV2 slider, a damaged-looking session) and a continuous segment from 1/20 to 0
    (ratios above 20 the plan does not have).
25. **Parameter details frozen with the IDs:** the key bell at 1 kHz, Q 1.0 by default; `charPost` a
    switch with Post the default; read-outs in µs, ms and s that parse back to the same text
    *(M0, to confirm)*. Rejected: 800 Hz and Q 0.707, a two-entry choice for Placement, ms
    everywhere.
26. **The chain starts as M0 built it:** Output and Bypass in `src/dsp/chain/BasaltChain` with
    Halite's fades, every other control inert until M1, identity tests at Ratio 1 *(M0, to
    confirm)*. Rejected: inline code in `processBlock` and identity tests at the defaults, which M1
    would break.
27. **The detector scale and the meaning of the time knobs:** a sine reads its peak on every
    detector (RMS as 10·log10(2 × mean square)), so the constant-magnitude carrier reads 3.01 dB
    higher on RMS detectors and Auto Gain's reference is a sine peaking at −18 dBFS; times are
    63 % times of the gain in dB on that carrier from silence, sample j after the step at
    (j + 1)/fs, interpolated, unless the model's reference publishes its own definition (the FET's
    63 % recovery, the Opto's 50 %, VCA RMS's dB per second, Pumping's full recovery) *(M0, to
    confirm)*. Rejected: plain RMS readings (the static curve would depend on the detector), and
    10–90 % times or sine carriers.
28. **Feed-forward ballistics:** smooth decoupled in the log domain (Giannoulis eqs. 17, 23), the
    release solved exactly through a table h(ρ) so the measured release is the knob *(M0, to
    confirm)*. Rejected: the paper's τR − τA, up to 7.3 % long.
29. **The feedback loop** of *Feedback models*: pre-hold, the estimate from the key, the inverted
    curve, smooth branching with the attack divided by the ratio, Range on the state, look-ahead
    kept *(M0, to confirm)*. Rejected: smooth decoupled, branching without the hold, and any
    decoupled hold inside the loop.
30. **Feedback ratio caps:** 50 by default, FET and Vari-mu 20 *(M0, to confirm)*. Rejected: 20 for
    every model (∞ would repeat 20) and 100 or more (the loop chatters on noise).
31. **Look-ahead is a running-maximum window** with a 50 ms glide when it changes *(M0, to
    confirm)*. Rejected: a plain advance, which releases a look-ahead too early.
32. **Stereo:** Link blends static reductions, (1 − λ)·r + λ·max(r_L, r_R); whatever steers the
    ballistics (crest factor, light history, PWM's event rate) comes once from the linked pair, so
    the gains are bit-identical at Link 100 %; VCA RMS links by power sum; reductions under 10⁻⁶ dB
    snap to 0 *(M0, to confirm)*. Rejected: per-channel steering in Linked mode, and louder-wins for
    VCA RMS.
33. **A model or VCA detector switch** starts the incoming path at the applied reduction, with the
    key-only level states running all the time *(M0, to confirm; from the M0 review)*. Rejected:
    starting it from rest, a swell of the full reduction at slow Attack.
34. **Clean:** peak and RMS reductions blended, the RMS share and window following Attack, κ
    calibrating the attack; Auto at half the 2013 law, Release × √(2/C²) between Release/8 and
    √2 × Release, the crest factor held through silence *(M0, to confirm)*. Rejected: a fixed blend
    with a fixed window (attack up to 7.9 × the knob) and the paper's full law (0.18 × the knob on
    pink noise); pure peak stays M3's fallback if the blend earns nothing by ear.
35. **VCA Peak is feed-forward,** the threshold moving as T − 6 dB/R on both detectors, on the
    sample peak *(M0, to confirm)*. Rejected: the core's feedback loop (a capped ratio and an
    approximate Learn for a difference measured knobs calibrate away), no coupling, and an
    interpolated peak.
36. **VCA Auto** is a two-capacitor network, fast = Release, slow = 120 × Release (≤ 20 s),
    C₂/C₁ = 10, its release measured against the reduction when the signal stops *(M0, to
    confirm)*. Rejected: fixed 100 ms / 12 s ignoring the knob, and a floor follower without charge
    sharing.
37. **VCA RMS:** τ = Attack/0.4544, the attack measured from Threshold, and a release limiter of
    10 dB per Release *(M0, to confirm)*. Rejected: an asymmetric power one-pole (it reads sines
    1.4–2.9 dB high).
38. **FET's all-buttons is Ratio's ∞ step, All**: ratio 20, the 4:1 threshold, a 1 ms key
    lag (M3 voices 0.25–2 ms). FET also takes the 1178's threshold offsets (+4, +5, +6 dB), a 1 ms
    pre-hold, Attack and Release 1:1 over the whole knobs, and a dimmed Auto release *(M0, to
    confirm)*. Rejected: a Ratio position after ∞ or a tenth model (frozen-list changes), and knobs
    clamped to the hardware's ranges.
39. **Opto:** feed-forward, following the manual's figures; a light → conductance → divider cell
    with a memory for Auto; the knee from Knee + 12 dB; Release as the time to 50 %; Attack floored
    at 2 ms, its cell constant from a table computed offline; marks Compress 4, Limit 10 *(M0, to
    confirm)*. Rejected: feedback (the p. 11 sentence against the manual's own figures) and the bare
    divider law (a 51 dB knee at 4:1).
40. **Vari-mu:** eq. 4 plus a rise to 20:1 centred 16 dB above Threshold, cap 20; the attack
    calibrated (Φ) with a 0.1 ms floor; Auto as three tiers, 1, 5 and 12.5 × Release (≤ 25 s),
    charged by time under reduction, so several short peaks reach 1.6–3.9 × Release where the 670
    says 5 × *(M0, to confirm; the deviation recorded after the M0 review)*. Rejected: U_r = 12
    (the best 670 fit, but rising too early for the Manley), the delay-free solve (kept as the
    fallback), and per-event charging (it needs an arbitrary peak count).
41. **Upward:** 10 ms RMS, a one-pole attack, the lift coming back at 10 dB per Release, Floor faded
    over 12 dB, Auto slowing the lift up to 5 × *(M0, to confirm)*. Rejected: the core's decoupled
    form in the lift domain, and a constant lift below a boost threshold (it lifts noise).
42. **Diode bridge (1.1):** a one-sided knee, ∞ = 50:1 as the limiter, Auto's slow tier 20 ×
    Release, Gain outside the loop at every Ratio *(M0, to confirm)*. Rejected: two thresholds (no
    parameter for the second), and make-up inside the limiter's loop as on the /J.
43. **PWM (1.1):** the VCA RMS law for the compressor with Clean's crest law for Auto; a limiter 6 dB
    above the knee releasing at Release/2, its Auto following events counted on a 25 ms held level
    *(M0, to confirm; the held level from the M0 review)*. Rejected: a limiter-threshold control,
    the expander (*Open* 2), and counting on the raw peak (two events per cycle).
44. **Pumping (1.1):** a (1 − u²)² recovery reaching unity at Release, 20 ms RMS, Auto at 0.9 of the
    beat period *(M0, to confirm)*. Rejected: an exponential release with a hold, and a cosine curve.
45. **Character's curves:** Warm = tanh with an envelope bias and a 20 Hz high-pass on its residual;
    Iron = leaky flux into a core of residual slope 0.5; Edge = a rounded hard clip (k = 2.5) with a
    Drive-scaled 4 kHz shelf; full scale at the knee at Drive 6; small-signal compensation *(M0, to
    confirm; M3 voices within bounds)*. Rejected: erf and the static diode curve for Edge (darker),
    λ = 0.9 for Iron (it collapses to pulses), and a level-matched compensation for now.
46. **Character's antialiasing:** second-order ADAA in double with tabulated antiderivatives, inside
    4×/2×/1× (`LinearPhaseHalfBand<34>`, `<6>` at 100 dB in Normal), C5 for the droop, and in Normal
    the dry tap as the integer delay; the ultrasonic deviations at 2× and 1× accepted *(M0, to
    confirm; revises Settled 21's first order)*. Rejected: first order (Edge fails) and a second dry
    chain in Normal (+0.43 % of a core).
47. **The 5–12 kHz perceptual gate is calibrated at 60 dB SPL** *(M0, provisional: chosen after the
    results were known; M3 confirms it against Lehtonen et al.'s model)*. Rejected: 8× with
    second-order ADAA, which passes even at 90 dB SPL, at 1.0–1.6 % of a core.
48. **Link to Threshold:** raising Threshold raises Drive, 0.5 dB per dB, stateless, anchored at
    −18 dBFS; the key is the input before Character in both placements *(M0, to confirm)*.
    Rejected: a link relative to the moment it is engaged, and the key after a Pre Character (Drive
    and Learn would feed each other).
49. **The corpus:** AlbumDB, Guitar-TECHS, GuitarSet and VCTK, CC BY 4.0; windows by a written rule
    over levels (the mixes by closeness to their song's median level), levels as recorded *(M0, to
    confirm; the mix rule from the M0 review)*. Rejected: synthesised drum sets (StemGMD, WaivOps),
    3D-MARCo (its archive says NC), and normalised levels.
50. **Learn in CI** runs on 5 s captures of the committed excerpts; the 90 %-of-8 s gate runs on the
    full tier, split by recording, with the excerpts' sources outside any held-out half *(M0, to
    confirm)*. Rejected: committing 8 s excerpts for one gate.

M1, 2026-11-17 (each *to confirm*; `src/dsp/dynamics/NOTES.md` and `src/dsp/models/clean/NOTES.md`
hold the measurements):

51. **The snap waits for its target:** a ballistics state snaps to exactly 0 when it and its target
    are both under 10⁻⁶ dB *(M1, to confirm)*. Rejected: snapping the state alone, which held slow
    attacks towards small targets at 0 for good (the feedback loop at 0 instead of 0.020 dB).
52. **h(ρ) is tabulated as h/(ρ − 1) on 256 points**, within 0.034 % of the exact solve, and reads
    a NaN as its floor *(M1, to confirm)*. Rejected: 64 points of h (0.54 % off near ρ = 1.25).
53. **Clean's release subtracts the RMS half's drag δ** before the h(ρ) solve (Auto's release too),
    δ = b·c·ΔR²·τ_RMS / (2·4.343·D) at D = 10 dB, Ratios under 2 taking Ratio 2's; the floor is
    1.01·Attack/κ + δ, which the Ballistics gate measures against *(M1, to confirm)*. Rejected:
    the blend share falling as Release nears Attack (a hidden coupling), an offline calibration
    table (no more exact off the reference depth), leaving the release long (+45 % at the floor),
    a shorter RMS window (+3 dB on a sine's crests); pure peak (δ = 0) stays Settled 34's fallback.
54. **Stereo details:** Link applies before Range; a linked pair shares what steers its ballistics
    only while Link > 0, so Link 0 % is Unlinked to the bit with Auto release too; a mono bus has
    one detector channel whatever Stereo says *(M1, to confirm)*. Rejected: Range per channel
    before the link, shared steering at every Link (it breaks Link 0 % = Unlinked), and Side on a
    mono bus (silence).
55. **The model interface** (`DynamicsModel`, `src/dsp/dynamics/Model.h`): a model turns a key
    block into a reduction in dB per detector channel and sample (negative for Upward's lift),
    owns its look-ahead windows and reads the tap's glided look-ahead per sample, and offers
    `seed`, `follow`, `settleMs` and `staticReduction` *(M1, to confirm)*. Rejected: linear gains
    (the crossfades and seeds work in dB) and a window owned by the core (models window different
    signals).
56. **Only the model heard runs.** A switch warms the incoming model up unheard from rest for its
    `settleMs` plus the look-ahead window, its one-pole level states normalised for their start
    from rest, then seeds it with the applied reduction and crossfades (Clean: 5·τ_RMS, at least
    50 ms with Auto release; within 8.3·10⁻⁶ dB of an engine that ran throughout). Settled 33 keeps
    its outcome; its "key-only states running all the time" goes *(M1 review, to confirm)*.
    Rejected: every engine following all the time (Clean's follower alone 0.09–0.17 % of a core,
    M2's six about 0.5 %), key-only states shared between models (each windows its own signal),
    and replaying a stored key at the switch (a one-off spike of the whole warm-up in one block).
57. **Switches:** a model or VCA detector switch stays in its lane and blends the reductions in dB
    over 30 ms; a key source, stereo mode or bus width switch warms up a second lane and crossfades
    the audio, seeded channel by channel where the channels mean the same, else with the larger
    reduction, and linked when the lane comes in Linked, so Link 100 % is bit-identical from the
    first sample. One change at a time: a change during a fade waits, one during a warm-up
    restarts or cancels it *(M1, to confirm)*. Rejected: one mechanism for both (a dB blend means
    nothing across matrices), the mean as the seed, seeding a Linked lane channel by channel (2.75 s
    apart below Threshold), and queueing changes.
58. **Key lines run only while a lane hears them;** one heard again starts from rest and the lane
    switched to it waits the latency longer, which fills it. External with the side chain off
    hears the input, as Halite's Settled 143 *(M1 review, to confirm)*. Rejected: both lines
    always running (the side chain's key EQ ran unheard whenever the bus was on) and silence when
    the bus is off.
59. **The key is taken sane:** a NaN or an infinity reads as 0 and the key is clamped to ±10⁶
    (±10 since Settled 100) before the key EQ and the detectors; the audio and the dry path pass what they are given
    *(M1 review, to confirm)*. Rejected: nothing (one +∞ sample crashed the host; one NaN switched
    compression off for good) and sanitising the audio (the plugin passes its input on).
60. **Delays:** Normal delays the audio by round(10 ms·fs) plus Character's integer delay; the
    gain cell multiplies that audio, so the key is read at the whole latency less the look-ahead
    and Listen › Key at the whole latency; the settled tap sits on whole samples *(M1, to
    confirm)*, the gliding one too (Settled 82). Rejected: a fractional settled tap (a Nyquist
    key read 5.46 dB low at 44.1 kHz, 3 ms) and reading the key at the look-ahead's share alone
    (Character's delay would misalign it).
61. **Knob changes:** Threshold, Ratio, Knee, Range and Link fade over 20 ms with the new
    setting's ballistics beside the old, blended on a raised cosine (a change during a fade
    waits, the latest wins); Attack, Release and Auto release glide over 20 ms in log time on a C¹
    cubic; the key EQ's frequencies, Q and gain glide over 20 ms and a pass filter crossfades on
    and off *(M1, to confirm)*. Rejected: a linear parameter ramp (−39 dB at Attack 0.02 ms), a
    blend before the ballistics (−37 dB), Link at once or glided before the ballistics (−44.7 and
    −53.8 dB), time knobs at once (−27.2 dB), per-block key EQ coefficients (−48.1 dB at 10 ms) and
    Off through the band edge (a TPT low-pass nulls a Nyquist key at any cutoff).
62. **After the gain cell:** Gain and Auto Gain's make-up (two 8 ms poles; the make-up of the
    model heading in, at the target curve), Mix linear against the aligned dry path (exact at 0
    and 100 %), Listen (Delta = the aligned input − the gain cell's output), Output, Bypass (20 ms),
    the latency fade *(M1, to confirm)*. Rejected: equal-power Mix (bumps correlated signals),
    Delta after Mix or make-up (it would shrink with Mix, or carry Gain), a per-sample make-up
    from the fading curve.
63. **Meters are peaks since the display last read them** (lock-free) *(M1, to confirm)*.
    Rejected: Halite's per-block values, which a 60 Hz display misses at small blocks.
64. **Decisions at chunk starts, chunks ending at the next decision:** the chain works in chunks
    of at most 256 samples and ends each where a warm-up or a fade ends, so the output is
    bit-identical across block sizes with the settings still and across switches made at the same
    sample *(M1 review, to confirm)*. Rejected: per-chunk countdowns (outputs at blocks 1 and 4096
    differed by 1.06·10⁻³ after a stereo switch) and limiting the promise to still settings.
65. **M1 runs every model on Clean's engine** (`engineFor`), and every gate reports what a build
    cannot exercise (engine-less model slots, switches between them, Floor, Target, Character) as
    "not exercised", decided from `Engines.h` and a flag M3 flips *(M1, to confirm)*. Rejected: a
    Clean stand-in per model (a second engine's cost) and letting those rows pass.
66. **Cost measures:** dB through log2, the peak reduction cached while the window's maximum holds,
    a steady loop without fade or glide checks, the key EQ a chunk at a time with its stages fused
    at rest, the gain's exp in float *(M1, to confirm)*. Rejected: a lower-precision log (the core
    keeps 10⁻⁶ dB).
67. **The feedback loop takes a model's demand** (eq. 4's inverse by default), the reduction its
    estimate subtracts and an output for the linked demand, and a copy of it serves a curve fade,
    as Vari-mu needs; Learn's envelope replay is M3's addition to the interface, and Upward's
    Floor glides like the time knobs *(M1 review, to confirm)*. Rejected: a Vari-mu-only loop (a
    fork of the core) and adding the replay before the gate that tests it.
68. **How BasaltMeasure reads the gain:** the test signal on the side chain and a ±0.25
    constant-magnitude probe on the main bus, so output/input is the float gain at every sample,
    silence included; the measurement code shared with the tests (`tests/support`); its own
    double-precision transcription of the NOTES for pink noise, Auto release and self-tests; raw
    renders on request (`--dump`) *(M1, to confirm)*. Rejected: a gain accessor in the processor
    (measures something else than the output) and hand-computed constants (no pink noise).
69. **The click gate's keys:** two channels 26 dB apart for Link and Stereo, a level at Threshold
    for Knee, tones inside the key EQ's bands (1, 2 and 16 kHz) at the default release, a key gated
    150 ms on and off with Release and Auto release moved 10 ms into each release and measured
    around each move, the internal 330 Hz key held with Release 5 s; a baseline per key reported
    *(M1 review, to confirm)*. Rejected: one carrier on both channels (34 of 98 rows could not
    fail) and holding the tone rows with Release 5 s (Halite's measure normalises by the render's
    RMS, which then sits 24 dB down: −56.7 dB from that alone).
70. **The Ballistics gate's set-up:** attack steps held max(5·(Attack + Release), 10·Attack); Clean's
    Auto rows at Attack 1 ms (b = 0), Ratio 4, bursts held ≥ 1 s, pink noise against the
    transcription's C²; the look-ahead shift gated at every rate *(M1, to confirm)*. Rejected:
    5·(Attack + Release) alone (the attack read up to 0.9 % short).
71. **The Distortion gate** measures THD+N of the 1 kHz sine at 6 dB of static reduction (Ratio 4,
    hard knee), the fundamental fitted over 50 whole periods after 25 attack constants, THD of
    harmonics 2–10 beside it *(M1 review, to confirm)*. Rejected: THD alone (blind to the
    sidebands a moving sample crest makes at 44.1 kHz) and a shorter settling (a drift of 10⁻⁴ dB
    reads as −100 dBc).
72. **The performance budget is gated at 48 kHz per configuration:** a model's budget at its
    ordinary settings, + 0.1 % with the whole key path engaged (Look-ahead 10 ms, every key EQ
    stage, the side chain on); other rates reported *(M1 review, to confirm)*. Measured: Clean
    0.284 % and 0.365 %. Rejected: one figure for every setting (it would take a lower-precision
    log or dropping the RMS half's look-ahead window) and gating the defaults alone (they are the
    cheapest setting).

M2, 2026-11-17 (each *to confirm*; the model NOTES and `src/dsp/dynamics/NOTES.md` hold the
measurements):

73. **VCA's detectors are two engines** of one class, the detector fixed for an instance; the
    detector switch is the lane's model switch (warm-up, seed, 30 ms crossfade) *(M2, to confirm)*.
    Rejected: one instance reading `vcaRms`, which would change detector under the outgoing path.
74. **The key's magnitude is taken sane in the core** (`saneMagnitude`, `KeyPath.h`) for the models
    that read the key's peak themselves (VCA, FET, Vari-mu) *(M2, to confirm)*. Rejected: a copy
    per model.
75. **BasaltMeasure per model:** each gate reads a model's specification (`ModelSpec`) built from
    its own `tests/models/<m>/Reference.h`; VCA's gates run both detectors; levels are on each
    detector's reading; Upward's static grid runs from Floor − 14 dB (amplitude) and its keys sit
    in its lift region; Opto's staircase steps the way its cell settles faster *(M2, to confirm)*.
    Rejected: one Clean-shaped specification with model exceptions in the gates.
76. **Range's attack row by topology:** feed-forward models gate the attack with Range engaged
    against the unclamped one (±10 %); a feedback loop, whose state clamp follows the unclamped
    trajectory until Range, gates a step whose demand passes Range against the knob and reports
    the Range-clamped ratio; Opto (Range on the light) and VCA RMS (the detector's own rise) report
    it *(M2, to confirm)*. Rejected: the same ratio gate for every model (0.25–0.32 × by
    construction on a feedback loop).
77. **Goldens through the chain** at the excerpt's own rate (44.1 or 48 kHz): 0.75 s of the left
    output from 3.5 s, each model at the settings its NOTES name, VCA in both detectors, Upward with
    Floor and look-ahead; the error against what the golden render changes must stay under
    −60 dB (a 0.1 dB Threshold move reads −47.9 dB, float noise −280 dB) *(M2, to confirm)*.
    Rejected: model-level goldens alone (they miss the chain) and a sample-exact comparison
    (compilers differ).
78. **The probe keeps its key source through automation** (`renderKey`): an automated render
    switched the key back to Internal and read the probe itself; M1's model-switch rows were never
    exercised, so nothing passed on it *(M2, fix)*.

M2 gates, 2026-12-04 (decided by the maintainer, each on its GitHub issue):

79. **The Opto's history ratio is gated from Ratio 2.5** (≥ 2 at Knee 6, Release 30 ms … 1 s:
    2.37–9.75 measured); Ratio 2 is a reported row (1.86–1.88, engine and transcription alike). At
    low ratios 10 dB of reduction takes deep light (20 dB over Threshold at 2:1), which charges the
    memory even in half a second: the "how bright" half of the manual's dependence on the previous
    reduction *(decided 2026-12-04, #3)*. Rejected: changing the memory's law to reach 2 × at
    Ratio 2 (the model equals the transcription of its NOTES; the gate was wrong for it).
80. **FET's static curve is gated at 1 kHz and on the carrier; 100 Hz and 50 Hz are reported**
    (`BasaltMeasure static --model fet`, Attack 10 ms, Release 1 s: 1 kHz and carrier 126 rows each,
    worst 0.0003 dB; 100 Hz −0.04 to −0.41 dB over the same grid, 42 rows past ±0.25 dB from 8:1 up,
    −0.29, −0.33, −0.35, −0.41 dB at 8, 12, 20:1 and All; 50 Hz −0.15 to −0.60 dB). The 1 ms
    pre-hold (Settled 38) lets the gain move within a low-frequency cycle: between the held peaks
    the closed loop releases towards the lower demand and the attack wins it back at the knob's
    speed, so the steady reduction reads low. That is the model's ballistics, which *Models* keeps
    ("measured and kept"). The other feedback models keep their 100 Hz gate *(decided 2026-12-04,
    #2)*. Rejected: fixing the model with the core's 5 ms hold, which would make 100 Hz exact and
    take away the in-cycle modulation the reference is kept for.
81. **Rate limits land, and Vari-mu's takeovers are rounded** (`src/dsp/dynamics/NOTES.md`,
    *Clicks*, Landings): a state limited to a rate (VCA RMS's release, Upward's lift-in) lands on
    its target on a 0.5 ms one-pole once it has fallen 0.5 ms of its rate behind, and Upward's
    rise eases out over 0.5 ms where a louder key takes the lift; Vari-mu's r = max(s, m, ℓ) is
    rounded over 0.5 dB and its loop's attack lands on Range. Exact where nothing lags its target
    by more than 0.5 ms of its rate, and settled; Vari-mu with Auto on reads up to 0.035 dB low
    for seconds while a memory charges to within 0.5 dB of the state. Goldens re-recorded for it: `upward-speech`, `upward-piano`, `varimu-mix`,
    the model's `varimu-mix-bus` *(issue #1, 2026-12-11)*. Rejected: smoothing the reduction after
    the ballistics (VCA RMS's ripple and attack gates), a rounded max inside a rate limit (biased
    or crossed within a sample), Vari-mu's rounding one-sided (worse corners, 0.2 dB on the golden
    at 1 dB wide). FET's loop keeps its hard stop at Range (its rows pass).
82. **The look-ahead tap glides on whole samples:** read at the nearest whole sample, it steps one
    sample at a time over the 50 ms glide *(issue #1, 2026-12-11)*. Rejected: the fractional read
    with linear interpolation (M1), which nulls a Nyquist-rate key at half a sample: VCA RMS's
    Look-ahead row read −11.7 dB, Upward's −54.8 and VCA Peak's −59.3 at 44.1 kHz; all pass now.
83. **No accent of Basalt's own** (issue #71, 2026-12-15, the user; supersedes 19): every tool draws with the lane
    palette the kit defines (common/DESIGN.md, *Workbench*, *Lane palette*): the reduction, the threshold and focus in
    the lane's amber, a second stage that needs its own colour (Character, Upward's lift) in the second accent, burnt
    orange; `brand()` gives only the name and version. Olivine is not used.

M3 to M5 (2026-12-25, under the delegation of the build handoff; the user has not seen them yet):

84. **Character as built** (`src/dsp/character/NOTES.md`, *Implementation (M3)*): two wet paths, one running;
    a change of placement or of on and off fills the other for 20 ms, then crossfades over 30 ms. Warm's
    envelope is a 10 ms mean square with a 200 ms release and its bias has a soft corner (c = 0.008); Drive is
    smoothed by two 10 ms poles; ADAA's near-coincident samples use exact expansions *(M3; confirmed 2026-12-25)*.
    Rejected: the single two-speed pole (it reads above the RMS), the straight √ (the slope at rest moved, and
    the transparency gate failed), one smoothing pole (its corner clicks).
85. **Learn runs the plug-in's own model on a key rebuilt from the capture**, 16 samples a millisecond that keep
    the frame's peak and mean square, prepared at 16 kHz (`src/dsp/learn/NOTES.md`) *(M3; confirmed 2026-12-25)*.
    Rejected: an envelope entry point in the model interface (a second path to keep in step for every model),
    8 s of raw key (a slower solve, more memory).
86. **Auto Gain's reference stays −18 dB**: −0.24 LU median on the corpus's tune half, +0.13 LU held out
    (`src/dsp/learn/NOTES.md`, *Auto Gain's reference*) *(M3; confirmed 2026-12-25)*. Its spread is wide (10–90 %: −3.0 to
    +5.6 LU), which the manual says. Rejected: −17 and −16 dB (further from 0).
87. **32 factory presets, set by measurement** on the corpus's recordings of each kind of source, not by ear; each
    asks for a Learn after loading, and stores Target. `SessionSnapshot` (Galena's, its Settled 81) moved to
    `common/plugin/` for the same host-thread save *(M4; the presets to confirm by ear, in 90's pass)*. Rejected: a second copy of it here.
88. **The editor stands on one dB ruler:** levels, timeline, curve and meters share 0 to −60 dBFS at one height, so
    Threshold is one line through the first three (`src/ui/DESIGN.md`) *(M4; confirmed 2026-12-25 on the screenshots)*. Rejected: Halite's separate meter scale, an inset curve, a horizontal histogram.
89. **A padlock beside Mix** keeps Mix through presets and A/B (the preset kit's mix lock, which had no control
    in the workbench) *(M4; confirmed 2026-12-25)*. Rejected: the preset menu alone (the lock's state would not show).
90. **The ear decides later, and has a kit:** `BasaltMeasure listen --out DIR` renders the committed excerpts
    through every model at 3 and 6 dB (loudness-matched), Character at each Drive (raw and matched) and the
    presets. Left to that pass: Character's compensation at the reference level, the Drive link's slope, the
    presets, how fast automated Thresholds follow, Warm's soft tails (96).
    The pass comes before 0.1.0 *(M3; confirmed 2026-12-25)*.
91. **Upward's Drive row in the click gate runs its sines 20 dB lower**, so Character gets the level it gets behind the
    compressors; the limit stays −60 dB *(M5; confirmed 2026-12-25)*. At the usual level Upward's 10 dB of lift saturates the sine
    at Drive 24, and its own edges read −34 dB with nothing moving. A second gated row keeps that level and reads what
    the jump adds over either Drive held still (`clickExcessDb`, shared with the other plugins), limit −60 dB:
    −62.4 dB, and −28 to −38 dB with Drive smoothed over 0.3 ms, so it does hear a click. Rejected: holding the row
    (nothing clicks), smoothing Drive in decibels (tried: no change, the waveform is the reading), the crest against the
    settled render (the first version: it could not fail).

After the reviews of 2026-12-25 (five independent ones: DSP, Learn and state, editor, tests, docs):

92. **A switch of model carries the net level over with Auto Gain on:** each engine keeps its own make-up through the
    fade and the incoming one starts at the applied reduction plus the make-ups' difference
    (`src/dsp/dynamics/NOTES.md`) *(confirmed 2026-12-25)*. Rejected: the incoming make-up at once for both (a dip or a jump by
    the difference). With Auto Gain off nothing changed, to the bit.
93. **Pressing Learn again stops it** *(confirmed 2026-12-25)*. It restarted, so there was no way out but to wait or edit.
    A change of the Key EQ starts the capture over, like the stereo mode and the key source.
94. **FET's Ratio handle moves as a knob does**, not under the pointer *(confirmed 2026-12-25)*: its threshold rises with Ratio, so
    one output level belongs to several Ratios and a 3 px drag could jump from 4:1 to 20:1. The other models keep the
    handle under the pointer.
95. **Levels colours what is acted on** by over 0.1 dB, and the knee's handles stand around the curve's own bend
    (`DynamicsModel::bendDb`), since VCA and FET move their threshold with Ratio *(confirmed 2026-12-25)*.
96. **Warm's quieting of soft tails after loud parts stays** and is in the manual *(to confirm by ear)*: it is what a bias
    that follows the level does. What changed is when silence stops the computing (`src/dsp/character/NOTES.md`, *Rest*).
97. **An unknown text for a choice parameter changes nothing**, and names are read in any case *(confirmed 2026-12-25)*. Rejected:
    the first choice, which a mistyped "optoo" silently was.
98. **Typed numbers go through the shared reader** (`common/plugin/TypedNumber.h`, issue #107, 2026-12-26, to confirm). "4,500 Hz",
    refused before as possibly misread, is 4500 Hz as in the other plugins; so a lone comma before three digits in a dB
    value is also a thousands separator.
99. **An engine keeps the settings it was heard with through a switch** (issue #111, 2026-12-26, to confirm): its parameters, Gain,
    Auto Gain, Mix and Output. What the controls say belongs to the model, key and stereo mode they ask for, so a knob turned
    in the warm-up or the fade is heard with the incoming one, and the incoming one starts at the level heard, its dry part
    included (extends 92). Both engines shared one set, and a preset loaded over Upward burst by up to 21.8 dB. The chain keeps what both
    engines share: look-ahead, key EQ, Character, Listen, Bypass, latency. Rejected: holding only the parameters and the
    make-up (Parallel crush, at Mix 40 % and Output 2.5 dB, still dipped by up to 9 dB) and a key line per engine (the shared key EQ
    costs at most 2.1 dB between factory presets, `src/dsp/dynamics/MEASURED.md`, *Preset switches*).
100. **The key stops at +20 dBFS** (issue #113, 2026-12-26, to confirm), not +120 (59): past that a single broken sample lit Opto's memory
    for more than 10 s. A key at or under +20 dBFS renders as before, to the bit, in every model; one over it reads as +20.
    Rejected: a clamp in Opto alone (after the key EQ, whose high-pass rings on for tens of milliseconds after such a sample),
    a cap on the memory (its light stays bright long enough to fill any cap that ordinary levels need) and +24 dBFS (more left over at a hard knee).
101. **Auto Gain's make-up moves with the reduction it makes up for** (issue #112, 2026-12-27, confirmed by ear the same day against the old make-up): both change on the
    curve's 20 ms fade, and the new setting's ballistics start at the reduction plus the make-ups' difference, as an incoming
    model does (extends 92 to a change within one model). The level then moves only by what the two settings differ. The make-up went ahead on
    16 ms of its own: a jump of Threshold burst by up to 5.8 dB and dipped by up to 11.1 dB on the corpus excerpts, now 0.7 and 2.0 dB
    (`src/dsp/dynamics/MEASURED.md`, *Jumps of Threshold with Auto Gain*). With Auto Gain off nothing changed. Gain, Mix and Output keep their own 16 ms:
    a preset that also changes those within one model can still dip. Rejected: a make-up smoothed by Attack and Release (each model has its own law, Auto Release and memory).
102. **Opto fades Link from the law it is on** (2026-12-27): after a change of Threshold, Ratio, Knee or Range, a later turn of Link faded from the curve
    before that change, a jump of 4.5 dB where the channels were alike and nothing should have moved.
103. **VCA RMS rounds its reduction while the key EQ moves** (issue #1, 2026-12-27, the user's decision by ear): two one-poles of 0.2 ms, never more than
    1.5 dB behind, for the key EQ's glide and 40 ms after it, faded over 5 ms. A move of Bell Gain or Bell Freq put a corner into the gain. With no key EQ move
    every model renders as before, to the bit; during one, a hit can come out up to 1.5 dB louder for about a millisecond.
    Rejected: smoothing always (`src/dsp/models/vca/NOTES.md`, *Clicks*: it moves the ripple and the gated attack times).
104. **The click gate reads four key moves against the settings held still where the crest alone misses** (issue #1, 2026-12-27, the user's decision):
    Key Bell Gain, Freq and Q and Key Internal ↔ External. The limit stays −60 dB and the crest is tried first; past it, the row reads what the
    move adds over either setting held (`clickExcessDb`, as Upward's Drive row, 91). What the detector does on such a key, or the render's loud
    start, reads there with nothing moving. All rows of the six models pass at 44.1, 48 and 96 kHz. Without 103, VCA RMS's Bell Gain and Bell Freq still
    fail, at −31 to −42 dB, so it does hear a click. No row is held any more.

# Galena: Decisions

The decision log moved out of PLAN.md (*Settled*): each entry with its date and reason, numbered as
PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where an entry
and a PLAN.md section disagree, the entry rules. Search it for the area a task touches (`grep -n`)
rather than reading it whole; new entries are appended here.

## Settled

Agreed with the user on 2026-12-04 (three rounds of questions, then the mocks).

1. **Tools lane:** mineral name, Navy workbench with its own accent, free resizing, a `PLAN.md`
   like the siblings.
2. **A loudness tool, not colour.** Memoryless curves only, so the Ceiling holds; colour stays in
   Umber. CLIP's hardware-named modes are not taken.
3. **Modes Hard, Soft, Smooth, Warm**, named by sound, a menu, no Knee knob.
4. **Ceiling 0 … −24 dB, Auto Gain peak-matched and on by default, Output ±24 dB last.**
5. **Sample-peak guarantee** by a fixed safety clip at the host rate after ↓OS; true peak later.
6. **Oversampling:** Live and Render factors (Off–32×, defaults 4× and 16×) and a Filter
   (Linear default, Minimum).
7. **Display:** a scrolling waveform with what is clipped in the accent, a draggable Ceiling,
   clip and output meters, on the workbench kit.
8. **L/R only**, no link, no M/S.
9. **Delta in; no Mix, no Input.** ("No Input" superseded by Settled 108, the user, 2026-12-11.)
10. **Name Galena (`Glna`)**, screened before the code freezes.
11. **VST3, CLAP, LV2, Standalone; mono and stereo; no side chain.**
12. **Plan now, build when the user says.**
13. **Default mode Soft** (recommended Hard, for bit-identity on insert; the user chose Soft).
14. **Every curve reaches the Ceiling exactly at a finite input**: Soft's quadratic knee from
    −6 dB, Smooth's from −12 dB, Warm Soft above and Smooth below.
15. **Delta at the main output's gain** (after Auto Gain and Output).
16. **No factory presets** (recommended eight to ten; the user chose none). The preset manager,
    A/B and undo stay; the list holds Default.
17. **Auto Gain adds exactly −Ceiling dB**, whatever the mode; the knee's peak reduction stays
    part of the sound. (Superseded by Settled 108, the user, 2026-12-11: −Ceiling − Input dB; the
    knee's peak reduction still stays part of the sound.)
18. **Latency constant per Filter choice**, padded to the slowest factor.
19. **A DC blocker (~5 Hz) before the safety clip** (in Warm only since Settled 26).
20. **The build by workflow**, milestone by milestone, when the user starts it.
21. **Whichever of Basalt and Galena reaches its editor first moves the workbench kit** to
    `common/`.
22. **Quality gates:** ceiling, aliasing (limits from M0/M1), bypass and switch clicks, CPU at
    16×, goldens.
23. **Mock canvas before the UI section** (two or three directions).
24. **Layout A · Scope**, approved 2026-12-04, **without the transfer-curve drawing**: the curve is
    not of interest to the user, so no view draws it.
25. **Accent lead-blue cyan** `#6cc4e0` (Dark), kept by the user with layout A.
26. **The DC blocker runs in Warm only**, crossfaded with the mode switch, so Hard, Soft and
    Smooth keep the lane's idle identity (the plan's Open 2, confirmed 2026-12-04).
27. **The oversampled rate is capped at 1.6 MHz**: 32× to 48 kHz, 16× to 96 kHz, 8× at 192 kHz;
    the menus show the factor in effect (confirmed 2026-12-04).
28. **Live, Render and Filter are state, not host parameters**: saved with the session and in
    user presets, not automatable (confirmed 2026-12-04).

Taken by the manager on 2026-12-05 from M0's NOTES (*Proposed changes to PLAN.md*), under the
user's delegation (decide, log the alternatives, report at the end):

29. **The safety clip stays** (Settled 5), and PLAN says what it costs: aliasing gated before it,
    reported after it (NOTES change 1). Alternatives for the user: a look-ahead safety limiter with
    the same guarantee (−39 dBc at 0.67 ms, −59 dBc at 10 ms of look-ahead, gain riding); dropping
    the sample-peak guarantee for an overshoot allowance.
30. **Antialiasing per factor** (change 2): Off the bare curve; 2× ADAA1 after C8; 4× and up ADAA2
    after C5. Alternatives measured and rejected: ADAA1 everywhere (−11.74 dB at 20 kHz at Off),
    ADAA1 with pre-filters (20–28 dB more aliasing), residual ADAA (+10.6 dB overshoot), ADAA1 from
    2× without pre-filters (fails the passband).
31. ***Modes* wording**: an average over an interval or a simplex (change 3); figures stand.
32. **Oversampler: JUCE with hand-specified stages** (change 4). Alternative: `common/dsp`
    cascades extended. (Linear's FIR stages replaced by Galena's own at the same lengths: Settled 121.)
33. **Latency 94 / 93 / 91 (Linear), 7 (Minimum)**, pads in oversampled samples (change 5).
    Alternative: −100 dB stages (T = 86, −95.6 dB rejection).
34. **Residue gate on 20·log₁₀(Σ|h| − 1)** per factor and filter, Warm with the blocker in series
    (change 6, as corrected by the review).
35. **Aliasing limits per mode**, before the safety clip (change 7). Alternatives: Hard's limits
    for every mode; limits per rate.
36. **Delta = L − y** with its own resampler instance (change 8).
37. **DC blocker first order at 5 Hz, Warm only; Warm's bass is safety-clipped** (change 9).
    Alternatives: a 2 Hz cutoff (+1.26 dB instead of +2.76 dB, slower settle); second order (rings).
    Measured in M1: up to +3.45 dB before the safety clip and 0.49c removed, at the start of a 20 Hz
    sweep from silence (NOTES, *Measured in M1*).
38. **The smoothed Ceiling is delayed with the audio** for the curve, the safety clip, Auto Gain
    and Delta's gain; a gate for Auto Gain under automation (change 10).
39. **Idle means nothing over the knee after the pre-filter** (change 11).
40. **Performance budget 1.5 % (4×) / 4.5 % (16×)**, Linear, Warm, Delta off (change 12).
41. **M1 measures a two-pass re-clip** (clip, down, up, clip, down, then the safety clip) against
    the safety clip's residue and aliasing. Adopted only if it lowers the post-safety aliasing by at
    least 15 dB at the default 4× within the CPU budget, keeping the latency per Filter constant;
    otherwise reported and dropped. (The manager's addition; not in the NOTES.)
    **Measured in M1 and dropped** (NOTES, *Two-pass re-clip (M1 study)*): a second Hard pass at c at
    the same factor lowers the worst aliasing after the safety clip at 4× by 6.3–6.4 dB (Linear) and
    1.1–1.2 dB (Minimum), a cheaper second pass at 2× by 6.8–6.9 and 1.2–1.4 dB, three passes by
    8.8–9.4 dB (Linear): each pass only halves the overshoot in dB. Against the rule it also costs
    +0.47–0.82 % at 4× (about 1.6–2.0 % against 1.5 %), doubles the latency (Linear 94 → 175–187,
    Minimum 7 → 13; constant per Filter with pads, still), adds its own in-band aliasing before the
    safety clip (−31.6 dBc at 8 kHz, Linear) and fails the ±0.01 dB passband at 2× (0.0145 dB). The
    look-ahead limiter of Settled 29 stays the user's alternative. (M1)

Taken in M2, step 1 (the kit move, 2026-12-10), under the user's delegation:

42. **The kit is `common/ui/workbench/`, namespace `myzel::workbench`, an INTERFACE target
    `MyzelWorkbench` on `MyzelUi`, linked by a workbench plugin's own CMake** (one line in
    `plugins/halite/CMakeLists.txt`); other plugins build unchanged. Alternative: a `WORKBENCH` option in
    `myzel_add_plugin()`, or the kit inside `MyzelUi` for every plugin. (M2, to confirm)
43. **A plugin supplies `brand()`**, declared in the kit and defined once per binary in its UI sources
    (as `Theme::palette()`): name (wordmark, settings file), version, and the accent per theme (`fill`,
    `text` the ink, `edge`, `tint`; `focus` is the ink). Calcite breaks "one plugin per binary"
    (`CalciteTests` links Tap and Switch): it defines one `brand()` in a source both targets list, and
    `userSettings::windowSize (editor)` keeps the two editors' sizes apart in the one settings file; the
    header's wordmark widens for a name longer than Halite's. Alternative: name and accent passed to each
    part at construction, or a `Controller` virtual. (M2, to confirm)
44. **The accent tokens are named for the kit:** Halite's `essFill` / `essText` became `accentFill` /
    `accentText` in the kit and in Halite's code (pixel-identical); `removedEdge`, `selectedTint` and
    `focus` come from the accent; Harsh (`harshFill`, `harshText`) stays Halite's, in a `Tokens` derived
    from the kit's. Alternative: the kit keeping Halite's names, or a second "deep" accent in the kit.
    (M2, to confirm)
45. **A kit `Controller`** (the generic half of `HaliteController`: parameter access, gestures and undo
    steps, the status line's help and messages, the UI-changed signal) with three virtuals a plugin
    fills: `help (id)` (default: the kit's texts for the header's parts, so a plugin need not copy
    Halite's), `step (id)` (default a fortieth), `modeSummary()` (default none).
    Alternative: free functions each plugin defines at link time, or callbacks on each part. (M2, to confirm)
46. **The `Header` takes the bypass parameter ID and an optional latency read-out
    (`setLatencyText`, which shows and lays it out at any time)**; without it the read-out is hidden and
    not laid out (Galena shows latency in the toolbar). Alternative: the read-out
    always there, or a config struct. (M2, to confirm)
47. **`DisplayToolbar`, `MeterStrip` and the Timeline's drawing stay in Halite:** their content is Halite's
    (tabs, legend, zoom, freeze, sidebar; In, Out and a two-band Cut). Galena copies and adapts them from
    the kit's widgets, as *Shared infrastructure* already said for the meter strip. Alternative: a
    configurable toolbar and an N-meter strip in the kit now, built before a second user exists.
    (M2, to confirm)
48. **`Dialog` is its own file** (`Dialog.{h,cpp}`, split from `StatusLine.h`), since Galena's layout has
    no status line but needs dialogs. Alternative: keep it in `StatusLine.h`. (M2, to confirm)
49. **The fonts move with the kit** (`common/ui/workbench/assets/fonts`, `MyzelWorkbenchAssets`), and the
    licence writer (`installer/common.sh`) adds the kit's OFL for every plugin whose CMake links
    `MyzelWorkbench`; `NOTICE` says so. Alternative: each workbench plugin bundling its own copy.
    (M2, to confirm)
50. **The kit defines the family kit's `Theme::palette()`, `look()` and `studio()`** for workbench plugins,
    from its tokens (Halite defined them before); their `accentDeep` is now the accent fill instead of
    Harsh's, which nothing draws. Alternative: each workbench plugin defining them. (M2, to confirm)
51. **`Widgets` moved whole**, the band pill, solo and switch included (Halite's look for them stays in its
    `DESIGN.md`). Alternative: band pill and solo kept in Halite. (M2, to confirm)
52. **The filled button's progress strength is the kit's `theme::progressRemainderAlpha`** (Halite's
    `learnRemainderAlpha`, 0.45). Alternative: keep the Learn name in the kit. (M2, to confirm)

53. **Exact knee shortcuts in ADAA.** When a whole interval (first order) or simplex (second order)
    lies in one knee, the mean of the quadratic is taken in closed form; the ε fallbacks stay for the
    rest. Alternative: only NOTES's all-linear and all-clipped shortcuts. (M1)
54. **Delta's decimator is a second JUCE instance run down only**: L − y written into its last stage's
    buffer, then `processSamplesDown`. Alternative: a full up and down pass (NOTES, *CPU*), or a copy of
    JUCE's half-band design in Galena. (M1) (Since Settled 121 a second resampler of either kind, L − y
    written into its `top()` buffer, then `down()`.)
55. **Engines and Delta's decimators warm up unheard before they crossfade in** (their impulse tail
    under 10⁻⁵ of the L1 norm: 136–147 host samples Linear, 239–289 Minimum), and after a Filter change
    before the fade-in; a switch asked for during a crossfade waits for it to end. Alternative: crossfade
    from reset, hearing the filters' start-up. (M1)
56. **Delta's DC blocker starts from minus the main blocker's state.** Alternative: from 0, a seconds-long
    DC settle in Warm's Delta. (M1)
57. **The DC blocker always runs and is crossfaded in and out over 20 ms with Warm** (Settled 26 stands:
    the other modes hear none of it, exactly). Alternative: started when Warm is chosen, a DC step. (M1)
58. **The mode crossfade's weight is interpolated per oversampled sample; a mode switch during one waits
    for it.** Alternative: the weight held per host sample; a three-curve mix. (M1)
59. **Input sanitising:** the clip takes samples past ±1000 (+60 dBFS) as ±1000, ±inf included, and NaN
    as 0; within ±1000 bit for bit. Bypass's dry path is the raw input. Alternative: no cap; zeroing only
    non-finite samples; ±inf as 0 too. (M1)
60. **Internal blocks of at most 256 samples, cut at every event** (a warm-up's or fade's end), so the
    output does not depend on the host's block size. Alternative: decisions per host block. (M1)
61. **The safety clip is a compare and a sign copy**, so denormals pass under DAZ. Alternative:
    `std::clamp` (zeroes them, breaks the idle identity). (M1)
62. **`JUCE_DSP_ENABLE_SNAP_TO_ZERO=0` for Galena**: JUCE's IIR stages zero small states at every block's
    end, which made Minimum depend on the block size; `ScopedNoDenormals` covers denormals. Alternative:
    keep it and give up block-size independence for Minimum. (M1)
63. **Minimum's D(M) is the group delay at 100 Hz of each engine's measured impulse response**, once per
    process; Linear's is exact. Alternative: an analytic group delay of JUCE's polyphase allpasses. (M1)
64. **Every engine the rate allows, both filters, is built in `prepare` and kept across prepares**, each
    pad split into whole host samples and the rest in oversampled samples. Alternative: the active filter
    only (a Filter change would allocate). (M1)
65. **The feed is columns** of 32 host samples (doubling above 50 kHz) in a ring of 2¹⁵ atomic columns
    (Halite's `HopHistory`): latency-aligned input, kept and output extremes, RMS, c; the Clip meter is
    the column's input peak over kept peak. Alternative: a sample FIFO reduced in the editor; the safety
    clip's residue as the Clip meter. (M1, M2 to confirm)
66. **The measurement tap is a virtual `SafetyClipProbe`** called per internal block and channel, null by
    default. Alternative: copies into buffers the chain owns. (M1)
67. **Auto Gain on/off is a 20 ms raised-cosine crossfade of the gain between 1 and 1/c.** Alternative: a
    one-pole on the gain. (M1)
68. **The budget is tightened to 1.3 % (4×) / 3.7 % (16×)**, Linear, Warm, Delta off, as Settled 40 and
    NOTES change 12 asked of M1: the product's worst measured figures (1.17 / 3.32 % at load average
    4.7–5.1, against 1.08 / 2.95 % at the quietest) plus about 10 %, the margin the first budget had over
    the study code. Alternatives: keep 1.5 / 4.5 % (as first built in M1, before the review); the
    measured figures plus 25 % (1.5 / 4.2 %). The automated Ceiling, which costs more, has its own budget
    (Settled 80). (M1)
69. **The clicks gate reads Basalt's third difference against steady renders** (NOTES, *Gates*): a
    switch's |Δ³| beyond twice the steady renders' within two samples, a Ceiling sweep against the
    render of input/c at 0 dB; events upstream of the safety clip with its removal put back, Bypass,
    Delta and Auto Gain on the output. A clipper's steady output has corners far above −60 dB, and a
    smooth upstream change moves the safety clip's. Alternatives: Basalt's absolute crest on a
    programme under the knee (cannot exercise a mode switch); a residual against an ideal crossfade;
    reading before the safety clip (misses Delta, Bypass and the Filter change's level). (M1)
70. **The curve reads the Ceiling per oversampled sample**, on the line between host samples at the up
    path's exact delay (NOTES, *Ceiling automation*, as built). Held per host sample at a rounded delay
    it lagged Auto Gain's and the safety clip's by up to 0.63 samples, so every Ceiling ramp stepped the
    gain at its ends (sweeps −51.4 dB against −60). Alternative: held at the rounded delay with only Settled
    71 (sweeps −90.5 dB; the gain still lags c by 0.6 samples in a ramp). (M1)
71. **The Ceiling smoother is followed by a 1 ms moving average**, so its ramps bend instead of stepping
    in slope (the band-limited audio and the host-rate Auto Gain read such a step differently); exact
    once settled. With Settled 70, Ceiling sweeps read −89.4 dB worst. Alternatives: a raised-cosine ramp
    (steps in slope at every retarget), a one-pole (never settles on the exact c). (M1)
72. **The aliasing limits on the resampler's stop band come from the product** (limits superseded by
    Settled 121): Hard 16× and 32× −107;
    Soft, Smooth, Warm 8× −107, 16× and 32× −108 dBc (the M0 rule on M1's full grid; NOTES, *Aliasing*,
    as built), as NOTES foresaw; the curve's limits stay. M1's resampler floor reads −110.9 dBc at 16×
    (Linear, 48 kHz) against the study's −114.0. Alternatives: keep −111 (fails by 0.08 dB, and passes
    CI at 44.1 kHz by 0.06 dB); raise the resampler's stop band (cost, latency). (M1)
73. **A perf row that fails above load average 2 is void** (Agate's rule); a pass stands; the load is
    printed beside every figure. Alternative: fail regardless (this machine runs at 3.5–5). (M1)
74. **Eight goldens:** every mode at 4× Linear and 16× Minimum, each excerpt twice, −9 dB Ceiling,
    Auto Gain on, 0.75 s of the left channel from 3.5 s (Basalt's format and −60 dB tolerance), and the
    output bit-identical across eight block sizes. Alternatives: every factor (×3 the files), stereo
    whole excerpts (×13 the size). (M1)
75. **The corpus is Basalt's four AlbumDB excerpts, copied** (overheads, bass, vocal, a full mix;
    1.5 MB, CC BY 4.0), so Galena's tests do not depend on another plugin's folder. Alternative: read
    Basalt's corpus by path. (M1)

76. **The Ceiling smoother's value is held on its target's side** (`min` while rising, `max` while falling)
    before the 1 ms average: JUCE's float multiplicative ramp drifts past its target before it lands, by up
    to 3.5·10⁻⁵ relative at 48 kHz and 2.0·10⁻⁴ at 192 kHz (hundreds of float ulp; NOTES, *Ceiling
    automation*), which after the average put c and the output up to 6.7·10⁻⁶ over a 0 dB Ceiling at
    192 kHz (the M1 review's finding; `ChainTests` now checks c and the output against the Ceiling asked
    for at 44.1–192 kHz).
    Alternatives: a smoother in double; a ramp computed in dB from its start; clamping c to the current
    parameter only (would cut a downward ramp's start short). (M1)
77. **The Ceiling's own glide is gated** (the clicks gate, *Ceiling glide*): a gain ride on a −40 dBFS
    programme under every knee with Auto Gain on and the Ceiling stepped 0 / −24 / −6 / −12 / 0 / −18 /
    −3 dB, by Basalt's absolute crest (−60 dB); and the c the clip used against the steps asked for: 99 %
    of each step in 15–25 ms, no sample turning back beyond 2 ulp, |Δ³ ln c| at most twice |ln step| /
    (20 ms · 1 ms in samples²), both read from the step's first sample, so their windows straddle its start
    (the M1 audit). The ceiling gate ties c to the parameter (Settled 76). Shown to fail with
    the 1 ms average removed (crest −40.7 dB, Δ³ 49×) or the smoother at 5 ms (5.7 ms, Δ³ 5.2×). The
    sweep rows of Settled 69 check alignment only. Alternatives: an Auto Gain off sweep against steady
    renders (the clip's corners move between the steady renders' and are read instead of c); the crest
    row alone. (M1)
78. **The perf gate's crossfade row times only the blocks that ran two engines** (`ChainStatus::enginesRun`,
    a warm-up or a crossfade in the block) against twice the 16× figure; averaged over a switching cycle it
    was mostly one engine. Alternative: the worst single block (noisy under load). (M1)
79. **A factor crossfade's dip near 20 kHz is reported, not gated** (clicks gate, Minimum): −0.05 dB
    worst (15 kHz, 2× → 4×, 44.1 kHz), as the steady engines' phase difference there (≤ 12°) predicts;
    Linear's engines are the same delay (≤ 0.004 dB, their passband). Alternative: a gate (−0.5 dB) on a
    figure this far from audible. (M1)

80. **The perf budget covers an automated Ceiling too: 1.5 % (4×) / 4.0 % (16×)**, Linear, Warm, Delta off,
    the Ceiling moving every block (a 1 Hz triangle 0 to −24 dB), gated beside the still Ceiling's 1.3 /
    3.7 % (the M1 audit: the automated row measured 1.31–1.33 % at 4×, over 1.3 %, while only reported).
    Measured 1.26–1.33 % and 3.53–3.61 % at load average 3.1–5.0; the budget is the worst plus about 10 %,
    as Settled 68. Alternatives: one budget for both at the automated figure (gives up the tighter
    regression guard on the common case); Settled 68 stated as covering a still Ceiling only (leaves a
    normal use uncovered); making the automated path cheaper (a DSP change, not needed for the budget). (M1)

Taken in M2 (the editor, 2026-12-11), under the user's delegation. Settled 42–52 (the kit move) stand as
taken: the editor is built on them unchanged, one additive kit change apart (89).

81. **The session a host thread saves is a published copy of the tree; the parameters and the oversampling
    state come from their atomics** (*Open* 3). `SessionSnapshot` (`src/plugin/`; since Basalt's M4 `common/plugin/`) listens to the APVTS state
    tree and, after every change on the thread that made it, publishes a deep copy, swapped in under a lock that
    guards the swap alone. `getStateInformation` (any thread) never reads the live tree: it copies the published
    tree, writes every parameter's value from the parameter (as the APVTS's own flush does) and the version (until issue
    #101 also `osLive`, `osRender`, `osFilter` from `OversamplingState`'s atomics; the copy holds them already), so the bytes are those of
    `sessionState::write` at rest (`SessionSnapshotTests`: at rest, after a preset with text values, after
    undo, after a restore). The safety is structural: the host's thread never touches the live tree, only a
    published copy no one writes. The concurrent case in the tests (a host thread saving in a loop while the
    message thread sets Live, Render and Filter, loads presets, switches A/B, undoes, redoes and writes UI
    state: every save parses, holds six parameters and in-range oversampling values) is a stress smoke test, not
    a proof: it was not shown to fail on the old path, and no ThreadSanitizer run was made. Presets, A/B and
    undo keep writing the tree on the message thread, unchanged. Alternatives: Halite's `latencyMode` pattern (atomics only, written into the tree in
    `getStateInformation`), which needs the shared preset manager to carry non-tree state (a `common/plugin`
    change); a Galena lock around every tree write, which the shared writers (preset manager, A/B, undo) do not
    take; `MessageManagerLock` in `getStateInformation` (a deadlock where a host saves from the audio thread's
    neighbour while the message thread waits on it). (M2)
82. **Light's accent: fill `#5fbcd9`, ink `#0f6f8f`, the removed part edged in the ink, tint `#e9f4fa`; Dark's
    tint `#1c2a3a`, no edge.** The ink measures 4.99:1 on Light's canvas, 5.50 on the surface, 4.68 on the
    track; the fill 1.9:1 on the canvas, so it is an area only and the removed part carries the ink as its
    edge (Halite's N7). Alternatives: a darker ink `#0e6a88` (5.4:1 on the canvas, further from the Dark hue);
    Dark split too (its single accent is 7.0–9.7:1 on every ground, no need). (M2)
83. **The window: default 920 × 560, minimum 720 × 420 (760 × 420 since Input: Settled 114), maximum 3840 × 2400, compact below 480 px tall**
    (header 40, bar 112, discs 60 / 46: the kit's compact sizes); ⚙ › Window size S 800 × 488, M 920 × 560,
    L 1150 × 700, XL 1380 × 840 (the default × 0.87, 1, 1.25, 1.5). The meters keep 84 px, the toolbar's
    "OVERSAMPLING" title gives way first, the bar's cells spread with 40 px ends (12 at the least).
    Alternatives: Halite's sizes (960 × 576 up, too wide for one scope and a bar); compact at 600 px as Halite
    (Galena's bar fits whole down to 480). (M2)
84. **Help is a card, not a status line and not the kit's tooltip** (*UI*: "M2 decides"): after 0.6 s of
    hover or keyboard focus a raised card shows the control's name and sentence beside it (above a control in
    the bar, below elsewhere, following the pointer over the scope and the meters); leaving, a press, a menu or
    a dialog takes it away; it never takes the mouse and assistive tech reads the controls' own descriptions.
    Galena's own (`src/ui/HelpCard`), driven by `HelpHost` and the frame clock. Alternatives: a status line
    under the control bar (28 px off a 420 px window's scope, and the mock has none); the family kit's
    `TipWindow` (a different look from the workbench's); a kit card now, before a second plugin needs one. (M2)
85. **The scope's drawing.** Linear amplitude, 0 dBFS 10 px inside the edges; labels 0, −6, −12 (−18, −24
    where they keep 13 px apart) at the right on a backing of the canvas; the louder channel each way; **a pixel
    column shows at least the 40 ms of records up to its end** (one period of 25 Hz: each half of the scope
    draws one sign's extremes, so a shorter window misses a low note's peaks; the review measured 20 ms drawing
    a comb of 20–25 px notches at the programme's 41 Hz bass, and the self-test's steady 30 Hz sine drew a top
    edge 26 px uneven then, flat within 1 px at 40 ms; reaching back rather than centred keeps an attack where it
    happened); the core is the RMS over the column's records; **the removed part only where the input passed the
    mode's knee start `t · c`**, from the kept peak to the input's (a resampler's reshaping of a peak under the knee is not a
    cut, and drew accent slivers on a quiet programme before); input over 0 dBFS runs into the margin. The
    Clip meter reads the same rule. Alternatives: a dB scale (the mock and CLIP are linear); the max RMS
    record as the core (it filled the peak on drums); every kept-to-input difference as removed; a 20 ms
    centred window (the comb); 35 ms (covers 29 Hz, not a 5-string's low B or an 808 under it); interpolating
    between half-wave peaks (no step per period, but a column would depend on records outside its window). (M2,
    the envelope from the M2 review)
86. **The Ceiling's lines are the Ceiling parameter, not a control of their own**: either line or the chip
    grabs within 5 px, the drag starts after 3 px, one gesture and one undo step; the line follows the pointer
    (the height maps to the dB whose amplitude lies there, mirrored below), Shift a fifth as far, a
    double-click resets; the scope is a picture to assistive tech and no Tab stop. The lines sit at the
    parameter's value, not the smoothed `c`, so they move with the hand. Alternatives: relative drags as the
    knobs (the line would leave the pointer); the scope as a second accessible Ceiling slider. (M2)
87. **Bypass draws the removed part at 40 %, and dims the Clip meter the same way (its bar and hold line at
    40 %, its read-out `secondary`); Delta changes nothing in the scope.** In Bypass the chain still computes the
    kept signal, so the scope and Clip show what Galena would take, quieter. Alternatives: no removed part in
    Bypass (hides what the Ceiling does while comparing); Clip at full strength in Bypass (the meter would say
    clipping happens while nothing is clipped: the M2 review); Delta drawing only the removed part (the scope
    would change meaning under a monitoring switch). (M2)
88. **Meters:** Clip over 24 dB (Ceiling's range), released at 30 dB/s, the hold a line in the full ink
    (4.68:1 on Light's track; at 70 % it was 2.80:1, under a mark's 3:1) and the read-out (the most since a
    click); Out 0 … −48 dBFS, peak falling 20 dB in 1.5 s, RMS over 300 ms, the hold a line and the read-out
    (the higher channel's); one bar for a mono bus; a click resets that meter's hold; bars at 30 Hz at most,
    figures ten times a second. Alternatives: Clip's read-out as the reduction now (unreadable
    on drums); Halite's −60 dB Out scale (Galena's output sits near 0 dBFS). (M2)
89. **The kit's `RingKnob` gains `setArcOrigin`** (additive, default 0, the old drawing path unchanged):
    Output's arc grows from 0 dB at the top either way. Halite's 33 and Calcite's 24 snapshots pixel-identical
    before and after (`tools/ui_diff.py`), both self-tests PASS. Alternatives: a Galena copy of the knob
    (`RingKnob` is final; the copy would drift from the kit). (M2)
90. **Auto Gain's read-out is the gain for the current Ceiling at all times** ("+6.0 dB", exactly −Ceiling; −Ceiling − Input
    since Settled 116),
    in `text` while on and `secondary` while off: what it adds, or would add, readable either way (4.5:1 or more).
    The lamp is the ink when on, `zeroLine` when off, and says which. Alternatives: "off" while off (the mock;
    hides what switching it on does); `faint` while off (2.3–2.8:1, too faint for a figure meant to be read:
    the M2 review). (M2)
91. **The oversampling fields show the factor in effect; the menus tick the choice and note the cap**
    ("32×  (16× at 96 kHz)"); Filter reads "Linear" / "Minimum", its menu the latency of each; the latency
    read-out `1000 · T / rate` ms, one decimal, two under 1 ms, in a box as wide as its longest reading so a new
    latency moves no field (the M2 review: it moved them 7 px). The labelled field (`FieldButton`) and the lamp
    button are Galena's: the kit takes them when a second plugin needs them (as Settled 47). Alternatives: the
    field showing the choice with a capped mark; the latency in samples. (M2)
92. **The scope's window is UI state `scopeWindow`** (float seconds, 1 … 10, default 3; the menu offers 1, 2,
    3, 5, 10 s; a value that is not a number reads as 3, out of range clamps), saved with the session, no undo
    step. Alternatives: a user setting (the window is a session's view, as Halite's zoom); a free field. (M2)
93. **Mode is the kit's segmented well, its segments as wide as their text** (the mock's 72 px each would
    make the bar wider than a 720 px window allows beside the discs); "Mode" captioned under it as the knobs'
    labels; Delta is the kit's latched `ToolButton`, checkable to assistive tech. Alternatives: a Galena
    segmented control with fixed segments. (M2)
94. **The snapshot tool draws a menu with the look's own menu drawing**, under its field: a JUCE pop-up
    does not stay open on a headless display without a window manager. Its scenes are deterministic (the M2
    review found the real pointer hovering Output and stealing the help card, and vblank mixing wall-clock
    frames in): the pointer is parked off the window, vblank does not drive the frame clock in the tool, and
    the help-card scenes fail when no card shows; two runs give the same bytes. Alternatives: a window manager under
    xvfb (another tool to install); no menu screenshots. (M2)
95. **The editor's budget is Halite's: under 5 % of a core at 200 %** (frame clock and the parts' repaints in
    the image timing), and nothing repaints while no audio comes, or only silence (Settled 97). Alternatives: a
    real-window timing as Halite's (needs a 2560 × 1600 screen; the image timing is the gated figure there
    too). (M2)
96. **The scope's history keeps how it was clipped** (the M2 review): `ScopeModel` marks each record, as it reads
    it, with whether its input passed the knee of the mode then (each side) and whether Bypass was on, and the
    scope draws each record by its marks; Mode and Bypass are no longer part of the scope's cache key, so a
    switch draws the new columns only. A column's removed part is dimmed unless a record that cut in it was read
    with Bypass off. The marks are the mode and Bypass a frame after the audio (the editor's reading), which is
    as close as the scope's columns resolve. Alternatives: redraw the whole history under the new setting (a
    switch from Smooth to Hard erased cuts Smooth made, and Bypass dimmed what was clipped before it); carry the
    mode in the feed's columns (a DSP change for a display detail). (M2)
97. **A host feeding silence repaints nothing once the window has scrolled clear** (the M2 review: a stopped
    transport kept the scope scrolling a blank picture at 60 fps, about 1.4 % of a core at 200 %). `ScopeModel`
    keeps the newest record with any extreme over −90 dBFS (`silentBelow`, under a tenth of a physical pixel on
    the tallest scope at 200 %); while it is older than everything the drawn image shows, the scope asks for no
    repaint: a window of silence scrolled over silence is the same picture. When audio returns, the image
    catches up (one full redraw if it fell a whole window behind). Self-tested with silence playing.
    Alternatives: narrowing Settled 95 to "no `processBlock`" and stating the silent cost; stopping on exact
    zeros only (a dithered or denormal-noise silence would scroll on). (M2)
98. **The knobs' keyboard focus ring is open at the bottom like their track** (`RingKnob::setOpenFocusRing`, a
    kit option that defaults off): the kit's full circle crossed the read-out under both knobs (the audit, scene
    `20-focus`). The arc runs the track's 270° at the full ring's radius, in `focus`, 1.5 px; it ends above the
    read-out at every size. Self-tested: everything from the read-out down paints the same focused and
    unfocused, at 1x and 2x, and fails with the full ring. Halite's knobs have the same crossing; the option
    is theirs to take. Alternatives: change the kit's default (fixes Halite too, but changes Halite's drawing,
    outside Galena's remit); move the read-out lower (taller knobs than the kit's grid). (M2) Corrected by issue
    #46 (2026-12-11, Halite's Settled 170): "at every size" did not hold, since on the compact rail the 46 px knob's
    arc cap reached about 0.7 px into the read-out (the check ran at the default size only; it now runs on both
    rails), and the arc at the full ring's radius left the knob's box at the top, cut off at 12 o'clock. The arc
    now lies midway between the track and the disc, the kit's only focus ring, and the option is gone.

Taken in M3 (the docs and checks, 2026-12-11), under the user's delegation:

99. **macOS ships the AU too**, beside VST3, CLAP and the Standalone: `myzel_add_plugin()` adds AU on Apple for
    every plugin and the suite's macOS installer packs it (`installer/macos/formats.sh`), so Settled 11's "AU
    later" is now; the release notes and the README say so, untested by hand like the rest of macOS.
    Alternatives: the docs without AU (wrong: the installer ships it); a `NO_AU` option in the shared CMake to keep
    it out (shared code for no gain). (M3)
100. **The manual's CPU figures are NOTES *As built (M1)*'s product table** (48 kHz stereo, one core, best of
    three, Warm, Delta off, every factor and filter), the automated Ceiling from the perf gate; the README quotes
    the gate's ranges against the budget. Alternatives: the gate's ranges in the manual (harder to read); a fresh
    perf run (the machine at load average 3–5; the gate's figures are the reference). (M3)
101. **The README takes the siblings' user-facing form** (what it is, the modes, controls, then *For developers*:
    how it's built, Status with the `Version` line `tools/release.py` rewrites, building, testing with
    clap-validator, measuring, references) and links no `PLAN.md` (gitignored: a dead link on GitHub).
    Alternative: the developer-first README of M0–M2 with the link. (M3)
102. **Root `CLAUDE.md`'s Galena row reads "workbench editor; unreleased"**, as Calcite's, until 0.3.0 is tagged;
    the docs column gains `docs/MANUAL.md` and `docs/RELEASE_NOTES.md`. Alternative: Halite's released wording now.
    (M3)
103. **Galena joins 0.3.0 by `tools/release.py prepare --bump halite=patch --no-render`**, a0837b6's decisions
    replayed (Halite already 0.2.1, Cerulean, Mulberry and Umber unchanged, Calcite new): it wrote only the
    changelog intro's link; the rest of *A plugin released for the first time* by hand. Its `installer/plugins.tsv`
    blurb: "A clipper: shaves the peaks off at exactly the Ceiling, in four modes". Alternatives: everything by
    hand (the tool's own output is the reference); a blurb naming Auto Gain (longer than the siblings'). (M3)
104. **The website demo is drums and bass, Ceiling −6 dB in each mode, then Delta** (`tools/demos/galena.json`): the
    Umber stems, 48–60 s (the window with the most hits within 6 dB of its peak), the input at −20 LUFS so its
    peak (−0.24 dBFS) stays under full scale and Ceiling −6 clips up to about 6 dB; Soft, Hard, Smooth and Warm with
    Auto Gain, loudness-matched by `make.py`, so the notes say what matching hides (5.5–5.7 LU louder than Dry at
    the same peak); Delta at the dry's gain with Auto Gain's +6 dB, its peaks already level with the dry's (more
    would lower the whole demo, `make.py` trims together). Alternatives: −18 LUFS as the others (the input peaks
    at +1.8 dBFS); `match: false` on the modes to show the gain (the louder version would win); Delta raised 6 dB
    (every version 6 dB quieter). (M3)
105. **The site card shows `01-default` at 2× in Light, with the Dark switch; the social preview puts one lane per
    row** (Cerulean, Umber, Mulberry; Halite, Calcite, Galena at 2× Dark) and reads "De-essing · Clipping · Reference
    A/B". Alternatives: `03-ceiling-low` (no 2× render); a third row (too tall for the 640 px card). (M3)
106. **The release notes' Linux row says glibc 2.35**, as the root README: the installer builds on Ubuntu 22.04
    (`release.yml`); the 2.38 of part 1 was this machine's local build. Alternative: no glibc figure, as Calcite's. (M3)
107. **The M3 reviews' fixes stay in the docs.** Auto Gain, Delta and Bypass are documented as taking Return, which
    is what the kit's `HelpedButton` does (JUCE's `Button`); Space is not added to the kit (shared code, every
    workbench plugin's self-test and ui_diff), and `common/DESIGN.md`'s "Space / Return" for the kit's buttons is
    left for that change. Idle identity is claimed with the Ceiling and Output at 0 dB, what the tests check, not
    "or Auto Gain off" (untested at a lower Ceiling). Delta's level is given as arithmetic (peak/Ceiling − 1 after
    Auto Gain), measured only at −6 dB (the listening kit). The demo notes keep the plugin's figures (5.5–5.7 LU),
    not the MP3s' (about 5.1–5.4 LU). Alternatives: Space in the kit's buttons; re-rendering the demo with
    different notes. (M3)

Decided by the user on 2026-12-11 (Input, Auto Gain, Learn), reversing Settled 9's "no Input" and 17; the
rest taken under the user's delegation:

108. **Input, and Auto Gain undoes Input and Ceiling** (the user, 2026-12-11): Auto Gain assumed the input
     peaks at 0 dBFS, so on a bus peaking at −10 dBFS a −6 dB Ceiling clipped nothing yet added 6 dB.
     **Input**, host parameter `input`, −24 … +24 dB, default 0, 0.1 dB steps, linear in dB as Output, before
     the clip, a small disc knob like Output with a bipolar arc from 0 dB; **Auto Gain = −Ceiling − Input dB**,
     so the output's peaks land where the input's were, only denser, and Bypass compares at the same peak; off,
     the output is the clipped signal at Input's gain (Input as drive); **Learn** as *Controls* says. The
     guarantee becomes: before Auto Gain and Output, no sample of the Input-scaled signal exceeds the Ceiling.
     **As built** (`src/dsp/clip/NOTES.md`, *Input: the effective Ceiling*): clipping g·x at c is g times
     clipping x at c / g, so Input and Ceiling fold into one effective Ceiling **c' = c / g** on the raw input
     through the existing curve, ADAA, safety clip, DC blocker and Delta; after the safety clip the gain is
     **1/c** with Auto Gain on and g with it off (Settled 67's crossfade now between g and 1/c), then Output.
     At Input 0 dB the chain is bit for bit the one before (goldens and identity tests unchanged).
     Alternatives: 1/c' after the clip, as first proposed (every clipped bus at 0 dBFS, not at its own peak:
     the user's −10 dBFS bus would come out at 0 dBFS); scaling the input by g before the engines (a multiply
     per sample, the input's sanitising then relative to Input, no gain in exactness). (Input)
109. **`input` has version hint 1 and comes first in the host's order**, before `ceiling`, as the signal flows:
     Galena was never released (0.3.0 not tagged), so no session, preset or automation lane knows another
     order or hint; an older state or preset without `input` loads with 0 dB (the session's missing-parameter
     defaults and the preset manager's). Alternatives: hint 2 (the rule for a parameter added after a
     release); `input` appended last (the host lists the controls out of signal order). (Input)
110. **c and g glide separately and c' is their quotient**: each through the Ceiling's glide (20 ms
     multiplicative ramp held on its target's side, then the 1 ms average: Settled 71, 76), c' = c / g per host
     sample, c' delayed to the curve and the safety clip, c and g to the gain after it (Settled 38, 70), so g · c'
     never passes c through any move (c' a float step down where the quotient's rounding would: Settled 117). Alternatives: one glide on c' and another on g (g · c' leaves c
     while both move, so the Input-scaled signal could pass the Ceiling with Auto Gain off); a one-pole on g
     (never lands on exactly 1, so Input back at 0 dB would not be bit-transparent). (Input)
111. **The scope's feed is on the Ceiling's scale**: its input and kept extremes are stored times g, each
     sample by the g it was clipped with, and its `ceiling` is c, so the scope draws the Input-scaled signal
     against the Ceiling line with no change in the editor (`src/dsp/feed/NOTES.md`). Alternatives: the feed
     carrying c' and g for the editor to scale (two more fields, and every reader must apply them). (Input)
112. **Learn's measurement is the processor's `LearnPeak`**: the raw input's sample peak before Input and the
     chain's sanitising, the louder channel, a running maximum; a reset is a request the audio thread serves
     at its next block (`learnPeak()` reads 0 until then); NaN counts for nothing, ±inf as 1000;
     `params::inputForPeak` gives the Input (−peak dB rounded down to 0.1 dB, Settled 118; ±24 dB, nothing under
     −60 dBFS). The
     editor owns Learn's state, gesture and end. Alternatives: Learn reading the feed's columns (latency-aligned
     and Input-scaled, so it would undo Input, and the ring keeps 21.8 s); a true-peak reading (the guarantee is
     sample peak, Settled 5); the editor exchanging the peak atomic itself (races the audio thread's store). (Input)
113. **The gates take Input**: the ceiling gate's automated rows gain Input stepping over its range, alone and
     0.125 s apart from the Ceiling's steps; the Auto Gain gate reads −Ceiling − Input dB (0 dB off) over both
     ranges in 0.1 dB steps and a grid, the output peak under Ceiling and Input steps, and, with Auto Gain off
     and Input stepping, the output under the Ceiling (the row that catches a g out of step with c': 1.50 × c
     with g read T early); Delta also at Input +7.5 dB, Auto Gain off; the clicks gate Input sweeps (Auto Gain
     off and on, against the render of the input over c', times c' with it on) and an Input glide group as the
     Ceiling's. Alternatives: Input switches against steady renders (a glide moves the curve's corners between
     the steady renders', as a Ceiling glide does: Settled 69). (Input)
114. **The control bar runs in the signal's order, Input and Learn first; the minimum window is 760 × 420**: Input,
     Learn, Ceiling, Mode, Auto Gain, Output, Delta, and Tab the same. Input is the kit's small disc as Output (arc
     from 0 dB, open focus ring, "+4.5 dB" read-out, "Input" under it); Learn the kit's latched `ToolButton` with the
     word, 24 px tall, 2 px right of the Input disc's 72 px cell and level with the disc's centre, so it sits clear
     of the read-out under the disc and reads as Input's. The six cells at full size need 744 px (ends 12, gaps 8),
     so 720 px no longer holds the bar: the minimum width is 760 (the scope keeps 644 × 218 at 760 × 420; Settled
     83's 720 superseded; the ⚙ sizes from 800 wide are unchanged). Alternatives: Learn under the Input disc (28 px
     under its label at full size, 22 compact: no room for a button); Learn in a cell of its own with a caption
     (wider still); the compact layout below 760 px wide too (small discs in a tall, narrow window); 64 px knob
     cells (8 px of slack at 720, none for a font's difference); hiding Delta's caption when narrow. (Input)
115. **Learn in the editor** (`GalenaController`, src/ui/DESIGN.md, *Controls*): a press resets the processor's
     peak and opens one host gesture on Input; each frame writes `inputForPeak (learnPeak())` when it differs from
     Input by 0.1 dB or more; the gesture's end records the whole Learn as one undo step of its own (Settled 119),
     and a Learn that sets nothing leaves no step. It ends on a second press, the editor closing, a hand on the
     Input knob (its binding ends Learn before its own gesture, and Learn's button closes a burst of the knob's
     wheel or arrow steps before it opens its own: no overlapping gestures on one parameter), undo and redo (Settled
     119), and anything else moving Input (a preset, A/B, the host), read as Input differing from what Learn last
     wrote. Another control edited while it listens leaves it listening. Alternatives: ending Learn on any other edit (one step always, but Learn would stop as the user
     turns the Ceiling while playing the loud part); writing Input only when Learn stops (no knob moving while it
     listens); a parameter-gesture listener for the ends (undo, presets and the host move Input without a gesture).
     (Input)
116. **Auto Gain's read-out is −Ceiling − Input dB** (`params::autoGainDb`), rounded to 0.1 dB with its sign, the
     minus typeset ("+6.0 dB", "−4.0 dB"), "0.0 dB" with no sign at zero; `text` while on, `secondary` while off as
     Settled 90. Alternatives: the Ceiling's share alone (the user's complaint: it reads +6 dB while the output
     stays where the input peaked); "−0.0 dB" for a gain that rounds to nothing. (Input)

117. **g · c' never passes c** (review of the Input change): c' = c / g rounds to the nearest float, so on 5 703
     of the 115 921 static 0.1 dB Ceiling × Input pairs (never at Ceiling 0 dB) fl(c' · g) came out one float ulp
     over c (+1.1·10⁻⁷ relative) with Auto Gain off. `GalenaChain::quotientCeiling` takes c' one float step down
     wherever c' · g > c; one step always suffices (it puts c' under c / g, so the product rounds to c at most),
     and at g = 1 it never fires, so Input 0 dB stays bit-identical. The guarantee is exact again on the
     Input-scaled signal; the gates read ≤ c with no tolerance. Alternatives: keep the quotient and qualify the
     guarantee as "to one float ulp below 0 dBFS Ceilings" (a guarantee with a footnote); a `while` loop (never
     needs a second pass). (Input, review)
118. **Learn rounds Input down to the 0.1 dB step**: `floor (−peak dB · 10 + 10⁻³) / 10`, so the learned peak
     lands at 0 dBFS or up to 0.1 dB under it, never over: at a 0 dB Ceiling in Hard the loudest peak is not
     shaved, and with Auto Gain on the output peak never sits under the bypassed one by the rounding. The 10⁻³
     of a step (10⁻⁴ dB) keeps an exact −10 dBFS, read through log10's rounding, at +10.0 dB rather than +9.9.
     Alternatives: round to nearest (the peak up to 0.05 dB over 0 dBFS); no tolerance (an exact −10 dBFS could
     learn +9.9). (Input, review)
119. **Learn's undo step is its own, recorded when it ends; undo and redo end it first.** The recorder records a
     gesture when it ends, so Learn's writes reach the history only at its end; `stopLearn` opens a new transaction
     before closing the gesture whenever Learn wrote, so an edit made while it listened (Mode, a Ceiling drag, a
     preset that leaves Input) is a step of its own before Learn's, and one undo takes back only Learn's Input.
     Ctrl/Cmd+Z, Ctrl/Cmd+Shift+Z, Ctrl/Cmd+Y and the header's Undo and Redo end Learn before they act, so an undo
     while it listens takes back what it set (and a redo after a Learn that wrote finds the redo history cleared,
     as after any edit). Learn's button closes the Input knob's open burst (400 ms of wheel or arrow steps) before
     it opens its gesture. When a preset, A/B or the host moves Input during a Learn that wrote, Learn's step holds
     Input from before Learn to the new value; one that wrote nothing joins the edit that moved Input. The header
     offers Undo while a Learn listens with Input moved from where it started, an empty history or not, and greys
     Redo then; a Learn back at its start holds no step (the recorder keeps only a gesture that moved its
     parameter), so neither changes (issue #49, 2026-12-11; until then Undo was greyed through the first Learn of
     an empty history). The kit's `Controller` has `undo()`, `redo()`, `canUndo()` and `canRedo()` hooks, which
     the header's buttons run and read in its per-frame update (a repaint only on a change); `GalenaController`
     overrides all four, and the keys call the same two. Alternatives: opening the transaction at Learn's first
     write, as first built (the review showed a Mode edit inside a Learn swallowed the whole Learn into Mode's
     step); Learn's own `UndoableAction` performed at its end (the same result, a second path beside the
     recorder); ending Learn on any edit (Settled 115's alternative); for the header, Galena's editor enabling Undo
     after the kit's update (greyed and lit again every frame, a repaint each time) or a header option holding an
     extra "can undo" function (a second source beside the controller, which carries the plugin's hooks). (Input,
     review)
120. **The scope keeps 0 dBFS at the edge when Input is raised**: an Input-scaled signal over 0 dBFS (Input as
     drive, Auto Gain off) runs into the 10 px margin and stops at the edge, as any over did before (Settled 85);
     the Clip meter reads how deep the clip goes (24 dB scale). A fixed scale keeps the Ceiling's lines and the
     grid still while Input turns, so turning Input up shows the signal growing into the lines. Alternatives: a
     scale whose top follows Input (or the Input-scaled peak) up to +24 dBFS, with labels to match (the Ceiling's
     lines would move as Input turns, every Input move would redraw the whole history, and the Ceiling drag's
     mapping would shift under the pointer); a dB scale (Settled 85). (Input, review)
121. **Linear phase runs Galena's own half-band FIRs** (`clip/HalfBand.h`; issue #47): equiripple
     (Parks–McClellan) at the lengths JUCE's design gives the same specification, 159 taps at transition
     0.045 and 31 at 0.25, so every delay, pad and T is unchanged (Settled 18); stop bands −116.1 and
     −136.5 dB against JUCE's −109.5 and −87.2 (the inner stage's at its stop edge; −136.8 above 0.396, where
     audio folds at stage 2). Why M1's floor sat 3 dB above the study's: not float
     (JUCE in double reads within 0.02 dB), not the window, but the pad. At 12 kHz the up-sampler's image,
     intermodulated by the curve, and the down-sampler's alias of the third harmonic land in one bin
     (fs − 3f), and their phase follows the pad modulo M: 12 kHz reads −116.8 … −110.9 dBc over the pads,
     the product's 27 at 16× the worst, the study's 0 a phase that half cancels (NOTES, *The stop-band
     floor*). With the new stages the floor reads −117.1 dBc worst at 16× and −117.5 at 32× (Linear,
     Hard; −114.0 in the study, −110.9 in M1), and the limits by the M0 rule: **16× and 32× −114 dBc for
     every mode; 8× Soft −110, Smooth −108, Warm −110** (Hard's 8× and every limit the curve sets
     unchanged). Minimum keeps JUCE's IIR. The four 4× Linear goldens re-recorded (an intended sound
     change). Alternatives: keep JUCE's taps and record M1's figure as right (the limits
     stay −107 / −108); longer stages (deeper still, but more latency against Settled 18). CPU still to be
     measured on a quiet machine. (#47)
122. **The kit's buttons take Space as well as Return** (issue #45, 2026-12-11; supersedes Settled 107's "Return"):
     `HelpedButton` clicks on Space, as the family's `LampButton` does, so Learn, Auto Gain, Delta, Bypass and the
     header's and toolbar's buttons agree with `common/DESIGN.md`; the manual says Space or Return. Galena keeps
     no Space of its own. Alternative: correcting `common/DESIGN.md` to Return.
123. **The website demo is a song of its own, Ceiling −9 dB** (the user, 2026-12-11; supersedes Settled 104's
     source and depth): −6 dB on Umber's stems was too subtle to hear once matched in loudness, and the site
     already played that song. AlbumDB's "No More Mr Nice Guy", raw kick, snare, overheads and bass, 30–42 s
     (the most hits within 6 dB of the window's peak, every part playing; its peak 17.9 dB over its loudness),
     the input at −20 LUFS (peak −2.1 dBFS), Input +2.1 dB as Learn would set it, Ceiling −9 dB: Soft, Hard,
     Smooth and Warm play 7.9, 8.2, 7.5 and 7.7 LU louder than Dry at the same peak before matching; Delta
     at the dry's gain lowered 9 dB (Auto Gain's +9 dB taken back off), so it plays at the level it has in the
     dry, about 13.7 LU under the others; at Auto Gain's level it would peak over the dry and lower the whole
     demo. Matched, every version plays at −19.0 LUFS (the Dry's peak sets the trim). Alternatives: −12 dB
     (9.6–10.3 LU; rendered, the user chose −9); a stereo master (already limited, the peaks 8–9 dB over the
     loudness); Karma's drums (its piano is Cerulean's demo).
124. **Galena draws with the lane palette** (issue #71, 2026-12-15, the user; supersedes Settled 25 and 82): the
     lead-blue cyan sat in the Navy canvas's own hue family and turned the window cool and close to monochrome, so
     Galena read as another product than Halite. No tool keeps a colour of its own, the header's cube included: the
     removed part, the Ceiling, the Clip meter, Learn, Delta and focus take the lane's amber and its Light split
     (common/DESIGN.md, *Workbench*, *Lane palette*). Every contrast pair Galena draws is one of the kit's.
     Alternative: the cyan kept as Galena's identity (one colour per tool).
125. **The help card grows into its manual section with F1** (issue #74 of #65, 2026-12-16; the maintainer's
     brief, extends Settled 84): the small card is the small state; F1 grows it in place into the kit's manual card
     (common/DESIGN.md, *Workbench*, *The manual card*); F1 again or Full manual ↗ opens the section online; every
     control's right-click menu offers "<Name> in the manual", ⚙ › Help a Manual ↗ link. `ManualMap.tsv` lists every
     help ID.
126. **How Galena's small card leads to the grown one** (issue #74, 2026-12-16; chosen while building it, **awaiting
     the maintainer's review**): the small card stays mouse-transparent (Settled 84) and gains a last line,
     **Manual ›** and the F1 keycap, that says what F1 does, not a link; it stands aside while the grown card is
     open. Mode links its *Controls* row with *The four modes* under See also, since that section's five-column
     table reads on the card as one line to the full manual. The scope and the meters are displays the card may
     cover, off the pointer's spot or their top edge, where nothing beside them holds a card with its section.
     Alternatives: a clickable small card (it would take presses meant for the scope and the knobs under it); Mode
     linking *The four modes*; the card never covering the scope, compact instead.
127. **Typed text goes through the shared reader** (`common/plugin/TypedNumber.h`, issue #107, 2026-12-26, to confirm): Mode
     takes its names in any case and keeps its place on any other text. A lone comma before three digits ("4,500"), refused
     before, is a thousands separator as in the other plugins.

# Mulberry: Decisions

The decision logs moved out of PLAN.md (*Deviations from this plan*, *Settled (2026-11-11)*): each
entry with its date and reason, numbered as PLAN.md, the NOTES and the code cite them. Kept local
beside PLAN.md (.gitignore). Where an entry and a PLAN.md section disagree, the entry rules. Search
it for the area a task touches (`grep -n`) rather than reading it whole; new entries are appended
here.

## Deviations from this plan

Decisions taken while building, each with its reason. PLAN.md's sections describe the plan as
settled; where they and this list disagree, this list is what the code does.

1. **Ⓜ is a re-bound knob, not one shared normalised parameter.** Its three meanings are
   parameters already: Width (also on the Advanced deck), Dual's `timeRight` / `noteRight` (which
   the plan freezes) and `steps`. One shared parameter would have duplicated Width and Right
   time. Ⓜ re-binds like Cerulean's synced Pre-delay; each meaning keeps its own automation lane.
2. **Note values are Mulberry's own (`dsp/NoteValues.h`), not moved from Cerulean.** Cerulean's
   note enum (14 values, frozen in its sessions) and Mulberry's 21 values share no indices; a
   shared helper would have changed Cerulean's frozen table or added a mapping for nothing.
3. **Feel moves the output heads only.** The feedback taps stay at Time, so the loop keeps its
   period and Feel shifts every echo by the same amount (echoes at nT + Feel), as the plan's
   "pushes or drags every echo" asks.
4. **Groove on Loop with more than one head is ignored.** The heads are fixed on the tape; their
   spacing is the rhythm. With one head selected, Groove works as in Single.
5. **Hold release** lets the held loop decay by the feedback gain per cycle (as a sample loop,
   not through the machine), while the machine, whose input was cut, takes over again.
6. **Diffuser.** Four Schroeder allpasses of whole-sample lengths (0.43–1.49 ms); the feedback
   reads move earlier by their total delay, so Diffuse 0 is an exact delay and Diffuse never
   moves the echo time (fractional allpass lengths through cubic Lagrange cost 0.036 dB per pass
   at 1 kHz). Below 3.7 ms the loop is that much longer than Time.
7. **Loop Low/High Cut Off is an exact bypass** (the filter is blended out), so Off never shifts
   the echo time; between Off and a cutoff the blend ramps over 20 ms.
8. **Every routing change crossfades the tap plan** (20 ms, eased) instead of starting a new slot;
   weight-only changes (Width, Cross-feed, step levels, Ping-Pong ↔ Single routing) ramp the
   weights per sample. Machine and preset changes use the slots (Trails).
9. **Clean adds its limiting after the fact.** The sample is written as recorded; the residual
   tanh(x) − x is computed at 8x on a linear-phase path (Kaiser half-band FIRs) and added to that
   sample 39 samples later, so the loop's linear part stays exact and the limiting is
   alias-free (−106 dBc at Drive max). An IIR-oversampled clip would have put its phase (+3
   samples of group delay at 16 kHz per pass) into every repeat; a linear-phase path on the
   written sample would have delayed it past Time's 1 ms. Feedback reads wait for the limiting
   (≥ 46 samples back), so below 46 samples plus the diffuser's 3.7 ms the loop is a little
   longer than Time. tanh replaces the Padé approximant (whose clamp left foldable harmonics).
10. **Tape losses live in the 2x record path.** Bertram's losses depend only on the recorded
    wavelength, so they are applied when the tape is written, at the speed then, instead of at
    every playback head: one set of filters per line instead of one per read, the same response.
11. **Tape loss fits miss the 0.3 dB gate** against the closed forms (0.55 dB, 1.03 dB where a
    corner sits in the matched/bilinear blend zone; loop/NOTES.md). The per-repeat gate, which
    compares with the filters as built, passes at 0.001 dB.
12. **Every saturating record path is unnormalised with slope ≤ 1** (a Padé-residual record amp,
    the JA core's describing-function expansion divided out, Bucket's transfer, Oil Can's tube
    stage), so trails at 100 % decay at every level; the cost is that a runaway builds from the
    loop's small-signal gain only (seconds, not a burst).
13. **Loop's head field is ×2.0** (from 1.4). A dark loop's runaway from a click builds slowly
    (its peak follows the low end, +1 dB a pass); hotter into the core it reaches its ceiling
    inside the gate (peak change 1.45 dB, gate 1.5). Loop saturates a little earlier at playing
    level (THD at −12 dBFS 0.84 %, from 0.74 %).
14. **Bucket's taps come from the target clock**, not the gliding one (taps from the gliding
    clock jumped); the clock glides and wobbles per sample. When the clock runs low for the
    filters, the loop's gain summed over aliases and images exceeds 1 at some frequency; the
    device output is scaled by that excess (`imageExcess`, cached per 0.5 % clock change), so a
    trail at 100 % decays: long times on a short chip are a little quieter.
15. **Bucket's compander** uses one expander per output bus, and the expander never undoes more
    than the compressor did one Time earlier: a full compander inside the loop otherwise pumped
    itself into oscillation below 100 %.
16. **Rack reads whole words** at Wobble 0 (linear interpolation between words lost top end per
    pass); with Wobble the address moves between words, linearly. Its glide gate is measured
    against the steady floor of its own grain (quantisation and images dominate an absolute
    crest).
17. **Oil Can** is a `TapeMachine` with a non-magnetic record path (tube stage, no JA core, no
    emphasis), an aperture loss as its "gap", charge leakage over each pickup's dwell
    (30 / (1 + 3 Oil) s) and a belt-driven drum transport. Its gates run with one pickup
    (Brushes 0): a cluster is a deliberate comb.
18. **The tape record path runs at 8x** (Loop, Reel, Oil Can). Measured one stage at a time:
    at Drive 0 the aliases came from the Jiles–Atherton core at 2x (H11–H13 folding about
    88.2 kHz; an all-linear path was at −130 dBc); at Drive max from the record amp's clipped
    harmonics, boosted by the pre-emphasis into the head and the core (at 8x: amp alone −103 dBc,
    amp and head −64, the core alone −44). The interpolated playback is not a source (Clean's
    moving reads at nominal Wobble: −107 dBc). The fixes: the nonlinear part at 8x (IIR
    half-band cascade), the record amp's bandwidth (a 4-pole low-pass: 24 kHz, Loop 16 kHz),
    the pre-emphasis boost levelling off at 12 kHz (no effect on the linear response: the
    de-emphasis is its exact inverse), and a core solver fit for 8x (Deviations 23). Outside the
    gates' settings, Reel at 7.5 ips fully under-biased still aliases at −75 dBc at Drive 0:
    the under-biased loop's own switching (wide hysteresis, c 0.55) has harmonics past 8x.
19. **Pattern CPU** is met by trimming every read rather than sharing reads (each step reads its
    own place on its own line): steady entries skip the plan gain, output reads add into two
    buses, tape heads keep the positions of their sample pair (one lookup per step), a direct
    ring read, rounding without the C library, four running sums in the sinc, and a wear
    dropout looked up once for both lines.
20. **Studio echo graph:** Pattern steps are draggable, as on the panel; the Time and Feedback
    handles the plan sketched were not built (Time and Feedback are the first sliders under the
    graph).
21. **47 factory presets** (Utility 3, Slapback 5, Tape Echoes 7, Analog 6, Digital & Lo-Fi 6,
    Rhythmic 8, Dub & Runaway 6, Ambient & Diffuse 6; the Drum's five added in M5; 52 with
    Delta's, Deviations 48). Voiced by measurement and the snapshots,
    not yet by ear (M5 listening pass).
22. **Panel geometry** (src/ui/DESIGN.md): the 4 × 2 block kept, at a 112 px column pitch; the
    centre narrowed (machine keys 92 px, Time Ø160) to make room. (Every key is 67 px since
    Delta, Deviations 48.)
23. **Mulberry solves the shared Jiles–Atherton equations with its own solver** (`TapeCore`):
    the Langevin function tabulated (cubic Hermite, within 1e-10), midpoint (RK2) sub-steps of
    at most 0.2 in field, both lines in lockstep so the processor overlaps them. Umber's RK4
    solver in `common/dsp/JilesAtherton.h` is untouched. At 8x it costs less than RK4 did at 2x
    (Loop 4.1 % against 4.9 %).
24. **Drum's Time is its last head**, not its first (Loop's Time is head 1). The heads read at
    1/4 … 4/4 of Time: with Sync they land on the note's subdivisions, and the memory never holds
    more than Time (four heads at 1 × … 4 × Time would need 16 s at a 4 s Time).
25. **Groove on the Drum** works only with head 4 alone and Swell 0 (one head at Time feeding back
    alone), as on Loop with one head. Otherwise the heads are the rhythm.
26. **Drum's head bump sits at a 40 mm wavelength** (20 Hz at 300 ms). At 8 mm its contour loss
    took 1.2 dB per pass off 125 Hz, and the runaway from a click was still rising 2–5 dB per 2 s
    at 10 s whatever the head field (2.0 … 3.6); with the low end flat it settles (0.76 dB).
27. **Drum is Machine index 6**, appended to the frozen choice list; the panel (3 over 4 keys,
    the bottom row narrower: 67 px) and the studio list (rows at a 28 px pitch) show the machines
    in `machineOrder` (electronic (3), then mechanical (4), `MachineInfo::kind`), not in index
    order (4 over 4 at one width and a 24 px list pitch since Delta, Deviations 48). The Machine
    choice parameter's normalised values move with the longer list; Mulberry has not been
    released, so no session holds the old ones.
28. **Clean's Reverse, as built** (machines/clean/NOTES.md): windows are at least 1 ms and at most
    about 6.4 s (the 13 s memory holds a reversed read's 2 × window plus a seam; Groove's fraction
    2 at 4 s would need 16 s); on the host grid a window is anchored in beats, so a tempo change
    moves its end with the beat and needs no seam, while a start, jump or loop re-aligns through
    one; a seam starts only once the new read has left the sinc's 6-sample minimum delay. A jump
    that keeps the window's start (a loop over whole windows) keeps the window without a seam;
    a tempo slow enough to stretch a window past the memory re-aligns it through a seam rather
    than capping it off the grid. A host grid that is not finite or outside 20 … 999 BPM (the
    synced notes' range) is ignored: the windows run free. B snaps to 0 below 0.5 % and to 1
    above 99.5 %, where the read-out says Off and Reverse. The seams are equal power, so a
    steady tone swings +2.7 / −7.5 dB inside the 20 ms seam, depending on its phase over 2 W
    (kept; machines/clean/NOTES.md). Part way (B between 0 and 1) every output read is read
    forward and reversed. Paired reads of the two lines (`readPair`) brought Pattern 16 at B 0.5
    from +2.24 % to +1.48 % added (best of three; single measurements +1.48 … +1.71 %), so
    Pattern's allowance with Reverse part way is 2 % (Performance budget, decided 2026-12-06).
    Single stays within its 2 % (1.63 %). Old sessions and presets with the pitch
    Shift's "off" (B 0.5) open half reversed (Settled 2).
29. **The Drive stage's 39 samples come off the output reads** (Drive stage). A read floors at the
    sinc's 6-sample minimum delay, so an echo closer than 45 samples to the input lands at 45:
    Time 1 ms at 44.1 kHz (44.1 samples) comes 0.9 sample (20 µs) late, and so do Pattern steps
    that close. Every other Time, at every rate, lands within 0.1 sample. Shorter half-bands would
    shrink the delay but let more aliasing through.
30. **The 120 % square stress is bounded at +20 dBFS**, not +6. With Drive in the loop the gate
    ran at +24 dB, and the 1/Drive make-up after the loop turned the runaway down by 16–23 dB;
    at Drive 0 dB (the old default) the same stress already peaked at +3.8 … +18.2 dBFS (HEAD
    before #25, per machine). The loop no longer sees Drive, so every setting runs at that level
    now: the gate checks the loop stays bounded, not how loud a runaway with a square wave on
    top gets.
31. **Aliasing is gated at Drive 5**, not 10. With first-order ADAA at 8x, through the chain
    (7 kHz at −1 dBFS, 44.1 kHz), Drive 10 (+36 dB into the circuit) aliases at −62 dBc on Clean
    (Desk), −73 on Loop (Class A), −74 on Oil Can and −78 on Drum (Valve), −64 on Reel; Drive 5
    at −82 (Clean), −81 (Loop), −91 (Oil Can), −82 (Drum). Meeting −80 dBc at Drive 10 would take 16x
    with ADAA and double the stage's cost; at +36 dB the aliases sit under a wall of harmonics.
    Drive 10 is reported, not gated. **Reel misses at Drive 5** (−74.6 dBc): Clean, on the same
    circuit, measures −82.1, so the rest is Reel's record path on the stage's third harmonic at
    21 kHz, near Nyquist at 44.1 kHz. Kept; open (Open 4).
32. **The Drive jump gate compares with a level ramp.** At −60 dBFS the circuit is linear and the
    make-up turns into a level step of 11–20 dB; Bucket's compander answers any such step with a
    −38 dB crest, the stage or not. The gate is that the jump is no worse (+3 dB) than the same
    step applied as a gain ramp on the input, or the −60 dB floor: on every machine the two
    measure within 0.3 dB of each other except Drum (−62.9 against −65.4), so the stage adds no
    click of its own.
33. **User presets keep their Drive number.** Sessions convert (state version 2, A/B slots too);
    the preset format version is 2, but a user preset saved before it opens with its old dB value
    read as the knob (a +6 dB preset opens at Drive 6), as Clean's Reverse did with B (Settled 2).
    Factory presets are rewritten.
34. **The stage costs 1.0–1.3 % of a core** (stereo, 48 kHz, any Drive above 0; 0.006 % at
    Drive 0), not the 0.6 % targeted: the half-bands run both channels at once with the
    symmetric taps folded (1.95 % before), and the rest is the 16 antialiased curve evaluations
    per stereo sample at 8x, with the filters around the curve at 8x too (Desk's second shelf
    the most, 1.3 %). A 4x residual would about halve it, at an aliasing cost not yet measured.
    1.1 % accepted 2026-12-07; the refit (35) added about 0.2 % on Desk. The budgets
    (Performance budget) hold at Drive 0 and rise by 1.4 % above it.
35. **The fits miss some first targets** (`MulberryFit report`, at −12 / 0 / +12 dBFS, 100 Hz –
    5 kHz). Refitted 2026-12-07 with more structure, as decided: a symmetric curve mixed into
    each (odd harmonics without even ones) and, for Desk, a second low shelf in cascade (its
    transformers' cores: Umber's Desk is 11 dB dirtier at 40 Hz than at 100 Hz at 0 dBFS, alike
    at −12 dBFS). Before → after:

    | Circuit | THD (gate 2 dB) | H2 (3 dB) | H3 (3 dB) | Loudness curve (0.5 dB) |
    |---|---|---|---|---|
    | Desk | 2.9 → **2.85** | 5.2 → **3.2** | 3.0 → 2.8 | 0.54 → **0.76** |
    | Class A | 1.3 → 1.2 | 2.0 → 2.6 | 5.1 → **3.1** | 0.84 → **0.88** |
    | Valve | 0.7 → 0.7 | 0.7 → 0.8 | 3.1 → 2.2 | 0.2 → 0.2 (squash 0.2) |

    Valve now passes everything. Desk follows the lows far closer (40 Hz at +12 … +36 dBFS
    within 1–4 dB of THD, where one shelf was 10 dB off), but still makes 100 Hz at 0 dBFS 2.8 dB
    dirtier than Umber's, and its loudness curve bends 0.2 dB further. The loudness curve is how
    the circuit compresses, not how loud the echo comes back: the make-up is calibrated on the
    stage itself. Class A's misses are its blocking (over 100 ms after a +18 dBFS hit; the fit
    dips 0.6 dB) and H3 at 0 dBFS by 0.07 dB over. A parallel core branch (its own shelf and
    curve, the residuals summed) was tried for Desk and dropped: both residuals take the linear
    part away, so at high drive they cancel the signal. Multi-start Nelder–Mead from the
    earlier fits; `DriveTables.h` records each fit's error.
36. **Bucket takes the Drive stage's lead from its clock** (machines/bucket/NOTES.md): the
    clock runs for Time less the 39 samples, so the output taps stay at fixed stages through a
    Time change; converted to buckets at the target clock the lead moved the taps 7 buckets on
    a 300 → 450 ms jump, a −38 dB click. The feedback taps sit the lead further down and move
    with the clock, as for the diffuser's delay. Pattern steps scale the shortened chain: a step
    at fraction f comes (1 − f) × 0.8 ms late. The machines get the lead as
    `MachineSettings::outputLeadSamples`.

37. **Reel's trails may rise 1 dB** over their first window (the other machines 0.5 dB), decided
    2026-12-07. A Pattern trail at Feedback 100 % (stability corner 11, diffuse 0.42) rises
    0.75 dB, then ends 5.3 dB down. The record stages now always run at their nominal level;
    before #25 the same corner rose 0.75 dB at Drive 0 dB too and passed only because it had
    picked −11.9 dB.
38. **Rack's Drive loudness gate is ±4 dB at Drive 10** (the others ±3.5 dB). The make-up is
    calibrated on the stage alone; Rack's band-limited echo drops the harmonics Drive 10 makes,
    so pink noise comes back 3.50 dB down (the hit 2.05). It was 3.20 with the first fits; the
    refit's Desk (35) makes more upper harmonics. `driveLoudnessAtTenDb` in
    `tests/support/MachineGates.h`.
39. **Bucket on Desk: the Drive loudness gate is ±4.5 dB at Drive 10** (issue #40, a circuit
    other than Bucket's own). Pink noise comes back 4.22 dB down (the hit 2.13), for Rack's
    reason (38): the make-up is calibrated on the stage alone, and Bucket's band-limited echo
    drops the harmonics Desk makes at Drive 10 (on Class A, its own, 2.57). Every other
    combination meets the general gate (Drive circuits under Measured status).
    `driveLoudnessAtTenDb` in `tests/support/MachineGates.h`.
40. **Two circuits other than the machine's own alias above −80 dBc at Drive 5** (issue #40):
    Clean on Valve −77.1 dBc, Reel on Class A −76.7 dBc; their gate is −76 dBc
    (`aliasLimitDbc` in `tests/support/MachineGates.h`). The cause is not traced: Valve meets
    −80 on Oil Can, Loop, Reel and Drum, and Class A on Clean, Oil Can, Loop and Drum, so it is
    the pairing, as Reel on Desk (31). The fits and the 8x residual stay as they are; Drive 10 is
    reported, not gated.
41. **Delta's clocked domain runs at every clock** (decided 2026-12-09), where the plan had
    Holters–Parker only at low clocks and an interpolated, CIC-decimated path above. Per tick at
    the 2 MHz cap it costs 3.76 % (Delta's bound 4 %), 2.21 % at the defaults (budget 3 %), and
    stays exact: one structure, validated once.
42. **Delta's loop normalisation adds a codec trim** to Bucket's image excess (decided
    2026-12-09): c(f) = 0.5 / (1 + (f / 400 kHz)²) + 0.05 + 0.75 / (1 + (f / 100 kHz)⁴) dB,
    0.07–1.3 dB over the clock range (0.17 at the defaults). Re-encoding adds grain power on every
    pass; without it the loop at 100 % grows by up to +0.22 dB per pass (the prototype, 128–437
    kHz, ADAPT 0), so a trail would not decay. The third term is from the C++ stability case
    (64k at 1 s, 65.5 kHz, ADAPT 0, a 0.02 burst): with the first two the trail rose 0.84 dB.
43. **The slot memory grows to Delta's need** (decided 2026-12-09): `SlotMemory::bitCapacity`,
    2 × 524288 + 70000 bits per line, independent of the host rate, for the decoded values and
    the mode checkpoints; about 9 MB per line for both. `SlotMemory::capacity` stays the audio
    machines' 13 s, since Clean's longest reverse window follows it. Sized in `prepareToPlay`.
44. **Delta's flutter at Wobble 0 is 0.00025 %, not 0** (agreed 2026-12-09; gate 5e-4 %, the others 1e-4 %). The
    clock is steady; the meter reads the codec's grain around the 3150 Hz tone as phase noise:
    the core alone at the same fixed clock reads 0.00026 % (tested). 512k reads 0.00013 %.
    `stillFlutterPercent` in `tests/support/GateRows.h`.
45. **Delta's echo-time gate uses a noise burst** (decided 2026-12-09): 50 ms of noise low-passed
    at 8 kHz, 0.05 RMS, the delay from the cross-spectrum phase slope over 200 Hz – 3 kHz; the
    same ±0.1 %. A syllabic codec starting from rest loses a lone 0.1 click (its echo is −37 dB
    and mostly grain at 1000 ms), so the click's group delay is noise. `echoTimeBurstMs` in
    `tests/support/MachineGates.h`.
46. **Delta's output filter is stepped at write time** (decided 2026-12-09): exact at a steady
    clock; during a clock glide the stored modes carry the write-time tick spacing, −31 dB error
    energy during an octave glide (prototype). The 300 → 450 ms glide gate passes as written.
47. **Delta's taps that move** (agreed 2026-12-09): at the clock cap a Time change crossfades the taps over 10 ms
    (Bucket's taps move bit by bit; a 50 → 80 ms change on 512k would jump). A Memory change
    steps the clock instead of gliding and refills the taps: the old bits are read at their own
    clock until the new ones fill Time, so the echo neither glides nor jumps (a crossfade alone
    left a pitch sweep 4.5 dB over the steady crest).
48. **Delta on the panel, in the studio and in the presets** (2026-12-09, issue #34). The panel's
    machine keys are 4 over 4, every key 67 px (the Drum's bottom-row width), in the block's
    292 px: no empty slot, no new legend or well (the owner's decision on the issue).
    `layout::machineTopRowKeys` is 4; OIL CAN and BUCKET fit at 75, 100 and 200 %. The studio's
    eight machine rows did not fit their card at the Drum's 28 px pitch (256 px under the title,
    the card has 228): they run at a **24 px pitch** (22 px rows), which keeps the studio grid
    (decided 2026-12-09, `src/ui/DESIGN.md`, Studio view). Delta's Memory reads "64k" … "512k" without a unit: "512k
    bits" did not fit beside MEMORY in a studio card's row (typed "64k bits" still parses).
    Adapt's scale prints SYL and INST. Five presets (52 in all): Delta Slap (Slapback, 125 ms,
    128k, Syllabic: about 1.05 MHz, off the clock cap, where 256k and 512k would sound alike), Grain Throw (Digital & Lo-Fi, 1/2, 64k, 50 %), Crackle Ping (Rhythmic,
    Ping-Pong 1/8D, 128k, Instant), Delta Drone (Dub & Runaway, 106 %, 128k, 30 %), Codec Haze
    (Ambient & Diffuse, Dual, 256k, 20 %, Diffuse 55 %). Voiced by measurement as the others (21):
    on the preset test's −18 dBFS programme each sits inside its category's spread of output
    level (Delta Slap +1.2 dB, Grain Throw +1.6, Crackle Ping +0.4, Delta Drone +3.7, Codec Haze
    +2.0 after Feedback 65 → 58 % and −1.5 dB Output; siblings −1.7 … +7.6 dB); approved by ear by
    the owner 2026-12-09.
    The echo map draws Delta's repeats at −0.15 dB per pass at 1 kHz (its prediction at 256k,
    300 ms: −0.14 dB).
49. **Delta at exactly 100 % may hold a trail at low clocks** (proposed 2026-12-09, for the owner):
    the stability rule says trails always decay up to 100 %. On Delta the codec's grain per pass
    meets the trim and the trail settles instead: −90 dBFS (the resolution) from about 200 kHz up;
    at 40–65 kHz clocks (64k at 1–1.6 s, longer Times on bigger memories) about −60 dBFS at ADAPT
    0 and −34 … −40 dBFS at ADAPT 1 from a loud trail (a slope-overload limit cycle; 0.75 dB more
    trim still left it at −40). Every gate passes; below 100 % trails reach exact zero
    (`machines/delta/NOTES.md`). Open: accept as the codec's character, or bound it.
50. **One set of gates for MulberryMeasure and the machines' tests** (2026-12-15, issue #68). The
    tool kept its own settings per machine beside the tests' `GateOptions`, and the two had
    drifted. Now every gate is a function in `tests/support/GateRows.h` with its limits stated
    once, each machine's settings in `gateOptions()`, and the tool and the tests call the same
    functions. Where they disagreed:
    - **Flutter** is measured at the machine's gate settings (Oil Can one pickup, Drum's Swell 0,
      Bucket without the compander, Rack at 16 bits), where the tool read A and B 0.5; every
      target holds there (`MulberryMeasure`, 2026-12-15: Oil Can 1.02 %, Drum 0.150 %). Wobble 0
      over 8 s, nominal Wobble over 24 s.
    - **Loop's flutter target, 0.25 % ±20 %, is a gate** at the default Wear (one head, B 0.5:
      0.251 %), not a report: the tests had no target, as their gate settings take new tape, and
      checked it in a test of its own.
    - **The still-flutter and trail-rise gates reach the tool** (Reel's trail rise 1.0 dB,
      Deviations 37; Delta's still flutter 5e-4 %, Deviations 44), with the trails at 100 % and
      exact silence at Noise 0.
    - **The square stress runs in every mode** (the tool ran Single only): 60 s in the tool, 20 s
      in the tests.
    - **Across rates** the per-repeat loss of the first 6 repeats is read against 48 kHz (the tool
      read 6 against 44.1 kHz, the tests 5 against 48 kHz).
    - **CPU** is measured at A and B 0.5 in both (Clean part way through Reverse, its dearest, as
      `clean/NOTES.md` has it), Pattern's addition gated in both.
    - **Aliasing joins the machines' tests** on their own circuit; Reel's miss at Drive 5
      (Deviations 31) is a held row there, and fails in the tool while it is open.
51. **A bad sample never outlives itself** (issue #91, 2026-12-25; **to confirm**). NaN and infinity at the input read
    as 0 before anything sees them, as in Umber; finite input stays bit-identical, so Umber's clamp to +60 dBFS is
    left out (every machine recovers from one sample of 3.4e38: the Drive stage holds it). The chain's guard now
    sees a NaN too and resets the machine. It looks at the output only: a NaN inside a tape machine's or Delta's
    loop reads as silence there, but with the input cleaned nothing known puts one in.
52. **Bucket's look-back counts samples, not calls** (issue #94, 2026-12-25; **to confirm**): the compressor's gain is
    stored on a grid of 32 samples from the machine's reset, whatever the block (`machines/bucket/NOTES.md`).
    Alternative: one value per sample, which would change the sound at every block size.
53. **The reported tail takes the host's last tempo when synced** (issue #95, 2026-12-25; **to confirm**), the BPM
    parameter only before the first block or without a host tempo.
54. **The session a host saves is `SessionSnapshot`'s copy**, never the live tree, as a host may ask on any thread
    (issue #84, 2026-12-25; `common/DESIGN.md`, *Presets, A/B, session*).
55. **What a control shows reads back as itself** (issue #103, 2026-12-26; **to confirm**; `MulberryTests "[text]"`).
    Every text now has a parser (Wobble's "2.50x" and "Nominal", Wobble Shape's words, Duck Amount's "-8 dB" did not),
    which also takes a decimal comma and a printed minus. Unit and precision follow the number as printed ("10 ms", never
    "10.0 ms"). Next to a word the number gets the decimals that tell it from the word: just above Off, Low Cut shows
    "20.3 Hz", as "20 Hz" is Off. What rounds to 0 dB has no sign. Rejected: showing Off up to 20.5 Hz, since the
    filter runs there. Which comma is a decimal: `common/plugin/TypedNumber.h`. Text that says nothing leaves every
    parameter where it is, and a choice takes its names in any case (issue #107).
56. **Clear is saved off as well as loaded off** (issue #103, 2026-12-26; **to confirm**), in the saved copy only: the live
    parameter stays on while it is held. clap-validator's three *state-reproducibility* tests still fail: they set Clear
    on, read it on, and expect it on in the new instance. Passing them takes a Clear that is loaded on, or one that
    releases itself; both change what a host sees.

## Settled (2026-11-11)

1. **Name and palette:** "Mulberry" (plugin code `Mlby`), the deep mulberry panel with a leaf-green
   accent. A trademark/name-clash check is still to do before a public release, as Cerulean.
   Hosts list it as "Mulberry Delay" (`TYPE Delay`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Mulberry".
2. **Clean's Param B** is Reverse, replacing the pitch Shift (2026-12-06, issue #10;
   see Clean under The machines). Mulberry is beta, so B's mapping changes in place: the ID stays `paramB`.
   A session saved with the Shift off (B 0.5, its centre) opens half reversed, and any other
   Shift opens as that much Reverse; the factory presets were updated, user presets and sessions
   were not.
3. **Feedback** goes to 120 %: above 100 % the loop self-oscillates, held by the machine's own
   saturation. Hold remains the clean infinite loop.
4. **Noise** defaults to 0; presets turn it on where the hiss is the point.
5. **Max Time** is 4 s (12 s buffers per line for Loop's third head and Groove's double loop).
6. **The machine keys link *The machines*, Ⓜ the control it edits** (issue #75 of #65, 2026-12-16; chosen while
   building it, **awaiting the maintainer's review**): a machine key's grown Tip shows *The machines*, whose six-column
   table the card draws as one line to the full manual, as #65 settled for that table; Ⓜ's tip names `width`,
   `timeRight` or `steps` with the mode, all linking *Mode and output*, whose Mode table explains Ⓜ per mode; the
   deck's Width shares `width`. Alternatives: the machines table split into narrower ones the card can draw; Ⓜ
   linking its row of the *Advanced deck* table (Width only).

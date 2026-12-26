# Viridian: Decisions

The decision logs moved out of PLAN.md (*Deviations from this plan*, *Settled*, *Provisional (to
confirm)*): each entry with its date and reason, numbered as PLAN.md, the NOTES and the code cite
them. Kept local beside PLAN.md (.gitignore). Where an entry and a PLAN.md section disagree, the
entry rules. Search it for the area a task touches (`grep -n`) rather than reading it whole; new
entries are appended here.

## Deviations from this plan

Decisions taken while building, each with its reason. PLAN.md's sections describe the plan as
decided; these are what the code does instead.

1. **Matched sections: a matched frequency map, not one biquad per section (M1).** Vicanek's
   matched biquad misses by up to 9.1 dB to 20 kHz at 44.1 kHz (bell 10 kHz, Q 1, −18 dB), and
   the best any single biquad can do (a minimax fit of all five coefficients) is 0.05 … 0.18 dB
   for broad and high bells (`tools/netlist/matched_study.py`): the gates (0.1 dB, Mastering
   0.05 dB, to 20 kHz) need more digital order than analog order at 44.1 and 48 kHz. Each section
   goes through a fitted rational frequency map of degree D (3 at 44.1 … 96 kHz, 2 at 176.4 and
   192 kHz): a digital order of D per analog order, the magnitude exact up to the map's
   frequency error (worst 0.008 dB to 20 kHz at 44.1 kHz). It keeps both references' ideas: in
   band the poles land where impulse invariance puts them (Vicanek), and Nyquist reads a finite
   analog frequency (21.3 kHz at 44.1 kHz), so there is no cramping (Orfanidis).
2. **No exact Nyquist prescription (M1).** Forcing the map's Nyquist to fs/2 triples the error to
   20 kHz at 44.1 kHz (0.033 dB) and multiplies it by six at 48 kHz; the gates end at 20 kHz.
3. **The correcting roots run as one direct-form filter, not SVF stages (M1).** Splitting them
   into stages would need a grouping that jumps when roots cross; as one filter its coefficients
   are continuous, and its roots stay well inside the unit circle (|z| ≤ 0.71). The main stage,
   which carries the band, is the TPT SVF.

4. **Interacting blocks run as root cascades, not second-order SVF sections (M1).** A block whose
   bands interact (the Console's bands around one summing amp, degree 8 ... 22) is factored at
   control rate into tracked roots, paired once (a band's two poles together, coupling
   capacitors' roots together), the zeros filling the stages in order of size, one stage per pair
   in transposed direct form with complex coefficients that follow a quartic B-spline through
   the designs (`RootCascade`, tools/netlist/README.md, *Interacting blocks*). Grouping the roots into real sections has to
   re-pair them whenever two real roots meet and turn complex, which the Console does all the
   time, and each re-pairing clicked (crest -17 dB, *Open* 2 of the first M1 step); a stage per
   root clicked at -53 dB where roots meet across stages. Roots of different stages still meet in
   fast glides, each stage taking a square-root corner: the spline must be C3 there, a quadratic
   one (C1) clicked down to -38 dB (*Open* 14). The quartic spline lags the controls by about two
   control blocks (the quadratic by one); the gain and the matched sections follow the same one.
   Roots beyond a thousand times the sample rate count as at infinity, by a bound on the largest
   root instead of the leading coefficient's size, which dropped a root at 293 kHz from the later
   card's high-pass front. Blocks of degree 1 and 2 stay `MatchedSection`s.
5. **Exact cuts, and a join at run time where there is none (M1).** tools/netlist splits a
   network where an op-amp output alone joins the input's side to the output's (the pieces'
   product is exact, each piece solved and factored alone) and drops what hangs behind an op-amp
   output the output does not see. Where no cut exists the symbolic analysis does not finish: the
   later Console card with its high-pass in and low-pass out (the high-pass drives the EQ input
   through 10 ohm and takes its feedback there; about 21 interacting poles, seven pots) ran 50 CPU minutes
   per state without finishing. There each side is generated alone (the high-pass's open-circuit
   output and output impedance, the EQ input's impedance, the bands) and `PortComposition` joins
   them exactly at control rate (console `NOTES.md`, *Implementation*).
6. ~~**Models not built yet are placeholders (M1).**~~ Closed with M3 (2026-12-25): all five models
   are built, `PlaceholderModel` and `isPlaceholder()` are gone. What it taught stands: every model's
   path runs through the chain's two 2x pairs, or a model crossfade combs at the top of the band.
7. **Crossfades along a raised cosine (M1).** The model crossfade is amplitude-complementary
   (Settled 17) along a raised cosine, and switch changes inside a model fade linearly in
   amplitude along one, over 10 ms: a fade with no slope at either end enters and leaves without
   a corner.
8. **A change is built before it is heard (M1).** A model change runs the incoming model unheard
   beside the active one until it is ready and has run 20 ms of input, then the 20 ms crossfade
   starts: the change is heard about 20 ms later than "~20 ms crossfade, both models run during
   the fade" reads, and both models run for 40 ms (25 and 45 ms since 19). Until the fade starts the change follows the
   Model knob (back to the active model drops it unheard, a third model restarts it), and its
   steps fall on the chain's own sample count, not on host blocks. A Console switch change builds
   its incoming networks one bounded step per 32 samples (about 40 µs of design each, *Settled*
   19), runs them unheard for 10 ms so the transient of starting from rest has died away, then
   crossfades over 10 ms: it is heard 10 ... 35 ms after the switch at 48 kHz. The set being built
   and warmed keeps the pots of its own design steps and glides on from them when it fades in, so
   only the active set re-designs as knobs move. A model change to the Console builds the same way
   (complete 51 ... 53 ms after it at 48 kHz).
9. **The amps' clip runs at 8x on a linear-phase path, near the rails only (M1 close-out, M1c).**
   The plan has 2x minimum-phase oversampling around the nonlinear stages and a latency of a few
   samples (*Decisions*); Settled 16 allows up to 8x and antiderivative antialiasing at a constant,
   reported latency. 2x does not reach -80 dBc even with antialiasing (-58 estimated), nor does 4x
   (-81 measured, one stage, at Init; -70 ... -78 dBc with a band boosted even on a cubic spline),
   and 8x on every sample costs 1.6 % for the two stages alone. So each op-amp stage
   (`OpAmpClip`) splits: a main path at the chain's 2x (the linear output delayed and the loop's
   smooth residue, near the rails under a triangle kernel) and the residual at 8x through
   linear-phase half-band FIRs (as Mulberry's Clean, its *Deviations* 9): the 8x samples taken as
   an interpolating cubic spline, the clip and the slew solved exactly on each of its segments and
   integrated under a cubic B-spline, the loop's knee under a triangle; exactly zero, and not
   computed, while the input stays below 0.315 of the swing (-4.75 dBFS at Drive 0), and skipped
   where it is zero while it runs (the output the same to the bit). The close-out ran the clip on
   the 8x samples' linear interpolation, whose images (sinc² down) the clip mixed into the band
   where a band boosts the clipped tone's top harmonics into T8 (-63.5 dBc, *Provisional* 4); the
   spline's lie sinc⁴ down (M1c). Where the knee is nearly linear over a segment (clear of it, or
   slow against its distance from the rail) its triangle runs on the line through its values at the
   segment's knots, not on the knee itself (M1c review round 2: about 28 % of a stage's cost near
   the rails, the aliasing grid within 0.5 dB of before at its worst). The latency grows from 6 to
   30 samples at every rate (33 since *Deviations* 14; *Deviations*
   10); the cost at rest stays within the budget and rises near the rails (*Performance budget*).
10. **The chain's 2x pairs have half Oversampler2x's transition, and band-limits around them (M1
    close-out, M1c).** A half-band of 10 coefficients, pass band to 0.48 fs and stop band from
    0.52 fs below -100 dB (`ChainOversampler`, `EqChain.h`), where Oversampler2x passes to 0.46 fs
    and stops from 0.54 fs. Behind the host-rate network the second amp saw the image of the
    clipped tone's 21 kHz harmonic only 43 dB down and mixed it into the band (-72.7 dBc at Drive
    +9). It costs two allpass sections more per pair and 0.25 samples more latency per pair. The
    transition band still passes half of what lies near Nyquist (M1c): a clipped harmonic just
    above Nyquist folded at the decimation, one just below came back from the next interpolator
    barely attenuated and T8's clip mixed it into the band (tones from 2 to 15 kHz at Init, Drive
    +12 and +24 dB: 12 of 131 over -80 dBc, the worst -26.2 dBc at 7.4 kHz, measured in M1c's design step; the gate's 7 kHz tone
    never put a harmonic there), and input near Nyquist reached the input amp's clip the same way
    (-68.9 dB re a 21.4 kHz tone at Drive +12 dB). An elliptic low-pass of order 10 at the host
    rate (`ChainBandLimit`: flat to 0.4535 fs within 0.001 dB, below -100 dB from 0.4702 fs, one
    set of coefficients for every rate) runs in front of a model's first pair and behind each, a
    placeholder's too (so a model crossfade stays in phase). It costs 0.43 samples of latency each
    (1.28 in all, so the latency is 30 samples, not 29), its group delay near the top of the band
    (1.9 samples at 15 kHz and 6.7 at 20 kHz each, 44.1 kHz) and the band between 0.4535 and
    0.48 fs, which the pairs alone passed (20.0 ... 21.2 kHz at 44.1 kHz). M1c's design had order 8
    with 0.01 dB of ripple, two band-limits and no input band-limit (latency 29): ten times the
    ripple, less attenuation from 0.455 to 0.48 fs, and the input near Nyquist left open.

11. **Network designs every 64 samples up to 72 kHz, and take turns above (M1 close-out, M1c).**
    *Signal flow* designs at control rate "every 32 samples". Up to 72 kHz the control block is
    64 samples (689 Hz at 44.1 kHz, 750 Hz at 48; M1c): where roots held in different cascade
    stages meet, each design carries the meeting's corner into the coefficients' spline, so
    designing more often clicks more (*Deviations* 4); at 32 samples the early card's back clicked
    at -51.2 dB (44.1 kHz) where 64 gives -70.4 dB (*Open* 14). It is the 1.33 ms that 96 kHz
    already had, and the pots' glides keep their time constants; the coefficients lag the controls
    by about 1.45 ms more at 44.1 kHz (about two control blocks in all, *Deviations* 4). Above
    72 kHz the control block is 128 samples (750 Hz at 96 kHz, 1.5 kHz at 192) and each network of
    a model designs in its own quarter of it on the model's sample clock (`Network::setStagger()`,
    `align()`; the Console: each channel's front, then each channel's back), so a 32-sample
    callback at 96 kHz holds one network's design: with every knob automated at 32 samples a
    callback held all four (0.45 ms of a 0.33 ms period, Settled 19). Up to 72 kHz the networks
    design on one boundary: a 32-sample callback holds every design or none.
12. **Op-amps inside the networks do not clip (M1).** Settled 18 has the op-amp stages clip like
    the op-amp. The generated networks are linear, so the Console's rails sit at two places only,
    the channel's input amp and T8 at the card's output; T3 and the bands' op-amps are ideal. A
    front boost that the back cuts again therefore clips nowhere in the model, where the card would
    clip at T3: reached only with a band boosted by more than the 5.3 dB of headroom above 0 dBFS
    and cut again behind it (console `NOTES.md`, *Amplifier*). Clipping inside a network needs a
    nonlinear solve of the whole card per sample, which the method (*Decisions*: linear networks
    at host rate) does not have.
13. **One set of gates for ViridianMeasure and GateTests (2026-12-15, issue #68).** The tool and the
    tests wrote the limits (−60 dB, −80 dBc, 0.05 and 0.1 dB) as literals each, and the tool ran its
    own threads. Every gate is now a function in `tests/support/GateRows.h` returning gate rows
    with its limits stated once; the tool runs them through the gate kit (`runMeasureTool`, threads
    by `runJobs`, `--jobs` default 2) and the tests check them (`checkRows`) on their own grids.
    Where the two disagreed:
    - **The netlists' H(s) is gated in the tool too**, 0.1 dB to 20 kHz (the tool reported it, the
      tests gated it): 0.0033 dB at worst over both cards' 650 settings at every rate (2026-12-15).
    - **Drive's small-signal level** is gated at 44.1, 96 and 192 kHz in the tool (it had 44.1 and
      96, the tests 44.1 and 192); the tests keep 44.1 and 192.
    - **Alt** is the tests' crossfade, both ways, 44.1 and 48 kHz, blocks of 32 and 256, in both
      (the tool stepped it once at 44.1 kHz); the first callback after prepare and reset is timed
      on both cards with and without Tolerance and on a placeholder model, in both.
    - **The tool's gates are named** (`curves`, `flat`, `drive`, `thd`, `aliasing`, `automation`,
      `identity`, `cpu`, `callback`); `all` leaves out the timings, which run alone. `--aliasing`
      is `aliasing`, `--curves FILE` an option of `curves` (compare.py calls it so).
    - The `[.report]` tests that printed the long runs are gone: `ViridianMeasure automation` and
      `thd` print them.
14. **The coils' nonlinearity is an excess over the linear network, without hysteresis (M3, changed in
    the review round, 2026-12-25).** The plan had `NonlinearInductor`, a WDF inductor at 2x.
    `SaturatingCoil` adds only what the real core does beyond the ideal coil, so the matched linear
    network keeps the curve to 20 kHz. First built as a Jiles-Atherton core at the host's rate, which
    this entry said stays below -89 dBc: true flat, false with the bands boosted (-37.7 dBc), and at
    some boosts the solver ran away (+55 dBFS). Now a memoryless core with an exact solution, the presence
    coil at 2x inside its section; the latency grew from 30 to 33 samples for every model (inductor
    `NOTES.md`, *Coils*). Not done: the plan's ngspice transient with a saturating core
    (PLAN.md, *Open* 19).
15. **`TriodeStage` and `ClassACircuit` stay Umber's (M3, 2026-12-25).** Passive's valves are a static
    curve solved from the drawing with its feedback closed, Inductor's class-A amplifiers an
    `OpAmpStage` with uneven rails (*Provisional* 16, 17). Viridian uses `MagneticCore`,
    `TransformerStage` and `OpAmpClip` of the shared blocks.
16. **Small networks are written out by hand (M2, M3).** Only the Console's cards and Inductor's
    shelves come out of `tools/netlist`. Mastering, Proportional, Passive and the rest of Inductor
    have their polynomials in `<Model>Topology.h`; Passive's and Inductor's are tested against ngspice's
    figures of their netlists, Proportional's against a hand solution of `band.cir` (which equals ngspice
    within 3e-6 dB, 84 settings, 2026-12-25). `compare.py` renders the Console only.
17. **One frequency map per sample rate and process (M4, 2026-12-25).** `FrequencyMap::prepare` keeps
    the fits it has made, behind a lock, off the audio thread; the numbers are the same to the bit. The
    editor's models fitted their own before and stalled it for up to 0.9 s.
18. **Bad input is made safe at the chain's door (review round, 2026-12-25).** A NaN or an infinity
    becomes 0 and the circuits see at most +80 dBFS; one bad sample stayed in every filter until the host
    reset the plugin, and crashed Passive. Dry stays as it came, bad samples apart. `OpAmpStage` takes at
    most 64 times its swing, past which the shared clip's polynomials lose their digits.
19. **Each model keeps its own settings through a model change (issue #105, 2026-12-26, to confirm by ear).**
    A preset, A/B or undo moves the Model and every knob at once, and a position means something else on
    another model: the outgoing one glided towards the incoming one's for its 40 ms. Now all settings but
    Bypass belong to the model the knob points at. The others keep what they had, also through a second
    change during the fade, and a model starts at its settings instead of gliding to them. Drive, Auto Gain
    and Output move with the model, so each model has its own glides and its own DC block, and the crossfade
    comes after Output.
    - A preset's parameters are set one by one, the Model first, and a callback can fall between them. What
      follows within 25 ms (`EqChain::gatherSeconds`, past a block of 1024 at 44.1 kHz) starts the
      incoming model again, unheard; the fade starts no earlier than that, so about 25 ms after the change
      instead of 20. Without it, a flat preset dipped by up to 10 dB where the callback fell so.
    - Not covered: host blocks longer than that, and undo, which sets the Model last, so a callback that falls
      between its parameters plays the old model at the new positions for that one block.
    - 1278 pairs of factory presets on different models, pink noise, 10 ms RMS against both steady sounds:
      at most 0.5 dB over and 2.3 dB under, before 4.6 and 14.8 (148 pairs beyond 3 dB over or 6 dB
      under, now none). The deepest dip is the two curves' phase: an ideal fade between the two steady
      sounds dips there by 2.2 itself. Between flat presets at 100 Hz, 1, 4 and 12 kHz within 1 dB.
      `ViridianTests "[modelchange]"`, all pairs with `"Model change: every pair*"`
      (`VIRIDIAN_PAIRS=0/3` for a third).
20. **The displays count what is no signal as silence (issue #106, 2026-12-26, to confirm).** `measured()`
    (`src/plugin/Measured.h`) is the one place: a sample that is not finite or past +80 dBFS, the chain's own
    limit, is 0 for the meters, the analyser and Drive's caption. The meter showed one infinite sample for good,
    one of 1e25 for half a minute. The shared `StudioMeters` guards itself as well.

## Settled

2026-11-11:

1. **Scope:** EQ plus each model's amp stages and transformers, with Drive. No dynamics in v1;
   the code stays open for a channel strip.
2. **Panel:** one layout relabelled per model; switching model never moves a knob.
3. **Five models:** Passive, Inductor, Proportional, Console, Mastering.

2026-11-12:

4. **Name:** Viridian, plugin code **`Vrdn`** (frozen at M0). Hosts list it as "Viridian EQ" (`TYPE EQ`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Viridian". Trademark/name-clash check before
   the first public release, as the siblings.
5. **Passive's slot mapping:** Low-Mid the dip, High-Mid the high boost, High the attenuator,
   in the hardware's left-to-right order. The M4 snapshots confirm it reads well.
6. **Mix:** none in v1 (an EQ blended with its dry signal comb-filters through the phase shift);
   the ⚙ menu hides Lock Mix. Revisit if presets want parallel EQ.
7. **Tolerance:** default 0 (matched): mono-safe, Init presets exactly the model's curve.
   Presets may set a spread.

8. **Console's Alt:** 02 ↔ 242, the early and later E-series EQ (both documented with figures),
   not E ↔ G.
9. **Circuits without a schematic** (Console, Proportional, Mastering): one focused search for
   public clone and DIY documentation, used as a behaviour reference where it exists; otherwise
   our own circuit, designed to meet the manufacturer's published curves and steps, and
   documented as ours in the model's `NOTES.md`. ngspice checks our implementation against our
   netlist either way.
10. **Inductor's saturating cores** follow the schematic: presence bell and HPF inductors; the low
    shelf is a linear RC network.
11. **Proportional is reciprocal**, as the manufacturer documents.
12. **Flat is flat, per circuit:** a model whose drawn circuit is not flat at flat settings
    (Console: +0.61 dB on 02, +0.38 dB on 242 at 20 kHz, from the summing amp's feedback
    capacitor) is modelled as drawn and gated against its netlist's own flat response; the
    lift is documented in its NOTES.md and in MANUAL.md. Flat circuits keep the 0.1 dB gate.
13. **Phase is reported, not gated** (decided 2026-11-12 after M1, replacing "2° below fs/8"):
    the drawn circuits have poles far above Nyquist (Console 100–220 kHz), which no
    minimum-phase digital realisation can follow; the difference is close to a small pure delay.
    Each model's NOTES.md records its measured phase error per rate; magnitude stays gated.
14. **Matched sections use the fitted frequency map** (2–3 digital orders per analog order), not
    a single Vicanek/Orfanidis biquad: a single biquad misses the 0.1 dB gate near the top at
    44.1/48 kHz. The CPU budget is measured with controls at rest; the cost while controls move
    is reported.
15. **Netlists from manufacturers' drawings** are published, purely functional: topology,
    reference designators and values. No drawing notes, explanatory text or proprietary part
    descriptions copied word for word, no scans, no links to where scans are hosted. Sources
    are cited to identify them (model, drawing number, revision). The root `NOTICE` says what
    the AGPL covers (our code and our transcriptions, not the circuits), that names only
    identify circuits with no endorsement implied, and how a rights holder raises a concern;
    on a complaint, take the material out of the current branches first, then look into it.

16. **Aliasing gate holds at every Drive** (-80 dBc, 7 kHz at -1 dBFS, 44.1 kHz). The clipping
    stages may run above 2x (up to 8x, as Mulberry) and use antiderivative anti-aliasing,
    whichever cheapest combination meets the gate within the model's CPU budget; the latency
    stays constant and reported.
17. **Model crossfade is amplitude-complementary** (the two models carry the same, correlated
    signal; equal power swells by 3 dB). Decided by the orchestrator.
18. **Op-amp stages clip like the op-amp** they model: a real loop gain and knee, not a soft knee
    that colours at Drive 0. Shared code changes keep Umber bit-identical. Decided by the
    orchestrator.
19. **Networks are designed off the audio thread where the host allows it**: in prepareToPlay
    for the current settings; reset() clears states without redesigning; switch changes spread
    their designs so no callback exceeds its period at 96 kHz in 32-sample blocks. Decided by
    the orchestrator.
20. **Drawing over fax:** where a drawn circuit and the manufacturer's published figures
    disagree, re-read the drawing; if the reading stands, the drawing wins and the difference
    is documented (models are tuned by component values, never by curves). Decided by the
    orchestrator.
21. **Provisional decisions:** from 2026-11-12 the build does not stop for questions that are the
    user's to answer. It takes the recommended option, records it under *Provisional* below,
    and continues; the user confirms or reverses each at the next milestone report.

22. **CPU budget relaxed** (user, 2026-11-13, after comparing published figures for analogue-modelled
    EQs and the sibling plugins' budgets): worst case instead of at rest, Console and Mastering
    3 %, Proportional 4 %, Passive and Inductor 5 % (*Performance budget*). Replaces Settled 14's
    1 % at rest and Provisional 6's 2.5 % near full scale. Aliasing and click gates are unchanged.
    The separate ceiling for Drive into the rails (Console 10 %) is the orchestrator's,
    provisional: the alias-free clip solver measures 8.6 to 8.8 % at Drive +24.

23. **Auto Gain is a key** (user, 2026-12-25, after the first listening: a Drive that never gets louder
    reads as broken). `autoGain`, on by default as in Umber, so presets and earlier sessions sound as before. Off, the
    chain keeps Drive in the level (`EqChain::kept`): the circuit is driven alike either way, the outputs
    differ by exactly Drive. The key glides as Drive does. Rejected: renaming Drive to Colour, which leaves
    no way to push the level.

## Provisional (to confirm)

1. **Settings that change between `prepareToPlay` and the first block, or across a host's
   `reset()`, glide.** Settled 19 designs the networks in `prepareToPlay` for the settings then
   and keeps `reset()` free of designs, so a change the host makes while no block runs (a preset
   or session loaded after `prepareToPlay`, a knob moved while stopped) arrives with the next
   block as automation does: pots glide (0.13 s to within 1 %), switches and the model crossfade.
   Options: (a) glide, as automation; (b) jump: design in the first callback, as before
   Settled 19 (up to 0.9 ms at once, past a 32-sample period at 96 kHz); (c) hold the output
   muted or at the old settings until a spread design is ready. Chosen: (a), the only one that
   keeps every callback bounded without dropping or delaying sound; the processor test sets its
   Output before `prepareToPlay`. Reversing it to (b) means designing in `EqChain::reset()` and
   in a first callback whose settings differ from those `prepare()` saw.

2. **The op-amps' loop gain (M1 close-out).** The model's op-amp loop is memoryless, so it takes
   one loop gain where the chip's falls 20 dB per decade from about 200 Hz. Options: (a) the
   datasheet's open-loop gain at 10 kHz with the cards' 22 pF, 2.2 V/mV, times each stage's
   feedback fraction (input amp 2200, T8 550); (b) at 1 kHz, about ten times that (THD below the
   rails about 20 dB lower, the chip's at 1 kHz and too low at 10 kHz); (c) the DC figure,
   100 V/mV (lower still); (d) a loop with the chip's frequency response (a dominant-pole
   integrator in the loop: the THD rising with frequency as the chip's, an implicit solve per
   sample at 8x, far over the CPU budget). Chosen: (a), the datasheet's own audio-band figure for
   the drawn compensation, conservative where op-amp distortion is highest: THD at -1 dBFS, Drive
   0, -81.4 dB at every frequency (console `NOTES.md`, *Amplifier*). Reversing it is a constant in
   `ConsoleModel.h` (`openLoopGain`) and a re-recording of the Console's golden files.
3. ~~**The amps' 8x path: its cost while it runs, and the latency (M1 close-out).**~~ Superseded
   in review round 1: Settled 16 already asks for the antialiasing within the CPU budget, so the
   cost near full scale is a gate (*Open* 12), not a question; the latency (29 samples) is
   *Deviations* 9. As first recorded: the residual runs
   whenever an amp's input exceeds a quarter of its swing (-6.6 dBFS at Drive 0, earlier with
   Drive or boosted bands), and then the Console costs 2.6 ... 4.3 % at 48 kHz stereo instead of
   0.67 ... 0.84 %; the latency is 29 samples (*Deviations* 9). Options: (a) as built: within the
   budget at rest (Settled 14's measurement), the gate met with 4.6 dB to spare, the output the
   same as running the 8x path always; (b) the 8x path always on with IIR cascades (latency about
   8 samples, about 2 % always: over the 1 % budget at rest); (c) a cheaper 8x path (FIRs with
   several accumulators, both channels together: perhaps 40 % less while it runs, not yet tried).
   Chosen: (a), the only one that meets the gate and the budget at rest; (c) is an optimisation
   left open. Reversing to (b) means running `OpAmpClip`'s residual every sample through
   `OversamplerCascade`, at the budget's cost.
4. ~~**The aliasing gate's EQ settings (M1 close-out, review round 1).**~~ Resolved in M1c: (b),
   built, every setting gated (*Provisional* 6 chose it; *Open* 12). Measured: -85.5 dBc at worst
   over 5720 renders (1, 3, 7, 11 and 15 kHz; Init, every band at work, each band boosted at five
   positions of its travel with both shapes or Q, every band boosted; both cards; Drive -12 ... +24
   dB in 3 dB steps), the known case -106.7 dBc at Drive +12 dB (was -63.5) and -103.1 at worst
   (+24), tones from 2 to
   15 kHz -94.3 dBc (*M1 status*, M1c). As recorded: with a band boosting the
   clipped tone's top harmonics into T8's rails the aliases reach **-63.5 dBc, 16.5 dB over the
   -80 dBc gate** (later card, HF bell at full boost near the top of its travel, Drive +12 dB), and
   ordinary boosts come close: the HF shelf boosted at the bottom of its travel -69.3 dBc (later)
   and -72.5 dBc (early), near its top -67.3 / -68.7 dBc, every band boosted as shelves -64.0 /
   -65.2 dBc, the HMF at its widest Q near the top -70.4 dBc (early; re-measured in review round 2,
   `ViridianTests "Gates: aliasing with a band boosted*"`). Settled 16 says the gate "holds at every Drive" and names no EQ
   setting; the milestone asks for -80 dBc at every Drive. The limit there is the input's linear
   interpolation between 8x samples (console `NOTES.md`, *Amplifier*), not the kernel. Options:
   (a) gate the tone at Init and with every band at work, at every Drive, and report the boosted
   settings, as built; (b) gate every setting, which needs a cubic interpolation of the input in
   `slewedClip()` with its clip and slew solved on it (not built; the cheaper route), or the
   residual at 16x (twice the cost while it runs; -74 dBc still measured in the worst case at that
   rate); (c) gate a band boosted at the tone only at the highest Q. Chosen: (a), the settings the
   build meets now with margin (Init -88.9 dBc, every band at work -91.5 dBc); the boosted settings
   are printed by `ViridianTests "[gates][.report]"` and `ViridianMeasure`. Reversing to (b) means a
   cubic `slewedClip()` (or a third up/down stage in `OpAmpClip`), and the CPU gate (*Open* 12)
   moves further away.
5. **The Bypass glide at high frequencies (M1 close-out, review round 1).** Bypass fades over
   20 ms to the dry signal delayed by the reported latency, 29 samples; the wet path is 28.6
   samples at low frequencies and has the IIR 2x pairs' phase near the top, so the fade combs
   there for its 20 ms: 17.3 dB at 15 kHz and 10.9 dB at 20 kHz at 44.1 kHz, 8.0 and 15.8 dB at
   48 kHz, 0.25 dB at 10 kHz. Options: (a) the dry signal as a plain delay, as built; (b) the dry
   signal through the same two empty 2x pairs, as a placeholder model (no comb; the bypassed
   output loses what lies above 21 kHz at 44.1 kHz and takes the pairs' phase); (c) a fractional
   delay for the 0.36 sample (helps below 5 kHz only, where the comb is already under 0.02 dB).
   Chosen: (a): bypassed, the plug-in hands back the input delayed and untouched, which the
   processor tests check and the host's bypass implies; the comb lasts only the glide. Reversing
   to (b) means a pair of `ChainOversampler`s per channel on the dry path in `EqChain` and the
   processor test's bit-exact check becoming a band-limited one. M1c: the latency is 30 samples
   and the wet path 29.92 at low frequencies, with the three band-limits' phase near the top
   besides the pairs'. Re-measured then (the Console at Init, the deepest dip of a tone's envelope
   through the glide against its level before and after, which may differ from round 1's method):
   1.9 dB at 10 kHz, 0.07 dB at 15 kHz, 6.0 dB at 18 kHz and 5.7 dB at 20 kHz at 44.1 kHz; 1.0, 5.7,
   27.2 and 6.8 dB at 48 kHz; nothing measurable at 1 and 5 kHz. Option (b) would now mean the dry
   path through the pairs and the band-limits.

6. ~~**Aliasing first, then CPU (orchestrator, after the M1 close-out).**~~ Superseded by Settled 22
   (the budget) and resolved in M1c (the aliasing, *Provisional* 4 (b)). Achieved: -80 dBc at
   every Drive and every setting the gate measures (-85.5 dBc at worst over 5720 renders); CPU at
   48 kHz stereo at rest 0.67 ... 0.94 % (Noise and Tolerance at 100 % included), noise peaking at
   -1 dBFS 1.97 ... 2.39 %, so within this item's 1 % and 2.5 % as well as Settled 22's 3 %; Drive
   +24 dB 8.13 ... 9.46 % against Settled 22's provisional 10 % (*M1 status*, M1c; after M1c's
   close-out 7.87 ... 9.22 %, noise peaking at -1 dBFS 1.97 ... 2.41 %). Those CPU figures cover
   only noise and Drive +24 dB at -12 dBFS: at their worst (a sine just under the rails, Drive
   +24 dB louder or boosted) both CPU limits are red (*Open* 17). As recorded: the user chose -80 dBc at
   every Drive (Settled 16); the orchestrator reads that as every EQ setting too, which replaces
   Provisional 4's option (a) with (b). The CPU budget stays 1 % at rest (Settled 14); near full
   scale the cheapest design that meets -80 dBc everywhere sets the figure, capped provisionally
   at 2.5 % for Console at 48 kHz stereo, gated there and reported. Reversing: back to
   Provisional 4 (a) and a 1 % budget at every level, which means a cheaper antialiasing that
   misses -80 dBc when pushed.
7. ~~**Many knobs jumping at once (orchestrator, after the M1 close-out).**~~ Resolved in M1c: a
   large multi-knob jump keeps gliding, no switch crossfade. As recorded: a preset change or an A/B
   switch moves every knob at once; it must meet the -60 dB automation crest like any other
   automation (Open 14). The fix is chosen after a measured root-cause analysis; treating a
   large multi-knob jump like a switch change (fresh networks, crossfade) is one allowed answer.
   The analysis (*Open* 14) found the clicks in the cascades' spline and the root finder's degree
   rule, which fast ramps share with jumps; the crossfade would not have reached the ramps. M1c's
   control-block step added a design every 64 samples up to 72 kHz (*Deviations* 11) for a meeting
   the spline alone left at -51.2 dB; still no crossfade.
8. **A whole setting's change: its clicks against the tone's level, its swell reported (M1c).** A
   preset change or an A/B switch moves Output and the bands together, each gliding at its own
   pace (Output two stages of 10 ms in dB, the pots two of 20 ms in their own coordinate). Where
   Output rises while the bands cut the tone, the level swells over both settings in between: up
   to 26 dB in 1000 random pairs per card (Output ±24 dB, the bands at their ends). Against the whole render's level the -60 dB crest then reads
   the tone's own curvature in the swell (-56.6 dB at worst in 1000 pairs per card; every pair
   over -63 dB swells by 12 ... 26 dB, every pair swelling under 1 dB stays at -70 dB or below),
   on the code before and after M1c alike. Options: (a) read a whole setting's change against
   the tone's level within ±5 ms of each sample (a clean tone reads the same at any level, a click
   where the tone is quiet reads larger) and report the swell, as built; (b) crossfade a whole
   setting's change from the old chain to fresh networks and gains (no swell; a build per change,
   the switch machinery for every knob, Output and Drive); (c) one glide time for Output and the
   pots (moves the swell to the opposite pairs: with Output at 40 ms stages 28 and 34 of 1000
   pairs per card swell over 10 dB instead of 17 and 12). Chosen: (a), the behaviour each control already has, and a measure that
   still finds every click the old code had (-33.3, -40.7, -53.4 dB on round 2's worst pairs).
   Reversing to (b) means a whole-setting crossfade in `EqChain` with the Console's two sets
   built for it; the gate would then read against the whole level as the knob gates do.
9. **A band gliding past the tone in the every-knob jumps (M1c, control-block step).** The random
   every-knob jumps are read, as every knob gate, against the tone's level over the whole render.
   Where a mid band boosted at high Q glides past the 330 Hz tone, the tone swells over that level
   and the crest reads the swollen tone's own 3rd difference (the clean tone's -76.6 dB at 44.1 kHz
   plus the swell). The worst random pairs left are such glides (ctest -64.7 dB, `measureSeeds`
   -62.6 / -62.9 dB at 44.1 kHz), the same at every control block. A third seed set (offset 104729
   from the ctest's, later card) has one pair over the gate at 44.1 kHz: the LMF at full boost and
   Q about 4.2 gliding from 4 % of its travel to 84 %, across the tone, -59.4 / -59.7 / -59.6 dB from
   the three bases with the high-pass in (-60.3 dB from the other two), the same at control blocks
   of 1 to 64 samples (the LMF alone -62.2 dB, every band but it -73.9 dB). The tone swells 15 dB
   over the render's level; against its level within ±5 ms (*Provisional* 8's measure) the jump
   reads -73.0 dB. Slower pot glides barely move it (two stages of 25 / 30 / 40 ms: -60.0 / -60.5 /
   -61.2 dB). A fourth set (offset 271828, review round 2) reads further over: the later card's
   pair 113 (the LMF from 0 to the top of its travel, at full boost, its Q from 1.0 to 0.67, the
   other bands moving too) -57.1 dB at 44.1 kHz (base 1; -58.1 from bases 0 and 2, -60.7 from 3
   and 4) and -59.3 dB at 48 kHz (base 1), against its local level -71.8 dB; the LMF alone -61.4 dB,
   every band but it -70.6 dB. That is 4 of that set's 20 000 renders at 44.1 and 48 kHz (each
   card's 1000 knob draws at the five bases' filter and shape states; the bases share the draws), the
   early card's worst -64.2 dB. Held-out seeds therefore exceed the gate by up to 2.9 dB against the
   whole render's level: the gate's -60 dB holds on its own seed sets only. Options: (a) keep
   reading knob jumps against the whole level on the gate's seed sets (the ctest's 200 per base,
   `ViridianMeasure`'s 1000 of `measureSeeds`), these pairs recorded, as built; (b) read random every-knob jumps against the local level, as preset changes are (this
   pair -73.0 dB; a click where the tone is quiet reads larger); (c) slower pot glides (stages of
   40 ms still read -61.2 dB, and every knob settles twice as late). Chosen: (a): it is the circuit's
   response at the glide's speed, not the realisation, and a change of the gate's measure is the
   user's to make; under (a) held-out seeds read up to -57.1 dB, which this item records plainly. Reversing to (b) means `randomJumpsCrestDb()` passing `local = true` to
   `jumpPairsCrestDb()` and re-measuring.
10. **What the CPU budget's "up to the rails" covers (M1c, review round 1).** Settled 22 gives the
   Console 3 % "at any signal level and EQ setting up to the amps' rails at Drive 0" and a 10 %
   ceiling for "Drive pushed into the rails". At Drive 0 an amp also reaches its rails from a float
   input above +5.3 dBFS or from a boost (a band at full boost puts T8 there from -12.7 dBFS).
   Options: (a) the budget covers every signal whose peaks stay at or below both amps' rails, and
   whatever drives an amp into them (Drive, the input's level, a boost) is "into the rails", under
   the ceiling; (b) the budget covers every case at Drive 0, into the rails included; (c) the
   budget covers Drive 0 up to digital full scale whatever the EQ does. Chosen: (a): the budget
   names the rails as its edge, and the cost into them depends on how far the amps clip, not on
   what drove them there. One deliberate exception, stricter than (a): noise peaking at -1 dBFS at
   Drive 0 stays under the budget although its sparse peaks touch both amps' rails (1.07 of the
   swing in the input amp, 1.15 in T8, at Init; 1.1 % of its samples above the knee's 0.65), as
   ordinary full-scale programme material whose rare peaks graze the rails. Measured
   (`consoleCpuCases()`, *M1 status*, M1c review round 2): up to the rails 0.68 ... 4.10 %, red
   with a sine just under them (*Open* 17); into the rails at Drive 0 3.76 ... 8.15 % (the HF bell
   at full boost with noise peaking at +4 dBFS), within the ceiling. (b) would also fail those (up
   to 8.15 % against 3 %); (c) leaves out the sine above 0 dBFS but takes in a boost into the rails
   from a full-scale input (up to 6.25 % at -1 dBFS), so it fails too. Reversing means `consoleCpuCases()` moving the Drive-0 cases into the rails
   between the two limits.
11. **What an alias is read against where the EQ cuts the tone (M1c, review round 1).** dBc reads
   the aliases against the tone, and the gate read it at the output. Where the network cuts the
   tone behind the input amp that clipped it, the output's tone is smaller than the one that made
   the aliases: of the cut and random settings (`cutSettings()`) at 15 kHz and Drive 0, +12 and
   +24 dB, 8 of 390 renders read over -80 dBc against the output's tone, the worst -71.2 dBc (the
   later card's random 4, Drive +24 dB), the later low-pass at its bottom -79.8 dBc. On settings no
   step had used (review round 2: each band at 0, 0.8 and full gain at five frequencies with both
   shapes or three Q, the filters at their ends, every band cut or at work, 20 random settings per
   card from other seeds; 1 ... 15 kHz, Drive -12 ... +24 dB, 23 140 renders) the spread is wider:
   against the output's tone 14 renders over -80 dBc, all at 15 kHz, the worst -64.2 dBc (the later
   card's random 0, Drive +24 dB); against the stage that clips it none, the worst -83.6 dBc (the
   early card's random 18, Drive +24 dB, 15 kHz); at 7 kHz the worst -97.5 dBc. Options: (a)
   read against the tone at the stage that clips it: the output's tone with the network's cut at
   the tone undone (its realised response there, where below unity), so every alias is read against
   the tone before the network cuts it, exact for the input amp's and optimistic by the cut for
   any T8 adds where the network cuts (a cut tone seldom drives T8 to its rails; those renders -88.6
   dBc at worst; random 4 -96.6); (b) against the output's tone always (cut settings fail at 15 kHz,
   up to 16 dB over on random cuts, until the amps alias that much less); (c) against the input's tone (Drive into the rails compresses
   the tone the clip passes on, by about 15 dB at +24 dB, so the aliases would read that much
   better than against the tone they ride on: random 4 -112.3 dBc). Chosen: (a); Init, the boosts and every Drive read as before (the network is at
   or above unity at the tone there), the compressed tone stays the reference, and every band at
   work reads against its tone before its cuts. Reversing to (b) means a stronger antialiasing in
   the amps, or a grid without cuts; it is `AliasReference::output` in `aliasDbc()`.
12. **What Q means on Mastering (M2, 2026-12-25).** The reference gives a Q range and no
    definition. Ours: centre over the bandwidth between the points at half the gain in dB, the
    same at every gain. A shelf's Q is scaled by 0.559, so the knob's middle is the steepest
    shelf without a bump. Alternatives: the -3 dB bandwidth (narrow at low gains).
13. **Mastering's 26 kHz stays at every sample rate (M2, 2026-12-25).** At 44.1 kHz the centre lies
    above Nyquist; the band's lower flank is realised as the circuit has it and the curve ends
    at Nyquist. Alternative: stop the knob at 20 kHz.
14. **Proportional is our own circuit (M2, 2026-12-25).** No schematic was found, so nothing is a copy: a
    series L-C leg behind the gain ladder, built to the published steps, ranges and reciprocity. First-order
    shelves and the band-pass's 12 dB/oct are ours. A shelf stands at half its step's gain on the legend at
    every step (review round; before, the corner wandered with the gain).
15. **Inductor where the drawing is silent (M3, 2026-12-25).** Hi-Q is twice the coil and half the
    capacitor; the low-pass an 18 dB/oct Butterworth; the high-pass driven from 300 ohm; the cores'
    fluxes and materials ours; the coils' self-capacitance left out.
16. **Inductor's class-A amplifiers are op-amp stages with uneven rails (M3, 2026-12-25)**, +26 dBu up
    and 0.93 of it down (a resting point off the middle), for the CPU budget's sake. Alternative: Umber's Class A circuit twice, whose
    cost here was not measured.
17. **Passive's valve amplifier is a static curve (M3, 2026-12-25)**, solved from the drawing's push-pull
    stages with the feedback closed. It has no memory: the bias shift after a loud passage is left out. The
    dip sits in the same make-up amplifier, unloaded by the program network. The interstage steps up 1:2 and
    the output stage works into 620 beside 600 ohm (review round): it ends at the sheet's +21 dBm, 1.4 % at +22. Flat is the circuit's own:
    up to +0.54 dB at the High-Mid frequency, +1.2 dB with Bandwidth at Sharp.
18. **The interface's measures (M4, 2026-12-25).** 1088 x 640, 60 taller than PLAN's sketch: three rows
    of printed scales under a curve window need it. Amber accent, vermilion caution. The panel's curve
    window is for looking, the nodes are the studio's. The studio lists the models in its own `ModelRow`
    (name over tagline). Alt reads HI-Q, FILTERS, TIGHT.
19. **The analyser (M4, 2026-12-25)** is tilted by 4.5 dB/oct about 1 kHz, post by default, its settings
    saved with the session and in no preset. Drive's read-out in the studio is in dBu in the circuit
    (0 dBFS = +18 dBu).
20. **The curve window draws the whole plugin (review round, 2026-12-25):** the network times the
    transformers' small-signal response, so an Inductor at flat shows its +0.23 dB at 20 kHz. What is
    heard at low level is within 0.03 dB of it at every rate (gated).
21. **What a control shows reads back as itself (issue #103, 2026-12-26;** `ViridianTests "[text]"`, every model
    and Alt**).** Unit and precision follow the number as printed ("1.00 kHz", never "1000 Hz"), and what rounds to
    0 dB has no sign. Typed numbers take a decimal comma and a printed minus (`common/plugin/TypedNumber.h`). Text that says nothing leaves every
    parameter where it is, and a choice takes its names in any case (issue #107).

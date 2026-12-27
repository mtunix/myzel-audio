# Inkcap: Decisions

The decision log moved out of PLAN.md (*Settled*): each entry with its date and reason, numbered as
PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where an entry
and a PLAN.md section disagree, the entry rules. Search it for the area a task touches (`grep -n`)
rather than reading it whole; new entries are appended here.

## Settled

2026-11-12:

1. **A second product lane.** Character over modelling, its own look; the family's engineering
   rules stay. Inkcap is its first plugin, after Ochre in the queue.
2. **Concept:** colour modules plus controlled malfunctions, two macros (Damage, Chaos).
   "Not as crazy as Freakshow." A physically modelled object resonator (Cinnabar) was considered
   and dropped as too unpredictable for users.
3. **Look:** M4 *Glass face*: warm grey appliance, dark glass display, XY pad, amber accent, no
   big knob (the user disliked I4's orange knob).
4. **One view, no studio view.** The display's pages give what a studio view would (every
   control, typed values, a second level of detail) without a second visual language to design,
   test and keep in sync.
5. **Presets:** yes, factory and user, with the shared preset manager.
6. **Seeds:** copy and paste are required; the seed is shareable text, words hash to seeds, Lock
   keeps it across presets.
7. **The lane is named after mushrooms, not colours,** and every lane plugin shares the
   glass-face style with no studio view (*The second lane*). The XY pad and seeded chaos are
   Inkcap's, not the lane's. Names chosen over insects, wear words and appliance words.
8. **Name: Inkcap,** plugin code **`Inkc`** (frozen at M0, after the name check). Replaces the
   working name Puce. Hosts list it as "Inkcap Degrader" (`TYPE Degrader`, issue #13, 2026-12-03); file names, IDs, presets and settings keep "Inkcap".

2026-11-13:

9.  **Header: Inkcap's own editor on `EditorController`**, not a `HeaderConfig` option to hide
    the shared header. `common/ui/` stays unchanged and the siblings' self-tests untouched; the
    editor joins the lane kit and moves to `common/` with it (*Shared infrastructure*).
10. **Hiss is synthesised, no recordings in v1.** Every Hiss type (vinyl crackle, rumble, tape
    hiss, hum) is generated from the seed and the song position, so it obeys the determinism
    gate like everything else, never loops audibly, ships no audio files and needs no recording
    rights. The M2 listening test compares the beds with reference noise; a gap is closed by
    improving the synthesis. Recorded beds of our own are a later option as *extra* Hiss types,
    never a replacement.
11. **Module order is fixed in v1** (Glitch → Warble → Crush → Bits → +Hiss → Room, *Signal
    flow*). Reordering is an M6 candidate if users ask for it; the state format leaves room for
    an order field so it can be added without breaking presets.
12. **Share code: not in v1, M6 candidate.** v1 already shares the seed as text and presets
    carry their seed. The later share code is versioned (a leading version character) and maps
    values to the frozen parameter IDs, so codes stay readable across versions.
13. **No separate lane label for v1.** The lane plugins ship under "Myzel Audio" like the
    siblings; the lane is a product line, shown by its look and names. *Myzel Spores* isn't
    used (`LEGAL.md`).
14. **The parameter layout (M0, frozen with the IDs).** Order: the macros and the output
    section, then each module in signal order (On, Amount, Type, its own). Damage, Chaos, Mix,
    every Amount and Spread, Jitter, Duck: 0–100 %. Output ±24 dB. BPM 40–240. Glitch Rate: a
    choice of 12 grid values strictly slow to fast (1/4D, 1/4, 1/8D, 1/4T … 1/32T), so a higher
    index is always a faster grid. Groove: 50–75 % swing, as Mulberry's. Tone (Crush, Hiss) and
    Hiss Follow: −100 … +100 around a neutral middle (Follow: −100 ducks, +100 follows). Every
    control whose meaning depends on the type (Glitch Length, Warble Rate, Crush Drive, Bits Rate
    and Depth, Room Size) is stored as a 0–100 % position and read out per type (and Warble's per
    Sync), as Mulberry's Param A/B per machine: a type change re-reads a control, never moves
    it, and the voicing of each read-out stays the module's (`typedControlText`, percent until
    then). Text that does not parse leaves a control where it is. Defaults are provisional until
    M3: Damage 50, Chaos 25, Mix 100, Amounts 50, Warble, Crush and Hiss on (worn tape), Glitch,
    Bits and Room off, Glitch Rate 1/16, types Skip, Wow, Tape, Sampler 12, Vinyl, Room.
15. **Match and BPM are session settings,** like Bypass: not in presets, not undoable. Match lives
    in the ⚙ menu next to the mix lock; a preset never switches level matching off.
16. **Where the seed lives.** The state tree's root holds `seed` (the code as text,
    `3F2A-91C7`, readable in sessions and preset files) and `seedLabel` (the word, or empty). The
    session's UI state holds `seedLock` and `SeedHistory` (up to 8 `Seed` children with `code`
    and `label`, newest first). A fresh instance's seed is the word "inkcap" (`4393-0A3D`, label
    `inkcap`), and Init carries the same, so a fresh instance is Init, unmodified. A session or
    preset without a valid seed loads that seed (a preset without one: without the word).
17. **Seed actions, history and Lock.** Paste, a typed word, Reroll and a history pick are seed
    actions: each is one undo step and puts the seed it replaced and the new one at the top of
    the history (no duplicates). Preset loads, A/B and undo change the seed but never the history,
    so a rerolled seed stays reachable. The Lock keeps seed and word through preset loads **and
    A/B**, as the mix lock keeps Mix; a different seed marks a preset modified unless locked. The
    shared code gained `PresetFormat::stateProperties` (a state-tree property per entry, its
    default, its lock key) and `PresetManager::isStateLocked` / `setStateLocked`; empty for the
    siblings, whose presets and sessions load unchanged.
18. **Latency: 3 samples from M0 on** (9 from M3, *Settled* 47). The 2x pair's low-frequency group delay is 3.07 samples at
    every rate; the chain rounds it and delays the dry path by exactly that, so hosts compensate
    from the first version and the number never changes when Crush arrives. The pair is minimum
    phase, so the Crush path is never part of a null test: Damage 0 and Off take the integer-delayed
    clean path.
19. **The word fold is ours, Unicode 15.0.** Trim Unicode White_Space (and U+FEFF), fold with
    Unicode 15.0's simple lowercase mapping from a generated table, no normalisation, no collapsing
    of inner spaces; broken UTF-8 hashes as U+FFFD. The platforms' `towlower` depends on the C
    library and the host's locale, which a frozen hash cannot. The label keeps the trimmed text as
    typed, cut after 64 code points. Spec and vectors: `src/dsp/common/NOTES.md`.

2026-11-13 (M1):

20. **Mix is linear (equal gain), not equal-power.** Inkcap's wet is mostly a coloured copy of
    the dry, correlated with it: an equal-power law lifts the middle by up to 3 dB there, and
    breaks the Damage-0 gate at any Mix below 100 (the wet *is* the dry at Damage 0). Linear, as
    Umber's Mix; the fade lands exactly, so Mix 0 and 100 are exactly the dry and the wet.
21. **Every fade is C2** (M5: Output and Mix glide instead, *Settled* 59) (`Crossfade.h`: u − sin (2πu) / 2π, zero slope and curvature at both
    ends): Output, Bypass, Mix, module On/Off, Glitch's jumps. A linear fade's corners show at
    −35 dB in the click gate; this shape keeps a 2 ms jump below −60 dB. Equal gain between a
    signal and its coloured copy, equal power between unrelated sources (a jump in time).
22. **Warble has no fixed delay, so Damage 0 nulls without a crossfade** (M3: it rests at 6 samples, *Settled* 47). The head's centre comes
    from the depth: it follows the swing at no more than 0.5 % of the speed and the swing never
    exceeds it, so at intensity 0 the head reads the input itself (`CaptureBuffer` at delay 0,
    to the bit), and a Warble that comes on starts there and glides out. Reads below 6 samples
    use Hermite and linear interpolation, so no look-ahead and no latency. Mulberry's
    `Transport` was not used: its wow and flutter come from running generators, which a render
    from bar 17 cannot reproduce; Warble's LFO phase and wander come from the song position.
23. **Glitch after a jump** (M5: Chew, Stall and Bend play on the jump's slot, *Settled* 57). Decisions are a pure function of seed, settings and slot, so a
    render from bar 17 decides exactly what bar 17 decided. Audio cannot always follow: an event
    under way at a jump (play, locate, loop) is dropped with a 3 ms fade, and an event whose
    source lies before the jump (Skip's piece, a few samples for the others) is not played. From
    the first event both renders play, they are the same to the bit; loops repeat their
    glitches. The seed in use is taken at each slot (a new seed waits for the next one).
24. **Built for parallel work in M2.** Each module is a class in its own directory satisfying
    one concept (`ChainModule`), its typed read-outs in its own `<Name>Controls` (ModuleInfo only
    dispatches), its own `InkcapTests_<m>` built from its own sources alone, and every source
    list a glob (a module may add `tests/modules/<m>/module.cmake`). The display reads atomics
    only (`Telemetry.h`); Glitch's coming events are not sent but computed by the editor with
    the same pure `glitch::eventAt` the audio thread uses.
25. **Glitch's numbers (provisional until M3):** intensity i = Amount × Damage^0.75; density 0.5
    i² (at most every second slot); at Chaos 0 every Nth slot, N the nearest of {2, 3, 4, 6, 8,
    12, 16, 24, 32, 48, 64, 96, 128}, at a seeded phase; Chaos blends that pattern into a
    probability per slot. Events last at most 2 s (the tail). Chew's "−6 … −30 dB above 2 kHz"
    is a 2-pole low-pass whose loss at 10 kHz is the depth (a head lifting off the tape), since
    a first-order shelf cannot reach 30 dB in the audio band.
26. **Interpolators moved to `common/dsp/`** (namespace only, Mulberry bit-identical: its suites
    and golden renders pass). `NoteValues` stays Mulberry's: Inkcap's grid (`glitchRates`) and
    Warble's note values are its own tables, frozen with their indices.

2026-11-13 (M4, the glass face):

27. **The face is drawn to the mock's grid,** 928 × 568, every size and colour a token
    (`src/ui/DESIGN.md`); checked against a render of the mock, the main page's layout lands on
    the mock's to the pixel. The window is the appliance edge to edge (no table around it, no rounded window).
    JetBrains Mono is its own binary-data target (`InkcapAssets`), Inter the kit's.
28. **Module bars show two things:** the Amount faint, where Damage takes it now bright
    (`moduleIntensity`), so they are calm at Damage 0 and full at 100 while the number keeps the
    Amount; a module page says it in words under its rows. The wear matrix lights with Damage
    alone (the mock's rule), in an order drawn from the seed, and stays grey with every module off.
29. **The seed line keeps the mock's form** (`sync · seed 3F2A-91C7`); a seed with a word shows
    the word in the place of "seed" (`sync · "thrift" 8719-8E02`) so it fits beside the macros.
    *sync* / *free* says whether the clock follows the host's position; Glitch's grid is on its
    page.
30. **Pages:** a click on a module row opens its page (stored in the session, `modulePage`), its
    dot switches it, a drag sets Amount, its number takes typed entry and never opens the page.
    The preset browser is not stored: a session opens on its page. The ⚙ menu holds Match, the
    tempo without a host, Lock Mix, Lock seed, Copy a to b, Redo, the seed menu and the window
    size; a right-click on *a/b* copies, on *undo* redoes.
31. **The self-test is Inkcap's own** (`tools/ui_snapshot`): the shared `runEditorChecks` assume
    the shared header, so presets, A/B, undo and the mix lock are checked through the soft keys
    and the ⚙ menu, as a user reaches them.
32. **The factory set waits for the sound** (written in M3, *Settled* 49). M4's ~50 presets and the host programs are written
    once M2's modules exist and M3 has voiced them; presets written earlier would all be redone.
    The browser, user presets, A/B and both locks work now.

2026-11-13 (M2, Hiss and Room):

33. **Hiss's beds (provisional until M3).** The bed's RMS is −62 + 40 · i^0.6 dBFS (i = Amount × Damage^0.75), each bed normalised to RMS 1 at prepare so the mapping holds at every rate and type; intensity 0 fades to exactly nothing. Vinyl's surface noise and clicks go through the RIAA playback curve, as a phono stage colours everything the stylus picks up; clicks are velocity shapes (zero area), their levels measured through that curve so they are the same size at every rate. Hum is **50 Hz only** (the frozen layout has no place for 60 Hz: an M6 candidate).
34. **Crackle is a turning record.** 1 ms cells, 1800 to a turn (33⅓ rpm); dust is heard on up to four turns at Chaos 0 (steady wear repeats with the record), one at Chaos 1, where the density wanders in bursts. Every cell is a pure function of seed and index and every click is closed-form in its samples, so a render from any start has the same crackle to the bit. Stream `hissWander` (0x0505) was added in Hiss's block for the Tape and Hum wander.
35. **The chain's click gate excludes Hiss,** as it excludes Glitch: noise and crackle are broadband by design and the 3rd-difference crest on a sine reads them as clicks. Hiss's own fades (On/Off, type, seed, jumps) are checked on Hum, whose waveform is smooth (`InkcapTests_hiss`).
36. **Room's spaces from Cerulean's blocks,** moved to `common/dsp/` (namespace only, Cerulean bit-identical). `Fdn` gained an `update` taking the modulation per line from the caller, so Room's tank modulation is a function of the song position (stream `roomModulation`, slew-limited so seed changes and jumps never step a delay). The reflections' pattern is the type's, fixed: a space's shape is its sound, and the seed moves only the modulation. **Room and Hall use 8 lines,** not 16: the 16-line tank alone cost 1.05 % of a core; 8 keep the late tail's fine structure at 5.2–8.1 dB (Gaussian noise 5.6).
37. **Size is metres, Spring's Size its decay.** Closet 0.8–2.5 m, Room 2.5–10 m, Hall 10–40 m, geometric over the stored position; RT60 ∝ size^0.7 (Room 0.45 s at 5 m, Hall 1.7 s at 20 m); Spring 0.8–3 s. Amount × Damage brings the wet to its type's level (pink noise 4–6 dB under the dry) while the dry steps back by up to 3 dB.
38. **Room after a jump and on silence.** The bar-17 gate (−80 dB after 500 ms) holds for the Closet and Room: a hall's tail of the music before bar 17 is still there after half a second, physically, so InkcapMeasure checks Glitch's lines with the Closet and the Room suite checks every space after 0.6 × its ring time (−108 dB and better). With its input below −300 dBFS for 2.5 × RT60 (150 dB down), Room stops working, and exact zeros in give exact zeros out. `maxTailSeconds` is 4.5 s.

2026-11-13 (M2, Crush and Bits):

39. **Crush saturates below a split.** Each type's stage takes the band under its split (a
    2-pole low-pass at Q 0.5: Tape 4.5 kHz, Cassette, Valve 4 kHz, Fuzz 2 kHz) and the band above
    passes beside it (Fuzz keeps a quarter of it at full intensity). At 2x the 10th harmonic of
    a 7 kHz tone already folds back; without the split no type reached the −80 dBc gate at a
    drive worth calling Crush (Tape −78, Valve −67). Tape's HF saturation (pre-emphasis) is
    not modelled for the same reason. Tape's coating is tighter than Mulberry's (c 0.95, Cassette
    0.94, against 0.9): the irreversible part's kinks fold back too (c 0.9: −78 dBc).
40. **`ClockedDomain`, `TapeLosses` and `TapeCore` moved to `common/dsp/`** (namespace only,
    using-declarations in Mulberry; its 123 tests pass, golden renders bit-identical). `TapeCore`
    (Mulberry's solver of the shared Jiles–Atherton equations: tabulated Langevin, RK2) is the
    plan's "tape core": `JilesAtherton.h`'s RK4 with an exp per slope was too slow for Crush's
    budget. `ClockedDomain` gained `setClockPhase`, which only Bits calls.
41. **The tape head is TapeLosses' prototypes in TPT form** (`HeadLosses`). Damage wears the
    head in (lengths × intensity, the bump's wavelength ÷ intensity), redesigned on an 8-sample
    grid; TapeLosses' direct-form sections clicked under that movement (−30 dB crest), TPT
    sections stay at −65 dB and better. Within 0.52 dB of Bertram's closed forms at 88.2 kHz
    (TapeLosses' sections: 0.65); it stays at 2x, where that holds.
42. **Crush's pair rests at rest.** The plan had the 2x pair always running so the latency never
    changes; the latency is the clean path's 3-sample ring, so at rest (Off, Damage 0, asleep on
    silence) the pair stops and restarts from rest under the 20 ms fade. Idle costs nothing.
43. **Bits' Damage and clock.** Intensity takes the clock log-linearly from twice the host rate
    to Rate, the depth from 24 bits to Depth; the filters follow the clock but never open above
    0.4 of the host rate (the domain takes host samples as impulses; wider filters pass their
    images). The clock's phase is clock × song time at every start and jump, and Jitter is a
    displacement of the instants in value noise of the song time, so renders from any bar
    agree. The domain reads its input at the period's end: one host sample of the device's own
    delay, not reported (latency stays the pair's).
44. **The click gates switch Bits off** (`InkcapTests_chain`, `InkcapMeasure`), as they do Glitch
    and Hiss: the plan excepts Bits, whose steps are the sound.

2026-11-13 (M3, voicing; the factory set):

45. **A Damage curve per module, and maps that sound even.** `damageExponents` in
    `DamageCurves.h`: Glitch, Warble, Hiss and Room linear, Crush 0.6, Bits 0.75. Each module maps
    its intensity onto its controls in the unit it is heard in, so the curve only places the
    steps: Glitch's density stays 0.5 i² (events per bar ×4 per doubling); Warble's depth follows
    i^1.3 of its type's full (Wow 2 %, 34 cents, seasick at full; Flutter 0.6 %; Drift 2 % within
    a 15 ms swing, the plan's 30 ms window); Bits starts where it is first heard (the clock whose
    filters reach their 0.4 fs cap, 16 bits) instead of 2 × fs and 24 bits, which left the first
    two thirds of the pad silent; Hiss and Room keep their dB laws. The display's bars follow each
    module's curve; the pad's rings the six curves' mean (`padWear`).
46. **Chaos moves every module.** New: Crush's drive wanders by up to ±4 dB × Chaos × intensity
    (stream `crushDrift`, value noise of the song time at 0.7 Hz, on the 8-sample grid); Bits'
    jitter widens to Jitter + (1 − Jitter) × Chaos / 2. Glitch, Warble, Hiss and Room as before.
47. **Warble's head rests at 6 samples; the latency is 9.** Supersedes *Settled* 22's "no fixed
    delay" and the "3 samples" of 18: every LFO cycle took the head to delay 0, where linear and
    Hermite interpolation at half a sample have a zero at Nyquist; the top octave dipped once a
    cycle (12 kHz 3 dB, 18 kHz 8 dB) at every type and depth. From its rest the head always reads
    the flat sinc (±0.05 dB at 12 kHz), Damage 0 and Off are an exact integer read 6 samples back,
    and the chain aligns its dry to Crush's 3 and Warble's 6. Before v1.0, so no session ever knew
    another number. With it: a type change waits for the head to come home before the new type
    glides out (a deep Wow cannot become a fast Flutter in place: a 13 % speed lurch), the swing
    follows its glide at the centre's speed limit, and the buffer keeps its history while resting
    (M1 restarted it, and the head gliding out read zeros: a −34 dB click after Damage 0).
48. **Match from tables, Glitch by the share of slots that fire, boosts capped.** Glitch (Length,
    one row per Rate, the firing share: exact at Chaos 0, where the share steps with the steady
    pattern's period), Crush (Drive, Tone), Bits (Rate, Depth), Hiss (Tone, Follow) and Room
    (Size, Duck), each over its type and intensity, 7 points per control and 9 of intensity;
    Warble has none (pitch, not level: within 0.11 dB). Calibrated at 48 kHz on pink noise at
    −18 dBFS (Glitch: four seeds, 12 s), applied before Mix as one gain gliding in dB that lands
    exactly (intensity 0 is exactly unity). A boost stops at +12 dB, per module and in all: where
    a module takes most of a quiet mix away the matching boost would blow up a louder programme.
    Hiss's noise is matched at the calibration level, like the rest.
49. **The factory set: 54 presets, seeds as words, written in units.** Each preset's seed is a
    word (the label says what its chaos is), each typed control is written as a user would type
    it and read through the parameter's parser (a test proves every one parses), and the struct's
    defaults are the parameters' (Init names none of its own). Host programs follow Mulberry's
    pattern plus the seed: off the message thread they set the audio thread's seed at once
    (`SeedState::preview`) and the state tree adopts it on the message thread, without an undo
    step; the seed Lock is an atomic the state listener keeps, so a loader thread can read it.
50. **Lazily built tables are built in `prepare()`.** The windowed sinc's table (a function-local
    static in `common/dsp/Interpolators.h`) was first built in the audio thread's first read: an
    allocation and tens of milliseconds. `CaptureBuffer::prepare` builds it; `InkcapTests_chain`
    counts allocations from a fresh process's first block (0). Mulberry builds it the same lazy
    way (not changed here: its owner's call).
51. **The click gate on Crush compares with the steady settings.** Fuzz at Drive 100 % clips a
    sine into edges that read −55 dB on their own; a change passes when it is no sharper than the
    settings it moves between (or −60 dB, whichever is higher).
52. **The defaults stay: worn tape.** *Settled* 14's provisional defaults hold after voicing:
    at Damage 50, Chaos 25 and Amounts 50 the default is a cheap cassette's wow (6 cents), tape
    warmth at programme peaks (0.3 % THD, the head's wear), and a −45 dBFS vinyl bed; Glitch,
    Bits and Room off. Each type's own numbers (Warble's depths, Crush's drive ranges, Bits'
    clocks, Room's sizes) are the types' defaults at 50 %, voiced in M3 (*Settled* 45).

2026-11-13 (M5, the review):

53. **Mix's dry takes the wet's phase.** The wet passes Crush's minimum-phase 2x pair (3.07
    samples at low frequencies, 4 and more near the top) and Bits' converter; an integer-delayed
    dry combed against both at any Mix below 100 % (−18 dB at 17 kHz, −28 dB at 8 kHz). Mix's
    dry (`src/dsp/chain/MatchedDry.h`) takes an identical pair with nothing between its halves,
    a worn tape head's group delay at 2 kHz and Bits' delay (half a clock period plus its
    filters' group delay, stretched 16 % to match their phase near the cutoff), each by the
    module's own per-sample share; the fractional delays are one windowed-sinc read inside
    Warble's 6-sample rest, so no latency is added, and at rest it is the integer-delayed dry to
    the bit (the Damage-0 null holds). Bypass keeps the plain aligned dry. A module's own filters
    (a worn head's dull top, Phone's low cut) are its sound and are not compensated. While Mix
    rests at 100 % only the delay lines run.
54. **Bits' delay is not reported as latency.** It moves with Rate and Damage (2 samples at a
    light touch to 130 at Phone's lowest Rate, 48 kHz); a latency that moves with a control makes
    hosts re-align on every move, and a device's own group delay is never reported (an analogue
    filter's is not either). Mix aligns to it instead (53).
55. **Crush's tape coatings meet the aliasing gate at every Drive.** The reversal kinks' 13th
    harmonic folds back non-monotonically in Drive: M2's coatings met −80 dBc at the top of Drive
    only (Tape −79.9 at 94 %, −78.5 at 61 %; Cassette −75.7 at 43 %), and Chaos's wander took the
    top through those. Tape is now c 0.97 with its split at 4 kHz, Cassette c 0.97 at 3.5 kHz:
    every Drive under −82 dBc; the distortion at a programme's peaks moved by under a dB. The
    wander never drives above a type's top. The gate now covers the Drive range and full Chaos;
    Match was recalibrated and the Crush and chain goldens re-recorded for it.
56. **The CPU budget, restated.** M1's "every module at full Damage ≤ 3 %" was measured with the
    cheapest types (Fuzz, Phone). Measured at each module's heaviest type it is 3.4–3.5 % (under
    load; instruction counts put a quiet machine about 15 % above the default types), Crush's Tape
    alone 1.28–1.44 % against 1.2 %. The budget now names its configuration: ≤ 3 % at the default
    types, ≤ 4 % at the heaviest, Crush Tape alone ≤ 1.5 %. Room's late field remains the lever
    if a quiet machine shows otherwise (*Open* 3).
57. **Glitch plays on a jump's slot; loops wrap inside a block.** Settled 23 dropped every event
    on the slot of a jump, for every type: the downbeat after play or a locate, and the first
    slot of every loop pass. Chew, Stall and Bend start on the input and never read before their
    own start, so they play there; only Skip, whose piece lies before the jump, is dropped. A host
    that wraps a loop inside a block without splitting it (JUCE's loop points say where) has the
    block split at the wrap by the chain, so the jump lands where it happens.
58. **Room's Size glides through a second pole.** The spaces' one-pole length glide turned a step
    in Size into an instant change of every line's speed (−53 dB crest on Room); two more poles of
    50 ms keep the speed's slope continuous (−64 … −72 dB).
59. **Output and Mix are glides, not fades.** A C2 fade restarted from zero slope at each new
    value crawled behind continuous automation (at 64-sample blocks Output was −1 dB when the
    automation reached −24 dB, then stepped 23 dB in 50 ms) and depended on the block size. Two
    one-poles in series (30 ms in all) follow a ramp at a constant lag and land exactly (Mix to
    1e-6, dB to 1e-4 dB); Bypass, On/Off and type changes keep the C2 fade.
60. **Typed text that does not parse changes nothing, for every parameter.** JUCE's choice parser
    took unknown text as the first choice (typing `1/8d` set Glitch Rate to 1/4D) and its bool
    parser took any text without a digit as Off; Inkcap's choices match a name in any case and
    its switches on/off, yes/no, true/false, 1/0, and keep their value otherwise. A preset whose
    seed is not a code loads the fresh seed without a word (as *Settled* 16 says for a preset
    without one), in the load's undo step, so the line never shows a word beside a code it does
    not hash to and the session reopens as it was saved.

2026-12-15:

61. **Damage 0 nulls to the bit, gated so** (issue #68). The plan's null gate read −100 dB in
    InkcapMeasure while the chain suite asked for the bit (−300 dB, `nullDb` on identical renders);
    the chain is exact by construction (*Settled* 18, 20 and 22: Damage 0 takes the integer-delayed
    clean path, Mix is linear, Warble rests without a crossfade).
    Both now run `nullRows()` (`tests/support/GateRows.h`) at the bit: each module alone at every
    type and Chaos 0 and 1, every module on at Amount 0, 50 and 100 %, every Glitch type, Chaos 0
    and 1, Mix 100 and 37 %, at 44.1, 48, 96 and 192 kHz (416 renders, all exact); the suite runs
    the 48 kHz grid and one setting at each other rate. A step anywhere in the dry path then fails
    the gate rather than hiding under −100 dB.
62. ***a/b* and *undo* keep their right-click** (issue #75 of #65, 2026-12-16; chosen while building it, **awaiting
    the maintainer's review**): every tip of the face names its manual entry and F1 grows it, and the soft keys, the
    seed line, the preset's name and the pills offer the entry on a right-click (pressing nothing), but *a/b* and
    *undo* keep copy and redo there (src/ui/DESIGN.md, *Soft keys*), so F1 is their only way to the card. Alternative:
    their right-click a menu holding both, at the cost of a second click for copy and redo.

2026-12-25:

63. **A sample that is not a number, or infinite, reads as 0** (issue #85, to confirm). One of them stayed in Crush,
    Bits and Room for good, and an infinite one crashed Crush's tape. `InkcapChain::process` cleans its input before
    anything reads it, the dry included, so the render is the one with a 0 there, to the bit. Finite samples past
    ±1000 (+60 dBFS) read as ±1000, as in Umber and Galena: a larger one can overflow a float sum inside and be
    infinite again. As a last line of defence (Umber's), a wet chunk that is still not finite resets the modules and
    is silent; Room's tail is lost with it, which beats silence for good. `TapeCore` holds its state on a field that
    is not finite and never indexes its table with a NaN. Alternatives: ±1000 for an infinity (Galena's; a
    full-scale click from a bad sample); a check after each module (six scans for what one at the end sees, since
    no module swallows a NaN).
64. **A session is saved from a published copy of the state tree** (issue #84, to confirm): a host may save on any
    thread, and copying the live tree there while the message thread edited it crashed. `getStateInformation` writes
    `SessionSnapshot`'s copy (common/DESIGN.md, *Presets, A/B, session*); the bytes are the same.
65. **What a control shows reads back as itself** (issue #103, 2026-12-26, to confirm; `InkcapTests "[text]"`, every
    module and Type). The precision of times and rates follows the number as printed ("1.00 Hz", never "1.0 Hz"). A
    bipolar control that rounds to 0 shows its middle word ("Neutral", "Steady") instead of "Dark 0". Just above
    Straight, Groove shows a decimal ("50.3 %"), as "50 %" is Straight. What rounds to 0 dB has no sign. Typed numbers
    take a decimal comma and a printed minus (`common/plugin/TypedNumber.h`).
66. **The LV2 follows the song too** (2026-12-27, to confirm): JUCE's LV2 wrapper passed no position in quarter notes, so the
    seed's glitches ran free there and no two renders were alike. Our patch gives it (`common/DESIGN.md`); "Inkcap LV2 transport"
    checks the ways REAPER, Carla and Ardour send it. In REAPER 7.86 VST3, CLAP and LV2 render the same audio to the sample.

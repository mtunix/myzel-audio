# Agate: Decisions

The decision log moved out of PLAN.md (*Settled*): each entry with its date and reason, numbered as
PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where an entry
and a PLAN.md section disagree, the entry rules. Search it for the area a task touches (`grep -n`)
rather than reading it whole; new entries are appended here.

## Settled

1. **A sampler in the tools lane**, inspired by Logic Pro's Sampler and Quick Sampler, Linux first,
   with a beautiful interface (the user, 2026-12-02).
2. **One plugin, two depths:** a Quick page for one sound (Classic, One Shot, Slice, Record) that is a
   view of a one-group instrument, and the full multisampler in the same plugin (2026-12-02).
3. **Name: Agate** (`Agte`), pending the name screen (*Open* 1) (2026-12-02).
4. **Flex in v1:** time-stretch per zone and per slice with Follow tempo (2026-12-02; the
   recommendation was 1.1, the user chose v1 because slicing with stretch is a gap Linux users name).
5. **A file browser in v1** beside drag and drop (2026-12-02): places, search, preview, load, Send to
   the drop targets (*Browser*).
6. **UI direction A with the lavender accent** (2026-12-02, manager): tabs inside one display keep
   the map large and match the lane's one-view workbench; lavender was the mocks' default and is
   distinct from Halite's amber and Basalt's olivine. Direction B and the blue-lace and carnelian
   accents are not used.
7. **Agate adds `INSTRUMENT` to `myzel_add_plugin`** (2026-12-02, manager; done in M0): Agate was
   built first, so it does the work and Ochre uses it (*Open* 4 closed).
8. **Agate moves the workbench kit to `common/ui/workbench/` before its M4** (2026-12-02, manager),
   unless Basalt's M4a has done it by then: Agate's UI cannot wait on another plugin's queue.
9. **Interpolation tiers** (2026-12-02, M0 agent): Draft linear on a 2× source; Standard, High and
   Render a 16-tap sinc on the 2× source up to rx and a ratio-scaled Kaiser sinc above, with the
   taps per host rate in *Interpolation*; the 2× source always built: the only design that held the
   identity bit-exactly and −131.8 dB at every tier in the study.
10. **Stretch library: Bungee** at `61f52bf` (MPL-2.0), two Flex types, Signalsmith Stretch the
    fallback (2026-12-02, M0 agent): it kept drum onsets in place and started on time at under 1 %
    of a core, and MPL-2.0's file-level copyleft combines with AGPLv3 (*Open* 2 closed).
11. **Code layout** `src/dsp/{player,stream,engine,flex,analysis}`, `src/formats`, `src/plugin`, a
    `NOTES.md` per area (2026-12-02, manager): one folder per M0 study, so each NOTES stays beside
    the code it specifies.
12. **The 22 parameters, frozen at M0** (2026-12-02, M0 agent): no polyphony-cap or bypass
    parameter, Quality in the session only; pinned by hand-written tests so sessions made from M0 on
    keep their automation.
13. **The engine's NOTES are the authority on instrument data**, the formats NOTES its spelling
    (2026-12-02, manager): the M0 integration reconciled them (string IDs with run-time handles,
    fades in frames, anchor in `[start, end)`, pitch tracking as a factor, additive offsets,
    directional choke, round-robin chains, key-switch ranges, the tempo rule, one drive stage, a
    curve per envelope segment with `κ = c·ln 1001`, velocity curve `square` by default, the
    matrix's lists, units, curve and scope): two specifications of one model drift.
14. **ENV 1 follows the frozen amp parameters** (0–20 s, Decay 500 ms, Release 150 ms; Glide 0–5 s)
    (2026-12-02, manager), with a 2 ms engine floor on decay and release: the parameters were frozen
    and tested first; the engine study's 50 ms release default is not taken.
15. **Session state** (2026-12-02, manager): the scaffold's `AgateState` tree, its `Instrument`
    child holding the `.agate` JSON text and its path; a stored zip only with *Embed samples* on.
    One serialiser for files, presets and sessions, and the M0 state tests unchanged.
16. **MPE settings are instrument data, overridden for the session by an incoming RPN 6**
    (2026-12-02, M0 agent): an instrument made for MPE opens ready for it, and a controller that
    announces its zones still wins.
17. **Sample fingerprint: size plus XXH64 over the first and the last 64 KiB**, as 16 hex digits
    (2026-12-02, M0 agent): takes that begin with the same silence collide on the head alone.
18. **LV2 sample paths by fingerprint relink** (2026-12-02, M0 agent): JUCE's LV2 wrapper offers
    no `state:mapPath` and no Worker (*Open* 6 closed).
19. **Flex's 2× plane is made in real time** by the half-band on Bungee's output (2026-12-02,
    manager): every tier's figures then carry over to Flex voices; a Flex-only kernel on the raw
    output measured −20 to −46 dB.
20. **Gate 8c is gated for Rhythmic only, Tonal reported; Gate 8e in cycles under a load rule**
    (2026-12-02, manager): Tonal measured down to 75 % on dense drums, which it is not for, and a
    rerun on a loaded machine read 1.08 % at Speed 2.
21. **Root-key gate: VSCO exact on every label, NSynth pitch class and exact-note floors per source,
    an exclusion list decided by ear** (2026-12-02, manager): the label audit used the tracker's own
    partial measure, so it cannot choose the notes the tracker is scored on.
22. **Test corpus: NSynth and E-GMD (CC BY 4.0), VSCO 2 CE (CC0), 18 committed excerpts**
    (2026-12-02, M0 agent): labelled, openly licensed, and small enough for CI.
23. **Gate 12 in marginal cycles through the engine, one load rule** (2026-12-03, M1 agent): eight
    voices minus none, the least of five runs of 1 s, the measuring thread alone pinned to a P-core
    (`--cpu 4`), the 2× path at r = 1.02 gated and the copy path reported; a run above a 1-minute
    load average of 2 is void: the engine's fixed cost and the loader would otherwise land in the
    voice's figure, and the copy path is the cheapest case, not r ≤ rx.
24. **Gate 5's X = 0 bound is the same loop baked and played at the same ratio and tier, × 1.5**
    (2026-12-03, M1 agent): the baked Bassoon loop alone measures 0.750 at r 2.71 against 0.325 at
    r 1, so a bound taken at r = 1 failed every loop for a reason that is not the seam.
25. **Gate 7: the script generated in code from a fixed seed, goldens per tier within −100 dB**
    (2026-12-03, M1 agent): Basalt's −60 dB cannot tell Standard from High (−62 dB apart); two
    instrument variants carry the 41 targets in 24 slots each, Poly Mode static within a render.
26. **The ring pool is shared by snapshots through a weak reference; retired snapshots are freed
    after one `syncWithLoader()`** (2026-12-03, M1 agent): a pool per snapshot allocated and zeroed
    49.5 MiB per edit, and waiting for every ring of a shared pool to be free never ends.
27. **A stopped ring no job writes is taken back by the next voice, with 4 spare rings and at most
    4 loader workers** (2026-12-03, M1 agent, from the M1b review): a chord replaced within one
    block left new voices without a ring until the dispatcher's next round; waking the dispatcher
    from the audio thread would be a system call.
28. **An offline render settles the instrument on the render thread** (2026-12-03, M1 agent, from
    the M1b review): a bounce started right after a load was silent until the message thread ran;
    the store and the instrument host take locks off the audio path, and listeners stay on the
    message thread.
29. **Legato hands a line to another group's zone when its own group selects none** (2026-12-03,
    M1 agent, found by Gate 4 and the M1b review): a split across groups or a key switch mid-line
    fell silent; a voice no zone takes stays on the line.
30. **CLAP edge cases** (2026-12-03, M1 agent): velocity 0 plays at 1/127, per-note macro
    modulation lands at the sub-block start, note-offs take wildcards, and every note-on (a key
    switch's too) gets its `NOTE_END` at its gate's close: dropping or never ending a note would
    leave a host's note state wrong.
31. **The voice DSP is refactored only bit-exactly against its 696-render battery**
    (`AGATE_VOICE_REFERENCE`, 2026-12-03, M1 agent): the fused filters and the tick cache cut the
    voice from 79 to 48 cycles without a sound change; the remaining options (polynomial LFO sine,
    a prewarp table, SIMD drive) change the sound and wait for a decision.
32. **Modulated seam rows run as their own `[!mayfail]` case** (2026-12-03, M1 agent), as Basalt's
    click gates: their failures (4 of 92 at ≤ 1.035) are measured and shown without blocking CI.
    Revised 2026-12-12: the case gates; CI's reduced grid holds none of the four rows (#4).
33. **No accent of Agate's own; groups take the categorical set** (issue #71, 2026-12-15, the user; supersedes 6's
    lavender, direction A stands): every tool draws with the lane palette the kit defines (common/DESIGN.md,
    *Workbench*, *Lane palette*). What acts (the selection, markers, handles, focus) is the lane's amber; groups'
    and zones' tints are the categorical set "Stepped" in its order, a seventh group cycling to the first, each
    with its name or number beside it; a selected group is outlined in the accent, never in a categorical colour.
    The mocks' lavender and muted group tints (`GT`) are not used; the boards still stand for the layout.
34. **A document that loads wins over everything begun before it** (2026-12-18, M2 agent, from the M2
    reviews): an operation that finishes while a file or session document is loading, or after one
    replaced the instrument, fails at its commit and changes nothing; undo and redo refuse over a load and
    the history is cleared when a load applies; Save refuses while a load is pending. An operation began on
    an instrument that is gone, so its result would overwrite the user's load. Rejected: cancelling every
    running operation when a load is posted (the commit check covers every case, the cancel only some).
35. **Save writes the pending edit, its new samples located by their paths** (2026-12-18, M2 agent): an
    edit whose samples are still being located is what the user sees, so the file holds it. Rejected:
    waiting for the host to settle on the message thread (a blocked editor for up to a load's length).
36. **Crop on a slice, or on a zone sharing its sample, crops within the zone's own region**
    (2026-12-18, M2 agent): a crop read from the whole file moved every slice to the file's ends.
    Rejected: refusing Crop on slices (the user's request is meaningful there).
37. **Find root key keeps a zone's root when no source answers; a number in a file name is a root only
    with support** (2026-12-18, M2 agent): a lone number needs a numbered set across the drop or a
    confident analysis, and a number next to *bpm*, *tempo*, *take*, *copy*, *rr*, *var*, *version* or
    *alt* is never one. A drum hit set by hand to 36 went to 60, and `Loop 120 BPM` played at key 120.
    Rejected: the analysis default of 60 (it overwrote the user's edit).
38. **Zone jobs on overlapping zones run one after another** (2026-12-18, M2 agent): a second Auto-loop
    press started before the first finished and took the same candidate. Rejected: refusing the second
    press (the user asked for the next candidate).
39. **Slicing checks the sound at its commit; slicing from Classic re-slices the stashed slices on the
    same sample** (2026-12-18, M2 agent): a take recorded while onsets were measured was sliced at the
    old sound's onsets, and returning to Slice lost every slice edit. Rejected: cancelling the slicing
    on every edit (an edit to another zone does not change the sound).
40. **Render Flex records the stretched zone's length** (`FlexSettings::renderedLength`, `.agate`
    `renderedLength`; 2026-12-18, M2 agent): the file is the stretched zone and then the stretcher's tail,
    so loop points scaled by the file's length landed late; points scale by the stretched length, the
    tail plays as it does live unless the zone fades out or is reversed, and the file loads beside the
    original (the residency plan never loaded it, so the zone played live Flex). Rejected: trimming the
    tail from the file (it is the release a live voice plays); deriving the length from the hop.
41. **The polyphony cap steals in the plain order, a Flex voice first within a rank** (2026-12-18, M2
    agent): taking any Flex voice first stole a young held Flex note before a plain note in its release.
    Rejected: Flex first across ranks.
42. **The seam buffer's splice is cached per loop and ratio** (2026-12-18, M2 agent): it was rebuilt at
    every wrap, so a one-period loop cost up to 13× the unlooped file (the M2 review); the per-sample
    read through the splice stays (a block path is the next step if Gate 12 needs it).
43. **Gate 8c's "none beyond 10 ms" counts a strong onset the stretcher missed as beyond**, and the
    failing Gate 8 rows are held by name (2026-12-18, M2 agent): a miss is the worst case, not one to drop.
    egmd-117 at Speed 1.25 and 1.5 and Rhythmic's +7 and +12 st starts are held; nothing is loosened.
44. **Without a host tempo, LFO sync runs at 120 BPM and Follow tempo plays at the zone's own tempo**
    (2026-12-18, M2 agent): the instrument has no tempo of its own to fall back on. Rejected: an
    instrument tempo field (a format change for a case the host normally covers).
45. **A Flex pool holds the cap plus 4 slots per config: 11.0 MB Rhythmic, 31.4 MB Tonal at 48 kHz
    stereo** (2026-12-18, M2 agent, measured, flex `MEASURED.md`): the 4 serve voices fading after a
    steal. Rejected: sharing slots across configs (Bungee's state is per type, channels and rate).
46. **Gate 5's own-crossfade bound is max (1, 1.01× the same loop baked)** (2026-12-18, M2 agent): the
    viola ensemble's own crossfade measures 1.0498 baked at r 2.71, a seam the player cannot improve.
47. **A holdout gate runs once: each run is logged in the local corpus and a second refused**
    (`holdout-runs.tsv`, `--holdout-again`; 2026-12-18, M2 agent): the M2 integrate step re-ran all seven
    holdout gates after a fix, and Normalise's NSynth row turned from 1.22 LU (fail) to pass. The first
    figure stands. Rejected: an opt-in flag alone (it relies on remembering).
48. **The voice battery gates on every render bit-exact** (2026-12-18, M2 agent): Settled 31's rule was
    checked only within 1e-6, which a sound change can pass.
49. **Gate 9's Normalise row on the NSynth holdout counts the run after the M2 fix** (2026-12-19,
    manager; amends 47 for this row): Normalise has no tuned constant, so a bug fixed after seeing the
    holdout cannot fit it to the holdout. The first figure (1.22 LU against 0.1) stays in HISTORY.md's M2
    entry and PLAN's *Analysis* gives both. The other holdout failures stand.
50. **A document load's undo and redo refuse whole while the host rebuilds** (2026-12-19, M3 agent, from
    the M3 state review; completes 34): `PresetHost::presetDocumentBusy()` (Agate: the instrument host is
    loading) makes the swap's undo and repeated perform refuse, and a gate action opening the load's
    transaction makes a redo refuse before any parameter moves; JUCE then clears the history. An undo
    during the rebuild had swapped the child back while the worker built the loaded document, which
    then applied over it. Rejected: restoring a snapshot of the host's instrument on undo (two sources
    of truth for one load).
51. **SFZ caps sit ten times above the largest committed kit, with an include count and an expansion
    budget** (2026-12-19, M3 agent, from the M3 formats review): 16,384 includes, 16 MiB of text,
    131,072 regions, 2 Mi inherited definitions, all `$` expansion at most 4 × the text read + 16 KiB.
    A 9-level include fan-out and reused doubling defines reached gigabytes under the old caps.
    Rejected: a byte budget alone (a fan-out of empty files costs per include).
52. **A zip entry claiming more than 100 × its compressed size + 64 KiB is refused** (2026-12-19, M3
    agent, formats review): a deflated bomb filled the extraction cache. Audio and XML compress
    1.1–10:1; a long silent WAV deflated past 100:1 is refused (such entries are stored by the tools
    that write these formats). Rejected: no ratio (the declared size bounds memory, not disk); a
    ratio per file type; refusing the whole archive.
53. **The extracted-entry cache is held to 2 GiB, least recently opened archive first** (2026-12-19, M3
    agent, formats review): it grew with every re-zipped library previewed. Never the archive being
    opened. Rejected: no bound; a size per archive (many small zips evade it).
54. **Zip names Windows or macOS cannot hold refuse the archive; duplicates compare case-folded; the
    writers sanitise what they name** (2026-12-19, M3 agent, formats review): control characters,
    trailing `.` or space, device names (`CON`, `COM1`, …); `zip::safeComponent` for packs, unpacks and
    `.multisample` exports, so a file written on Linux opens everywhere. Rejected: renaming on read
    (an archive that escapes is not trusted, as for `..`).
55. **A stored entry read in place is not CRC-checked** (2026-12-19, M3 agent, formats review): the frame
    reader reads it in pieces, out of order; entries copied out are. A damaged stored sample plays
    damaged. Rejected: a CRC pass over every stored entry at load (a second read of the whole pack).
56. **A save that leaves a sample out of the embedding says which** (2026-12-19, M3 agent, state
    review): `notEmbedded` items in `AgateProcessor::lastSaveReport()` for the M4 warning; the save goes
    ahead with the samples it has. Rejected: failing the save (the host loses the whole state); a
    silent omission (the session seems self-contained and is not).
57. **A/B slots' samples are not embedded** (2026-12-19, M3 agent, state review): the hidden slot is a
    document text; its samples are embedded only where the current instrument uses them, and it
    relinks like any document. The M4 A/B control says so. Rejected: embedding both slots (doubles a
    save for a comparison aid).
58. **SFZ export decodes container samples to WAV and sanitises labels** (2026-12-19, M3 agent, formats
    review): an SF2 or zip member becomes `<Name> Samples/<stem>.wav` (a WAV entry byte for byte), since
    SFZ cannot name a member and every player read the container as one bad sample; `=`, `<`, `>`, `//`
    in a label become `-`, `(`, `)`, `/` and are reported. Rejected: refusing the export.
59. **No exporter ships a changed sample** (2026-12-19, M3 agent, formats review): a found file is
    fingerprinted again at export and one that differs from the document's is left out and reported
    `changedSample`. Rejected: exporting what is at the path (another recording under the instrument's
    name).
60. **FluidSynth's feature-bank rows are gated, the four that differ held by name** (2026-12-19, M3
    agent, formats review): presets 9 (key 60, 1000 ms: the LFO's volume modulation) and 13 (key 62, 50,
    200, 1000 ms: a decay needing another curve, `envelopeCurve`) differ; both presets had been left out
    of the check, so their other rows were never gated. The ConvertWithMoss oracle row stays not run. Rejected: loosening the 1 dB bound.
61. **The browser writes the settings file read-modify-write under a named lock, recents a second after
    the last use** (2026-12-19, M3 agent, browser review): two instances overwrote each other's
    favourites, and each preview wrote the file. Rejected: one writer per process (hosts sandbox
    plugins in separate processes); a write per click.
62. **"Undone to the same text reads unmodified" holds for documents this version writes** (2026-12-19,
    M3 agent, state review): a foreign or older `.agate` is kept verbatim until its first edit rewrites
    it, so undoing that edit gives other bytes. A sound with no baseline reads modified. Rejected:
    normalising every document on load (the file's text is what the report and the session keep).
63. **Every Agate test executable runs with `HOME` and `XDG_CACHE_HOME` in a temporary folder** (Linux;
    2026-12-19, M3 agent, state and browser reviews): the runs wrote the developer's settings, relink
    memory and caches, and an earlier run's cache answered a later one. A Catch listener in
    `tests/env/`, not in `tests/support/` (AgateMeasure compiles that without Catch). Rejected: an
    override per test (one forgotten writes the real folder).
64. **The analysis disk cache keeps one folder per analysis version** (`<cache>/v<N>/`; 2026-12-19, M3
    agent, browser review): two Agate versions sharing the cache deleted each other's entries as
    mismatched. Rejected: keeping only the newest version's entries.
65. **SFZ allocation is gated at 40 × (parse) and 256 × (import) the text + a fixed allowance, not 4 ×**
    (2026-12-19, M3 agent; PLAN *Gates* 10): SFZ is the densest text (`key=60` is 6 bytes and becomes a
    72-byte definition), and the parsers' bound counts every allocation, not the peak; the hostile
    shapes are stopped by the caps (51) instead. The other formats hold 4 ×. Rejected: 4 × for SFZ
    (fails on every real file, measured 29.5 × parse, 159 × import).
66. **Add modulation from a control is scoped to the focus group at Group and Zone scope** (2026-12-19, M4
    agent, integration): "… in <group>", since a slot cannot target one zone; a macro offers none (a macro is a
    source). Rejected: always instrument-wide (the scope the user chose would be ignored).
67. **One sound opens in Quick** (2026-12-19, M4 agent, integration): an empty instrument filled with one sound
    (one group, one sample) shows Quick, never on undo or redo; a file that is not an `.agate` (SFZ, a sample)
    holding one sound opens in Quick, an `.agate` in its saved view. Rejected: staying in the view the drop
    happened in.
68. **The Browser's drag is internal, then the system's past the window** (2026-12-19, M4 agent, integration):
    the editor is a `DragAndDropContainer` whose description is the absolute paths, so the Map and Quick take
    it as a desktop drop; past the window it becomes the system's file drag. Rejected: the system's drag only
    (Linux hosts' windows do not hand it back to the plugin reliably).
69. **The Browser's preview takes the status line's summary while it plays** (2026-12-19, M4 agent,
    integration). Rejected: a line of its own (no room at the minimum size).
70. **The kit's control menus end with the editor's items through `HelpHost::addMenuItems`** (2026-12-19, M4
    agent, integration; common/DESIGN.md): after the kit's items, behind a separator; Halite, Galena and
    Calcite pixel-identical. Rejected: Agate's own right-click handling over the kit's controls.
71. **A file the editor opens applies its `ui` at the document swap** (2026-12-19, M4 agent, integration):
    `Presets` keeps each read file's opening `ui` until the swap, as the host's file source does. Rejected:
    applying it when the read finishes (before the document it belongs to).
72. **Auto-loop keeps Play to end on release** (2026-12-19, M4 agent, integration): the zone job set loop
    fields only. Rejected: resetting the zone's release behaviour with its loop.
73. **One history for parameters and instrument edits, owned by the processor** (2026-12-19, M4 agent):
    Ctrl/Cmd+Z takes back the last edit of either kind; UI state is never in it. Rejected: two histories merged
    by time.
74. **The Map names groups by chips, thinned** (2026-12-19, M4 agent, visual review): a group number on a chip
    (the tint's fill, `onAccent`, ≥ 3:1) at a free corner, at most one of a group within 160 px of another, and
    one on the largest visible part of a group otherwise unnamed. Rejected: a number on every zone (a field of
    chips on a layered map); a legend (the eye travels).
75. **A lit zone is a stronger wash with a 2 px edge, not a fill** (2026-12-19, M4 agent, visual review): 30 %
    in Dark, 52 % in Light. Rejected: the solid fill, which flooded the Map whenever a wide zone played and hid
    the layers above it.
76. **A missing sample is marked, never in coral** (2026-12-19, M4 agent, visual review): hatched with a dashed
    edge on the Map, a crossed box and "(missing)" in secondary in the zone list and the Wave inspector, "Missing
    ·" first in the hover line. Rejected: the caution colour (Bypass's alone, the lane's rule).
77. **An operation that commits during a drag ends the drag first** (2026-12-19, M4 agent, code review): the
    builder's `aboutToCommit` hook lets the editor record the drag's step, the operation's lands on top, and the
    drag's later moves are dropped until the release. Rejected: holding the commit until the release (a
    worker's result waiting on the pointer); losing the drag's step (the old behaviour).
78. **A notch or arrow always moves the read-out** (2026-12-19, M4 agent, behaviour review): instrument values
    double their step until the text changes (`visibleStep`); parameters' steps grow the same way from where
    they are (`AgateController::step`). Shift, a fifth, may stay under a parameter's read-out. Rejected: a kit
    `Controller::stepFrom` hook (a kit change for the fine step); a larger fixed step (coarse where the range is
    linear).
79. **A bare typed number takes the unit the field shows** (2026-12-19, M4 agent, behaviour review): "250" in a
    field showing ms is 250 ms. Rejected: seconds always (the field said ms).
80. **The on-screen keyboard's note-offs are never refused** (2026-12-19, M4 agent, code and behaviour
    reviews): past a full queue they wait in a 128-bit set the next block reads; the editor lets every key it
    holds go when it closes, the strip on focus loss and when hidden. Rejected: a larger queue (still finite).
81. **Disabled kit buttons get Agate's `DisabledCover`** (2026-12-19, M4 agent, visual review): a sibling over
    a disabled filled or menu button, the panel with a `line` outline and the label in `faint`. Rejected: a kit
    change (the lane's three other plugins to prove unchanged for one plugin's need); the 45 % alpha (read as
    pale, not off).
82. **A failed or cancelled Quick drop over a sound gives the old sound back** (2026-12-19, M4 agent, behaviour
    review): the clearing step is undone when the drop does not finish `done` (it stays on the redo stack).
    Rejected: clearing inside the drop's own step (the drop operation cannot replace the sound); keeping the
    cleared group.
83. **The Wave's peak memory is bounded** (2026-12-19, M4 agent, code review): 48 MB, least recently asked
    out first, the newest kept even alone over the limit; a failed read is tried again after 10 s. Rejected:
    unbounded (a session browsing many samples grew without end); forgetting failures at once (a missing file
    asked every frame).
84. **The README's screenshots show a named instrument at Instrument scope** (2026-12-19, M4 agent, visual
    review): the snapshot tool saves the scene's instrument as a user instrument first (its own HOME). The
    headline is the Map's layered piano (`map-01-default-dark`). Rejected: "Unsaved •" in a product shot;
    editor-01's test instrument (less of the Map).
85. **The first release is 0.1.0, a beta** (2026-12-19, M5 agent, fix step): "Ship v1.0" in the M5 row means
    Agate's first release, at its folder's version 0.1.0, a beta like every sibling before 1.0 (root README);
    1.0 comes when the frozen identifiers freeze. Pushing, tagging, publishing and the shared first-release edits
    (`docs/RELEASING.md` §3) are the user's. Rejected: numbering the first release 1.0.0.
86. **Parameter read-outs parse back to themselves** (2026-12-19, M5 agent, validation; clap-validator's
    `param-conversions`): a non-zero time under 0.005 ms reads "0.01 ms"; Volume and Pan take two decimals where
    one would land on the floor or the centre ("-59.99 dB", "L 0.04"). Tested on 20,001 points per parameter.
    Rejected: two significant digits below 0.01 ms (meaningless below a sample, fragile at 0.005).
87. **Typed text the CLAP wrapper hands over as Latin-1 is decoded again as UTF-8** (2026-12-19, M5 agent,
    validation): clap-juce-extensions passes the host's UTF-8 as `const char*`, so "−∞ dB" arrived garbled;
    `getValueForText` repairs text whose bytes form valid UTF-8. Rejected: ASCII read-outs in every format; a
    patch to clap-juce-extensions in `cmake/patches` (shared by every plugin).
88. **A reused Flex slot drops Bungee's first two output chunks after a reset** (2026-12-19, M5 agent, gates):
    those chunks still blend the previous note's grains at valid positions, so a slot's later notes began with
    up to 512 (Rhythmic) or 2048 (Tonal) frames of the note before. An intended sound change for a reused slot;
    a fresh slot is unchanged and the goldens hold no Flex, so nothing was re-recorded; a test compares a used
    slot with a fresh one to the bit. Rejected: a new stretcher per note (allocates on the audio thread);
    judging chunks by position (the stale ones carry valid positions).
89. **A Flex voice makes plane O only when the player reads it** (2026-12-19, M5 agent, gates; test from the
    fix step): at ratio 1 on both ends of a tick and a whole position the player copies plane E, so the
    half-band waits and is made from the player's trailing edge once a tick wants it. A voice bent off the
    root mid-note renders to the bit as one that made plane O all along (`[planeo]`). Rejected: computing the
    half-band always (0.11 % of a core per voice at the root in an interleaved A/B).
90. **The Flex voice budget is gated where the half-band runs** (2026-12-19, M5 agent, fix step, review of
    Settled 89): the budget was written "r = 1, the half-band included"; since 89 the root skips the
    half-band, so the root rows are the copy path and the rows off it carry the budget, scaled with r as
    *Budget and cap* says: ≤ max (1, r) % at Speed 1 for ±1, ±12, +24 st and for 44.1 and 96 kHz files at the
    root. Rhythmic passes every row; Tonal fails four, by 2–10 % (1.098 % at +1 st against 1.059). Rejected:
    redefining the budget as the copy path (the gate would pass on the one ratio that skips the work);
    gating only +1 st.
91. **Gate 8e's note-on bound stays 1.5 ms, failing** (2026-12-19, M5 agent, fix step): sixteen fresh Rhythmic
    slots take 3.84 ms in their first block; the M0 figure (1.46 ms) came from reused engines. A bound fitted to
    the measurement (4.5 ms, proposed by the gates step) would still exceed a 128-sample block (2.67 ms at
    48 kHz), which is what the gate protects; the manual names the limit. The fix is a design that spreads a
    chord's start-up grains over blocks. Rejected: 4.5 ms.
92. **Flex cost is measured on held notes from 0.1 s** (2026-12-19, M5 agent, gates): the note-on row carries
    the start-up grains; the from-the-note-on figure stays in each row's note. Rejected: gating the
    from-the-note-on figure (it mixes the note-on into the per-voice budget).
93. **Relink is Agate's own dialog in the kit dialog's look** (2026-12-19, M5 agent, ui-gaps): opened from the
    status line's count, the Map's and zone list's menus and Wave; the search runs off the message thread,
    closing stops it, a finished search is one undo step. Rejected: growing the kit's `Dialog` in `common/`
    (three plugins to prove unchanged); chained kit dialogs (lose the progress).
94. **Settled 56 and 57 are kit dialogs, and embedding gets a control** (2026-12-19, M5 agent, ui-gaps): a save
    that left samples out names them with Relink…; the first A/B switch with embedding on says the other slot
    is not embedded; *Embed samples in the session* is the instrument menu's last item, an undo step.
    Rejected: the help card; the status line alone.
95. **The Browser drains for at most 1 ms a frame, its batches sorted on the listing thread** (2026-12-19, M5
    agent, ui-gaps): each entry carries an order key equal to `compareNatural` on plain names. Gate 13 (a)
    17.10–17.27 ms against 20 in 12 runs at load ≤ 1.8. Rejected: a 4 ms budget (measured 20.15 ms); one
    batch a frame (the merges grew with the list).
96. **The factory pack is CC0 only, 17 instruments, built by `tools/content`** (2026-12-19, M5 agent, content;
    rules in `tools/content/README.md`): VCSL, VSCO 2 CE, Osiris Piano, Karoryfer's legato vocal tutorial and
    Caveman Cosmonaut, Virtuosity Drums, each pinned with its CC0 text checked; FLAC at source rate and depth;
    a chord or demo at velocity 127 peaks at −3 dBFS; the pack a separate download, not in the installer.
    Rejected: Salamander (CC BY 3.0 breaks CC0-only); VCSL alone (no orchestral strings, winds or brass);
    importing the source SFZs through Agate's importer (no crop, loop choice, levels or root checks).
97. **The content build carries what a source region says, or stops** (2026-12-19, M5 agent, fix step, content
    review): `tune` becomes the zone's fine tune (Vocal Ah was 19–60 cents flat on 14 zones), `loop_mode=one_shot`
    the zone's one-shot (Osiris's undamped top keys), an uncarried pitch opcode stops the build; overlapping key
    ranges a source masks with `note_polyphony=1` are trimmed to the nearer root (Osiris key 41 sounded two
    samples); looped instruments order their velocity layers by the held level (K-weighted 0.5–2 s), not the
    attack. The check fails a fine tune or one-shot off the spec and any two zones of a group sounding together
    without round robin. Rejected: a tuning gate against the pitch tracker (VCSL's harp, harpsichord and
    vibraphone have outliers of 30–49 cents with no source tuning to carry: reported for the listening pass
    instead); the group's note polyphony 1 for the piano (Agate's counts earlier notes on the key, not the
    zones one note starts: both would still sound).
98. **Load into RAM stays on, 1 GiB per instrument, without a control in 0.1.0** (2026-12-19, M5 agent, fix
    step, manual review): the manual and release notes now say an instrument under the limit is held whole (the
    factory piano 710 MB), and the Preload setting matters only when it streams. Rejected: building the control
    in the fix step (a new settings item, its self-test and screenshots); turning it off by default (a change
    to a measured default with no listening or host run behind it).
99. **No embedded-size warning in 0.1.0** (2026-12-19, M5 agent, fix step, manual review): the manual promised a
    warning above 512 MB that nothing calls; it now says there is none, and `embeddedSampleBytes()` stays for
    it. Rejected: building it now (a threshold the self-test cannot reach without a 512 MB instrument).
100. **A new session's Map shows C0 – B6** (2026-12-19, M5 agent, fix step): the fallback zoom (24–107) is the
    zoom menu's entry, as the docs said; an opened instrument brings its own (All keys when it has none).
    Rejected: 24–96 (C0 – C6, no menu entry); All keys for a new session (the Map's zones too thin to read).
101. **The development machine is a desktop; the power rule reads the governor** (2026-12-19, M5 agent, fix
    step): `chassis_type` 3 and only USB-C `ucsi-source` supplies (scope Device); their "Discharging" is a port,
    not a battery. Earlier entries that say "on battery" (M4's Gate 13 (a) red "on battery", HISTORY) mean
    the `powersave` governor at load. Timed figures report the load average and the governor. Rejected: keeping
    the battery wording.
102. **POSIX calls in tests and tools are guarded for Windows** (2026-12-19, M5 agent, fix step, ship review):
    every `getloadavg` sits under `__unix__ || __APPLE__` like `common/testing/Gates.cpp`; the casts are
    `std::ptrdiff_t`, the snapshot tool's `setenv` Linux-only. Found by reading; a Windows CI run is the test.
    Rejected: a lint test for POSIX names (a list that never ends).
103. **The first Windows CI run: allocation bounds scale with the library, two Flex rows held there, an unknown
    load voids the SFZ cost** (2026-12-22, CI run 51052059001): the allocation rows count every `operator new`,
    and MSVC's containers grow by 1.5 × where libstdc++ and libc++ double, so the same code counts up to 1.5 × the
    bytes; the preset header read (200 bytes over 4 × the input) and the SFZ fuzz import (168 bytes over 256 ×
    + 64 KiB) failed by that. Their bounds scale by 1.5 under MSVC's library (`tests/support/AllocationBound.h`).
    Gate 8's 8c `egmd-117` at 0.75 × (11 of 12 onsets found) and Gate 4's Speed-jump crest (0.036 dB over the
    steady state's worst, both about −88.3 dB) are held by name on MSVC only, findings like the four held
    everywhere; Linux gates them. Windows has no load average, so the SFZ cost (16,225 regions/s on the shared
    runner) is void there, as a load above 2 is. Rejected: one bound for every library (either loose on
    Linux or red on Windows); holding the rows on every system (Linux passes them).
104. **The importers' numbers go through `json::parseDecimal`, not `std::from_chars`** (2026-12-23, CI run
    51063112390, the first macOS build): Apple's libc++ has no floating-point `from_chars` (Xcode 16.4), so the
    `.multisample` and Decent Sampler readers did not compile there. One strict reader (the whole text, a finite
    decimal, any C locale) replaces their two copies. Rejected: `strtod` alone (it takes hex, `inf` and trailing
    text).
105. **The first macOS test run: the pitch loops check for a cancel every 8 frames, the cancel latency is a paced
    test** (2026-12-23, CI run 51277086234): three of 595 tests failed. Two read a `SampleRef` of an instrument
    already gone (`DemoM2Tests`, `BuildTests`; test bugs). The third, a cancel within 50 ms, took 290.6 ms: a
    background-priority worker on the shared runner with a check every 64 frames. The check is one atomic load,
    so it runs every 8; the bound is wall-clock time and joins the `[paced]` tests, while what a cancelled job
    delivers is still gated everywhere. Rejected: a longer bound (it would hide a slow cancel on Linux).
106. **Gate 13's preview latency follows the load rule, a tmpfs only drops the cache check** (2026-12-25, #77,
    to confirm): a reading over 50 ms above load average 2 is taken again up to three times, then void; within
    50 ms it counts at any load, since load only makes a preview later. An unknown load (Windows) still gates,
    unlike Settled 103's cost row, because the limit passes there. On a tmpfs the pages can't be dropped, so that
    row is not gated and says why; the 50 ms limit stays on the warm read. Previews that never sound and
    audio-thread allocations fail at any load. Rejected: a higher limit; voiding every reading above 2 (a pass
    under load is still a pass); taking the latency out of the gate on a tmpfs (a slow warm read is slow).
107. **Gate 5's four modulated rows need a decision; the gate stands until then** (2026-12-25, #4; decided: 111):
    the player plays the moved passes as an offline render of the same passes does (the jump equal within
    0.0001, the outputs −81 dB or closer), and the measure can't tell a seam from the recording itself: the
    same recordings with no loop read over 1 in 13–31 % of places. Evidence: `src/dsp/player/NOTES.md`, *The four
    modulated rows*. The options: (a) bound the modulated rows by the same moved passes baked, max (1, 1.01×
    baked), Settled 46's rule carried over (proposed: it still fails a player that adds anything); (b) leave them
    failing by name; (c) match the crossfade's gains to where a moved loop lands. (c) is a sound change with its own
    issue, #90 (a moved loop's crossfade dips about 3 dB in its middle), and releases only the trumpet's rows.
108. **The keyboard strip takes one finger at a time** (2026-12-26, #100, to confirm): the first pointer down owns
    it, any other does nothing, and a note whose release got lost ends at the next frame, so none is left
    sounding. Open: one key per finger, the natural behaviour of a keyboard on a touch screen. It needs a held
    note per pointer and a rule for the focus key, a design change of its own.
109. **Typed text goes through the shared reader** (`common/plugin/TypedNumber.h`, issue #107, 2026-12-26, to confirm), the
    parameters' and the editor's own fields': a decimal comma works in every field, "1,000 Hz" is 1000 Hz (refused
    before), Poly Mode and Quality take their names in any case and keep their place on any other text, and a lone "-" no
    longer sets the browser's level to 0 dB or an LFO's phase to 0.
110. **A file's header and samples are not trusted** (2026-12-26, #110, #115, to confirm): Flex works from 1024 Hz to
    below 1 048 576 Hz for both types (the stretcher's limits, `src/dsp/flex/NOTES.md`, *File rates*); outside it the
    zone plays without Flex and the editor says so. The analysis takes 100 Hz to 1 048 576 Hz, a stream's ring never
    grows past a 768 kHz file's. NaN, infinity and samples past ±10^15 load as 0, resident, streamed, analysed and
    recorded; every other sample keeps its bits. A length is bounded by what the file's bytes can hold
    (`src/dsp/stream/NOTES.md`, *Load*); a file that holds what it claims reads as before.
111. **Gate 5 holds a modulated crossfade against the same passes baked into a file** (2026-12-27, #4, the user's decision;
    option (a) of 107): step and jump ≤ max (1, 1.01× the baked passes'), Settled 46's rule. The gate logs each pass the player took, writes
    them into a file and plays it without a loop under the same vibrato. All 295 rows pass. A player broken on purpose (a moved loop's crossfade
    cut to a sixteenth) fails 11 of them. No sound change.
112. **A loop moved by modulation keeps the gains of its own seam** (2026-12-27, #90, the user's decision by ear): today's crossfade and the
    equal-power one sounded best, gains matched to each landing did not. Today's stays: equal power trades the dip (typically
    2.3–3.2 dB) for bumps of up to 3 dB. The dip is a known limit in the manual.
113. **Names a whole number of octaves off follow the pitch** (2026-12-27, to confirm): beside the two octave conventions, a
    drop's vote takes any shift of whole octaves when at least 8 files and three quarters of the voters agree on it, and the
    drop and Find root say "The names are 2 octaves above the measured pitch: the roots follow the pitch". A set of 20 sung
    vowels named `eb3` … `bb4` sounded two octaves under its keys. Eight, because a small set can share the analysis's own octave
    error (six VSCO organ notes do). The order header, name, analysis stands, and so does the vote between the
    two conventions. Rejected: taking the analysis for single files that disagree (its own octave errors, 6.8 % on NSynth).
114. **A loop's tempo from its length: exact fits, then 1, 2, 4, 8 … bars, then the closest to 120** (2026-12-27, to confirm):
    the closest to 120 within 1 % came first and gave a two-bar loop at 96 BPM 143. A number alone in the name that makes the
    length whole bars wins (`Kit Loop 96`), a sloppy trim included, unless another tempo fits to the sample. Known limits, unnamed:
    3, 6 or 12 bars at 120 read as 80, 174 as 87. Rejected: 120 first whenever it fits exactly (4 bars at 80 and 8 at 160 would read 120).
    The browser and the slicer read "bpm" in a name with one parser.
115. **The analysis reads samples inside packs, libraries and SoundFonts** (2026-12-27, to confirm): through the
    loader's readers, handed to the service (`ContainerSamples`), with one decode for both, so a pack's instrument has
    loop candidates, Auto-loop, Crop, Normalise and Find root like a plain file. The cache key names the entry, since
    every sample of an archive has the archive's fingerprint. What reads the sample to write a new file (Crop to new
    file, Render Flex) stays refused with the reason. Rejected: linking the analysis against stream and formats (each
    area's tests build alone); unpacking the entry to a temporary file.
116. **A new instrument nobody touched has nothing unsaved** (2026-12-27, to confirm; narrows 62): no dot, and opening
    another asks nothing, while the document was never written and every parameter is at its default. Rejected: a
    baseline taken when the presets are made (an instance restored later would compare with it); an edit undone back
    to empty counting as new.
117. **The header shows an instrument's own name** (2026-12-27, to confirm): it said "Unsaved" for everything outside
    the preset list, which is every import and every instrument in a pack. One opened from a pack or bank also starts
    unmodified, as an imported file does. The name goes in once the load applies, so a failed load changes nothing.
    Rejected: the document's `meta.name` (a file saved under another name would show the old one).
118. **Gate 13 reads a late preview again when the load is unknown** (2026-12-27, #77, to confirm; extends 106):
    Windows has no load average, so one busy moment on a shared runner failed the gate at the first reading. Up to
    four readings, then it fails: with no load to blame, a preview late four times is late. Rejected: void (Windows
    would never gate).
119. **Work a user waits for runs at low priority, not JUCE's `background`** (2026-12-27, to confirm): the analysis, the
    browser's listing and headers and the relink search. macOS gives `background` its class for work nobody waits for:
    the efficiency cores and throttled disk reads. An Optimized drop of five files took 66–77 s on the macOS runners and
    once ran into its test's 120 s limit, against 3 s on Linux, where JUCE's classes are all alike. The stream loaders
    stay at `high` and still win. Rejected: a longer limit (it would hide the wait).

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

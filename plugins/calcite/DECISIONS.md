# Calcite: Decisions

The decision logs moved out of PLAN.md (*Agreed*, *Settled*): each entry with its date and reason,
numbered as PLAN.md, the NOTES and the code cite them. Kept local beside PLAN.md (.gitignore). Where
an entry and a PLAN.md section disagree, the entry rules. Search it for the area a task touches
(`grep -n`) rather than reading it whole; new entries are appended here.

## Agreed

With the user, 2026-12-05:

1. **A reference A/B for the master bus**, the reference as a track on the grid in the project.
2. **Pressing the button plays only the reference** in place of the mix.
3. **The reference bypasses the mastering chain**: it reaches the output after the chain's
   plugins, through Switch.
4. **Tap on the reference track outputs silence**, so the reference is never in the mix and never
   goes through the chain; no routing or muting in the DAW.
5. **Loudness matching** of the reference to the mix.
6. **Click-free switching** by a short crossfade.

Proposed on 2026-12-05 and confirmed by the user on 2026-12-10:

7. **Two plugins**, Tap and Switch, rather than one plugin with a role switch. Clearer in the
   host's list, and a wrongly set role (silencing a track by accident) cannot happen. Alternative:
   one "Calcite" with a Tap/Switch selector, one binary to install.
8. **In-process registry first**, cross-process shared memory only if M0's host study says a
   common Linux setup needs it (*Open* 2).
9. **Render safety**: offline renders always pass the mix.
10. **No Standalone** format.
11. **Several Taps**, chosen in Switch by name (one Tap: no choice to make).
12. **Match window** 30 s sliding integrated loudness, gain −24 … +6 dB, 2 s smoothing, reference
    only. Alternatives: whole-playback integrated; short-term; matching the mix down instead.
13. **Accent** chosen from a mock canvas in M2.
14. **Listen not stored**: a session always opens on Mix.

Proposed after M0's host study and confirmed by the user on 2026-12-10 (*Host study (M0)*):

15. **The handover is keyed by timeline position**, stream order only while stopped.
16. **OS shared memory from v1**, one segment per user, so Taps pair across processes too.
17. **The Handover gate** covers seeks, loops and render-ahead up to 1 s, aligned against the
    playhead position.

Chosen by the user on the mock canvas on 2026-12-10 (M2):

18. **Accent B, pale amber** (`#efd59c` Dark; Light fill `#f1d8a2`, ink `#6e5522`). Alternatives on
    the canvas: A honey `#efc35a` (too near Halite's amber), C mangano rose `#ee93b2`.
19. **Switch layout B with A's Match:** Listen as two panels, each with its loudness, and under them
    layout A's Match block: the switch and the match figure, the difference, shown whether Match is
    on or off. Alternative: layout A, one wide two-half button over Reference, Match and a Trim knob.

Chosen by the user on 2026-12-10 (M3):

20. **The suite installers learn folders with several plugins and no Standalone**, and Calcite joins
    `installer/plugins.tsv` as one entry. Alternatives: a Linux tarball only, the installers later; Tap
    and Switch as two entries (two boxes to tick, one could be installed without the other).

Chosen by the user on 2026-12-10, after the REAPER run on two plain tracks (*Placement*):

21. **Any track is opt-in:** Switch on the master bus keeps no latency; a Placement setting, Any track,
    adds a fixed delay so Switch works on any track. Alternative proposed: the delay always on (simpler,
    but 20 ms of latency for everyone using Switch as intended).
22. **Placement in sight, and a gear that reads as one** (the user, the same day: ⚙ looked like a sun, a
    theme switch, with unrelated choices behind it). Placement is a drop-down at the right end of Switch's
    status line, always naming the choice; the kit's gear gets six teeth, in Halite too. Alternatives: a
    lit "Any track" button in the header beside Bypass; a three-dot menu icon in Calcite only.

## Settled

Decided in M1 (2026-12-10) under decide-and-report; each with the alternative left.

1. **Segment layout:** 16 slots, 2¹⁸ frames each, ≈ 64 MB of address space per user, written pages
   only (≈ 4 MB per Tap that played). Alternative: a ring sized per rate; more slots.
2. **A tag per frame**, not per chunk: any block boundary, any seek point. Alternative: 64-frame
   chunks with partial-fill masks (an eighth of the tag memory).
3. **Liveness by process ID and its start time**, no heartbeat: a crashed host's slots are
   reclaimed by the next Tap.
4. **A duplicate link ID is renewed on the newcomer**, so the original keeps its Switch.
5. **A bypassed Tap sends nothing** (and stays silent): Switch says No signal.
6. **Stream order only while stopped or without a position**; Taps of other processes are listed
   (marked as such for M2's list).
7. **Auto choice** only with nothing chosen and exactly one live Tap; the choice is then stored.
8. **Two Switches on one Tap** each read the whole reference (reads change nothing).
9. **Every fade on a raised cosine** (crossfade angle, source fade, Trim, Match on/off): a linear one
   reads about −53 dB on the click gate.
10. **Match smoothing:** one-pole, 0.5 s time constant (98 % in 2 s); the first reading, and any
    while the mix plays settled, taken as it is; the drift a line per block.
11. **The loudness window holds non-silent blocks only** (the −70 LUFS gate decides entry), so a
    pause keeps both readings.
12. **A new Tap** fades the old one out over 10 ms, then in, and restarts the reference meter.
13. **Rate mismatch** plays silence with its own status.
14. **Mono Switch** plays `0.5 (L + R)` of the reference.

Decided in M2 (2026-12-10) under decide-and-report; each with the alternative left.

15. **A header of Calcite's own** (`MiniHeader`: cube, name, role, Bypass on Switch, ⚙). The kit's
    `Header` is laid out for 720 px and carries a preset field Calcite has no use for. Alternative: give
    the kit's `Header` a compact mode without presets (common code, Halite's pixels at stake).
16. **An empty preset host for the kit's controller** (`KitHost`: no presets, no A/B, no undo history,
    the processors unchanged). Alternative: the processors implement `PresetHost`, or the kit's
    `Controller` stops requiring one (common code).
17. **The match figure is published whether Match is on or not** (`Readouts::matchDb`), for Agreed 19;
    no figure until both sides were measured once.
18. **Tap's send meter** from `TapProcessor::takeSendLevels`: the largest peak since the editor's last
    frame (compare-and-swap) and the last block's mean square; peak falls 26 dB/s, RMS over 300 ms,
    −48 … 0 dBFS. Alternative: a level ring per block (more memory, nothing more to see).
19. **Window sizes:** Switch 420 × 240 (minimum and default) to 1260 × 720, ⚙ S/M/L 420 × 240,
    560 × 320, 700 × 400; Tap 320 × 140 to 960 × 420, S/M/L 320 × 140, 400 × 176, 480 × 210. The
    loudness figures grow with the panels, 26 to 48 px; type otherwise keeps its size.
20. **No undo keys, no Help on Tap:** a handful of controls and no presets leave nothing worth undoing;
    Tap's window is too small for the kit's dialog. Alternative: the kit's undo and redo buttons.
21. **The Reference list** reads the Taps four times a second and when the menu opens; two Taps of one
    name read "Reference", "Reference (2)"; another process's Tap says so. Alternative: a Tap's link ID
    beside its name (exact, but noise for the usual case).
22. **The snapshot tool maps a segment of its own** (`/calcite-ui-<pid>`), so it never pairs with a
    host the user has open, as the tests do.
23. **Both plugins ask the host for keyboard focus** (a new opt-in `KEYBOARD_FOCUS` in
    `myzel_add_plugin`; every other plugin keeps `EDITOR_WANTS_KEYBOARD_FOCUS FALSE`): JUCE's macOS
    wrappers otherwise refuse the editor keys, Tap's name field and Space alike. A click on a Listen
    panel gives the editor focus; a held Space toggles once.
24. **The theme across the two binaries:** each window re-reads the stored theme once a second
    (`followTheme`), since a theme chosen in Tap cannot reach Switch's copy of the kit's theme in
    another shared library. Alternative: re-read on focus or visibility only (a window left open would
    stay in the old theme).

Decided in M3 (2026-12-10) under decide-and-report; each with the alternative left.

25. **The loudness gate's music is Basalt's two AlbumDB masters**, copied byte for byte into
    `tests/corpus` (git stores them once), each 5 s looped. Alternatives: longer excerpts of other songs
    (several MB in the repository for a 30 s window); reading Basalt's folder (one plugin's tests
    depending on another's files).
26. **A write generation in every frame tag** (7 bits, counted per block of Tap's, positions keep 40
    bits), layout 3. Alternatives: a count per frame from the old tag (one more load per frame); a
    separate sequence word per frame (another 2 MB per slot).
27. **clap-validator's findings are accepted:** Switch fails its three state-reproducibility checks
    because Listen is not stored (Agreed 14); Tap's *param-conversions* crashes in the validator (a
    division by zero for a plugin without parameters, `params.rs` line 82); the denormal timing and
    random state warnings as Halite's (its Settled 137). Alternatives: storing Listen (against Agreed
    14); a dummy parameter on Tap (noise in every host's list).
28. **The manual promises one computer and one user account**, not one process: Agreed 16 made pairing
    across processes work, so the plan's "one-process requirement" no longer applies. Sandboxed hosts
    (Flatpak, GarageBand) are named as untried.
29. **The release notes' platform lines assume a green CI run** on Windows and macOS (as Halite's did):
    the Windows and macOS branches of `Segment.cpp` have never compiled.
30. **The excerpt gate runs at the excerpts' 44.1 kHz,** which also gives the match a rate other than
    48 kHz; the synthetic match gate stays at 48 kHz.
31. **Tap's name has no automatic numbering** ("Reference 2"): the Reference list tells two of one name
    apart (Settled 21); the manual describes that.
32. **The removed layout-2 segment:** `/dev/shm/myzel-calcite-2-1000` (no process had it mapped) was
    deleted; layout 3's is the live one.

Decided after M3 (2026-12-10, Placement) under decide-and-report; each with the alternative left.

33. **Any track's delay: 20 ms, or the host's largest block if longer** (960 samples at 48 kHz), so
    a Tap a block behind has written all Switch reads. Alternatives: a delay measured at run time (a
    latency that changes on its own); a fixed 1024 samples (shorter at high rates).
34. **Placement is session state** (`anyTrack`), not a host parameter: an automatable latency would make
    the host re-align mid-play. (First in the ⚙ menu; moved to the status line by Agreed 22.)
35. **A change of Placement dips the output** for 10 ms on a raised cosine and swaps the delay at 0;
    the delay line is fed all the time, so the new delay starts with its history. Alternative: a
    crossfade between the two delays (two reads of the reference during the fade).
36. **Tap late needs 0.25 s of misses on end** (or twice the delay, if longer), each one a frame the
    running Tap had not reached yet: Any track's first reads, before the play position, and a host's
    one-off reordering stay quiet. A Tap silent for 250 ms is No signal, not late.
37. **No layout change:** "not reached yet" is read from the frame tags (an older position of this
    epoch, another epoch, or none) and the Tap's last write time. Alternative: a timeline head in the
    slot (layout 4; exact, but a new segment for every user).
38. **Space stays Listen's in Switch, whatever has focus** (issue #45, 2026-12-11): the kit's buttons take
    Space as well as Return, and Switch turns that off on its own (the panels, Reference, Match, Placement,
    Bypass, ⚙; `HelpedButton::setTakesSpace (false)`), so Space toggles Listen even after Tab and those
    buttons take Return. Tap's buttons keep the kit's Space. Alternative: Space clicks the focused button
    (the usual rule; Space would bypass or open a menu where the manual promises Listen).
39. **The write generation takes 25 bits, layout 4** (issue #61, 2026-12-13): the tag keeps the position's
    bits 18 to 39 only, the ring index holding the low 18, so the range stays 2⁴⁰ samples. With 7 bits
    a Switch preempted mid-frame while the threaded test's unpaced Tap wrote 128 × k blocks took a torn
    frame. Alternatives: fewer position bits for the generation (a shorter range); only the test
    accepting tears 128 passes apart (the limit stays in the design).
40. **Left and Right choose the Listen panel, Space is the host's** (issue #62, 2026-12-14): Space is the
    transport in every host, and a Switch window in focus took it. Left listens to Mix and Right to
    Reference, the panels' sides; a held key changes nothing. Supersedes 38 and the Space in 23: the kit's
    buttons take Space again (Tab focus only; `HelpedButton::setTakesSpace` is gone). Trim in focus keeps
    the arrows for its steps. Alternatives: a letter (L for Listen); Tab (the keyboard's focus traversal);
    no key at all (map `listen` in the host).
41. **Match is off by default** (issue #64, 2026-12-14, the user): a new Switch plays the reference at its
    own level until Match is switched on; a session keeps the value it saved, and one saved without it
    takes the default. The match figure shows either way (17). The snapshot tool's bench turns Match on,
    so its scenes and the committed screenshots show it applied. Alternative: on by default (Agreed 5's
    reading until now).

Chosen by the user on 2026-12-15 for issue #63 (several references in one click), the rest decided while
building it; each with the alternative left.

42. **Reference slots beside Mix, room for three, up to sixteen** (the user): Mix │ Ref 1 │ Ref 2 │ Ref 3
    in one row, an A/B/C/D, in the 420 px window, whose panels give up the "LUFS" unit where they are
    narrow (the status line names it). A Tap in a slot past the third shows that slot and widens the window
    by one panel and its gap; emptied, the slot goes and the window narrows. Sixteen slots, one per Tap the
    segment holds. Alternatives: a fixed three, four or five; a smaller cap (8).
43. **`listen` stays Mix/Reference; a `reference` choice (Ref 1 … 16) names the slot** (the user), so a host
    key mapped to `listen` still toggles A/B, between Mix and the slot last chosen. `reference` is saved;
    Listen still is not (Agreed 14). Alternative: one `listen` choice, Mix and Ref 1 … N.
44. **A Trim per slot, as host parameters; one Match switch** (the user): `trim1` … `trim16` (version hint 2,
    with `reference`), listed by the host whether the slot is used or not; `trim` and the state's
    `referenceId` from 0.3.0 become Ref 1's when a session loads. Each slot's match is its own difference to
    the mix. Alternatives: Trims as session state (a short host list, no automation); one shared Trim.
45. **Switch fills its slots** (the user): a Tap this Switch has not seen before takes the first empty slot,
    in the segment's order; after that only a choice in a slot's menu moves it (choosing a Tap another slot
    holds moves it there, "No Tap" empties a slot and it stays empty). A slot keeps a Tap that is gone, as a
    session reloading builds its Taps after Switch. Tap and the segment's layout are unchanged, and two
    Switches may order their slots differently. Supersedes 7 (auto choice of the only Tap) and the drop-down
    of 21; the menu keeps 21's naming. Alternatives: Tap picks its slot (a slot number in the segment, layout
    5, every Switch the same order); any unplaced Tap refills an emptied slot (the first build: "No Tap" then
    did nothing while another Tap waited).
46. **Every filled slot is read and metered all the time**, and a slot not heard takes its match as it
    stands, so a switch lands on a settled match instead of gliding (dsp/NOTES.md, Switch). An empty slot
    reads nothing. About 0.03 % of a core a filled slot: 0.11 % on Mix and 0.17 % on a reference with
    three, 0.46 % and 0.53 % with sixteen (load average 3.9). The budget, 0.2 %, holds for three; more slots
    cost their share. Alternative: read only the heard slot (a match that glides in at every switch).
47. **A new choice waits until the running crossfade lands** (at most 20 ms): a choice made mid-fade turned
    a level round mid-ramp, a corner at −48.7 dB on the click gate; every fade now starts settled
    (−102.7 dB). Alternative: a level that turns round on a raised cosine (still a corner in its slope).
48. **Layout B** (the user, on the mock canvas https://claude.ai/artifact/BGi2T8itYrD6ka4EYmTeKK): under each
    slot's panel its match figure and its Trim; under Mix the Match switch and the TRIM title. Alternative:
    layout A, one Match figure and one Trim, the heard slot's.
49. **Left and Right step** through Mix and the shown slots holding a Tap, one step a press (a held arrow
    steps once); Right from Mix is Ref 1. Extends 40. Alternatives: a key per slot (1 … 9); stepping through
    empty slots too.
50. **The window widens through the kit** (`EditorShell::extraWidth`, `extraWidthChanged`; common/DESIGN.md):
    the stored size and ⚙'s sizes are the window for three slots, so a size chosen once holds whatever the
    slot count, and each slot more adds the panel width that size gives. Halite and Galena add nothing
    (their snapshots pixel-identical). Alternative: Calcite resizing itself and storing the widened size (a
    window saved with four slots reopening too wide for three).
51. **Calcite draws with the lane palette** (issue #71, 2026-12-15, the user; supersedes Agreed 18): no tool keeps
    a colour of its own, the header's cube included. The lit panel, the lamp, Match and focus take the lane's amber
    and its Light split (common/DESIGN.md, *Workbench*, *Lane palette*); every contrast pair Calcite draws is one of
    the kit's. Alternative: the pale amber kept as Calcite's (close to the lane's amber, and one colour per tool).
52. **F1 grows Switch's help into its manual section; Tap opens it from ⚙** (issue #74 of #65, 2026-12-16; the
    maintainer's brief): Switch takes the kit's manual card (common/DESIGN.md, *Workbench*, *The manual card*); its
    `LinkStatusLine` gains **Manual ›** and the F1 keycap; every control's right-click menu "<Name> in the manual",
    ⚙ › Help a Manual ↗ link. Tap has no card: ⚙ › **Manual ↗** opens *Calcite Tap* online.
53. **How Switch's card and link fit its small window** (issue #74, 2026-12-16; chosen while building it,
    **awaiting the maintainer's review**): the keycap alone where the sentence needs the room (every help fits
    beside it at 420 px); a help lingers 0.8 s after the pointer leaves its control and stays while the pointer is
    on the line, except in Placement's slot away from the link, where it goes at once so the button comes back; at
    420 × 240 the card is 144 px and its section scrolls; a panel is a button and is never covered: its card is
    compact (name, state, links) in the room under it. Panels and slots link *Calcite Switch*, a Trim its
    *Controls* row, Placement *Switch on another track*. Alternatives: covering the panel below its top edge (the
    card with its section, over a click target); no F1 on Switch below a size.

Decided on 2026-12-25 while fixing issues #84 and #86 to #89, under decide-and-report; each **to confirm**, with
the alternative left.

54. **A new Tap in a slot starts without a match** (issue #86; to confirm): the old Tap's match goes with its
    fade-out, the new one plays at its own level and its match glides in from 0 dB once it is measured (400 ms
    of signal). The figure is a dash until then, also for an emptied slot and for a Tap that is gone and comes
    back. "Silence on either side holds the gain" (PLAN.md, *Loudness match*) is for a pause of the same Tap
    only. Alternative: silence until the new Tap is measured (no level jump, but 0.4 s without sound).
55. **A NaN or infinite sample counts as silence in the loudness meter** (issue #87; to confirm); what is heard
    is left as it is. Alternative: drop the whole 400 ms block that holds one (exact, but a stream with one bad
    sample a block would never be measured).
56. **On Any track the reference follows the mix's own delay line** (issue #88; to confirm): Switch keeps the
    play position of each of the last `delay` samples and reads the reference for those, not for the position
    minus the delay. So after a loop's wrap, a seek or a stop, both play the last 20 ms from before the jump,
    then go on after it. From the plugin a seek looks the same as a wrap, and this is right for both.
    Alternatives: the host's loop points (not every host gives them, and a seek stays wrong); fading the
    reference out and in at a jump (20 ms of the loop lost at each pass).
57. **The Taps Switch has met that hold no slot are saved** (issue #89; to confirm): `unplacedTaps`, their link
    IDs, absent while there are none, so such a session keeps its bytes. They never fill a slot by themselves; any other live Tap
    fills an empty one, after a restore too. A session from 0.2.0 or before cannot say that a slot
    was emptied by hand: a live Tap that holds no slot there fills it once. Extends 45.
    Alternative: a mark on the emptied slot, which would also keep new Taps out of it.
58. **A Tap that changes its link ID before it has played gives up the slot it took** (with issue #89; to
    confirm): a Tap has a random ID from its constructor until its session is restored, and Switch's timer may
    run in between. Seen in a test that forces the order, not in a host. Alternative: wait some time before a new
    Tap is placed (slower for everybody, and still a guess).
59. **The session is saved from a published copy** (`SessionSnapshot`, issue #84; to confirm), as Galena
    (its Settled 81) and Basalt do. The bytes at rest are the same as before. Alternative: a lock around every
    write of the state tree (the APVTS's own is private).
60. **Typed Trims go through the shared reader** (`common/plugin/TypedNumber.h`, issue #107, 2026-12-26, to confirm): a lone
    comma before three digits ("4,500"), refused before, is a thousands separator as in the other plugins.
61. **Switch keeps its own copy of what a Tap has sent ahead** (issue #97, 2026-12-27, to confirm), so a loop slightly longer than
    the ring keeps its end. The shared memory stays as it is, and versions still work together. Loops longer by less than the Tap sends
    at once still lose a moment. Alternative: a new layout with places that do not follow from the position, which closes that too,
    but a Tap and a Switch of different versions would no longer meet.
62. **The Taps of a Switch on Any track report its latency too** (2026-12-27, to confirm). REAPER starts a track earlier by the latency
    its plugins report, in whole blocks, so Switch's 20 ms cancelled itself and the reference lost about 20 % of its samples at blocks of 512
    and almost half at 256 (`src/dsp/NOTES.md`, *A host that runs a track ahead by its latency*). Switch leaves the wish in the Tap's slot
    of the shared memory, in bytes that were padding: the layout stays 4, and a Tap or Switch of an older version works as it did.
    Alternatives: a longer delay (cancels itself just the same); a delay Switch does not report (the mix would be late against the project);
    Tap always reporting 20 ms (delays every project, also with Switch on the master).

# Spinel: Decisions

Each entry with its date and reason. Where an entry and a PLAN.md section disagree, the entry rules.

## Settled

Agreed with the user on 2026-12-25 (three rounds of questions).

1. **Use:** doubles, harmonies and ad-libs sharing the lead's words. No promise for dialogue or instruments.
2. **Timing only** in v1. No pitch or level matching.
3. **Learn, then apply live.** A timing map in the session, a look-ahead delay on the track, no stored audio.
4. **One plugin, Role Lead or Double,** linked by Calcite's shared-memory method.
5. **Automatic, then by hand:** drag a point, mark a section to leave alone.
6. **Tightness is a limit on looseness,** not a share: small differences stay as sung, words outside
   the limit are pulled in to it. 100 fully on the lead, 0 untouched.
7. **Tools lane,** mineral name, the lane's palette.
8. **No automatic detection of sections that do not match.** The user marks them.
9. **Learn per Double, Learn all in the Lead.** A result stays until learned again; learning one verse
   again leaves the rest.
10. **Windows:** the Double shows the lead above and itself below, matched points joined by lines; the
    Lead lists its doubles.
11. **Range** 250 ms, options 100 and 500. Nothing moves further.
12. **Whole pieces,** changes in gaps and held vowels rather than consonants.
13. **A double edited since Learn** plays that part unshifted and says so; offline renders do the same.
14. **Gates:** 90 % of word starts within 20 ms at Tightness 100, no harm, an artefact limit from M0.
15. **Several leads,** each named; a sole lead is picked by itself.
16. **Default Tightness** lets about 15 ms stay; the final value by listening.
17. **No neural network** in v1.
18. **The first instance is the Lead,** later ones Doubles; one click changes it.
19. **Moved points and marked sections survive** learning again; Clear edits drops them.
20. **M0 is a command-line prototype** and a host test.
21. **Splices, not a time-stretcher** (2026-12-26, from M0). Joins one or a few pitch periods long, planned
    over the whole take, change the sound about half as much as Bungee on the same moves (median
    log-spectral distance 0.60 against 1.05 dB), leave everything between them bit-identical, and cost a
    delay line instead of about 0.9 % of a core. Agate's Bungee build stays where it is.
22. **The word-start gate is missed on harmonies** (2026-12-26): 75–82 % within 20 ms in speech, 76–93 %
    sung, on the holdout. Judged good enough to build on, not to call the gate met.
23. **Heard and approved** (2026-12-26, the maintainer, on the listening kit): splices sound good (21 stands), and
    Tightness 80 is good enough and stays the default (closes 16).
24. **Joins of up to 40 ms** (2026-12-26): about a third fewer of them. Regions learned before are not
    read; learn again. `src/dsp/edit/NOTES.md`.
25. **A neural network after all** (2026-12-26, the maintainer's wish; replaces 17): a small one of our own, trained for this
    question only, in plain C++ with its weights in the plugin (378 KB). No library, no download, nothing leaves the machine.
    Built in because it won: 99 to 100 % of points within 20 ms on the exact tuning pairs, fewer joins. `src/dsp/net/NOTES.md`.
26. **Uncertainty decides where joins go** (2026-12-26): where the network cannot tell two moments apart, a listener cannot either.
    `src/dsp/match/NOTES.md`, *Room*. Session format 3.
27. **Matches to check are marked, not changed** (2026-12-26): dashed in the display where the network is unsure. 8 stands.
28. **Matches can be added, not only moved** (2026-12-26). A new one starts on the line it is put on, so the timing stays until
    it is moved; at most a join nearby shifts a little. The session keeps it as any point set by hand; there is no second kind.
29. **The result can be shown** (2026-12-26; the display's first rule was to draw the double as recorded only). A switch, opening on
    *Sung*: that is where matches are judged and dragged. *Aligned* is for looking; there a drag on a point would have to move the opposite
    way, so points are only chosen and nudged by key.
30. **The lead asks, the double decides** (2026-12-26). A lead writes the Tightness it wants into the double's slot; the double sets its own
    parameter. So there is one value, in the double, saved and automated there. Opening a session never sends anything.
31. **Both tracks are watched, the lead's changes only reported** (2026-12-26). While the song plays, the double's worker compares both with
    what was learned and remembers where they differ. A changed double plays unshifted there, as before (13). For a changed lead the
    double keeps the old timing and both windows say so: the sound never depends on the lead playing, so a solo, a mute or a render
    gives the same audio. `src/dsp/learn/NOTES.md`, *Watching*.
32. **A change names its part** (2026-12-26): time, place in the display and what to do, until that part is heard as learned or learned again.
    Not saved: the next playback finds it again.
33. **Keep and Remove** (2026-12-26). Every match to check can be settled without moving it. Both are edits: saved, undone, and good after
    another Learn if it finds the match within 10 ms on both sides. A removed match leaves no room (26) in its place, and comes back
    by adding one there. Dragging across the double only chooses the part; *Leave alone* is a second step.
34. **Bypass in the lead bypasses its doubles** (2026-12-26). The lead's own sound never changes, so its Bypass did nothing. It is a state each
    double reads, not a value it sets: their own Bypass is untouched, and all is as before when the lead lets go or is gone.
35. **Learn is an undo step** (2026-12-26; replaces *no undo step* in `src/ui/DESIGN.md`). It swaps what was learned and leaves the edits.
36. **Swap, not two leads** (2026-12-26). Pressing Lead in a double that follows one offers to change places. The new lead takes the old one's
    ID, so every double stays with it. A lead of another process may be another project's: there a lead of its own is offered first.
37. **A song is not a phrase** (2026-12-26): above 40 pixels a second matches are lines; below, a curve of how far each word is off.
38. **A session may be restored on any thread** (2026-12-27; issue #101; *to confirm*). Role, name, link ID, chosen lead and what was learned are
    the session's when the restore returns, and the history before it never reaches the new session. `src/plugin/NOTES.md`, *Restoring on any thread*.
39. **Typed text is read as in every plugin** (2026-12-27; issue #103; *to confirm*), through `common/plugin/TypedNumber.h`: Tightness takes one number
    with a point or a comma, Range its names in any case, Bypass on and off. Text that says nothing leaves the value where it is; it was 0, 100 ms or Off.
40. **A different lead is called one** (2026-12-27). If a track's levels do not rise and fall with the learned ones for six seconds, it is another take,
    however loud (`src/dsp/learn/NOTES.md`, *Another take*). Changed from start to end, the windows say so and ask to learn all of it, not a part.
    It works from what sessions already hold.
41. **A reset empties the delay** (2026-12-27; *to confirm*) and keeps what is learned: without `reset()` the end of one render came out
    at the start of the next where a host only reactivates (LV2; `common/DESIGN.md`).
42. **A stalled machine does not end a take** (2026-12-28; *to confirm*). Learn takes a second without a block for a host that has stopped; the time
    the worker was held up itself no longer counts (`src/plugin/NOTES.md`, *Listening*).

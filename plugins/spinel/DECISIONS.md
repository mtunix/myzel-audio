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

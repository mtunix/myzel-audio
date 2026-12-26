# Spinel release notes

## 0.1.0: not released yet

Spinel lines up doubled vocals: it listens to the lead and to each double once, then plays the double with the lead's
timing. How to use it: the [manual](MANUAL.md).

### What is in it

- **One plugin, two roles.** The first Spinel is the Lead, the others follow it by themselves. No routing.
- **Learn** in a double, or **Learn all** in the lead. One phrase can be learned again on its own.
- **Live:** the double is aligned while the song plays and in every render. No files are written, no audio is stored.
- **Tightness** as a limit on how loose the double may stay; words inside it are untouched.
- **The timing display:** drag a match, leave a part alone. Both survive learning again, with undo.
- **Harmonies and other singers:** the double's voice is fitted to the lead's before they are compared.
- **A new take is noticed** and played as recorded until it is learned.

### Measured

Word starts after alignment at Tightness 100, on recordings the settings were never tuned on. They were scored once, in
three batches; the ranges are the batches' figures.

| Material | Within 20 ms | Within 30 ms |
|---|---|---|
| Made harmony: a spoken take, its timing bent and its pitch moved 3 or 4 semitones | 75 to 82 % | 89 to 97 % |
| Made harmony: a sung take, bent the same way, moved 3 to 7 semitones | 76 to 93 % | 92 to 94 % |
| Two people speaking the same sentence | 57 to 65 % | 73 to 77 % |
| Two people singing the same song | 56 to 78 % | 69 to 83 % |

The goal was 90 % within 20 ms, and the harmonies miss it. They are the exact measure, but an easy one in one way: the
performance is the same on both sides. For two people the word marks were set by a program and are uncertain themselves, so
some of the misses are the marks'. The recordings are from VCTK and VocalSet (both CC BY 4.0).

### Known issue

- With another project open that has a lead, a new project's first Spinel starts as a Double of that one. Set its Role to Lead
  (the manual's *Names and following*).

### Not yet verified

- Nobody has judged it by ear on real doubles from a song. The figures above are all there is.
- Tried in REAPER 7 on Linux only (VST3, CLAP and LV2). Not in other hosts, not on Windows or macOS.
- Two plugins in separate processes at once, a sandboxed host, a screen reader.

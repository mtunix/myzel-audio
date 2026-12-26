# Spinel release notes

## 0.1.0: not released yet

Spinel lines up doubled vocals: it listens to the lead and to each double once, then plays the double with the lead's
timing. How to use it: the [manual](MANUAL.md).

### What is in it

- **One plugin, two roles.** The first Spinel is the Lead, the others follow it by themselves. No routing.
- **Learn** in a double, or **Learn all** in the lead. One phrase can be learned again on its own.
- **Live:** the double is aligned while the song plays and in every render. No files are written, no audio is stored.
- **Tightness** as a limit on how loose the double may stay; words inside it are untouched.
- **The timing display:** drag a match, add one, leave a part alone, and switch between the double as sung and as you hear it. Both survive learning again, with undo. Matches
  Spinel is not sure of are dashed.
- **Harmonies and other singers:** a small neural network, trained for this alone, hears the same word in different voices. It is
  part of the plugin and runs on your machine; nothing is sent anywhere.
- **A new take is noticed** and played as recorded until it is learned.

### Measured

Word starts after alignment at Tightness 100, on 53 pairs of recordings that neither the settings nor the network were tuned on.

| Material | Within 20 ms | Over 50 ms off |
|---|---|---|
| Made harmony: a spoken take, its timing bent and its pitch moved 3 or 4 semitones | 81 % | 0.5 % |
| Made harmony: a sung take, bent the same way, moved 3 to 7 semitones | 85 % | 0.5 % |
| Two people speaking the same sentence | 63 % | 12 % |
| Two people singing the same song | 60 % | 12 % |

The goal was 90 % within 20 ms, and the harmonies miss it. They are the exact measure, but an easy one in one way: the
performance is the same on both sides. For two people the word marks were set by a program; where they and Spinel disagreed
widely, the marks were wrong more often than not, so those two rows say little. The recordings are from VCTK and VocalSet (both CC BY 4.0).

### Known issue

- With another project open that has a lead, a new project's first Spinel starts as a Double of that one. Set its Role to Lead
  (the manual's *Names and following*).

### Not yet verified

- Listened to on test recordings only, not yet on doubles from a real song.
- Tried in REAPER 7 on Linux only (VST3, CLAP and LV2). Not in other hosts, not on Windows or macOS.
- Two plugins in separate processes at once, a sandboxed host, a screen reader.

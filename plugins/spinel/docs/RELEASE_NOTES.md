# Spinel release notes

## 0.1.0: not released yet

Spinel lines up doubled vocals: it listens to the lead and to each double once, then plays the double with the lead's
timing. How to use it: the [manual](MANUAL.md).

### What is in it

- **One plugin, two roles.** The first Spinel is the Lead, the others follow it by themselves. No routing.
- **Learn** in a double, or **Learn all** in the lead. One phrase can be learned again on its own.
- **Live:** the double is aligned while the song plays and in every render. No files are written, no audio is stored.
- **Tightness** as a limit on how loose the double may stay; words inside it are untouched.
- **The timing display:** drag a match, add one, or leave a part alone; what you set survives learning again, with undo. A switch shows
  the double as sung or as you hear it, and a whole song shows how far each word is off.
- **Matches to check:** Spinel says where it is not sure. Go from one to the next, keep it, move it or remove it.
- **The lead's window** lists the doubles, how many matches to check each has, sets Tightness for one or all of them,
  and plays them all as recorded with one button.
- **The wrong lead** is swapped with one button; the doubles follow the new one.
- **Harmonies and other singers:** a small neural network, trained for this alone, hears the same word in different voices. It is
  part of the plugin and runs on your machine; nothing is sent anywhere.
- **A new take is noticed,** in the double and in the lead, and Spinel names the part to learn again. A changed double plays as recorded
  until then.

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

- With another project open that has a lead, a new project's first Spinel starts as a Double of that one. Press Lead there and add
  it as a lead (the manual's *Names and following*).

- Another take of a whole song by the same singer, in nearly the same rhythm, is not always noticed: on test recordings in 8 of
  12. A part sung again was noticed in 35 of 36, a part moved by 20 ms in all. Learn again after changing a whole track.

### Not yet verified

- Listened to on test recordings only, not yet on doubles from a real song.
- Tried in REAPER 7 on Linux only (VST3, CLAP and LV2). Not in other hosts, not on Windows or macOS.
- Learning across two processes, a host that sandboxes its plugins, a screen reader.

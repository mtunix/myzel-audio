# Spinel release notes

## 0.1.0: the first release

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
- **A new take is noticed,** in the double and in the lead, once it has been played, and Spinel names the part to learn again. A lead or
  double replaced from start to end is called *a different lead* or *a different take*, and Spinel asks for the whole song. A changed
  double plays as recorded until it has learned again.

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2 | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, *Known issues*); tried in REAPER 7. Needs glibc 2.35 or newer (the installer is built on Ubuntu 22.04) |
| Windows x64 | VST3, CLAP | built and tested by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU | built and tested by CI, unsigned; not yet tried in a host |

No Standalone: Spinel needs a host's song position. Mono or stereo, the same in and out. A double adds 140, 290 or 540 ms of latency by
its Range, which the host makes up for; the lead adds none. Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)).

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

### Known issues

- **Changes are noticed only in what has been played.** Play a part after you have changed it. A render faster than real time is not
  checked.
- **A changed lead is reported, not followed:** the double keeps its old timing until it learns again.
- **Heavy effects put before Spinel after Learn,** such as a strong reverb or very hard compression, can be reported as a change. Learn
  again, or put them behind Spinel.
- **A new take can be missed** where it is sung in very nearly the same rhythm. On the recordings it was tuned on, 8 to 16 s each, Spinel
  noticed all 15 second takes by the same singer, and 68 of 69 where only a part came from another take. After changing a whole track, learn again
  without waiting for a warning.
- **Two projects open at once** see each other: with another project open that has a lead, a new project's first Spinel starts as a Double
  of that one. Press Lead there and add it as a lead (the manual's *Names and following*).
- **clap-validator** gives one warning: a state of random bytes counts as loaded, though Spinel ignores it.
- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.

### Not yet verified

- Listened to on test recordings only, not yet on doubles from a real song.
- Tried by hand in REAPER 7 on Linux only (VST3, CLAP and LV2). Not in Bitwig, Ardour or any other host, and in no host on Windows or
  macOS.
- A host that runs plugins in separate processes or sandboxes them.
- A screen reader.

### Credits and licences

- Spinel is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The matching network was trained by us on recordings from **LibriSpeech** (V. Panayotov, G. Chen, D. Povey, S. Khudanpur) and
  **VocalSet** (J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo), both CC BY 4.0, resynthesised. It contains no audio from them.
- The window embeds **Inter** 4.1 (The Inter Project Authors) and **JetBrains Mono** 2.304 (The JetBrains Mono Project Authors),
  unmodified, under the SIL Open Font License 1.1.

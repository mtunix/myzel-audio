# Learn: what a double knows

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

- **Region**: what one pass of Learn found out about one stretch of the song: the double's join data every 5 ms
  (`analysis::SpliceFrame`), the lead's level every 5 ms (for the display only) and the matched points.
- **Edits**: points moved or added by hand, matches kept or removed, and sections left alone, in song seconds.
- **Learned**: the regions, in order, never overlapping, and the edits.

**No audio is kept.** The join data is levels, pitch lags and match scores; the double cannot be rebuilt from it.

**A new region replaces older ones where it lies** (`insertRegion`), so one phrase can be learned again. The rest of an
older region stays. Edits are apart from regions, so they survive Learn (Settled 8); an edited point replaces the
learned ones it contradicts (`pointsWithEdits`). A kept or removed match is found again after another Learn if both its sides are
within 10 ms (`Edits::holds`); two matches are never that near each other.

**Sample rates.** A region remembers the rate it was learned at; `atSampleRate` converts its start and lags. The
plan is made again whenever the host's rate changes.

## Watching (Settled 31, 32)

`Watch` compares a track with the levels learned from it while it plays and remembers where they differ. The engine runs two: the double's
own ring, and the lead's from the shared one, as far as it has been written. It never touches the audio; `play::Player` decides that by itself,
quicker and more roughly.

- **A block** of 0.25 s gets a verdict from the 1 s around it: the mean difference of the two level curves in dB, their median difference taken
  out, each frame counted up to 20 dB. Frames under -55 dBFS on both sides say nothing; digital silence on either side says nothing (a mute,
  a gap in a clip). With under 0.3 s of sound the old verdict stands.
- **Moved:** the same curve fits 15 to 300 ms away, under half as far off and under 1.5 dB. That finds a nudged clip long before its
  level would.
- **The threshold** follows how well the rest of the song fits: 2.5 times the best quarter's distance and 3.5 dB, at most 6. A change needs
  three blocks in a row over half of it, one over it. Neighbours within 1 s are one change.
- **Memory:** a verdict stands until its block is heard again. Learning a part anew clears that part only.
- **Not watched:** what the ring has lost, which is most of a render faster than real time.

**Measured** with this code on 36 takes of the tuning half, 12 s each, seconds 4 to 8 replaced
(`~/.cache/myzel/spinel/watch/real.cpp` on the maintainer's machine):

| What played | Noticed | Of it marked | Marked beside it |
|---|---|---|---|
| the same, plain, driven, or compressed 4:1 | 0 of 108 | | 0 s |
| the same through 10:1 at -40 dB | 6 of 36 | | 0.4 s |
| a part moved by +20, +30, -50 ms | 108 of 108 | 84, 89, 95 % | 0.1 s |
| a part from another take of the same words | 35 of 36 | 81 to 99 % | 0.2 s |
| another take throughout: another voice, or the same bent in time | 23 of 24 | 66 to 91 % | |
| the same, one singer's second take | 8 of 12 | 37 % | |

An EQ (low cut at 250 Hz, treble up) marked about a third of 45 clips in a model of the same rule. A threshold that falls when the whole song
fits badly was tried for the last row: it marked 45 % instead of 35 % of such a take, and ordinary compression in 13 % of clips instead of 2 %.

## In the session

`toBytes`: a version byte, then little-endian columns, like with like, so they compress well. The processor
adds gzip and base64 (`src/plugin/NOTES.md`). `fromBytes` checks every length against the data it has and returns
nothing for damaged bytes or a later version.

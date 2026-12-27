# Learn: what a double knows

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

- **Region**: what one pass of Learn found out about one stretch of the song: the double's join data every 5 ms
  (`analysis::SpliceFrame`), the lead's level every 5 ms (for the display, and to notice another lead) and the matched points.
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
- **Another take** (Settled 40): an effect changes how loud a voice is, not when it rises and falls. So the levels' movements over 20 ms, each up to 12 dB,
  are correlated with the learned ones over the 6 s around a block, at the best of -10 to +10 ms. Under 0.3, with at least 2 s of sound, the
  block is another take's, however alike the levels are. A stretch shorter than those 6 s is left to the rules above.
- **The threshold** follows how well the rest of the song fits: 2.5 times the best quarter's distance and 3.5 dB, at most 6. A change needs
  three blocks in a row over half of it, one over it. Neighbours within 1 s are one change.
- **Memory:** a verdict stands until its block is heard again. Learning a part anew clears that part only.
- **Not watched:** what the ring has lost, which is most of a render faster than real time.

**Measured** with this code on 69 takes of the tuning half, 8 to 16 s each (`~/.cache/myzel/spinel/watch2/real2.cpp` on the maintainer's
machine); *before* is without *Another take*. The effects are simple models, at the level of the voice:

| What played | Noticed, before | now | Of it marked, before | now |
|---|---|---|---|---|
| the same | 0 of 69 | 0 | 0 % | 0 % |
| the same, compressed 4:1, gated, or driven | 0 to 5 | the same | up to 1 % | the same |
| the same, driven hard | 23 | 23 | 3 % | 3 % |
| the same, low cut at 250 Hz and treble up | 10 | 10 | 11 % | 11 % |
| the same with reverb, light / heavy | 15 / 63 | 15 / 63 | 2 / 30 % | 2 / 31 % |
| the same, 10:1 at 35 dB under the peak | 67 | 67 | 29 % | 29 % |
| the same, 20:1 at 40 dB under / only above 3 kHz | 69 / 68 | 69 / 68 | 55 / 38 % | 55 / 40 % |
| a part moved by 30 ms | 69 of 69 | 69 | 90 % | 91 % |
| a part from another take | 68 of 69 | 68 | 83 to 99 % | 85 to 100 % |
| another voice throughout | 40 of 40 | 40 | 80 % | 97 % |
| the same take, bent in time throughout | 14 of 14 | 14 | 66 % | 86 % |
| one singer's second take throughout | 14 of 15 | 15 | 38 % | 92 % |

Marked beside a changed part: 0.2 to 0.5 s. Heavy effects put before Spinel after Learn are still taken for a change, by their levels. A threshold that
falls when the whole song fits badly was tried first: 45 % of a second take, and ordinary compression marked in 13 % of clips instead of 2 %.

## In the session

`toBytes`: a version byte, then little-endian columns, like with like, so they compress well. The processor
adds gzip and base64 (`src/plugin/NOTES.md`). `fromBytes` checks every length against the data it has and returns
nothing for damaged bytes or a later version.

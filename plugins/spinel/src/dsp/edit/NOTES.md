# Edit: planning and joins

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## Splices

A plan is a list of joins, each a change of offset (samples) with a short crossfade. Everything between
is the input, sample for sample. `analysis::SpliceFrame` says every 5 ms where the take repeats
itself: the best lag of 2.5–8, 8–20 and 20–40 ms, and how well. The session keeps these frames, so
Tightness or a moved point makes a new plan without the audio.

## Planning

A shortest path over (song frame, offset in 1 ms buckets, each keeping its exact offset). Moves: stay;
join by any of the three lags, forwards or back; or, in the quiet, to any offset whose source is in the same quiet
run. After a join nothing happens for 25 ms. `PlanTuning` is the trade, in units of one clean join.

The sweep that set `stray` (exact speech / one singer's takes within 20 ms; poor joins, both sides
sounding and correlating under 0.5):

| stray, mismatch | words | poor joins |
|---|---|---|
| 5, 14 | 69 / 67 % | 0.10 /s |
| 40, 14 | 91 / 76 % | 0.17 /s |
| 100, 30 | 92 / 75 % | 0.19 /s |
| 250, 30 | 96 / 75 % | 0.26 /s |

50 and 20 are set.

**The 20–40 ms lag** (2026-12-26) moves as far with one join as the shorter ones with two to four. It is matched over
18 ms of sound, not 12, and its fade is up to 20 ms, not 12: with a 12 ms fade it saved joins but each was plainer to
hear. Measured with the same matcher, Tightness 100, joins per word:

| Material | up to 20 ms | up to 40 ms |
|---|---|---|
| One singer's two takes | 5.95 | 4.36 |
| Two people, sung | 7.44 | 5.26 |
| Two people, speech | 4.06 | 2.83 |

*Added change* is how much faster the spectrum changes across a join (over 8 ms) than anywhere within 30 ms of it on
either side: what the join itself puts there. Summed per second at Tightness 80, 30 real pairs, it went from 0.63 to about
0.5 dB (the second figure with the network's points, which alone gave 0.56).

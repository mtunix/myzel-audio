# Edit: planning and joins

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## Splices

A plan is a list of joins, each a change of offset (samples) with a short crossfade. Everything between
is the input, sample for sample. `analysis::SpliceFrame` says every 5 ms where the take repeats
itself: the best lag of 2.5–8 ms and of 8–20 ms, and how well. The session keeps these frames, so
Tightness or a moved point makes a new plan without the audio.

## Planning

A shortest path over (song frame, offset in 1 ms buckets, each keeping its exact offset). Moves: stay;
join by either lag, forwards or back; or, in the quiet, to any offset whose source is in the same quiet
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

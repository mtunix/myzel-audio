# Play: a double's audio path

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

`Player` is a delay of `latency` samples that reads a little ahead or behind where the plan says. Between joins it
copies samples: no filter, no interpolation.

## Latency

`ceil ((range + 0.040) * rate)`: the range, because a double that is `range` early or late must be read that
far to either side, and 40 ms for a join's fade and for noticing a changed double before it is heard. Bypass
and every fallback use the same delay, so nothing moves against the song.

## Runs

The history is a ring of what was played, not of the song. A **run** is a stretch of it in which the song's position
moved on without a break; a start, a jump or a loop's end opens a new one. The plan speaks in song positions, so a
read is allowed only if its source lies in the same run as the output: after a loop's end the ring holds the
wrong bar where the plan would read. Until the source exists the double plays unshifted, then fades over 5 ms to
where the plan has it. This is why the first `latency` samples' worth after a start may be unaligned: the
part of the take before the playhead was never given to the plugin.

A host that counts in seconds may be a sample out from block to block; up to 2 samples count as unbroken.

## Taking over a new plan

The worker publishes a plan through one atomic pointer; the audio thread takes it, fades to it over 10 ms and hands
the old one back through another for the worker to free. No lock and no allocation on the audio thread. Where
both plans read the same sample, that sample goes out unchanged.

## A changed double (Settled 11)

A plan is only right for the recording it was made from. Every 5 ms the double's level is compared with the
learned one at that position, their overall difference tracked and taken out, so a new gain before Spinel is no
change. The smoothed mismatch passes 7 dB: changed, play unshifted. Under 3.5 dB: the learned take again.
The look-ahead catches most of it before it is heard, not all: the measure needs about 200 ms of singing and
the latency gives it 140 to 540 ms.

This is for what is heard now. What the windows say about it, and keep saying, is `learn::Watch`'s (`../learn/NOTES.md`, *Watching*).

It compares level, not words: a new take sung in very nearly the same rhythm passes as the old one. It is
aligned with the old take's plan then, which such a take nearly fits.

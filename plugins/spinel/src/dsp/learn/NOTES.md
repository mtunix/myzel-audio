# Learn: what a double knows

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

- **Region**: what one pass of Learn found out about one stretch of the song: the double's join data every 5 ms
  (`analysis::SpliceFrame`), the lead's level every 5 ms (for the display only) and the matched points.
- **Edits**: points moved by hand and sections left alone, in song seconds.
- **Learned**: the regions, in order, never overlapping, and the edits.

**No audio is kept.** The join data is levels, pitch lags and match scores; the double cannot be rebuilt from it.

**A new region replaces older ones where it lies** (`insertRegion`), so one phrase can be learned again. The rest of an
older region stays. Edits are apart from regions, so they survive Learn (Settled 8); an edited point replaces the
learned ones it contradicts (`pointsWithEdits`).

**Sample rates.** A region remembers the rate it was learned at; `atSampleRate` converts its start and lags. The
plan is made again whenever the host's rate changes.

## In the session

`toBytes`: a version byte, then little-endian columns, like with like, so they compress well. The processor
adds gzip and base64 (`src/plugin/NOTES.md`). `fromBytes` checks every length against the data it has and returns
nothing for damaged bytes or a later version.

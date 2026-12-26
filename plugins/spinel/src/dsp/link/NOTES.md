# Link: how the Spinels of a session find and hear each other

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## The segment

`Layout.h`. One shared-memory segment per user, mapped by every Spinel, in one process or many (a host may
sandbox its plugins). `common/link/SharedMemory` maps it, as it does Calcite's. Its name carries the user
and `layoutVersion`: any change to the layout takes a new version, so two builds never read each other wrongly.

- **16 lead slots**: identity, name, sample rate, a Learn-all counter, and a ring of 2^18 mono frames
  (5.5 s at 48 kHz) addressed by song position.
- **64 double slots**: name, the lead followed, and the status shown in the lead's list. No audio: a
  double's own audio never leaves its process.

A full segment, or one the system refuses, leaves an instance on its own: a lead still passes its audio, a double
says "No lead".

**The ring's tags.** Each frame carries its song position and its writer's epoch. A reader asks for a position and
gets that sample or nothing: never a sample from the previous pass of a loop, from before a sample-rate
change, or half-written. The writer clears the tag, writes, then sets it.

**Ownership.** A slot is claimed with the process ID and the process's start time. A slot whose process is
gone is taken over at the next claim, so a crashed host leaves nothing behind.

## Who follows whom

A double follows the lead it was told to, by link ID (saved with the session). Told nothing, it follows
the only lead there is, or the only one in its own process, so two open projects don't cross. With several
leads and no choice it follows none and says so.

A duplicated track carries its original's link ID: the second live lead with an ID is refused it and
draws a new one (`setLinkId`).

## Order on the audio thread

A host may run a lead's track before or after its doubles', a block apart or, with anticipative processing,
hundreds of milliseconds. Nothing on a double's audio thread reads the lead, so no order can be heard. Only
Learn reads it, on the worker, which waits for positions still to come (`src/plugin/NOTES.md`, Listening).

# Link: how the Spinels of a session find and hear each other

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## The segment

`Layout.h`. One shared-memory segment per user, mapped by every Spinel, in one process or many (a host may
sandbox its plugins). `common/link/SharedMemory` maps it, as it does Calcite's. Its name carries the user
and `layoutVersion`: any change to the layout takes a new version, so two builds never read each other wrongly.

- **16 lead slots**: identity, name, sample rate, a Learn-all counter, whether its doubles are bypassed, a request to hand over, and a ring of 2^18 mono frames
  (5.5 s at 48 kHz) addressed by song position.
- **64 double slots**: an identity (random, a new one with each claim), name, the lead followed, and what the lead's list shows: status,
  Tightness, matches to check, `DoubleFlags`, and which parts it has learned and which have changed (`Parts`, one word each). Beside them the lead's request and the double's answer. No audio: a double's own audio never leaves its
  process.

A full segment, or one the system refuses, leaves an instance on its own: a lead still passes its audio, a double
says "No lead".

**The ring's tags.** Each frame carries in one word its song position (36 bits), when it was written (16, in quarters of a second) and its
writer's epoch (12). A reader asks for a position and gets that sample or nothing: never one from before a sample-rate change, or
half-written. The writer clears the tag, writes, then sets it.

**An earlier pass** leaves its audio at the same positions, up to 5.5 s of it, and a host may render the double ahead of the lead. So the
double asks for frames written no more than 2 s before it played that position itself (`Engine::leadNotBefore`). Without that, a lead edited
between two passes was learned and watched in part from the pass before; found in REAPER, 2026-12-26.

**Ownership.** A slot is claimed with the process ID and the process's start time. A slot whose process is
gone is taken over at the next claim, so a crashed host leaves nothing behind.

## Who follows whom

A double follows the lead it was told to, by link ID (saved with the session). Told nothing, it follows
the only lead there is, or the only one in its own process, so two open projects don't cross. With several
leads and no choice it follows none and says so.

A duplicated track carries its original's link ID: the second live lead with an ID is refused it and
draws a new one (`setLinkId`).

## Asking for a Tightness

The value is the double's parameter; a lead only asks (Settled 30). `DoubleSlot::asked` holds the newest request in **one 64-bit word**:
the value in tenths of a percent, whether the lead's gesture goes on (`held`), a count, and a 32-bit address mixed from the double's
identity and the lead's.

- **One word**, so no reader sees half a request and no order of writes matters. The newest wins; a double that polls every 60 ms needs
  no other. The count tells a request from the same value asked before.
- **The address** covers the races. The lead looks up the slot and then writes; between the two the slot may pass to another double, or the
  double to another lead. The address then fits neither, and the request is dropped. So is one left in the slot by a crash. Two leads
  can write one slot only in that moment; the later word stands, and the earlier lead's list goes back to the double's value.
- **The answer**: the double puts every request it has dealt with, obeyed or not, into `answered`, after its Tightness. Until then
  `listDoubles` gives the lead what it asked for, so its list does not jump back while the double catches up (60 ms, or the few seconds
  matching takes).
- **Only once**: a double obeys a request it has not seen. Sessions, roles and leads that come and go write none.

`src/plugin/NOTES.md`, *A lead's request*, has the double's side.

## Bypass and swapping

**Bypass** (Settled 34) is a word in the lead's slot, written with every block and by the message thread when nothing plays. A double's audio
thread reads it there: the segment stays mapped as long as the process runs, and the slot's `linkId` says whether it is still that lead's.

**Swapping** (Settled 36): a double writes a random word into the lead's `handOver`. The lead polls it on its message thread, takes it with an
exchange, draws a new ID and becomes a double. The asker waits until the old ID is free and takes it. If nothing happens within 3 s it
takes its word back with a compare-exchange, so a lead that wakes later finds nothing: there is never a moment in which both lead, or a late swap.

## Order on the audio thread

A host may run a lead's track before or after its doubles', a block apart or, with anticipative processing,
hundreds of milliseconds. A double's audio thread reads nothing of the lead's but its Bypass, so no order can be heard. Only
Learn and `Watch` read its audio, on the worker, which waits for positions still to come (`src/plugin/NOTES.md`, Listening).

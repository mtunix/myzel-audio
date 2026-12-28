# Plugin: processor, worker, session

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## Roles

The first Spinel in a session starts as Lead, later ones as Double (Settled 18); the user can change it. A **lead** copies
its input to its ring and leaves the buffer alone: no latency, bit-identical. A **double** runs the `Engine`.

Changing the role swaps the endpoint under a spin lock the audio thread only tries; a block that finds it taken
passes through.

## Swapping

`swapWithLead()` asks, `continueSwap()` waits for the place (30 ms timer), `handOver()` is the old lead's side (150 ms timer, only in a lead).
All on the message thread, windows open or not. The old lead then follows the new one by itself if it was the only one, else by ID. A session
loaded or a role chosen meanwhile takes the request back. `../dsp/link/NOTES.md`, *Bypass and swapping*.

## The worker

Each double has one low-priority thread, for everything the audio thread must not do: follow the lead, listen,
match, watch both tracks, plan. It sleeps 60 ms between rounds, 20 ms while listening.

**Rendering offline**, a block waits (up to 30 s) for a plan being made, so a render does not depend on how fast the
machine is. Live, the old plan plays until the new one is ready.

`Engine::playing()` hands the display a copy of the joins last given to the player: what it draws as aligned is what plays.

## Listening

Learn arms; the take starts with the song: at the start position if stopped, from here on if it was already playing.
It ends when the song stops or jumps, at a second press, or after 10 minutes. A second without a block counts
as stopped, but not a second in which the worker was held up itself (a round over 250 ms late): host and lead then get theirs from its return
on. Before, a machine that stood still for a second ended the take, and the rest of the song was not learned. The double's audio comes from its own
ring, the lead's from the shared one, each position waited for: the lead may be rendered before or after. If the
lead's position has been passed, or 1.5 s after the end, what is missing counts as silence. More than half missing is
"Lead not heard".

Both sides are kept by the position the host reported with the block, so the host's latency compensation is in the
positions and no offset enters the match.

## Parameters

`tightness` (0 to 100 %), `range` (100, 250, 500 ms) and `bypass`. Range changes the latency, so it is not
automatable. Learn, roles, names and edits are not parameters. They mark the project as changed (`timingEdited`).

Typed text goes through `common/plugin/TypedNumber.h` (Settled 39). A lead's rows and its knob read it themselves: where text says nothing, the
parameter's reader falls back on this instance's Tightness, which in a lead is not the double's.

**Learn's undo step:** the worker leaves what it replaced (`Engine::LearnStep`), the message thread puts it in the history. It swaps regions
only, so edits made since stay.

## A lead's request

The worker finds it (`Engine::takeRequest`), the message thread sets the parameter (`obeyLead`, by `AsyncUpdater`), so it works with the window
closed and never from the audio thread. The lead's gesture becomes one gesture here: it opens with the first request, ends with the
one that is not `held`, or after 2 s without any, should the lead have gone. One undo step, one pass of touch automation. While
matching, the worker looks again when it is done. A session loaded in the double drops a request still waiting, in the slot too: what was saved stands.

A lead sends only from its window's controls and its history, never when a session opens. Its own `tightness` parameter stays unused.

## Session

`SpinelState`, version 1: the parameters; `role`, `name`, `linkId`, `follows`; a `Learned` child with one `Region`
per region (gzip, base64), a `Point` per moved or added point, a `Kept` or `Removed` per match settled so, and a `LeftAlone` per section. Damaged parts are left out, the
rest loads.

## Restoring on any thread

`common/DESIGN.md`, *Restoring on any thread*, holds for Spinel as for every plugin (Settled 38). Its own part:

- **Who the track is** (role, name, link ID, chosen lead) is in the state tree, which belongs to the message thread, and mirrored in `identity`, which
  any thread may ask. `follow (tree)` makes the plugin what a tree says: the endpoint, the worker, the names in the segment, bypass, latency. A
  link ID another live lead holds is replaced there, and the new one written into that tree.
- **On a host's thread** `setStateInformation` ends a swap, hands over what was learned and follows the session *before* it publishes it. What the
  message thread does afterwards comes after it and stays. Once it takes the session in, `sessionTaken()` follows the live tree again: a rename or a
  role the restore ran into loses.
- **`identityLock`** guards the mirror, the endpoint's ownership, the worker's start and stop and the swap, for every thread but the audio thread, which
  only tries `roleLock`. It is taken before `roleLock` and `modelLock`, and never held while the host is called or the live tree is written.
- **Edits know their session.** `Learned::session` counts the sessions loaded; `setEdits` and `setRegions` refuse one that was made to another. So neither
  an undo step nor a drag that a restore runs into changes the restored timing.
- **Message thread:** every change of the tree is a `SessionSnapshot::Edit` on `snapshot.tree()`.

*Left:* a save on a third thread at the very moment of a restore may hold one session's parameters and the other's timing.

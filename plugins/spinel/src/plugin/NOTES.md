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
It ends when the song stops or jumps, at a second press, or after 10 minutes. The double's audio comes from its own
ring, the lead's from the shared one, each position waited for: the lead may be rendered before or after. If the
lead's position has been passed, or 1.5 s after the end, what is missing counts as silence. More than half missing is
"Lead not heard".

Both sides are kept by the position the host reported with the block, so the host's latency compensation is in the
positions and no offset enters the match.

## Parameters

`tightness` (0 to 100 %), `range` (100, 250, 500 ms) and `bypass`. Range changes the latency, so it is not
automatable. Learn, roles, names and edits are not parameters. They mark the project as changed (`timingEdited`).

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

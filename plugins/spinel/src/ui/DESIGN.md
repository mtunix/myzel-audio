# Spinel: editor design

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

A workbench editor (`common/DESIGN.md`, *Workbench*): the kit's look, palette, controls, status line, shell, dialog and
manual card. This file holds what is Spinel's own.

## Layout

One window for both roles; from 640 × 360, opening at 860 × 460, free aspect.

| Row | Height | Lead | Double |
|---|---|---|---|
| Header | 40 | cube, name, version; Undo, Redo, Bypass, ⚙ | the same |
| Track | 44 | Role, Name | Role, Name, Follow, Sung / Aligned |
| Match bar | 30, once something is learned | | what is chosen, what can be done with it, zoom |
| Body | the rest | the list of doubles | the timing display |
| Controls | 104 | status, Tightness for all, Learn all | Tightness with the ms it allows, Range, status, Learn again, Learn or Check next |
| Status line | 26 | the kit's | the kit's |

**The header is Spinel's own** (`ui/Parts.h`), as Calcite's: the kit's always shows the preset browser and A/B, and Spinel has
neither (PLAN.md, Controls). Same height steps, cube, buttons and colours.

**One window** rather than two: a role is a setting, and changing it must not close the editor. The parts that do not
belong to the role are hidden and the row reflows (`animateFrame` follows the processor, so a restored session shows its
role at once).

## Match bar

`ui/MatchBar`, over the display: the match before and after, the chosen one in words, then only the buttons that act on what is chosen:
Keep (one to check), Remove or Put back, Leave alone or Follow the lead; Clear edits when nothing is chosen. Zoom at the right. So
every gesture of the display has a button, and a drag does nothing that cannot be seen.

## Timing display

`ui/TimingView`. The lead's level above, the double's below, the matches as lines between them.

- **Time** runs along the song, both lanes on the double's *input*: the double is drawn as recorded. The lines show what is done to it.
- **Aligned** (the switch, or V; Settled 29) draws the double where it is heard, from the joins that play (`Engine::playing`), so with
  Tightness's looseness and all (bypassed or changed, it is drawn as sung, as it then plays), and the lead's outline over it in `text`: what is still loose shows as a gap between the two. The window
  opens on *Sung*. Points are chosen and nudged there, not dragged: to move a word left one would drag its match right.
- **Levels** come from what Learn kept (5 ms), 48 dB from a lane's loudest frame to its middle line, squared so speech shows its
  syllables. No waveform exists to draw: Spinel keeps no audio.
- **A song is not a phrase** (Settled 37): under 40 pixels a second the lines are a solid block, so the space between the lanes, wider then, shows how
  early (up) or late (down) each word is, `secondary` as far as Tightness lets it be and the accent beyond. A click goes closer; matches
  cannot be grabbed there.
- **The strip** under the ruler (from 170 high) is always the whole song: level, matches to check, parts left alone or changed, the view as
  a window, its own playhead.
- **Changed** (Settled 32): a hatched frame over the changed lane and the matches, "Lead changed", "Double changed" or "Both changed" above.
  Aligned draws a changed double as sung.
- **While it listens** the lanes show the levels as they come in, and a side that is silent says so in its lane.
- **A match** is in the accent when Tightness moves it, `secondary` and without its line when it stays as sung: turning the knob shows what it
  does. Moved by hand: a diamond instead of a dot, always in the accent. Shape carries it, not colour alone.
- **To check**: where the matcher is unsure (`../dsp/match/NOTES.md`, *Doubt*) the line is dashed and its dots are rings, in
  whichever colour it has. A hint where to listen; nothing plays differently. Moved, kept, removed or left alone it is decided. The status says how many there are, and the filled button goes
  through them.
- **Left alone**: a wash and hatching over the double's lane; its matches quiet.
- **The playhead** is a line in `text`, at the last block's song position. It stands at what is heard, the plugin's latency behind the host's position. When it leaves the
  view while playing, the view turns the page: not during a drag, and after the user moved the view elsewhere not until it comes by.
- **The selection and a drag** hold the match itself, never its place in the list, which changes with every edit, undo and Learn. While a
  drag lasts, keys but Escape do nothing. A session loaded meanwhile ends it; a window closed meanwhile keeps it as one undo step.
- **Known:** a match dragged more than 80 ms away on *both* sides counts as another one, and the learned one is shown again in its old place.

| Gesture | Does |
|---|---|
| Drag a point | moves it on that side; Shift a fifth; stops 30 ms from where its neighbours stood when the drag began, and at Range. A learned neighbour within 80 ms of where it is let go gives way |
| Double-click a point | back to what was learned; one added by hand goes. One only learned stays: Remove is a word, not a slip |
| Double-click elsewhere, the menu, or A | adds a match on the line through that spot (A: at the playhead, stopped the middle of the view), so nothing moves yet. Within 80 ms of another that one is chosen instead; of a removed one, that comes back |
| V | Sung or Aligned |
| Escape | during a drag puts the point back, else lets go of what is chosen |
| Drag across the double | chooses that part; Leave alone acts, and touching sections join |
| Shift and Left, Right | chooses a part word by word, from the chosen match |
| L | leaves the chosen part alone, or lets it follow again |
| K | keeps the chosen match, on to the next to check |
| Click or drag in the strip | goes there; a double-click shows everything |
| Drag elsewhere, Shift-wheel | moves along the song |
| Wheel, pinch, + and - | zooms, about the pointer or the middle |
| Left, Right | chooses a match and brings it into view |
| N, or the menu | the next match to check, round the song |
| Up, Down | moves it 5 ms (Shift 1 ms), later is up |
| Delete | removes the chosen match or puts back one moved, or follows again in the chosen section |
| Home, double-click the ruler | shows everything |
| Right-click | keep, remove or put back, follow again, add, show everything, the manual |

A drag is one undo step. While it lasts the edit is live (`preview`), so a playing double follows the hand; `commit` puts one
step in the history.

The letters N, K, L, A and V work wherever the focus is in a double's window (`SpinelEditor::keyPressed`), except in the name field.

**In words**, in the match bar: the chosen one, "0:04.2 sung 38 ms late, plays 9 ms late (set by hand)" (or "not sure"). Screen
readers get the chosen one's as the display's value.

## Doubles' list

`ui/DoublesList`. One row a double: name, lamp, status, what to do about it, its Tightness. Read from the segment four times a
second. The names' column is as wide as they need, up to a third; in the
narrowest rows less, so that no status is cut. Lamp: filled in the accent
while learned or at work, a ring in `text` where something needs the user, a ring in `secondary` otherwise. No coral: that is
Bypass's (`common/DESIGN.md`, *Lane palette*).

**To check**: "5 to check" takes the place of "Learned", and only when learned: before that something else comes first.

**What a row may say beside its status:** the part it follows in ("from 0:00 to 0:48"), the part that changed, a side that is silent while it
listens, Bypassed. If the lead has changed, the line below says it once for all, and what to play. A track that
is another take from start to end is "a different lead" or "a different take", to be learned as a whole (Settled 40).

**Tightness in a row** is the kit's `ValueField` (so a double-click types a value, Delete resets), its label left out in rows under
700 px, where the words need the room. **For all**, the kit's knob beside Learn all, under the fields' column: the common value, or
"mixed" with the notch at the mean. Its first move sets every double to where the knob then stands. No doubles: dimmed, disabled,
a dash.

Both edit a `RemoteTightness` through a `TightnessBinding`; no parameter of the lead's is involved. The double answers a moment later
(`../dsp/link/NOTES.md`), so a gesture shows the user's value, and until the answer the list shows what was asked. A row is its
double's by identity, not by place: a list that changes under a drag moves the row and keeps the gesture. Beginning a gesture ends
an open one (a wheel burst lasts 400 ms), so two never overlap on one double.

## Learn

The bar's one filled button is the next thing to do: Learn / Stop / Working, or Learn all / Stop; learned with matches to check, Check next;
with nothing left, none. Learn again is then the quiet button beside it, because it replaces something good. The status beside it says what happens next, in
words: "Ready to listen: play the part from its start". `describe()` in `ui/SpinelController.cpp` holds every state's words, for
both windows.

## Lead or Double

Pressing Lead in a double that follows one opens a dialog (Settled 36): Swap, or *Add as a second lead* as its link. If the lead is in another
process the two change places. With no lead, the role changes at once. Double, and Follow, never ask.

## Undo

Parameters and edits share one history (`KitHost`). In the lead a gesture on one double's Tightness, or on all, is one step, which asks
each double for the value it had; one that has gone is skipped. The double records the same gesture in its own history, and the lead's undo
as a further step. A Learn is one step when it ends (Settled 35), and redo brings it back. Role and name are no undo steps.

## Self-test

`SpinelUiSnapshot --selftest` runs the editor against real processors in a private segment (`tools/ui_snapshot/Bench.h`): the
kit's shell, contrast and manual card, and Spinel's layout, roles, names, Follow, Learn, dragging, keyboard, settling matches, swapping, changed parts, Bypass from the lead, and the lead's Tightness and checks (`checkLeadsTightness`).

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
| Body | the rest | the list of doubles | the timing display |
| Controls | 96 | status, Tightness for all, Learn all | Tightness, Range, status, Clear edits, Learn |
| Status line | 26 | the kit's | the kit's |

**The header is Spinel's own** (`ui/Parts.h`), as Calcite's: the kit's always shows the preset browser and A/B, and Spinel has
neither (PLAN.md, Controls). Same height steps, cube, buttons and colours.

**One window** rather than two: a role is a setting, and changing it must not close the editor. The parts that do not
belong to the role are hidden and the row reflows (`animateFrame` follows the processor, so a restored session shows its
role at once).

## Timing display

`ui/TimingView`. The lead's level above, the double's below, the matches as lines between them.

- **Time** runs along the song, both lanes on the double's *input*: the double is drawn as recorded. The lines show what is done to it.
- **Aligned** (the switch, or V; Settled 29) draws the double where it is heard, from the joins that play (`Engine::playing`), so with
  Tightness's looseness and all (bypassed or changed, it is drawn as sung, as it then plays), and the lead's outline over it in `text`: what is still loose shows as a gap between the two. The window
  opens on *Sung*. Points are chosen and nudged there, not dragged: to move a word left one would drag its match right.
- **Levels** come from what Learn kept (5 ms), 48 dB from a lane's loudest frame to its middle line, squared so speech shows its
  syllables. No waveform exists to draw: Spinel keeps no audio.
- **A match** is in the accent when Tightness moves it, `secondary` when it stays as sung: turning the knob shows what it
  does. Moved by hand: a diamond instead of a dot, always in the accent. Shape carries it, not colour alone.
- **To check**: where the matcher is unsure (`../dsp/match/NOTES.md`, *Doubt*) the line is dashed and its dots are rings, in
  whichever colour it has. A hint where to listen; nothing plays differently. Moved by hand it is decided and drawn whole; left alone
  it is decided too. The status says how many there are while the double is learned, and the key.
- **Left alone**: the accent's wash over the double's lane and the words under it; its matches at 40 %.
- **The playhead** is a line in `text`, at the last block's song position. It stands at what is heard, the plugin's latency behind the host's position. When it leaves the
  view while playing, the view turns the page: not during a drag, and after the user moved the view elsewhere not until it comes by.
- **The selection and a drag** hold the match itself, never its place in the list, which changes with every edit, undo and Learn. While a
  drag lasts, keys but Escape do nothing. A session loaded meanwhile ends it; a window closed meanwhile keeps it as one undo step.
- **Known:** a match dragged more than 80 ms away on *both* sides counts as another one, and the learned one is shown again in its old place.

| Gesture | Does |
|---|---|
| Drag a point | moves it on that side; Shift a fifth; stops 30 ms from where its neighbours stood when the drag began, and at Range. A learned neighbour within 80 ms of where it is let go gives way |
| Double-click a point | back to what was learned; one added by hand goes |
| Double-click elsewhere, the menu, or A | adds a match on the line through that spot (A: at the playhead, stopped the middle of the view), so nothing moves yet. Within 80 ms of another that one is chosen instead |
| V | Sung or Aligned |
| Escape during a drag | puts the point back |
| Drag across the double | leaves that part alone; touching sections join |
| Drag elsewhere, Shift-wheel | moves along the song |
| Wheel, pinch, + and - | zooms, about the pointer or the middle |
| Left, Right | chooses a match and brings it into view |
| N, or the menu | the next match to check, round the song |
| Up, Down | moves it 5 ms (Shift 1 ms), later is up |
| Delete | resets the chosen match, or follows again in the chosen section |
| Home, double-click the ruler | shows everything |
| Right-click | reset, follow again, show everything, the manual |

A drag is one undo step. While it lasts the edit is live (`preview`), so a playing double follows the hand; `commit` puts one
step in the history.

The letters N, A and V work wherever the focus is in a double's window (`SpinelEditor::keyPressed`), except in the name field.

**In words**, top right: the match under the pointer, or the chosen one, "0:04.2, sung 38 ms late, set by hand" (or "not sure"). Screen
readers get the chosen one's as the display's value.

## Doubles' list

`ui/DoublesList`. One row a double: name, lamp, status, what to do about it, its Tightness. Read from the segment four times a
second. The names' column is as wide as they need, up to a third; in the
narrowest rows less, so that no status is cut. Lamp: filled in the accent
while learned or at work, a ring in `text` where something needs the user, a ring in `secondary` otherwise. No coral: that is
Bypass's (`common/DESIGN.md`, *Lane palette*).

**To check**: "5 to check" takes the place of "this double follows the lead", in the same quiet ink, and only when learned: before
that something else comes first.

**Tightness in a row** is the kit's `ValueField` (so a double-click types a value, Delete resets), its label left out in rows under
700 px, where the words need the room. **For all**, the kit's knob beside Learn all, under the fields' column: the common value, or
"mixed" with the notch at the mean. Its first move sets every double to where the knob then stands. No doubles: dimmed, disabled,
a dash.

Both edit a `RemoteTightness` through a `TightnessBinding`; no parameter of the lead's is involved. The double answers a moment later
(`../dsp/link/NOTES.md`), so a gesture shows the user's value, and until the answer the list shows what was asked. A row is its
double's by identity, not by place: a list that changes under a drag moves the row and keeps the gesture. Beginning a gesture ends
an open one (a wheel burst lasts 400 ms), so two never overlap on one double.

## Learn

The bar's one filled button: Learn / Stop / Working, or Learn all / Stop. The status beside it says what happens next, in
words: "Ready to listen: play the part from its start". `describe()` in `ui/SpinelController.cpp` holds every state's words, for
both windows.

## Undo

Parameters and edits share one history (`KitHost`). In the lead a gesture on one double's Tightness, or on all, is one step, which asks
each double for the value it had; one that has gone is skipped. The double records the same gesture in its own history, and the lead's undo
as a further step. Learn, role and name are no undo steps: Learn runs for as long as the song
and ends on its own; an undo of it would throw away what cannot be had back without playing again.

## Self-test

`SpinelUiSnapshot --selftest` runs the editor against real processors in a private segment (`tools/ui_snapshot/Bench.h`): the
kit's shell, contrast and manual card, and Spinel's layout, roles, names, Follow, Learn, dragging, keyboard, Changed, and the lead's Tightness and checks (`checkLeadsTightness`).

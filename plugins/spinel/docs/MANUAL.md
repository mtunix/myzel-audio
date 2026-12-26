# Spinel manual

Spinel lines up doubled vocals. You sing a line twice, or a harmony to it, and the words never start quite
together. Spinel listens to the lead and to the double once, works out which moment belongs to which, and then plays
the double with the lead's timing. It moves words in time and changes nothing else: not the pitch, not the tone.

## Quick start

1. Put Spinel on the lead vocal, first in its chain. The first Spinel in a session is the **Lead**.
2. Put Spinel on each double, first in its chain. These are **Doubles** and follow the lead by themselves.
3. In the lead's window press **Learn all**. Play the part from its start to its end, then stop.
4. Play it again: the doubles now follow the lead.
5. If the doubles sound too glued, turn **Tightness** down.

![The lead's window after Learn all](screenshots/08-lead-learned-dark.png)

Save the session and the timing is saved with it. You don't have to learn again.

**Put Spinel before** compressors, tuning and reverb. It joins audio at the voice's own periods, and it finds them best
in the dry recording.

## Lead and Double

**Lead** is the vocal the others follow. Its sound passes through unchanged, sample for sample, without delay.

**Double** is a track that gets moved. Doubles, harmonies and whispers all work, sung by the same person or another,
as long as they sing the same words at nearly the same time.

You need one Spinel on each track. A Double on its own has nobody to follow and says *No lead*.

## Learn

Press **Learn** in a double, or **Learn all** in the lead for every double at once. Then play. Spinel listens
to both tracks while the song plays and works out the timing when you stop, which takes a few seconds for a whole song.

- Pressed while the song is stopped, it starts listening when you press play. Pressed while it plays, it listens from there.
- It also stops at a jump or at the end of a loop, and when you press **Stop**.
- Learn as much or as little as you like. Learning one phrase again replaces that phrase and keeps the rest.
- Points you moved by hand and parts you left alone stay when you learn again.
- Both tracks have to be heard: a muted track, or a lead in a solo you forgot, gives *Lead not heard* or
  *Double not heard*.

Spinel keeps the timing it found, never the audio.

## What the status says

| Status | What it does |
|---|---|
| **No lead** | No Spinel is a lead, or there are several and you have to choose one under *Follow*. |
| **Not learned** | The double plays as recorded. |
| **Ready to listen** | Learn is pressed; it starts with the song. |
| **Listening** | It hears both tracks. The time is how much it has heard. |
| **Working** | It is matching the two takes. |
| **Learned** | The double follows the lead where it was learned, and plays as recorded elsewhere. |
| **Changed** | The audio is not the take that was learned, so it plays as recorded. Learn it again. |
| **Lead not heard** | The lead was silent while it listened. |
| **Double not heard** | This track was silent while it listened. |
| **Too short** | Less than a second was played. |

## The lead's window

The lead lists every double that follows it, with its status. You can do the rounds from here without opening the others.

- **5 to check** behind *Learned* means that Spinel is unsure of five matches in that double. Open its window and look for the
  dashed lines in the timing display. The number falls as you move them or leave their part alone.
- **Tightness** in a row is that double's own. Drag it, turn the wheel over it, or double-click it and type a value.
  Delete puts it back to 80.
- **Tightness** beside *Learn all* sets every double to the same value. It says *mixed* while they differ, and changes nothing
  until you move it.

It is the same setting as in the double's window, and the double's track saves it. The double's window can stay closed.

**Undo** in the lead takes back one move, of one double or of all, and gives each double the value it had. The double's own
Undo has the step too.

## Controls

| Control | Range | Default | What it does |
|---|---|---|---|
| **Tightness** | 0 … 100 % | 80 % | How close to the lead: 100 puts every word on it, less lets small differences stay as sung, 0 changes nothing. |
| **Range** | 100, 250, 500 ms | 250 ms | The furthest a word may be moved. It also sets the latency. Set it before you learn; after a change to a wider range, learn again. |
| **Bypass** | off, on | off | The double as recorded, kept in time with the song. |
| **Name** | | the track's name | What the other Spinels call this track. Empty takes the name the host gives. |
| **Clear edits** | | | Drops every point you moved and every part you left alone. What was learned stays. |
| **Undo**, **Redo** | | | Take back a change to the settings or the timing, or put it back. |

Tightness and Bypass can be automated.

## How close is close enough

Tightness is a limit on how loose the double may stay, not a blend. A word that is closer to the lead than the limit
is left exactly as sung; one that is further away is moved.

| Tightness | What it does |
|---|---|
| **100 %** | Every word goes onto the lead. |
| **80 %** | Words may stay up to 15 ms apart. Tight, still two singers. |
| **50 %** | Words may stay up to 60 ms apart. Only clear misses are moved. |
| **0 %** | Nothing is moved. |

Every move needs a join somewhere, so a lower setting also touches the sound less. In the timing display, the matches that
move are drawn in amber and the ones that stay are grey.

## The timing display

The lead is above, this double below, and each line joins a moment of the lead to the same moment in the double. An
upright line is in time. A slanted one is early or late.

- **Move a match:** drag its point, on either side. Shift drags finely. A moved point becomes a diamond, and a
  match Spinel found closer than 80 ms to it gives way.
- **Add a match:** double-click beside the points, or right-click and choose *Add a match here*. It starts on the line where
  you put it, so nothing moves until you drag it. While the song plays, **A** adds one at the moment you hear.
- **Put it back:** double-click the point. One you added goes again. Escape during a drag puts the point back too.
- **Dashed lines** are matches Spinel is not sure of, often because the double sings something else there. Listen there first.
  Most are right all the same, and a wrong one can be drawn like any other. **N** steps through them, and the status says how many
  are left.
- **Leave a part alone:** drag across the double. That part plays exactly as recorded. Right-click it to make it follow again.
- **Zoom** with the wheel, move along the song with Shift and the wheel or by dragging the space between the lanes.
  Double-click the time at the top to see everything.

**Sung or Aligned.** The switch at the top right, or **V**, changes what is drawn. *Sung* is the double as recorded: correct
matches there. *Aligned* is the double as you hear it, with the lead's outline over it, so what is still loose shows as a gap.
There you can choose a match and nudge it with the keys, but not drag it.

Zoomed in, the display follows the song while it plays, unless you have moved away from the playhead.

From the keyboard: Left and Right step through the matches, N goes to the next dashed one, A adds one, Up and Down move the chosen one
by 5 ms (Shift: 1 ms), Delete puts it back, + and - zoom, Home shows everything.

**When to help it.** Where the double sings other words than the lead, or holds a note the lead doesn't, there is no
right match, and Spinel won't guess that for you. Leave such a part alone.

## Names and following

A double finds its lead by itself while there is only one. With several leads in a session (a main vocal and a
backing group, say), choose one under **Follow**. The choice is saved with the session.

Spinel finds the other tracks even when the host runs plugins in separate processes. 

**Two projects open at once** can see each other. If another project already has a lead, the first Spinel in a new one starts as a
Double and follows that other song. Set its Role to **Lead**, and choose your lead under **Follow** in each double.

## When a double changes

What Spinel learned fits one recording. Move the clip, comp in another take or edit it, and the old timing would be
wrong. Spinel compares what it hears with what it learned; when they no longer match it says *Changed* and plays the
double as recorded. Learn that part again.

It needs a moment of singing to notice, so a syllable of the new take may still be moved. A change of level is no change.

## Latency

A Double has to look ahead, so it delays its track and reports that to the host, which makes up for it: 140 ms at
Range 100, 290 ms at 250, 540 ms at 500. Bypass keeps the same delay. The Lead has none.

This is too much to sing through. Record first, align afterwards.

Start playback in the middle of a word and the first fraction of a second may play as recorded: what lies before the
playhead was never sent to the plugin.

## Window and theme

⚙ sets the theme (Dark, Light or the system's) and the window's size, and has a short help. Drag the window's corner
for any other size. Both are your own settings and not part of the session.

## Good to know

- Spinel changes timing only. It does not tune, and it does not match levels.
- Moves are made by leaving out or repeating whole periods of the voice, or a little of a pause. Between those
  joins the sound is the recording, sample for sample.
- Two singers in one track, or a lot of room or bleed, make periods hard to find. Joins may be audible there: turn
  Tightness down or leave the part alone.
- It is made for one voice against another. Drums and instruments are not what it listens for.

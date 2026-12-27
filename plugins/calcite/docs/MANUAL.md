# Calcite manual

Calcite is a reference switch for the master bus, made of two plugins. Put a commercial track on
its own track in your project, on the grid next to your song, with **Calcite Tap** last on that
track. **Calcite Switch**, last on the master bus, has one button: press it and you hear the
reference **alone, without your mastering chain**, in place of your mix. Press it again and you
are back on the mix. With several references, each has its own panel beside the mix, one click away.
Switch on **Match** and all of them play at your mix's loudness, so the comparison is about tone and
balance, not about which one is louder.

![Calcite Switch](screenshots/02-switch-reference-dark.png)

The reference stays an ordinary track: it follows the transport, loops and seeks with your song,
and you move, cut and fade it with your host's own tools.

To install it, use the Myzel Audio installer for your system: [Installing](https://github.com/mtunix/myzel-audio#installing).
Your host lists the two plugins as **Calcite Tap** and **Calcite Switch**.

## Quick start

1. Import the reference track into your project on a track of its own, and line it up on the grid
   where you want to compare (the same section of the song, say).
2. Insert **Calcite Tap** as the **last** plugin on that track. The track goes silent: from now on
   its sound reaches you only through Switch. Leave the track routed to the master bus as it is.
3. Insert **Calcite Switch** as the **last** plugin on the master bus, after your mastering chain.
   Its status line says **Linked** to "Reference". (Your mastering chain on a bus track instead of
   the master? See *Switch on another track*.)
4. Play. Click **REF 1** (or press → while Switch's window has focus) to hear the reference, **MIX**
   to come back. The switch is a 20 ms crossfade.
5. Let it play for a while. The figure under REF 1 says how much louder or quieter your mix is than
   the reference, measured over the last 30 seconds of playback. Switch **Match** on to bring the
   reference to your mix's loudness.
6. More references? Put a Tap on each of their tracks: each takes the next slot, REF 2, REF 3, and
   one click switches between any of them.

## How the pair works

A plugin only hears the audio that reaches it. Switch, at the end of the master bus, cannot reach
back past your mastering chain, and no plugin can solo or mute tracks in the host's mixer. So the
reference is taken where it is still clean, on its own track, and handed to Switch through memory
the two plugins share:

```
Reference track:  … ─ [Calcite Tap] ─ silence ─→ master bus
                          │
                          └─ shared memory, by song position ─┐
                                                              ▼
Master bus:  your mix ─ EQ ─ Comp ─ Limiter ─ … ─ [Calcite Switch] ─ out
```

- **Tap outputs silence**, always, so the reference never reaches the master bus and never goes
  through your chain. You need no routing changes and no mute.
- **Switch replaces its own input.** On Mix it passes your master untouched, bit for bit. On
  Reference it plays the reference instead, matched and trimmed. Your chain keeps running either
  way, so compressors and limiters are settled when you switch back.
- **By song position.** Tap stores what its track plays at each position of the song; Switch plays
  the samples stored for the position it is playing. The reference therefore stays on the grid
  whatever the host does: process tracks ahead of time, jump on a seek, wrap at a loop.

## Calcite Tap

![Calcite Tap](screenshots/20-tap-linked-dark.png)

- **Last on the track.** Tap hears the track **before its fader and pan**: the fader does not change
  what Switch plays (use Switch's Trim). Plugins before Tap on the track do count; plugins after it
  get silence.
- **Name** (default "Reference"): the name Switch shows it by. Type a new one and press Return (or
  click elsewhere); Escape keeps the old one. Up to 64 characters; an empty name goes back to
  "Reference".
- **Lamp:** **Linked**, a Switch is reading it; **Waiting**, no Switch has read it in the last second;
  **Unavailable**, the system refused the shared memory (*Limits and known issues*).
- **Meter:** L and R of what Tap sends, peak and average (RMS), −48 to 0 dBFS. A mono track shows its
  one channel on both.
- **Silent when bypassed too.** Bypassing Tap stops it sending (Switch says *No signal*) but keeps
  the track silent, so the reference never slips into your mix. To hear the reference track
  through the master bus the ordinary way, remove Tap.
- ⚙: Theme, Window size, and **Manual ↗**, which opens this section in your browser.

Tap has no parameters. Its name and its link (which Switch it pairs with) are saved with the
session.

## Calcite Switch

From the top:

- **Header:** **Bypass** (the host's bypass; passes your mix whatever Listen says) and ⚙ (Theme,
  Window size, Help; Help's **Manual ↗** opens this manual).
- **MIX and REF 1, REF 2, REF 3**, the large panels, are the Listen button: click one to hear it. The
  one you hear is lit. Each shows its loudness in LUFS over the last 30 seconds of playback; a dash
  until it has been measured. MIX is what reaches Switch, after your chain; a REF panel is its
  reference as it is, before the match, with its Tap's name and a lamp, lit while it arrives.
- **Slots:** each REF panel holds one Tap. A Tap Switch hasn't seen before goes into the first empty
  slot by itself. The **⌄** at a panel's top right chooses which Tap it plays, or **No Tap** to empty it
  (that Tap then stays out until you choose it again, also after you reopen the session). Two Taps of one name read "Reference" and "Reference (2)"; a Tap in another
  program on the same computer (a separate plugin host process) says so, and one in another slot says
  which ("(in Ref 2)"): choosing it moves it here. A Tap that has gone keeps its slot (*Tap gone*) until
  you choose another, so a session that is still loading finds its references where they were.
- **More than three:** three slots are always there. A fourth Tap gets REF 4, and the window grows by
  one panel to show it; up to 16. Emptied, the extra slot goes and the window shrinks back.
- **MATCH:** under MIX, the switch turns the loudness match on or off (default) for every reference.
  The figure under each REF panel is the difference the match applies to that reference (mix minus
  reference). It is shown while Match is off too, in grey, so you can read how far apart they are
  without levelling them.
- **TRIM:** one under each REF panel, −12 to +12 dB on that reference, after the match, in 0.1 dB
  steps. Drag it or scroll it; double-click to type a value; right-click › Reset to default (or Delete)
  sets it back to 0.
- **Status line:** the state of the link (*Status messages*), or the help for whatever is under the
  pointer. At its right end, **Placement**: *Master bus* or *Any track +20 ms*, a click to change it
  (*Switch on another track*). A help ends in **Manual ›** and an **F1** key (only the key where the line is
  short): click it, or press F1, and the help grows into a card with that control's part of this manual. The help
  stays a moment after the pointer leaves its control, so the link can be reached.
- **The manual card:** **F1** on whatever is under the pointer or in keyboard focus, or *Name* in the manual in a
  control's right-click menu. It shows the control's value, its section or its row of *Controls*, and *See also*
  links to related sections; **Full manual ↗**, or F1 again, opens the section here in your browser. Escape, the ×,
  or a click anywhere else closes it (the click still works). Rest the pointer on another control and the card moves
  to it (or closes, where this manual has nothing on it); passing over controls on the way does not move it. In the
  smallest window its text scrolls, and beside a panel it shows only the name and the links.

**→** steps from Mix to REF 1, REF 2 and on, **←** back, while Switch's window has keyboard focus
(click a panel first); empty slots are skipped, and a held key steps once. With a Trim in focus they
step that Trim instead. Space stays your host's: play and stop work as ever. To switch from anywhere,
map the **Listen** parameter to a key or a controller button in your host: it toggles between Mix and
the reference last chosen (the **Reference** parameter picks which).

The window resizes freely from 420 × 240 to 1260 × 720 (with three slots; each more slot adds a
panel's width); ⚙ › Window size has three presets. Tap's
from 320 × 140 to 960 × 420. Both remember their size; the theme (Dark, Light or System) is shared
by both plugins.

## Controls

**Calcite Switch**, in the host's order:

| Parameter | Range | Default | |
|---|---|---|---|
| **Listen** | Mix, Reference | Mix | Not saved: a session always opens on Mix |
| **Reference** | Ref 1 … Ref 16 | Ref 1 | The slot Listen plays |
| **Match** | Off, On | Off | Loudness match of every reference (*Loudness match*) |
| **Trim 1 … Trim 16** | −12 … +12 dB, 0.1 dB steps | 0 dB | On that slot's reference, after the match |
| **Bypass** | Off, On | Off | Passes the mix |

Saved with the session: each slot's Tap, Reference, Match, the Trims and Placement (*Switch on another track*). **Calcite Tap** has no parameters; its name
and link are saved with the session. Neither plugin has presets: there is nothing worth keeping
in one.

## Status messages

The status line speaks for the slot you listen to, or last listened to.

| Switch says | Meaning | What to do |
|---|---|---|
| **Linked** to "name" | The reference arrives | |
| **No signal** "name" sends nothing | The Tap is there but its track did not run: muted, frozen, Tap bypassed, or the host suspended the track | Unmute or unfreeze the track, un-bypass Tap. On Reference you hear silence, so a missing reference is heard as missing |
| **Tap late** | The Tap runs, but the host runs it after Switch, so nothing has arrived yet when Switch plays: Switch is on a track other than the master | Move Switch to the master bus, or set Placement (bottom right) to Any track (*Switch on another track*) |
| **No Tap** | No Tap is running, or the slot is empty | Put Calcite Tap last on the reference track, or choose one with the slot's ⌄ |
| **Rate mismatch** | The Tap runs at another sample rate (another project or host open at once) | Play the Tap in the same project |
| **Rendering** mix passed | The host is rendering offline: Switch passes the mix whatever Listen says | |
| **Unavailable** | The system refused the shared memory | *Limits and known issues* |

## Loudness match

- **All are measured all the time,** whatever you listen to: the mix as it reaches Switch (after
  your chain, what you hear on Mix) and each reference as its Tap sends it. So a reference's match is
  ready the moment you switch to it.
- **The measure** is BS.1770 loudness (the one LUFS meters use), K-weighted and gated, over the last
  30 seconds of playback. Long enough not to ride the gain with the music, short enough to follow you
  to another section of the song. Pauses and silence don't count: stop the transport and both readings
  hold.
- **The match** is the mix's loudness minus the reference's, each reference its own, applied to the
  reference only, between −24 and +6 dB. It moves smoothly (most of the way in about 2 seconds), so it never pumps. Your mix
  is never touched.
- **The first reading** waits until both sides have played a moment: until then the figure shows a
  dash and the reference plays without a match. The same goes for a slot you give another Tap: it starts
  at its own level, and its match follows once it has been measured.
- **Trim** comes after the match: use it to hear the reference a little louder or quieter on purpose.

A limiter on your master usually makes the mix louder than an unmastered comparison would be; the
match follows the mix as you hear it, after the chain.

## Rendering and bouncing

Exporting with Listen left on Reference would bounce the commercial track instead of your master.
So **while the host renders offline, Switch passes the mix whatever Listen says** (the status says
*Rendering*), and Tap outputs silence as always: the reference never reaches a bounce.

**Real-time bounces are not caught.** Some hosts can record their output live (a real-time or
"online" render, recording the master to a track); to Switch that is ordinary playback. Set Listen to
Mix before you bounce that way.

## Switch on another track

Switch belongs last on the **master bus**: there the host finishes every track, the reference track
too, before it runs the master, so the reference has always arrived when Switch plays it. On any
other track (a mix bus or folder track carrying your mastering chain, say) the host does not know
that Switch waits for the reference track, and may run the two side by side. REAPER does, and Switch
then says **Tap late** and plays nothing on Reference.

For that case, click **Placement** at the bottom right of Switch's window (it says *Master bus*) and
choose **Any track**. Switch then plays everything 20 ms late (or one of the host's audio blocks, if
that is longer) and tells the host so; the host's delay compensation keeps your project in time, and
the reference has 20 ms to arrive. Placement then reads *Any track +20 ms*. The price is that delay while you play or monitor through that track, so leave
it on **Master bus** (the default, no delay) when Switch is on the master. The choice is saved with
the session; changing it dips the sound for a moment. When a loop wraps or you jump to another place, the
last 20 ms from before it play out first, for your mix and the reference alike, so the two stay in step.

The Taps in Switch's slots report the same 20 ms to the host while Switch is on Any track, so that both tracks run at the same time. Your
project is not delayed any further by it. Keep Switch the **last** plugin on its track: a plugin with latency after it can make the reference drop out.

## Latency

Switch reports no latency on Master bus (20 ms on Any track, *Switch on another track*); Tap reports none, or the same 20 ms while it is in a slot of a Switch on Any track. Your mastering chain's own latency (linear-phase EQs, look-ahead
limiters, oversampling) delays the mix but not the reference, so the reference plays early by that
much: a few milliseconds, up to about 100 ms with a heavy chain. Switching between two different
songs, that is not heard as a jump.

## Several Taps, several Switches

- **Several references:** put a Tap on each reference track and give each a name. Each takes a slot
  in Switch, one panel each; click between them, a 20 ms crossfade. Changing the Tap a slot plays
  while you hear it fades the old one out and the new one in.
- **Up to 16 Taps** run at once on one computer (for one user account), and Switch has a slot for
  each; a 17th Tap says *Unavailable*.
- **Two Switches** can read the same Tap; each plays the whole reference.
- **A duplicated track** carries a copy of Tap; the copy gets a new link, so Switch keeps the
  original.
- **Taps and Switches meet across programs** on one computer and one user account: a plugin host
  that runs plugins in a separate process (a sandbox or a bridge) still pairs.

## Tips

- **Line the reference up** with the part of your song you are working on: both then play the same
  kind of section, and the 30 s loudness window compares like with like.
- **Loop a section** and switch back and forth: the reference follows the loop.
- **Match off** shows how far apart the two are in loudness: a reading of −6 dB means your master is
  6 LU quieter than the reference.
- **Mono reference:** a mono Tap feeds both sides of Switch; a mono Switch plays the reference's two
  channels summed (at half level each).
- **While stopped**, Switch plays what the Tap's track sends right now, in order. A reference track
  is silent there, but a live input monitored on it stays audible.

## Measured, not claimed

- **Mix is your mix:** on Mix, Switch's output is its input bit for bit, Match on or off.
- **Reference is the reference:** on Reference with Match off and Trim at 0, Switch's output is
  Tap's input bit for bit (mono, stereo, a mono Tap into a stereo Switch; 44.1, 48 and 96 kHz; any
  block size from 1 to 4096).
- **On the grid:** in REAPER 7.85 on Linux, with its anticipative processing on (it runs the
  reference track about 0.2 s ahead) and two seeks during playback, every one of 304 448 samples
  after the first 100 ms matched the reference file at its position, bit for bit.
- **The meter:** the EBU Tech 3341 test signals 1 to 5 read within 0.1 LU at 44.1, 48 and 96 kHz.
- **The match:** on two album masters (CC BY 4.0 excerpts) and on synthetic programme, the reference
  plays within 0.15 LU of the mix after 30 seconds (gate: 0.5 LU).
- **No clicks:** switching Listen, between references, changing a slot's Tap, Match, Trim, Bypass and
  Placement all stay more than 95 dB under the programme (gate: 60 dB).

## Limits and known issues

- **One computer, one user account.** Tap and Switch meet in shared memory, so they pair inside one
  host and across hosts on the same computer, but not across computers or user accounts (on Windows:
  not across login sessions).
- **Hosts tried:** REAPER on Linux: Switch on the master bus, and on a plain track with Any track
  (*Switch on another track*). Bitwig, Ardour and others, and Windows and macOS as a whole, are not
  tried yet. Reports are welcome: [issues](https://github.com/mtunix/myzel-audio/issues).
- **Sandboxed hosts** (a Flatpak host on Linux; a sandboxed host on macOS such as GarageBand) may keep
  the shared memory from the plugins: Switch then says *Unavailable* or *No Tap*.
- **Real-time bounces** play what Listen says (*Rendering and bouncing*).
- **The reference plays early** by your chain's latency (*Latency*).
- **A very short loop** (shorter than the time the host processes the reference track ahead of the
  master, about 0.2 s in REAPER) plays silence on Reference.
- **A loop of almost exactly 5.5 s** (262,144 samples: 5.46 s at 48 kHz, 5.94 s at 44.1 kHz, 2.73 s at 96 kHz), or a
  multiple of that, and longer by no more than your host's buffer or a few of them, can lose a moment of the reference
  each time it wraps. Make the loop a little longer or shorter.
- **Sessions saved with 0.2.0 or earlier** don't say which slots you emptied by hand: a Tap that has no
  slot in them takes the first empty one when you open them. Empty it once more and save.
- **Tap silences its track**, bypassed too. Remove it to hear the track the ordinary way.
- **Listen is not saved** with the session, on purpose: a session always opens on your mix. A plugin
  validator that compares the parameters after a reload reports Listen as changed.
- **The shared memory** (on Linux and macOS a file in the system's shared memory, `/dev/shm` on Linux)
  stays until the computer restarts: about 64 MB of address space, of which about 4 MB per Tap that
  has played are in use. A container with a small `/dev/shm` (Docker's default is 64 MB) leaves Taps
  unlinked: Tap's lamp says *Unavailable*.

## CPU

Measured at 48 kHz stereo on the development machine (an Intel i9-12900K), in % of one core:

| | CPU |
|---|---|
| Calcite Tap | under 0.01 % |
| Calcite Switch, one reference, on Mix | about 0.05 % |
| Calcite Switch, one reference, on it | about 0.1 % |
| Calcite Switch, three references | about 0.1 to 0.17 % |
| Each reference more | about 0.03 % |

Switch measures every reference all the time, so its cost is the same whether its window is open or not.
The windows redraw only what changed.

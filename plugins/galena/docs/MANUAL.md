# Galena Clipper manual

Galena is a clipper for making things louder. Bring the loudest peaks to 0 dBFS with **Input** (or
press **Learn** and play the loudest part), pull the **Ceiling** down and Galena shaves the peaks off
at exactly that level; leave **Auto Gain** on and it takes Input and the Ceiling back off after the
clip, so the peaks stay where they were and the music gets denser. Four **modes** choose
how the corner is turned, from a hard clip to a wide, rounded knee. A scrolling scope shows what
is being cut, and the oversampling is yours to set, separately for playing and for rendering.

Reach for it on a drum bus, a mix bus or the master before a limiter, or on a single track whose
peaks stick out: wherever short peaks hold the level down and you would rather lose them than
squash everything under them.

![Galena](screenshots/01-default-dark.png)

*The screenshots in this manual show the test signal of Galena's snapshot tool, synthetic drums
and bass peaking a few dB over 0 dBFS, not a recording.*

To install it, use the Myzel Audio installer for your system: [Installing](https://github.com/mtunix/myzel-audio#installing). Your host lists it as **Galena Clipper**.

## Quick start

1. Insert Galena on a drum bus, a mix bus or the master (mono or stereo). The defaults: Input and
   Ceiling 0 dB, Mode **Soft**, Auto Gain on, oversampling 4× while you play and 16× when the host
   renders, Linear phase. Soft starts rounding 6 dB under the Ceiling, so at the defaults anything
   above −6 dBFS is already touched.
2. If the bus peaks well under 0 dBFS, press **Learn** and play its loudest part: Galena sets
   **Input** so that peak reaches 0 dBFS. Press Learn again to stop; Input stays where it was set.
3. Play, and pull **Ceiling** down with the large knob, or drag either dashed line in the scope.
   The parts in colour in the scope are what Galena cuts; the **Clip** meter says how much.
4. Auto Gain takes Input and the Ceiling back off after the clip: with Input at 0 dB and the
   Ceiling at −6 dB it adds 6 dB. The peaks land where the input's were, and everything under them
   comes up.
5. Try the four **modes**. Hard leaves everything under the Ceiling alone; Soft and Smooth round
   the peaks off over a wider range.
6. Press **Delta** to hear only what the clip removes: what the Ceiling costs. Press it again to go
   back. At a low Ceiling Delta is much louder than the output (*Delta*): turn the monitors down
   first.
7. Compare with **Bypass** (header). Bypass keeps the latency, so the comparison is in time. With
   Input learned and Auto Gain on, the output peaks where the bypassed input does, so you compare at
   the same peak; Galena still sounds louder, being denser. To compare at the same loudness, turn
   **Output** down by about the Ceiling's depth (*Tips*), then by ear.

## The window

![Galena, light theme, with a low Ceiling](screenshots/03-ceiling-low-light.png)

### Header

From the left: the wordmark and version; the **preset field** in the centre (‹ › step through the
presets; click the name for the menu with Save, Save as…, Rename… and Delete…; a dot after the name
means you have changed the sound); then **A/B** (right-click copies the slot you hear to the other
one), undo and redo, **Bypass** (red while engaged) and **⚙** (Theme, Window size, Help).

### Toolbar

- **SCOPE** and its window: how many seconds the scope shows, 1, 2, 3 (the default), 5 or 10 s.
- **OVERSAMPLING:** **Live**, **Render** and **Filter** as drop-down fields (*Oversampling*). Each
  field shows the factor in effect at the session's sample rate: Live 32× reads 16× at 96 kHz. The
  menus tick your choice and note a factor above the cap with what runs ("32× (16× at 96 kHz)").
- **The latency** at the right end: what Galena tells the host, in milliseconds (2.0 ms at the
  defaults at 48 kHz).

### Scope

The input, as **Input** sets its level, scrolls from right to left, mirrored about the centre line:
positive peaks up, negative peaks down, on a linear scale with labels at 0, −6 and −12 dB (−18 and
−24 where there is room). Turning Input up pushes the signal towards the Ceiling's lines. A stereo
bus draws the louder channel each way.

- **Grey-blue, in two tones:** what Galena keeps (after the clip, before Auto Gain and Output): its
  peak, and inside it its average level (RMS).
- **The accent colour (amber):** what the clip removes, from the kept peak out to the input's. It is
  drawn only where the input passed the knee of the mode it was clipped in. In the light theme the
  removed part has a dark amber edge.
- **The dashed lines** at plus and minus the Ceiling, with its value in a chip near the right end.
  Drag either line or the chip to set the Ceiling (Shift moves it a fifth as far); a double-click
  resets it to 0 dB. The lines follow the hand: they show the Ceiling you set, not the smoothed one.
- **The 0 dBFS lines** near the top and bottom edges; input over 0 dBFS (Input turned up as drive,
  say) runs into the margin and stops at the edge. The scale stays put so the Ceiling's lines do not
  move as you turn Input; the **Clip** meter shows how deep the clip goes.

In **Bypass** the removed part is drawn faintly: what Galena would take, not taking now. **Delta**
changes nothing in the scope. An Input or Mode change, or Bypass, applies from that moment on; the
history keeps how it was clipped.

### Meters

At the right of the scope:

- **Clip:** how much the clip takes off the peaks, hanging from the top over 24 dB, with a line at
  the most since you last clicked and that figure under it ("−6.8"; "0.0" in grey when nothing was
  clipped). It counts only what passed the mode's knee, as the scope does. In Bypass it dims.
- **Out:** the output level of L and R, 0 to −48 dBFS: the peak bar, the average (RMS, 300 ms) over
  it and a line at the highest peak; the figure is the higher channel's highest peak since you
  clicked. A mono bus shows one bar.

Click a meter to reset its hold.

### Control bar

In the signal's order: **Input** (a small knob; its arc grows from 0 dB either way) with **Learn**
beside it, **Ceiling** (the large knob), **Mode** (Hard, Soft, Smooth, Warm), **Auto Gain** (the lamp
button, with the gain it adds under it), **Output** (a small knob like Input) and **Delta** ("hear
what's clipped").

![Delta on, light theme](screenshots/04-delta-light.png)

## Controls

| Control | Range | Default | What it does |
|---|---|---|---|
| **Input** | −24 … +24 dB, 0.1 dB steps | 0.0 dB | The level into the clip. With Auto Gain on it moves what is clipped, not the output's peak; off, it is the drive (*Input and Learn*) |
| **Learn** | a button | off | Listens while you play and sets Input to bring the loudest peak to 0 dBFS (*Input and Learn*) |
| **Ceiling** | 0 … −24 dB, 0.1 dB steps | 0.0 dB | The level the peaks are clipped at, on the signal after Input. Also the dashed lines in the scope |
| **Mode** | Hard, Soft, Smooth, Warm | Soft | How the corner is turned (*The four modes*) |
| **Auto Gain** | on, off | on | After the clip, exactly −Ceiling − Input dB: Ceiling −6 dB at Input 0 dB adds 6 dB; at Input +10 dB it takes 4 dB off. The figure under the button is that gain, also while it is off (in grey): what switching it on would do |
| **Output** | −24 … +24 dB, 0.1 dB steps | 0.0 dB | The level after Auto Gain. At exactly 0 dB it changes nothing |
| **Delta** | on, off | off | You hear only what the clip removes, at the same gain as the main output |
| **Bypass** | on, off | off | The input, delayed by Galena's latency, with a 20 ms crossfade |
| **Live** (toolbar) | Off, 2×, 4×, 8×, 16×, 32× | 4× | Oversampling while you play |
| **Render** (toolbar) | Off, 2×, 4×, 8×, 16×, 32× | 16× | Oversampling while the host renders offline |
| **Filter** (toolbar) | Linear phase, Minimum phase | Linear phase | The oversampling filters; sets the latency |
| **Scope window** (toolbar) | 1, 2, 3, 5, 10 s | 3 s | What the scope shows; a view setting, not part of the sound |

- **Input, Ceiling, Mode, Auto Gain and Output** are host parameters: automatable, stored in
  presets, and every change is an undo step; a whole Learn is one.
- **Learn** is not a host parameter and not saved: it only sets Input.
- **Delta and Bypass** are for monitoring: the host can automate them and the session saves them,
  but they are not stored in presets and are not undo steps.
- **Live, Render and Filter** are not host parameters, so a host cannot automate them: a factor
  change is a crossfade, not something to sweep, and the Filter changes the latency. They are saved
  with the session and in your presets, and each change is an undo step.
- **Moves are smooth.** Input and the Ceiling glide to a new value over about 20 ms, without
  overshooting it; Output is smoothed over about 20 ms too. Mode, Auto Gain, Delta and Bypass
  crossfade over 20 ms.

### Mouse and keyboard

| Action | Knobs |
|---|---|
| Drag up or right | Adjust; Shift for fine |
| Mouse wheel, arrow keys | 0.5 dB a step; Shift 0.1 dB |
| Double-click | Reset to default |
| Alt-, Ctrl- or Cmd-click, Return or a digit | Type a value (`-6`, `−4.5 dB`) |
| Right-click | Type a value…, Reset to default, or *Name* in the manual (on a button: only that) |
| Delete or Backspace | Reset to default |
| Page Up / Down, Home / End | Ten steps, minimum, maximum |

**Mode** takes Left and Right (Space or Return chooses the focused segment); **Learn**, **Auto Gain**,
**Delta** and **Bypass** take Space or Return. A drag, or a burst of wheel or arrow steps, is one undo
step. **Ctrl/Cmd + Z** undoes, **Ctrl/Cmd + Shift + Z** (or Ctrl + Y) redoes; Escape closes the manual card,
then a dialog, then the help card. **Tab** moves through every control: the header, the toolbar, then the control bar
from Input to Delta. **⚙ › Help** sums this up.

**Help:** rest the pointer or the keyboard focus on anything for a moment and a card beside it says
what it does. Where this manual has more, the card ends in **Manual › F1**: press **F1** and it grows into a larger
card with the control's value and its part of this manual (its section, or its row of the *Controls* table). The
links under *See also* show related sections in the same card; **Full manual ↗**, or F1 again, opens the section
here in your browser. Escape, the ×, or a click anywhere else closes it (the click still works: a drag on a knob
turns it); moving the pointer away does not. Rest the pointer on another control and the card moves to it (or closes, where this manual has nothing on it); passing over controls on the way to the card does not move it. A control's right-click menu offers the same card, and **⚙ › Help**'s
**Manual ↗** opens this manual.

![The help card](screenshots/13-help-card.png)

## Input and Learn

**Input** sets the level going into the clip, before everything else. Galena clips the signal after
Input at the Ceiling, so Input and the Ceiling together decide what is cut: raising Input by 3 dB
cuts as much as lowering the Ceiling by 3 dB.

- **With Auto Gain on** (the default), Auto Gain takes Input back off after the clip, together with
  the Ceiling: the output's peaks stay where the input's peaks were. Use Input to bring a bus that
  peaks under 0 dBFS up to where the Ceiling means what it says: a bus peaking at −10 dBFS, Input
  +10 dB and Ceiling −6 dB clips 6 dB off its peaks and comes out still peaking at −10 dBFS, only
  denser.
- **With Auto Gain off**, Input is a drive: the output is the clipped signal at Input's level, its
  peaks at the Ceiling.

**Learn** sets Input for you. Press it (it lights up) and play the loudest part of the song: Galena
listens to the input before Input, takes the highest sample peak of either channel since you pressed
it, and sets Input so that peak sits at 0 dBFS: in 0.1 dB steps, rounded down, so the peak lands at
0 dBFS or less than 0.1 dB under it, never over; within ±24 dB. Press Learn again to stop. Then turn
Input by hand if you like.

- Input follows the peaks as they come: it starts high on the first, quieter notes and comes down as
  louder ones arrive. With Auto Gain on that changes only how much is clipped, not the level. With it
  off, Input drives the clip hard until the loudest part has played.
- Under −60 dBFS (silence, a stopped transport) Learn sets nothing. It listens in Bypass too.
- The whole Learn is one undo step of its own, recorded when it stops: anything else you change while
  it listens (the Mode, the Ceiling) stays a step of its own, and one undo then takes back only what
  Learn set. Touching the Input knob, undo or redo (they stop Learn first, so an undo takes back what
  it set), a preset or the host setting Input ends it, and so does closing the window. The header's
  undo button lights as soon as Learn has set Input.
- Nothing moves on its own after Learn: Input is an ordinary setting, so a render sounds as the
  playback did.

![Learn listening: a quiet bus brought up under a −6 dB Ceiling](screenshots/21-input-learn-dark.png)

## The four modes

Every mode is a fixed curve, the same on every sample: no attack, no release, no filter inside the
clip. Below its knee a mode leaves the signal alone; from the knee up it bends the signal over until
it lands exactly on the Ceiling, and nothing ever comes out above it.

| Mode | Starts to bend | Flat at the Ceiling from | A peak exactly at the Ceiling comes out at | Sound |
|---|---|---|---|---|
| **Hard** | at the Ceiling | the Ceiling | the Ceiling | A plain hard clip: clean until it isn't, then the most odd harmonics |
| **Soft** (default) | 6.0 dB under the Ceiling | 3.5 dB over it | 1.16 dB under it | The corner rounded over the top 6 dB |
| **Smooth** | 12.0 dB under the Ceiling | 4.9 dB over it | 1.80 dB under it | Thickens early; the gentlest |
| **Warm** | Soft on the positive side, Smooth on the negative | | | Asymmetric, so it adds even harmonics too; both sides still reach the Ceiling |

- **Soft and Smooth work before the Ceiling.** A peak at the Ceiling already comes out a little
  lower, and a signal well under the Ceiling (above −6 or −12 dB relative to it) is already
  rounded a little. Only Hard is untouched up to the Ceiling.
- **Warm makes a little DC** (its two sides differ), which a gentle high-pass at 5 Hz removes. The
  high-pass runs in Warm only, so the other modes keep the bass exactly as it was. It tilts the flat
  tops of clipped low bass, so on heavy bass Warm leans on the safety clip (*The Ceiling guarantee*)
  and clips some of that bass hard.
- **Switching modes** crossfades the two curves over 20 ms.

The curves' shapes are exact; the words above describe what each curve does by design. A listening
pass on real material is still to come.

## Auto Gain

Auto Gain undoes Input and the Ceiling after the clip: exactly −Ceiling − Input dB, whatever the
mode. At Input 0 dB and a Ceiling of −9 dB it adds 9 dB; at Input +10 dB and a Ceiling of −6 dB it
takes 4 dB off. Peaks that reached the Ceiling come back to where the input's peaks were, so with
Output at 0 dB the output's sample peaks never pass −Input dBFS: 0 dBFS at Input 0 dB, and the
learned peak after Learn. In Soft, Smooth and Warm the knee lowers peaks near the Ceiling a little
more; Auto Gain does not make that up, it is part of the sound.

**Auto Gain counts on the peaks reaching the Ceiling.** It does not measure the signal; it undoes the
two settings. When the peaks after Input reach 0 dBFS (what Learn sets), any Ceiling under 0 dB
clips them and the output peaks where the input did. When they stay under the Ceiling, little or
nothing is clipped and Auto Gain still adds its gain: a bus peaking at −10 dBFS, at Input 0 dB and a
Ceiling of −6 dB, comes out 6 dB louder and barely clipped. Press Learn first (*Input and Learn*), or
watch the **Clip** meter: while it reads 0.0, Auto Gain is only turning the level up.

Auto Gain matches peaks, not loudness: with Input learned, Bypass compares at the same peak, and
with the Ceiling below 0 dB Galena sounds louder than the bypassed signal. To judge the clip and not
the level, turn Output down until both sound equally loud, or use Delta. Off, the gain after the
clip is Input's: the clipped signal peaks at the Ceiling.

## Delta

**Delta** plays what the clip removes, at the same gain as the main output (after Auto Gain and
Output), so switching between the two compares like with like: the output plus Delta adds back up
to the input, as the oversampling filters pass it. With nothing over the knee, Delta is exact
silence.

**At a low Ceiling, Delta is much louder than the output.** It carries Auto Gain, and what the clip
takes off a peak grows with the Ceiling's depth. With Auto Gain on and Output at 0 dB, a peak that
reaches 0 dBFS after Input comes out of Delta at about the input's own peak with the Ceiling at
−6 dB, 9.5 dB over it at −12 dB and 23.4 dB over it at −24 dB, while the output peaks where the input
did. At Input 0 dB that is about 0, +9.5 and +23.4 dBFS. In general, for an input peak p (before
Input), the Ceiling c and Input's gain g, all as linear gains, Delta's peak in Hard is p / c − 1 / g
with Auto Gain on and g · p − c with it off. Delta is not clipped. Turn the monitors or Output down
before you press it.

Delta is a monitoring switch: not in presets and not an undo step. The session saves it, as it
saves Bypass, so a session saved with Delta on opens playing only what was removed.

## Oversampling

A clipper adds harmonics; above half the sample rate they fold back as aliasing, tones that are not
in the music. Galena runs the clip at a multiple of the sample rate and filters those harmonics out
before it comes back down. From 2× up, every mode is also antialiased by the way it is computed
(*Technical details*).

- **Live** is the factor while you play, **Render** the factor when the host renders offline (an
  export, a freeze or a bounce the host runs faster than real time; the host's "offline" or
  "non-realtime" flag). Live defaults to 4×, a light load; Render to 16×, where time does not matter.
  A real-time bounce, where the host plays the song through, uses Live.
- **Off** runs the curve at the session's rate. Below the knee, in Hard, Soft and Smooth with the
  Ceiling and Output at 0 dB (and Auto Gain on, or Input at 0 dB), the output is then the input, bit
  for bit (delayed by the latency), but
  a hard-driven high tone aliases strongly (in the worst case 9 dB under the tone).
- **The cap:** the oversampled rate stays at or under 1.6 MHz. 32× runs up to 48 kHz; at 88.2 and
  96 kHz the most is 16×; at 176.4 and 192 kHz, 8×. The fields show the factor in effect.
- **Changing a factor** while you play starts the new one silently, lets its filters settle (a few
  milliseconds), then crossfades over 20 ms. A host that switches to offline rendering without
  restarting the plugin hears that switch too, so the first 25 ms or so of such a render run at the
  Live factor.
  Hosts that prepare the plugin for the render start it at the Render factor.
- **Filter:**
  - **Linear phase** (default) keeps the timing of every frequency exact, at about 2 ms of latency.
  - **Minimum phase** has almost no latency (7 samples), but shifts high frequencies later
    than low ones (at 48 kHz, 20 kHz arrives about 16 samples late against 7 at 100 Hz). Its filters
    ring more past the Ceiling, so the safety clip does more work and aliases more
    (*The Ceiling guarantee*). Choose it for tracking and monitoring through Galena.

  Changing the Filter changes the latency Galena reports: the sound fades out, switches and fades
  back in (10 ms each way). Many hosts take up a new latency only at the next transport stop.

### Latency

The latency depends on the Filter and the sample rate only, never on Live, Render or the factor, so
switching factors or rendering never moves anything in time.

| Filter | 44.1 kHz | 48 kHz | 88.2 kHz | 96 kHz | 176.4 kHz | 192 kHz |
|---|---|---|---|---|---|---|
| **Linear phase** | 94 samples (2.13 ms) | 94 (1.96 ms) | 93 (1.05 ms) | 93 (0.97 ms) | 91 (0.52 ms) | 91 (0.47 ms) |
| **Minimum phase** | 7 (0.16 ms) | 7 (0.15 ms) | 7 (0.08 ms) | 7 (0.07 ms) | 7 (0.04 ms) | 7 (0.04 ms) |

Your host makes up for it (delay compensation). Bypass is delayed by the same amount.

### CPU

Measured at 48 kHz stereo on the development machine (an Intel i9-12900K), in % of one core, Warm,
Delta off:

| Filter | Off | 2× | 4× | 8× | 16× | 32× |
|---|---|---|---|---|---|---|
| **Linear phase** | 0.15 | 0.70 | 1.15 | 1.86 | 3.19 | 5.75 |
| **Minimum phase** | 0.15 | 0.33 | 0.63 | 1.04 | 1.80 | 3.24 |

- Hard costs a little less. Delta on runs a down-sampler of its own: 1.50 % at 4× and 4.44 % at 16×
  in all (Linear, Warm).
- An automated Ceiling, moving all the time, costs more: about 1.3 % at 4× and 3.6 % at 16×
  (Linear).
- While a factor change crossfades, two factors run at once for a moment.
- Not measured at other sample rates.

**The editor** draws its scope at your display's frame rate while audio plays. The drawing alone,
painted into an image at 200 % display scale, takes about 1.5 % of one core (on a virtual X display,
not a desktop or a DAW). An open window costs more than that: putting the picture on screen is not
in the figure, and the cost grows with the display's refresh rate. Neither is measured yet. With no
audio, or silence playing, it repaints nothing. Close the editor when you do not need it: the sound
does not depend on it.

## The Ceiling guarantee

**No sample of the signal after Input, before Auto Gain and Output, is above the Ceiling**, in any
mode, at any factor, with either filter. The curves themselves never pass the Ceiling; the
oversampling filters, coming back down, ring past it (up to about +2.3 dB on sines with Linear
phase, about twice that with Minimum phase). A **safety clip**, a hard clip at the Ceiling at the
session's rate, takes that off.

- **Measured:** zero samples over the Ceiling across every mode, factor and filter at 44.1, 48 and
  96 kHz, on sine sweeps 6, 12 and 24 dB over the Ceiling, square waves, impulse trains, full-scale
  noise, four music excerpts, and with the Ceiling and Input automated over their whole ranges.
- **Sample peaks, not true peaks.** Between the samples the waveform a converter rebuilds can rise
  above the Ceiling. If your delivery needs a true-peak limit, put a true-peak limiter after
  Galena.
- **After Galena's own gain:** Auto Gain and Output come after the guarantee. With Auto Gain on and
  Output at 0 dB the sample peaks stay at or under −Input dBFS (0 dBFS at Input 0 dB).
- **Delta and Bypass** are not clipped: Delta is what was removed, Bypass the input.
- **What it costs:** where the safety clip cuts, it is a hard clip at the session's rate, and it
  aliases. Hard-clipping a high tone 12 dB over the Ceiling, the worst aliasing after the safety clip
  measures −20.7 dB under the tone with Linear phase and −17.4 dB with Minimum phase at 44.1 and
  48 kHz, from 2× up (before it, −70 dB or lower from 4× up). At 96 kHz, −30 and −25 dB. On a 1 kHz
  tone it measures −56 dB. The safety clip is why a higher factor does not lower this figure.
- **Extreme input:** samples beyond +60 dBFS are taken as +60 dBFS, and invalid samples (NaN) as
  silence; Bypass passes the input as it is.

## Presets

No factory presets: the list holds **Default** (every default), plus your own (**Save as…** in the
preset menu; user presets are files in `~/.config/Myzel Audio/Galena/Presets` on Linux). A preset
stores Input, Ceiling, Mode, Auto Gain, Output, Live, Render and Filter; Delta and Bypass stay as they
are.
Since a preset carries the Filter, loading one can change the latency.

**A/B** keeps two settings to compare; right-click it to copy the slot you hear to the other one.
**Undo** and **redo** cover every sound setting and the oversampling choices. The session stores all
of it, plus Delta and Bypass, the preset's name, A/B and the scope's window.

## Settings, themes and window size

**⚙ › Theme:** Dark (the default), Light, or System, which follows your desktop's dark mode where
the desktop publishes it (on a Linux desktop that does not, System shows Light). Every open Galena
window follows a theme change.

**Resizing:** drag the window's corner to any size from 760 × 420 to 3840 × 2400, in any proportion.
**⚙ › Window size** offers S (800 × 488), M (920 × 560, the default), L (1150 × 700) and XL
(1380 × 840). The text stays the same size; the scope takes the room. Lower than 480 px, the header,
the knobs and the control bar get more compact.

![The smallest window](screenshots/02-minimum-dark.png)

Theme and window size are yours, not the session's: they apply to every Galena window and are
stored in `~/.config/Myzel Audio/Galena/Galena.settings` (Linux).

**Accessibility:** every control is reachable by Tab, carries its name and help sentence for screen
readers, and Learn, Auto Gain and Delta report whether they are on. The scope is a picture to
assistive technology; its lines are the Ceiling knob, which offers the same parameter. Galena has not been
tried with a screen reader yet.

## Tips

- **Where:** on a drum bus, a mix bus or the master, before a limiter. For a delivery with a
  true-peak limit, a true-peak limiter goes after Galena.
- **A quiet bus:** press Learn and play the loudest part first, so the Ceiling is measured from the
  bus's own peak.
- **The same peak is built in:** with Input learned and Auto Gain on, the output peaks where the
  bypassed input does, so Bypass already compares at the same peak. What is left is loudness, the
  clipped signal being denser: to match that too, turn Output down by about the Ceiling's depth, a
  little less in Soft, Smooth and Warm. On the four test excerpts, their peaks at 0 dBFS as Learn
  sets them, a Ceiling of −6 dB made them 4.5–5.9 dB louder (RMS), −12 dB 7.5–11.1 dB. Then compare
  with Bypass, or listen to Delta.
- **Oversampling:** Live 4× already keeps the curve's own aliasing 70 dB or more under a high tone
  driven 12 dB over the Ceiling; past that, the aliasing comes from the safety clip where it cuts,
  and no factor lowers it.
  Higher factors still clip the top octave more exactly (Hard holds a 20 kHz tone within 0.4 dB of
  the Ceiling from 8×), and the default Render 16× costs only render time. Off only when the CPU
  matters.
- **Tracking and live monitoring:** Minimum phase, 7 samples of latency.
- **Hard for an untouched signal under the Ceiling:** Soft and Smooth already round the signal from
  6 and 12 dB under it.

## Technical details

**Signal flow**, per channel (left and right each on their own, no link):

```
in ─┬─────────────────────────────────────────────── delay (latency) ────────────────────────────────────────────────┐
    │                                                                                                                │
    └─ Input ─ ↑OS ─ curve (Mode, Ceiling) ─ ↓OS ─ DC blocker (Warm) ─ safety clip ─ Auto Gain ─ Output ─ Delta? ─ Bypass ─ out
```

Bypass crossfades between the delayed input and the processed signal. Inside, Galena does not
multiply the input by Input: clipping the signal times Input's gain g at the Ceiling c is g times
clipping the input at c / g, so the curve and the safety clip run at c / g and the gain after them is
1/c with Auto Gain on (−Ceiling − Input dB on the signal after Input), g with it off. At Input 0 dB
nothing changes, bit for bit.

- **The curves.** Each mode is unity below its knee start t, a quadratic knee from t to 2 − t, and
  exactly the Ceiling above: t = 1 (Hard), 0.5 (Soft), 0.25 (Smooth), relative to the Ceiling.
- **Antialiasing per factor:** Off is the bare curve; 2× first-order antiderivative antialiasing
  (ADAA) after an 8-tap pre-filter; 4× and up second-order ADAA after a 5-tap pre-filter. ADAA
  averages the curve over each sample's interval, so it stays within the Ceiling too. At 2× and 4× the
  pre-filter lifts high frequencies before the curve, so Hard clips them below the Ceiling, a
  20 kHz tone by up to 2.4 dB (2×) and 1.5 dB (4×) at 44.1 kHz; under 0.4 dB from 8×.
- **Oversampling filters:** polyphase half-band stages specified for Galena: Linear phase, Galena's
  own equiripple FIRs (−116 dB in the first stage's stop band, −136 dB in the others); Minimum phase,
  JUCE's IIR, each stage at −110 dB.
- **DC blocker:** first order at 5 Hz, Warm only (at 20 Hz: −0.26 dB, 14°). It fades in and out with
  Warm over 20 ms.
- **Idle:** with nothing over the knee, the Ceiling and Output at 0 dB, and Auto Gain on or Input at
  0 dB, at Off, Hard, Soft and Smooth give back the input delayed by the latency, bit for bit; oversampled, the level within
  ±0.01 dB to 20 kHz (and Linear phase a pure delay).

**Measured** (Galena's own measurement tool, through the plugin as a host drives it; 44.1, 48 and
96 kHz, both filters, every factor and mode):

| What | Measured |
|---|---|
| Samples over the Ceiling | 0 |
| Aliasing before the safety clip, Hard, the worst of 1–15 kHz tones 12 dB over the Ceiling, 48 kHz | Off −9.0, 2× −35.5, 4× −80.3, 8× −101.6, 16× −117.4, 32× −117.5 dB (44.1 kHz: −9.0, −29.3, −70.5, −98.6, −117.1, −117.7); the other modes lower |
| Aliasing after the safety clip (same test) | Linear −20.7 … −21.5 dB, Minimum −17.4 … −18.4 dB (44.1, 48 kHz); 96 kHz −30.2 … −32.4 and −25.1 … −26.9 dB |
| Frequency response with nothing over the knee | Off bit-identical; oversampled ±0.0072 dB to 20 kHz at worst (2×), less from 4× |
| Auto Gain | exactly −Ceiling − Input dB, within 0.000003 dB, over both ranges in 0.1 dB steps |
| Output + Delta against the signal before the clip | within −130.7 dB; Delta exactly 0 with nothing over the knee |
| Clicks | Mode, factor, Live/Render, Filter, Auto Gain, Delta and Bypass switches at least 97.9 dB under the programme; Ceiling sweeps 89.4 dB; Input sweeps 89.5 dB; a Ceiling stepped on a quiet programme 72.6 dB (gate: 60 dB) |
| Latency | as the table, for every factor; Linear phase exact, Minimum phase 6.94 … 7.09 samples at 100 Hz |
| Block size | the output bit-identical whatever the host's block size |

How each figure was taken: `plugins/galena/src/dsp/clip/NOTES.md` in the repository.

## Limits and known issues

- **Sample peak only:** no true-peak guarantee (*The Ceiling guarantee*).
- **Delta is loud at a low Ceiling** and not clipped: with peaks reaching 0 dBFS after Input, it
  passes the input's own peak below a Ceiling of about −6 dB (*Delta*). The session saves it.
- **Auto Gain does not measure:** on a bus whose peaks stay under the Ceiling after Input, it adds
  its gain without clipping (*Auto Gain*). Learn sets Input from the bus's peak.
- **The safety clip aliases** where the oversampling filters overshoot, most on hard-clipped high
  tones and with Minimum phase (*The Ceiling guarantee*).
- **Warm on heavy bass** leans on the safety clip, which hard-clips some of that bass (*The four
  modes*).
- **At the defaults, Soft touches the signal from −6 dBFS** (6 dB under a 0 dB Ceiling). Choose Hard
  for a clipper that leaves everything under the Ceiling alone.
- **Hosts:** pluginval passes at its strictest level on the VST3 and the LV2, clap-validator on the
  CLAP. Galena has been tried in Reaper on Linux (VST3, CLAP). The Windows and macOS builds come from
  CI, unsigned, and are untested by hand.
- **A Filter change** reaches some hosts only at the next transport stop.
- **Offline renders** start at the Live factor for about 25 ms in a host that does not restart the
  plugin for the render (*Oversampling*).
- **System theme** on a Linux desktop that does not publish its dark mode shows Light.

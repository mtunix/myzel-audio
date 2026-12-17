# Mulberry Delay manual

Mulberry is an echo with eight machines inside. A machine is the kind of delay device being
modelled: an ideal digital memory, an early rack unit, a bucket-brigade chip, a 1-bit delta codec,
an oil-can drum, a magnetic drum, a tape loop and a studio tape deck. Each one is built from how it works, so each
one repeats, darkens, wobbles, changes time and runs away in its own way. Nothing clicks while
you move a control, and when you change machine or preset the old echoes ring out.

![Mulberry](screenshots/01-default.png)

To install it, use the Myzel Audio installer for your system: [Installing](../../../README.md#installing). Your host lists it as **Mulberry Delay**.

## Quick start

1. Insert Mulberry on a track (mono or stereo in; the output is stereo, or mono on a mono
   track).
2. Pick a **machine** with the eight keys in the middle: the electronic ones on top, the
   mechanical ones (spinning and running media) below.
3. Set **Time**. With **SYNC** lit (the default) the big knob picks a note value at the host's
   tempo; turn SYNC off for milliseconds, or tap **TAP** twice or more in time.
4. Set **Feedback** for how many repeats you hear, and **Mix** for how loud they are. Up to
   50 % only the echoes get louder and your dry sound stays at full level.
5. Press **HOLD** to freeze the loop you hear and play over it, and **CLEAR** (under Feedback) to
   empty the echoes at once.

On a send/return bus, press **WET**: Mulberry then outputs only the echoes, whatever Mix says.
On a return track, or everywhere if you choose so in ⚙, a new Mulberry can start that way by
itself: see **Start Wet** under [Header](#header).

## The machines

The machines come in two kinds, and the keys show them in two rows:

- **Electronic** (Clean, Rack, Bucket, Delta; the top row): a circuit holds the sound and nothing
  moves. A Time change moves a clock or a read position, and Wobble is a regular modulation.
- **Mechanical** (Oil Can, Drum, Loop, Reel; the bottom row): a moving medium holds the sound.
  A Time change bends the pitch with inertia (the medium changes speed, or on the Reel the head
  slides), and Wobble comes from the mechanics.

| Machine | Type | What it is | Param A | Param B | Changing Time |
|---|---|---|---|---|---|
| **Clean** | Electronic | Ideal memory: every repeat exact | **Glide**: Time changes crossfade (left) … glide like tape (right) | **Reverse**: Off … full. Each echo plays backwards; part way, the echo and its reverse play together | crossfades or glides, by Glide |
| **Rack** | Electronic | An early rack digital delay: a gain-ranging converter at the unit's own clock | **Bits**: 8 … 16 bits of grain | **Rate**: the unit's clock, set as its bandwidth: how much top end the echoes keep (6 … 20 kHz) | no pitch glide: the old and new echo crossfade |
| **Bucket** | Electronic | A bucket-brigade chip with its filters and compander | **Chip**: 1024, 2048, 4096 or 8192 stages. Long times on a short chip clock low: darker, grittier | **Compander**: the chip's noise reduction, off … full. Full breathes and pumps a little, as the real ones do | the clock moves: a pitch glide |
| **Delta** | Electronic | A 1-bit delta codec around a memory of bits, like the early "ADM" rack delays | **Memory**: 64k, 128k, 256k or 512k bits. Less memory clocks slower for the same Time: grainier, and loud highs break up sooner | **Adapt**: syllabic … instant. Syllabic follows the level, so the grain breathes with the playing; instant follows every bit, so attacks crackle | the clock moves: a pitch glide |
| **Oil Can** | Mechanical | An electrostatic drum spinning in oil | **Brushes**: one pickup (1) … a smeared cluster of five (5) | **Oil**: new … old: softer, leakier, more belt slip | the belt slips the drum to speed |
| **Drum** | Mechanical | A magnetic drum with four playback heads, at a quarter, half, three quarters and all of Time | **Heads**: which heads play, from one (1, 2, 3, 4) to all four (ALL), 15 combinations | **Swell**: off … full. Off: the playing heads feed the echoes back. Full: all four do, so the repeats pile up into a dense, swelling sustain | the heavy drum slowly changes speed: every echo bends |
| **Loop** | Mechanical | A tape loop with three playback heads | **Heads**: which heads play (1, 2, 3, 1·2, 2·3, 1·3, 1·2·3) at Time, 2× and 3× Time | **Wear**: new … worn tape: dropouts, ghosts of old passes, more wow | the motor changes speed: every echo bends |
| **Reel** | Mechanical | A studio tape deck with a movable head | **Speed**: 7.5, 15 or 30 ips (darker and fatter … brighter and cleaner) | **Bias**: under (brighter, distorts early) … nominal … over (duller, cleaner) | the head slides: the tone stays put while the pitch bends |

Choosing a machine with its key (or in the studio's list) also sets **A** and **B** to that
machine's starting point, so a setting that was mild on one machine never lands as the extreme
of the next: Clean Glide halfway and no reverse, Rack 16 bits at 11 kHz, Bucket 8192 stages without
the compander, Delta 256k bits with Adapt halfway, Oil Can one pickup and Oil halfway, Drum head 4
alone without swell, Loop head 1 on new tape, Reel 15 ips at nominal bias. One undo brings back the old machine with its A and B.
Automation, a preset or A/B switch the machine alone: A and B stay where they are (a preset's or
slot's own).

**Clean's Reverse** plays each echo backwards over its own length: what you play during one
stretch of Time comes back mirrored over the next, swelling up to each attack. A note played at
the start of a stretch lands its attack at the end of the next. The feedback stays forward, so
every later repeat is the forward echo played backwards and Feedback works as usual. With SYNC
on and the song playing, the stretches sit on the beat: a note played on the beat comes back
reversed, its attack landing one Time after the forward echo's; a tempo change keeps them there,
and a loop over whole stretches plays on without a break. Without SYNC, or with the song
stopped, they run from when the machine started. A Time change takes effect at the next
stretch, so a reversed note never jumps. B's read-out shows Off at the very bottom and Reverse
at the very top, and those ends are exactly forward and exactly reversed.

**Delta** stores the sound as one bit per clock tick: each bit says only "up" or "down", and the
step it moves by adapts to the sound. Its faults depend on how fast the sound moves rather than
how loud it is: loud highs and sharp attacks can't be followed (slope overload) and come back
softened and gritty, and the grain rises and falls with your playing. Every repeat is coded again,
so the grain builds down the trail. The clock is the memory divided by Time, so long times on a
small memory get grainy fast (64k at 4 s breaks up completely), and a Time change bends the
pitch. Short times reach the clock's top (below 33 ms on 64k, 66 ms on 128k, 131 ms on 256k and
262 ms on 512k): there a Time change moves where the echo is read, with a 10 ms crossfade
instead of a bend. A Memory change neither glides nor jumps: the echo stays at Time. Above 100 % the
runaway settles into a soft, triangle-like drone. **Adapt**'s read-out shows Syllabic at the very
bottom and Instant at the very top, and those ends are exactly the two codecs. At Noise 0 silence
stays silent; Noise brings up the codec's idle hiss.

With SYNC, the Drum's heads fall on the note's subdivisions: at Time 1/2 they play eighth notes,
so Heads picks a rhythm (1+3+4 gallops). Its tone darkens as Time gets longer: the drum turns
slower under heads that never touch it.

Each machine's own instability (wow, flutter, drift, clock wobble) is set by **Wobble**, its own
floor (hiss, clock noise) by **Noise** in the Advanced deck. Both default to the machine's spec
(Wobble) and silence (Noise 0).

## Controls

Hover over a control for a short description of what it does. Those of A, B, Ⓜ and Time follow
the machine and the mode.

**This manual in the plugin.** Hover over a control for its tooltip; its last line names the control's section
of this manual. Press **F1** while the pointer is over the control, or while it has keyboard focus, and the tooltip
grows into that section, beside the control: **Esc**, its **×** or a click anywhere else closes it (a click on
another control still works that control), and **F1** again or **Full manual ↗** opens this manual in your
browser, at the version you have installed. Rest the pointer on another control and the card moves to it (or closes, where this manual has nothing on it, and that control's own tooltip shows); passing over controls on the way to the card does not move it. Right-click a control for the same: **<Name> in the manual**, on a
knob after **Type a value...**. On macOS, and in any host that keeps F1 for itself, use the right-click entry.

Keys that switch something on and off (SYNC, HOLD, DUCK, WET, and Trails in the Advanced deck)
have a round lamp that lights while on. The machine keys, which pick one of eight, and
TAP and CLEAR, which do something when pressed, have a bar lamp instead.

### Time (centre)

**Time** is 1 ms to 4 s, or with **SYNC** a note value from 1/64 triplet to a dotted whole note.
In Dual mode it is the left echo's time (Ⓜ sets the right one), in Pattern mode the pattern's
length.
The read-out shows the note and its length ("1/8D  375 ms"). A note longer than 4 s at a slow
tempo plays an octave shorter (twice as fast) and says "folded".

Turning **SYNC** off with its key keeps the echo where it is: Time becomes the length the
read-out showed at the current tempo (the folded length for a note over 4 s), and in Dual the
right time does the same with its own note. Feel keeps its push or drag in milliseconds (at
most 30 ms). One undo brings back Sync, the old time and Feel. Sync switched by automation, a
preset or A/B leaves Time and Feel as they were stored.

**TAP**: tap twice or more; Time becomes the average of your last four taps, in milliseconds,
and SYNC turns off. A pause of more than 2 s starts over.

**HOLD**: the loop you hear plays on, without losing anything, while new input passes dry. Release
it and the held loop fades out by the Feedback amount per repeat while the machine takes over
again. With Clean's Reverse up, the held loop is the reversed sound you hear. **Hold Mode** in
the Advanced deck makes the key momentary (held while you press it).

### The loop (left, top row)

| Control | What it does |
|---|---|
| **Feedback** (0 – 120 %) | How many repeats you hear. Up to 100 % every trail fades out. Above 100 %, on the hatched **RUN** zone, the echoes keep growing until the machine distorts and holds them there: tape squashes, the bucket chip grits up, the rack converter clips. Pull it back below 100 % and they die away |
| **Drive** (0 – 10) | Saturates the echoes before the machine records them, in a circuit that suits the machine: a console on Clean, Rack, Delta and Reel, a transistor stage on Bucket and Loop, a valve on Oil Can and Drum. Choose another circuit with **Circuit** in the Advanced deck. 0 (the default) leaves them clean, 10 drives them hard. The level is made up so the echoes keep about the same loudness on most material; quiet echoes come up as Drive goes up, and hits come back a little louder at high Drive than steady sounds. Drive works before the loop, so the repeats themselves don't get dirtier with it, and a runaway sounds the same at any Drive |
| **Wobble** | The machine's instability. 0 is perfect, the middle (it sticks there) is the machine's spec, the top is worn out |
| **Diffuse** | A smear inside the loop: each repeat blurs more than the last, until the trail is a wash. It never moves the echo time |

**CLEAR** (the key under Feedback): every echo stops at once. The repeats fade out within 20 ms
(no click) and the delay is emptied: the echoes you hear, an old machine still ringing out after
a change, and the held loop. Your dry sound is untouched, and what you play from then on echoes
as usual, so holding the key down does not mute anything: each press clears once. Use it to stop
a runaway above 100 % without pulling Feedback back. Hold stays as it is: while Hold is on, it
holds the silence after the clear; release it and press it again to catch new echoes.

Drive was in dB (−12 … +24) in earlier betas. Sessions saved then open at the matching setting;
your own presets saved then keep their old number (a +6 dB preset opens at Drive 6), and Drive
automation lanes play back on the new scale.

### The colour (left, bottom row)

| Control | What it does |
|---|---|
| **Low Cut** (Off, 20 Hz … 1 kHz) | Inside the loop: every repeat gets thinner. Far left is off |
| **High Cut** (1 kHz … 20 kHz, Off) | Inside the loop: every repeat gets darker. Far right is off |
| **A**, **B** | The machine's two character controls (table above). Their names and tooltips change with the machine. Choosing a machine in the editor sets them to its starting point; automation and presets don't. Double-click or Delete brings them back to the starting point of the machine in use |

### Mode and output (right)

**Mode** chooses how the echoes are laid out. The knob next to it (Ⓜ) changes with the mode, and
so does its tooltip:

| Mode | What it does | Ⓜ |
|---|---|---|
| **Single** | Each side echoes itself | **Width**: 0 is a mono echo |
| **Dual** | Two separate echoes: Time sets the left one and Ⓜ the right one. Cross-feed (Advanced) feeds each side's repeats into the other | **Right time**: the right echo's time (or note with SYNC) |
| **Ping-Pong** | The input bounces left, right, left at Time | **Width**: how far it bounces |
| **Pattern** | Up to 16 steps spread evenly over Time, each with its own level and place in the stereo field | **Steps** (1 – 16) |

In Pattern mode, drag the steps' bars in the echo map up or down to set their levels;
double-click one to reset it to full. **Step Pan** and **Groove** (Advanced) place and swing
them. With the Loop or Drum machine in Pattern mode, the pattern replaces the heads (the Drum's
Swell still works).

**Mix**: pedal law. Up to 50 % the dry stays at full level while the echoes come up; past 50 %
the dry fades out. **Output**: −24 … +24 dB after the mix. **DUCK**: the echoes dip while you
play (−3 dB by default) and bloom back when you stop. The slim green strip right of the key shows
how far Duck is turning the echoes down right now: it fills from the top (the whole strip is
24 dB, the scale of the studio view's DUCK meter) and stays empty while nothing is ducked; while
Duck is off it is dimmed. **WET**: no dry signal at all.

### Echo map

The window top right draws the echoes of a single click from your settings: the left output on
top, the right below, each repeat at its time and level, over a beat grid when synced. The
header names the machine, the time and the feedback ("RUN" above 100 %). Behind it, the live
echo level scrolls by. It shows **HOLD** while Hold is on and **BYPASSED** when bypassed.

With Clean's **Reverse** up, each repeat's reversed part is drawn as a ramp: it swells from
where the echo starts to its loudest one stretch later, where the reversed attack lands. Part
way, the echo's line gets shorter as the ramps grow; at full Reverse only the ramps remain.

### Header

Presets (‹ › step through them; the field shows the category, and a green dot after the name
when you have changed the sound), **SAVE**, **Bypass** (lights amber), **A/B** compare (A→B
copies the current setting to the other slot), undo and redo, the view switch (**PANEL** |
**STUDIO**) and ⚙ for the mix lock, Start Wet and the window size (75–200 %).

Loading a preset or switching A/B behaves like changing machine: the old echoes ring out.

**Lock Mix and Wet** (⚙ menu): loading a preset or switching A/B then leaves Mix and Wet where
they are. The small padlock next to MIX shows it, dim while off and lit while on; click it to lock
or unlock, as the ⚙ entry does.

**Start Wet** (⚙ menu): how a new Mulberry starts.

- **On return tracks** (the default): Mulberry starts with **Wet** and the mix lock on when you
  insert it on a return (FX) track, if your host tells plugins that a track is one. Only the CLAP
  version can learn this, and only from a host that reports it; anywhere else it starts as usual.
- **Always**: every new Mulberry starts with Wet and the mix lock on, in any host and format,
  unless your host loads a saved state into it (below). For when you use it only on sends.
- **Never**: Mulberry never starts Wet by itself.

The choice is yours, not the session's: it applies to every Mulberry you insert from then on, and
changes none that is already open. Opening a saved session, duplicating an instance or loading
your host's default preset for Mulberry keeps Wet and the lock as they were saved. Starting Wet adds
no undo step, and the preset does not count as changed.

### Advanced deck

Click **ADVANCED** on the bottom edge to open a lower deck; the window grows and nothing is
covered.

| Control | What it does |
|---|---|
| **Groove** (50 – 75 %) | Swing. 50 % is straight; above it the odd echoes (Single, Ping-Pong) or the even steps (Pattern) land late. On Loop and Drum only with one head at Time (and the Drum's Swell off): otherwise the heads are the rhythm |
| **Feel** (−30 … +30 ms) | Pushes every echo early or drags it late. When synced, its range is a 1/64 note. Sticks at the beat |
| **Width** | The stereo spread of the echoes (also on Ⓜ in Single and Ping-Pong) |
| **X-Feed** (Dual) | How much of each side's feedback goes into the other |
| **Step Pan** (Pattern) | Where the steps sit: centre, alternate, sweep or scatter, times Width |
| **Rate** (0.25× – 4×) | The machine's own wobble rates. Sticks at 1× |
| **Shape** | Periodic (capstan, drum, LFO) … random (drift, scrape). 50 % is the machine's own mix |
| **Noise** | The machine's constant floor. 50 % is its spec; 0 (the default) is silent |
| **Circuit** (By machine, Desk, Class A, Valve) | What Drive saturates. By machine (the default) picks the circuit that suits the machine and follows it when you change machine; Desk, a console; Class A, a transistor stage; Valve, a valve stage. A chosen circuit stays when you change machine. The read-out under it names the circuit in use, dimmed while By machine picks it. It does nothing at Drive 0, and dims there. Sessions and presets from before it open on By machine |
| **Trails** | On (default): Bypass, machine and preset changes let the old echoes ring out. Off: they stop within 30 ms |
| **Duck Amount / Threshold / Release** | How deep the duck goes (3 dB by default), from which level it starts, how fast the echoes bloom back |
| **BPM** | The tempo used when the host gives none (e.g. Standalone) |
| **Hold Mode** | Latch or momentary |

## Studio view

![Studio view](screenshots/22-studio-dual.png)

Click **STUDIO** in the header for a flat, software-style view with every control on one
screen, its exact value printed. Same parameters, presets, A/B slots and undo history; switch at
any time.

- **Machine** and **Mode** lists on the left (click, or arrow keys). Under the modes: **Trails**
  and Hold's mode (**Latch** / **Press**).
- **Time** and **Right** as large values over the echo graph, with **SYNC**, **TAP** and
  **HOLD**. In Dual, Time sets the left echo and Right the right one. A synced time shows the
  note, with its length under it. In Pattern mode, drag the steps in the graph.
- **Loop**, **Machine**, **Stereo**, **Time** and **Duck** cards with the remaining controls;
  **CLEAR** sits in the Loop card's title, over Feedback.
  The Machine card names the machine; A and B show what they do on it. **Pan** on the Stereo
  card is Step Pan; **Circuit** on the Time card is Drive's circuit, as in the Advanced deck.
- **Output**: input, wet and output meters and the ducker's gain reduction, then Mix, Output
  and Wet only.

| Gesture | Does |
|---|---|
| Drag | Up or right raises the value; Shift for fine control |
| Click the value, or Return | Type a value: `375 ms`, `0.25 s`, `1/8D`, `reverse`, `12 bits`, `4096`, `128k`, `syllabic`, `1+3`, `15 ips`, `-6 dB`, `valve`, `by machine` |
| Double-click, or Delete | Back to the default; A and B back to the machine's starting point |
| Wheel, arrow keys | Small steps (one position on stepped controls) |

## Presets

52 factory presets in eight categories: Utility, Slapback, Tape Echoes, Analog, Digital &
Lo-Fi, Rhythmic, Dub & Runaway, Ambient & Diffuse. Every machine and every mode is in several
of them. The Dub & Runaway presets above 100 % Feedback are silent until you play into them;
then they take off. Your own presets are saved as files in your user preset folder.

## Trails and bypass

With **Trails** on, Mulberry's own **Bypass** stops new sound entering the echo but lets the
repeats ring out, so switching the effect off mid-song sounds natural. A machine or preset
change does the same: the old machine rings out (never running away, even if it was above
100 %) while the new one starts. If your host's bypass stops calling the plugin entirely, the
sound is cut; map your footswitch to the **Bypass** parameter instead.

## Footswitches and automation

Presets are also host programs: the factory presets in menu order (program 0 is Init), then
your own presets alphabetically ("User: …"). Send a MIDI program change to switch. Every
control, including **Hold**, **Clear**, **Bypass**, the machine and the mode, is an automatable
parameter (Tap is not: it is a button in the editor). Mulberry has no MIDI input of its own.

To stop the echoes from a footswitch, map it to **Clear** in your host: each press empties the
echoes, however short it is, and holding it changes nothing more. Like Hold and Bypass, Clear is
not saved in presets, A/B slots or the undo history, and a session never opens with it on.

## CPU

Mulberry runs at your project's sample rate with zero latency. One instance at 48 kHz, stereo,
Single mode, uses about 1 % (Rack) to 4 % (Loop, Drum) of one core; Delta, whose clock runs
faster at shorter times, about 2.2 % at 1/8D and up to 3.8 % at times short enough for its clock
to reach the top (above). Pattern mode with 16 steps adds up to about 1.5 % (2 % on Clean with
Reverse part way, 1.6 % on Delta); Drive above 0 adds about 1 %. The Drive circuit and the saturating stages of
Clean, Oil Can, Drum, Loop and Reel run oversampled (8×), so they add no audible aliasing; Bucket,
Rack and Delta alias as the real devices did, at their own clocks. While an old machine rings out after a change, both run; when
everything has died away Mulberry goes idle.

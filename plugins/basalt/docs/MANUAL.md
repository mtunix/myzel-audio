# Basalt Compressor manual

Basalt is a compressor for everything from one vocal to the master bus. You pick a **Model**, and each
one reacts to the music the way that family of compressors does. The controls stay the same, so you
can switch models and hear what changes. **Learn** listens to your track and sets Threshold for the
amount of compression you ask for. **Character** adds saturation, if you want it: the models themselves
stay clean.

While the compressor has nothing to do, the output is the input, delayed by the plugin's latency, bit for
bit (with Character and Auto Gain off, Gain and Output at 0 dB, Mix at 100 % and Listen on Output; in
Live with Mix under 100 % too).

![Basalt](screenshots/01-default-dark.png)

*The screenshots in this manual show the test signal of Basalt's snapshot tool, a synthetic groove,
not a recording.*

To install it, use the Myzel Audio installer for your system: [Installing](https://github.com/mtunix/myzel-audio#installing). Your host lists it as **Basalt Compressor**.

## Quick start

1. Insert Basalt on a track. The defaults suit most material: Clean, 4:1, 10 ms Attack, 150 ms Release
   with Auto.
2. Play a typical part, not the quietest one, and press **Learn**. After 8 seconds Basalt sets
   Threshold so that the louder half of what it heard is turned down by **Target** (3 dB) on average.
3. Want more compression? Drag the dashed threshold line down in the display, or raise Target and learn
   again.
4. Turn on **Auto Gain**, so a change of Threshold or Ratio does not simply sound quieter, and
   compare with **Bypass** in the header. It keeps the latency, so the comparison is in time.
5. Try the other models with the same settings. Threshold may want another Learn, since each model
   hears level in its own way.

Or start from a preset for your source, and press Learn (*Presets*).

## The window

### Header

The preset menu with its arrows, **A/B** (two complete settings to compare; right-click to copy one to
the other), undo and redo, the latency (click it to choose *Latency*), **Bypass** and **⚙** (theme,
window size, latency, help).

### Display

Everything in the display shares **one level scale**, 0 to −60 dBFS from top to bottom: the Levels
panel, the Timeline, the Curve and the meters. The dashed threshold line runs through the first three at
one height, so you can see which part of the music it touches, and where that lands on the curve.

### Timeline

The input scrolls from right to left: its peaks as a soft shape, its RMS level as the solid core inside. The **output's
peaks** are the line over it. The **reduction** hangs from the top, in the same decibels as
everything else; with Upward, the lift stands on the bottom in burnt orange. When the detector hears
something other than the input (a key filter, or the side chain), its level shows as a thin blue line.

- **Drag the dashed line** to set Threshold. Hold Shift for fine steps, double-click to reset.
- **Zoom** in the toolbar sets how many seconds you see, from 2 to 10.
- **Freeze** (the pause button) holds the picture for as long as it is on. The sound and the meters go on.

### Curve

Input level across, output level up, for the model and the settings you have now. The dot is the level
now, with a short trail. Drag its handles:

- **The filled point** on the threshold: Threshold.
- **The ring at the end** of the curve (with Upward, half way down it): Ratio. As far as the curve goes is ∞.
  In FET, where a higher Ratio also starts later, the ring does not follow the pointer: dragging down raises
  Ratio as a knob would.
- **The small rings:** Knee. They stand around the point where the curve bends: at Threshold, a little under it
  in VCA, over it in FET at high Ratios (*The models*).
- **The ring at the bottom** (Upward only): Floor. Below −60 dBFS it waits at the left edge.

Hold Shift for fine steps, double-click a handle to reset it. The curve is drawn before any make-up. The **Key EQ** tab shows the detector's filters in the curve's
place (*Key EQ and side chain*).

### Levels

How often each level occurred in the last 30 seconds, on the display's scale: the levels the detector hears,
after the Key EQ. The part the compressor acts on (by more than 0.1 dB, the knee included) is amber, or burnt orange
for the part Upward lifts. You can drag the threshold line here too. A threshold just under the bulge at the top touches the loud parts only; one through
the middle works all the time. After Learn, the panel holds the levels it heard, with a line showing
how much each level is turned down (or lifted), 24 dB across the panel; click the panel, or change a control, to
return to live levels. The caption says how Learn went: *learning*, *no audio yet*, *learned*, *too quiet* or
*out of reach*.
The button at the left of the toolbar hides and shows the panel.

### Meters

**In**, **GR** (the reduction, or Upward's lift) and **Out**, on the display's scale. In In and Out the
solid bar is the RMS level, the soft one reaching past it the peak, and the mark the highest peak since you
clicked, which the figure below gives. Click a meter to reset it.

### Control bar

The controls, in two rows. Above: **Model** with VCA's **Peak** and **RMS**, and at the right **Character**, **Drive**,
**Pre** and **Post**, and **Link** to Threshold. Below, in the order the signal meets them: **Learn** and **Target**,
then Threshold to Mix. The **Auto** beside Release is Auto Release, the one beside Gain is Auto Gain, with the dB it
adds under it. At the right are **Listen** and **More**, which opens a third row with Look-ahead, Stereo, Stereo
link, Key and Output.

### Status line

On the left, the control under the pointer and one sentence on what it does, or what Learn just did. On
the right, the state in short: `Clean · Linked · look-ahead 0 ms`.

### Settings, themes and window size

**⚙ › Theme:** Dark (the default), Light, or System, which follows your desktop where it publishes its
dark mode (on a Linux desktop that does not, System shows Light). Drag the window's corner to any size
from 960 × 520, or choose one in **⚙ › Window size**. Theme and window size apply to every Basalt
window; the session stores the zoom, the Levels panel, the Key EQ tab and the Advanced row.

## Controls

| Control | Range | Default | What it does |
|---|---|---|---|
| **Model** | Clean, VCA, FET, Opto, Vari-mu, Upward | Clean | How the compressor behaves (*The models*) |
| **Peak**, **RMS** | Peak, RMS | Peak | What the VCA model listens to: transients, or loudness |
| **Threshold** | −60 … 0 dBFS | −18.0 dBFS | The level compression starts at. With Upward, the level below which quiet parts are lifted |
| **Ratio** | 1:1 … 20:1, then ∞ | 4:1 | How firmly the level is held past Threshold: at 4:1, 4 dB more in is 1 dB more out. With Upward, how strongly quiet parts are lifted: at 4:1, 4 dB less in is 1 dB less out |
| **Knee** | 0 … 24 dB | 6 dB | How gradually compression sets in around Threshold. Wide is unobtrusive, 0 dB is abrupt |
| **Attack** | 0.02 … 300 ms | 10 ms | How fast the gain comes down. Longer lets the start of a hit through, shorter holds it back |
| **Release** | 5 ms … 5 s | 150 ms | How fast the gain recovers. Short is dense and lively, long is smooth |
| **Auto Release** | on, off | on | Lets the release follow the music, with Release as its base. FET and the VCA's RMS detector have none |
| **Range** | 0 … 40 dB | 40 dB | The most the level may be changed. At 6 dB, no part is turned down by more than 6 dB, however loud |
| **Floor** | −90 … −30 dBFS | −70 dBFS | Upward only: anything quieter than this is not lifted, so noise and room tone stay down |
| **Gain** | −24 … +24 dB | 0 dB | Make-up after the compression, before Mix |
| **Auto Gain** | on, off | off | Adds a make-up worked out from the curve (*Auto Gain*) |
| **Mix** | 0 … 100 % | 100 % | Blends in the untouched signal, kept in time: parallel compression. The padlock beside it keeps it through preset changes |
| **Character** | Off, Warm, Iron, Edge | Off | Saturation around the compressor (*Character*) |
| **Drive** | 0 … 24 dB | 6 dB | How hard Character is driven |
| **Pre**, **Post** | Pre, Post | Post | Whether Character sits before or after the compression |
| **Link to Threshold** | on, off | off | Raising Threshold raises Drive with it (*Character*) |
| **Learn** | button | | Listens for 8 seconds, then sets Threshold; press again to stop (*Learn*) |
| **Target** | 1 … 12 dB | 3 dB | The average reduction Learn aims for |
| **Listen** | Output, Key, Delta | Output | What you hear (*Listen*) |
| **Look-ahead** (More) | 0 … 10 ms | 0 ms | Lets the detector hear this far ahead, so the gain is already coming down when a hit arrives. An Attack much longer than it still lets part of the hit through. Normal latency only |
| **Stereo** (More) | Linked, Unlinked, Mid, Side, Mid/Side | Linked | Which channels are detected and compressed together (*Stereo*) |
| **Stereo link** (More) | 0 … 100 % | 100 % | In Linked: how far the louder channel's reduction also acts on the other |
| **Key** (More) | Internal, External | Internal | What the detector listens to: the track, or the side chain |
| **Output** (More) | −24 … +24 dB | 0 dB | The level of everything, after Mix |
| **HPF** (Key EQ) | Off, 20 Hz … 2 kHz | Off | Keeps lows out of the detector |
| **LPF** (Key EQ) | 2 … 20 kHz, Off | Off | Keeps highs out of the detector |
| **Bell** (Key EQ) | 40 Hz … 16 kHz | 1 kHz | Where the detector's bell sits |
| **Bell gain** (Key EQ) | −18 … +18 dB | 0 dB | Up: the detector reacts to that range more. Down: it ignores it |
| **Bell Q** (Key EQ) | 0.3 … 6 | 1.0 | How narrow the bell is |
| **Bypass** | on, off | off | The input, kept in time, with a crossfade |
| **Latency** (⚙) | Normal, Live | Normal | *Latency* |

- A control that does nothing at the moment is dimmed: one the current model does not read, or Drive while Character is
  off. It keeps its value and can still be set.
- With **Link to Threshold** on, Drive keeps showing the value you set, not the one Threshold moves it to.
- Listen, Bypass and Latency are not stored in presets. Every other parameter is, and can be
  automated and undone.

### Mouse and keyboard

| Action | Knobs | Fields (Target, Drive, Key EQ, …) |
|---|---|---|
| Drag up or right | Adjust; Shift for fine | Adjust; Shift for fine |
| Mouse wheel, arrow keys | Step; Shift for fine | The same |
| Double-click | Reset to default | Type a value |
| Alt-, Ctrl- or Cmd-click, Return or a digit | Type a value | Type a value |
| Right-click | Type, reset, or open the manual | The same |
| Delete or Backspace | Reset to default | The same |
| Page Up / Down, Home / End | Ten steps, minimum, maximum | The same |

Typed values take their unit or not: `-18`, `4:1`, `inf`, `80 ms`, `1.2 s`, `2.5k`, `off`. A burst of
steps is one undo step. **Ctrl/Cmd + Z** undoes, **Ctrl/Cmd + Shift + Z** (or Ctrl + Y) redoes. Tab
moves through every control. **F1** opens the part of this manual that belongs to the control under the
pointer.

## The models

| Model | What it does | Good for |
|---|---|---|
| **Clean** | Transparent. The release adapts to the material: quick after a peak, slower in steady parts | Anything; the place to start |
| **VCA** | Firm and precise, with a two-stage Auto Release that recovers quickly after a hit and slowly after a long loud passage | Buses, drums, a mix that should hold together |
| **FET** | Very fast: hears its own output, and works best with an Attack well under 1 ms. The higher the Ratio, the higher the level it starts at | Vocals up front, snare, bass, parallel compression |
| **Opto** | Gentle and slow to let go: half of the reduction goes quickly, the rest takes longer the more it has been working | Vocals, bass, acoustic instruments |
| **Vari-mu** | The ratio rises with the level: soft at first, firm when pushed | Mix bus, piano, overheads, warm vocals |
| **Upward** | Turns quiet parts **up** and leaves loud ones alone, so attacks keep their shape | Detail, ambience, room sound, soft words |

All six are built from the published behaviour of their families: detector, curve, attack and release.
They are not copies of a unit, and none adds distortion of its own beyond what a fast compressor does to
a waveform. Switching crossfades over 30 ms and moves no control. The old model
keeps the settings it was heard with until the new one takes over.

More notes on the controls:

- **Attack** goes no faster than 2 ms in Opto and 0.1 ms in Vari-mu.
- **VCA starts below Threshold** at low ratios: 3 dB below at 2:1, 1.5 dB at 4:1, hardly at all from 10:1. FET starts
  4 dB above it at 8:1, up to 6 dB at 20:1.
- **Ratio ∞** limits in Clean, VCA and Opto. FET reacts late and hard there, as with all its ratio
  buttons pressed, which suits effects more than limiting. Vari-mu stops at 20:1.

### VCA: Peak or RMS

**Peak** reacts to the highest point of the waveform and catches transients. **RMS** follows the
loudness: bigger jumps are caught faster, and the level recovers at a steady rate, 10 dB in the time
Release shows, though not faster than its Attack allows (about 70 ms at 10 ms Attack and 4:1). RMS sounds smoother on vocals, guitars and bass; Peak is the usual choice on a bus.

### Upward

![Upward, with the lift standing on the bottom](screenshots/03-upward-dark.png)

Upward raises everything between **Floor** and **Threshold**, more the quieter it is, and at most by
**Range**. Keep Range small (3 to 6 dB) for detail and raise it for effect. Attack sets how fast the
lift goes when a loud part comes, Release how fast it returns. If noise comes up between phrases, raise
Floor until it stays down.

## Learn

Learn hears 8 seconds of your track, then finds the Threshold at which the current model, with your
Ratio, Knee, Attack, Release and Range, turns the **louder half** of what it heard down by **Target**
on average. With Upward, it aims for the average lift of the quieter half instead. It sets Threshold
once, as one undo step. Nothing moves afterwards.

- Press **Learn** again to stop it. Threshold stays where it is.
- It needs sound: while nothing plays it waits and says so.
- **Target 1–2 dB** is subtle, **3–4 dB** is normal on a track, **6 dB and more** is audible.
- On **drums**, choose a low Target (1 to 2 dB). Hits are short, so the average says little about them:
  1.5 dB on a kick is about 4 to 5 dB on the hits themselves.
- Digital silence never counts: on a track that plays for 2 of the 8 seconds, the figure is for those 2.
- Play a typical part. If the song gets louder later, it will be compressed more there.
- If there is too little signal, no Threshold reaches Target (Ratio near 1:1, or a Range no larger than Target), or
  every Threshold gives more (a signal far over 0 dBFS), Threshold stays and the status line says why.
- Changing **Stereo**, **Key** or the **Key EQ** while Learn listens starts the 8 seconds again, so it never
  finishes while key filters are being automated. If you are holding a control when
  it finishes, it waits until you let go and works with what you set.

![After Learn, light theme](screenshots/06-learned-light.png)

*Measured:* on 427 passages of 8 seconds (voices, guitars, bass, piano, drums, mixes) at the default
settings and a Target of 3 dB, the reduction after Learn was within 0.15 dB of Target, in every model.

## Auto Gain

Auto Gain adds a fixed make-up: what the current curve takes away from a signal at −18 dBFS. It never
follows the music, so it does not pump. It keeps the level steady enough to judge a change of Threshold or Ratio.

It cannot know how loud your track is, so it is a starting point. On the recordings used to check it
(Clean, Target 3 dB) the output came out at the input's loudness in the median, with most tracks
between 3 LU quieter and 6 LU louder. It depends on the source: snare, overheads and speech came out 4 to 8 LU
louder, bass and whole mixes about 3 LU quieter. With Upward, Auto Gain turns the output down by the lift at −18 dBFS. Use **Gain** for the rest; it adds to Auto Gain.

## Character

Saturation, separate from the compression, and the same with every model:

| Mode | What it does | Good for |
|---|---|---|
| **Warm** | Rounds the peaks and thickens; more even harmonics the louder it gets | Vocals, mix bus |
| **Iron** | Works on the lows first, adding weight and overtones a small speaker can play | Bass, kick, a thin mix |
| **Edge** | Bright, odd harmonics and some extra presence | Guitars, drums, anything that should cut through |

**Drive** sets how much. The level of steady quiet material stays the same, so you hear the colour, not a
volume change; loud material gets quieter as it saturates, by many dB near full scale at high Drive. **Warm** also holds
soft tails down for a moment after a loud part: by at most 1 dB at the default Drive, by up to about 6 dB for half a
second at 24 dB. **Post** saturates the
compressed signal, which is steady. **Pre** saturates the raw one, so loud notes get more. The detector
always hears the input before Character, so Drive never changes the compression.

**Link to Threshold** joins the two: raising Threshold by 2 dB raises Drive by 1 dB, so one knob moves
from compression towards saturation. The Drive you set applies at a Threshold of −18 dBFS.

Turning Character on does not change the latency, and Mix stays free of phase problems with it.

## Key EQ and side chain

![The Key EQ](screenshots/04-key-eq-dark.png)

The **key** is what the detector hears. Filtering it changes what the compressor reacts to, not what
you hear. The **Key EQ** tab shows the key's spectrum before the filters and the filters over it.
Drag the handles, or type into the fields. While you drag, you hear the key (unless Listen is on Delta). Hold Shift for fine steps.
Turn the wheel over the bell's handle for its Q. A double-click turns HPF or LPF off, and puts the bell back to 0 dB.
HPF and LPF fall by 12 dB per octave.

- **A mix or drum bus that pumps with the kick:** raise HPF to 80–150 Hz.
- **A vocal whose esses should be held back more:** a bell of +6 to +10 dB around 6 kHz.
- **Cymbals triggering a drum bus:** lower LPF.

**External** (More › Key) takes the key from the side chain, so another track triggers the compression,
for example a kick that ducks a bass. Route that track to Basalt's side-chain input in your host.
While the side-chain input is switched off in the host, Basalt listens to the track itself; while it is on with
nothing sent to it, nothing is compressed.

## Stereo

| Mode | What it does |
|---|---|
| **Linked** | Both channels get the same reduction, set by the louder one, so the image stays still. Lower **Stereo link** to let each side react more on its own |
| **Unlinked** | Each channel is compressed on its own |
| **Mid** | Only the middle is detected and compressed; the sides are left alone |
| **Side** | Only the sides are |
| **Mid/Side** | Both, each with its own reduction |

On a mono track all five compress the one channel in the same way.

## Listen

| Mode | What you hear |
|---|---|
| **Output** | The normal output |
| **Key** | What the detector hears, after the Key EQ. In Mid, Side and Mid/Side the middle plays on the left and the sides on the right |
| **Delta** | Only what the compressor takes out: useful for hearing whether Attack and Release fit |

The menu lights while it is not on Output. Listen is not stored in presets.

## Latency

- **Normal** (default) reports a constant delay, which your host makes up for: 11.7 ms at 44.1 kHz,
  11.6 ms at 48 kHz, 10.8 ms at 88.2 kHz, 10.7 ms at 96 kHz. It is the same for every setting, so nothing you turn
  makes the host adjust.
- **Live** adds no delay to report, for playing and singing through the plugin. Look-ahead does nothing there.
  With Character on, its filters delay the sound by about 0.1 ms.

Click the figure in the header, or use **⚙**, to change it. The sound fades briefly as it switches. The
session stores it.

## Presets

32 presets for common jobs. Nearly all carry a Threshold, a Target and a make-up that fit a track at about
−18 LUFS, set by measurement on recordings of that kind of source, not by ear: **press Learn after
loading one** and it fits your track. (Init is the defaults, and the Threshold of Peak catcher and
Side-chain duck depends on your peaks and on the other track.) All six models appear, so the list is also a tour of them.

| Category | Presets |
|---|---|
| **Utility** | Init, Gentle, Firm, Peak catcher, Side-chain duck |
| **Vocals** | Lead vocal, Rap, Soft lead, Backing stack, Podcast |
| **Drums** | Kick punch, Snare crack, Overheads, Drum bus |
| **Bass** | Even bass, Picked bass, Solid low end |
| **Instruments** | Acoustic guitar, Electric guitar, Clean picking, Piano |
| **Bus** | Mix glue, Warm bus, Centre hold |
| **Master** | Light touch, Slow glue, Quiet detail |
| **Creative** | Room smash, Parallel crush, Pump, Everything up, Hot edge |

- **Side-chain duck** needs a track on the side chain (*Key EQ and side chain*).
- **Peak catcher** tames single peaks. It is not a true-peak limiter: put one last on a master.
- **Save as…** in the preset menu stores your own. The padlock beside **Mix** keeps your Mix
  while you try presets or switch A/B.

## Tips

- **Set Attack with Delta.** If Delta sounds like the clicks of a drum, Attack is short and the hits
  lose their snap; if it is only the ring, the hits pass.
- **Set Release by the Timeline.** The reduction should nearly return to the top between beats. If it
  never does, the track is held down all the time: shorten Release or raise Threshold.
- **Range as a safety net:** 6 dB of Range lets you set a low Threshold for an even sound without a
  shout being flattened.
- **Two gentle stages** often sound more natural than one heavy one: Vari-mu or Opto for the level,
  FET before it for the peaks.

## Limits and known issues

- **New.** Basalt has been checked by measurement. It has had little listening and little use in hosts
  so far. Reports are welcome: [issues](https://github.com/mtunix/myzel-audio/issues).
- **Before version 1.0**, sessions and presets may change between versions.
- **A preset change can jump in level for a moment.** While sound plays, a preset that uses the same model and also
  changes Gain, Mix or Output (or switches Auto Gain) can be up to about 5 dB too loud or too quiet until the compressor
  has caught up. A change of model is even in most cases; on drums it can dip as far.
- **Three more models** (Diode bridge, PWM, Pumping) hold a place in the host's list for a later version.
  A host that selects one gets Clean, and the status line says so.
- **Windows and macOS** builds come from CI, unsigned.

## CPU

Measured at 48 kHz stereo on an Intel i7-7700K (a desktop processor from 2017), in % of one core, at the default
settings with Character off:

| Model | CPU |
|---|---|
| Clean | about 0.41 % |
| VCA (Peak or RMS) | about 0.28 % |
| FET | about 0.31 % |
| Opto | about 0.42 % |
| Vari-mu | about 0.58 % |
| Upward | about 0.32 % |

- **Character** adds about 1.3 to 1.6 %; Warm costs the most.
- Look-ahead, the Key EQ and the side chain, all in use, add up to about 0.1 %.
- The open window costs up to about 5 % of a core at twice the size, on the same machine.

# Viridian EQ manual

Viridian is an analogue EQ. Five real circuits are simulated, each with its own network,
amplifiers and, where the original has them, coils and transformers. The curves, the way the
knobs pull on each other and the colour all come from the circuit you pick.

![Viridian](screenshots/02-inductor.png)

To install it, use the Myzel Audio installer for your system: [Installing](../../../README.md#installing). Your host lists it as **Viridian EQ**.

## Quick start

1. Insert Viridian. It starts flat, on the **Inductor** model.
2. Pick a **Model** (top right), then shape the sound with the band knobs. The curve window shows
   exactly what you get.
3. Turn up **Drive** for colour. The level stays the same; the circuit works harder.
4. Use **Bypass** (top right) to compare, or **EQ IN** to take out only the curve.

## The models

| Model | Character | Good on |
|---|---|---|
| **Passive** | A passive program EQ with a valve amp behind it. Wide, slow curves; low boost and low cut work together. | Kick and bass, vocals, mix bus |
| **Inductor** | A class-A module with coils in the mids and transformers at both ends. Musical curves on switched frequencies. | Drums, vocals, guitars |
| **Proportional** | A discrete module with stepped gains. Small moves are wide, big moves get narrow by themselves. | Drums, guitars, anything that needs punch |
| **Console** | A console channel EQ, fully variable, with two generations of curves. | Every channel, precise work in the mids |
| **Mastering** | A clean parametric with wide ranges and low distortion. | Mix bus, mastering, repairs |

**Flat is the circuit's flat.** Inductor, Proportional and Mastering are exactly flat with every gain at 0.
Passive is not, as the original is not: a gentle lift of about 0.5 dB stays around the High-Mid
frequency (1.2 dB with Bandwidth at Sharp). Console lifts the very top by 0.1 dB. The curve window shows it.

**Changing the model never moves a knob.** Every model reads the same knob positions its own way:
the legends and scales change with it, and a control the model does not have dims. Its position is
kept for the other models. Switching crossfades, so it never clicks.

A stepped model has switches instead of sweeps. Its knobs work on the nearest position, and the
read-out shows which one.

## Controls

### High-pass and low-pass

**High-pass** takes out everything below its frequency, **low-pass** everything above it. Fully
left (high-pass) or fully right (low-pass) is Off. Passive has neither. Proportional has one of
each at a fixed frequency; its **FILTERS** key switches them in.

### The four bands

**Low**, **Low-Mid**, **High-Mid** and **High** each have up to three knobs:

- **Freq**: where the band works.
- **Gain**: how far it lifts or cuts. It catches at 0 dB.
- **Q**: how narrow the band is. Low is wide, high is narrow.

The small key beside LOW and HIGH turns the outer bands from a shelf (everything beyond the
frequency) into a bell (only around it). On Proportional it is called PEAK.

What each model has:

| Model | Low | Low-Mid | High-Mid | High |
|---|---|---|---|---|
| Passive | 20–100 Hz, Boost and Atten | 200 Hz–7 kHz, Dip | 3–16 kHz, Boost and Bandwidth | 5–20 kHz, Atten |
| Inductor | 35–220 Hz shelf, ±16 dB | 360 Hz–7.2 kHz bell, ±18 dB | – | 12 kHz shelf, ±16 dB |
| Proportional | 30–400 Hz, ±12 dB | 75 Hz–1 kHz, ±12 dB | 800 Hz–12.5 kHz, ±12 dB | 2.5–20 kHz, ±12 dB |
| Console | 36–425 Hz, ±15 dB | 194 Hz–2.3 kHz, ±15 dB, Q | 620 Hz–7.2 kHz, ±15 dB, Q | 1.3–14.7 kHz, ±16 dB |
| Mastering | 15–800 Hz, ±15 dB, Q | 120 Hz–8 kHz, ±15 dB, Q | 400 Hz–26 kHz, ±15 dB, Q | 400 Hz–26 kHz, ±15 dB, Q |

### Passive's own knobs

Passive has no gain knobs with a middle. Each of its dials runs from 0, where it does nothing, to 10.

- **Boost** and **Atten** (Low) lift and cut the lows at the same frequency. Used together they do
  not cancel: the cut reaches a little higher than the boost, so the bottom comes up while the low
  mids above it dip. This is the trick the circuit is famous for.
- **Dip** (Low-Mid) cuts a wide dip into the mids.
- **Boost** (High-Mid) lifts the highs around the frequency. **Bandwidth** sets how wide: sharp is
  tall and narrow, broad is lower and wide.
- **Atten** and **Atten Sel** (High) turn down the top end from 5, 10 or 20 kHz.

### Alt

One key with a different job on each model that has it:

| Model | Key | What it does |
|---|---|---|
| **Inductor** | HI-Q | Makes the Low-Mid bell narrower |
| **Proportional** | FILTERS | Switches in a 50 Hz high-pass and a 15 kHz low-pass |
| **Console** | TIGHT | The later curves: more gain, narrower bells, a steeper high-pass |

Passive and Mastering have no Alt; the key dims.

### Drive

−12 … +24 dB. Turns the signal up into the circuit and back down by the same amount after it, so you
hear more of the amps, coils and transformers and not more level. At 0 dB, a peak at 0 dBFS meets
the circuit at +18 dBu, the level of a real desk.

- **Passive** warms up early and evenly, valve and transformer together.
- **Inductor** thickens the lows first, where its iron saturates; pushed hard, its class-A amps join in.
- **Proportional** stays firm, then clips hard at the rails.
- **Console** and **Mastering** stay clean until their amps reach the rails.

### EQ In

Takes the curve out and leaves the amps and transformers in, as the switch on the hardware does. Use it
to hear the circuit's colour alone. **Bypass** takes out everything.

### Stereo

What the curve works on. The amps always stay on left and right.

- **Stereo** (L R): both sides alike.
- **Mid**: only what both sides share, the centre: kick, bass, lead vocal.
- **Side**: only what differs between them, the width.

### Output

±24 dB, the level after everything.

### The curve window

The bright line is what the EQ does to the sound, at every frequency. It is the response the
circuit really runs, not a sketch. The faint shapes behind it are the bands on their own. On Passive
the bands pull on each other, so the line is not simply their sum.

Behind the curve runs the **analyser**. Point at the window to read a frequency and the gain there. When
a curve gets tall, the scale widens by itself.

### Header

Presets (the ‹ › arrows step through them; **SAVE** appears in the preset field when you have
changed a sound), **Bypass** (lit red while bypassed), **A/B** compare (A→B copies the current
setting to the other slot), undo and redo, **PANEL** and **STUDIO**, and the **⚙ settings** menu with
the window size (75–200 %; you can also resize the plugin window in your host, which keeps the
proportions).

## Advanced

**ADVANCED** on the bottom edge opens a deck below the panel.

### Tolerance

0–100 %, 0 by default. Real parts are never exactly their printed value. Tolerance lets the left and
the right channel stray from it, each its own way, as in two real units. The image gets a little
wider and less perfect. At 0 both channels match exactly.

### Noise

0–100 %, 0 by default. The circuit's own hiss and hum. At 0, silence in gives silence out.

### Analyser

- **Off**, **Post** (what leaves the EQ, as an area) or **Pre + Post** (what comes in, as a line, too).
- **Slow**, **Medium** or **Fast**: how quickly it follows the sound.

The spectrum leans up by 4.5 dB an octave, so a balanced mix looks level. The analyser is saved with the
session. It is not part of a preset and does not change the sound.

## Studio view

**STUDIO** in the header shows the same controls on one flat screen, with exact values, typed entry and
meters. **PANEL** brings the hardware face back. Your session remembers its view, and new instances
open in the view you chose last.

![The studio view](screenshots/20-studio.png)

**The curve has nodes.** Drag one sideways for the frequency and up or down for the gain. Hold Shift for
fine moves, turn the wheel for Q, double-click to take the band out. On a stepped model the nodes land
on the switch's positions. HP and LP wait at the edges: drag them in to switch a filter on, and back
out to switch it off.

Below the curve each band has a card with the same values as sliders. The line under **Drive** tells you
roughly at what level the signal meets the circuit.

The meters show the input and the output. The bar is the average level, the line the recent peak, the
number above it the peak (red after a clip). Click them to reset the peaks.

## Presets

There are 40 factory presets in seven categories, plus your own: **Utility** has a flat start for every
model. Use **Save as** in the preset menu to save one. User presets are plain files in
`~/.config/Myzel Audio/Viridian/Presets` (Linux).

Presets store the sound only. Bypass and the analyser belong to the session.

## Automation

Every knob can be automated without clicks, stepped ones too. A frequency, gain or Q lane stores the
knob's position, so it stays in place when you change the model; your host shows the value the model in
use makes of it ("110 Hz", "+4 dB").

## Latency

Viridian reports the same small, constant latency for every model at every setting, so changing the
model never shifts your timing. Your host compensates for it.

## Mouse and keyboard

| Action | Knobs |
|---|---|
| Drag up/down | Adjust (Shift for fine) |
| Double-click | Back to flat, or to the default |
| Alt-, Ctrl- or Cmd-click | Type a value ("120 Hz", "1.6k", "−3 dB", "off") |
| Right-click | A menu: **Type a value...**, and **<Name> in the manual** (keys: the manual entry only) |
| F1 | Over a control, or with it in keyboard focus: its tooltip grows into its section of this manual |
| Mouse wheel | Adjust (Shift for fine). Switches move one position per notch |
| Arrow keys, Page Up/Down, Home/End | Step, big step, minimum, maximum |

Hover over any control for a tooltip and its current value. The tooltip's last line names the control's
section of this manual, and **F1** grows the tooltip into that section. **Esc**, its **×** or a click anywhere
else closes it; **F1** again or **Full manual ↗** opens this manual in your browser. On macOS, and in any
host that keeps F1 for itself, use the right-click entry.

## Tips

- **Big kick, no mud:** Passive, Low at 60 Hz, Boost and Atten both around 5.
- **Vocal in front:** Inductor, high-pass at 80 Hz, 3.2 kHz up a few dB, the high shelf up a little.
- **Find a problem:** Console or Mastering, a narrow band turned up, sweep until it hurts, then cut there.
- **Air without harshness:** Mastering, High at 20 kHz as a wide shelf, +2 dB.
- **Colour only:** EQ IN off, Drive up. The amps and transformers work on the whole sound.
- **Wider mix:** Stereo on Side, a gentle high shelf up. The centre stays as it is.

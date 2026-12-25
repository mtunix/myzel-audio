# Umber Saturator manual

Umber is a saturator. Five real circuits are simulated at component level. Pick one, push
it with Drive, then shape what goes in and what comes out. Auto gain keeps the loudness steady,
so you hear the colour, not just "louder".

![Umber](screenshots/02-valve-slam-hot.png)

To install it, use the Myzel Audio installer for your system: [Installing](../../../README.md#installing). Your host lists it as **Umber Saturator**.

## Quick start

1. Insert Umber. **Auto** is on, so the output stays as loud as the input.
2. Pick a **Circuit**, then turn **Drive** until you like the colour. Around 3 is subtle, 6 is
   obvious, and 10 is heavy. **Slam** adds another 20 dB for destruction.
3. Use **Mix** for parallel saturation and **Delta** to hear exactly what is being added.
4. Use **Bypass** (top right) to compare. Because of Auto gain, the comparison is fair.

## The circuits

| Circuit | Character | Good on |
|---|---|---|
| **Reel** | A tube record amp into magnetic tape. Gentlest: soft and rounded, the highs soften as you push. | Mix bus, drums, anything that should just sit better |
| **Desk** | A transformer console line amp. Bright and forward; the lows saturate the iron first. | Bass, drums, a whole mix |
| **Class A** | A discrete transistor stage with an output transformer. Fat low mids, asymmetric and punchy. | Snares, vocals, keys |
| **Valve** | A 12AX7 triode preamp. Warm and dense, rich in 2nd harmonic, squashes on hits. | Vocals, bass, guitars |
| **Fuzz** | A triode driving a power pentode. Aggressive and odd-harmonic; it gates and sputters when slammed. | Effects, leads, parallel crunch |

Switching circuits crossfades, so it never clicks.

## Controls

Keys that switch something on and off (Slam, Weight, Delta, Auto) have a round lamp that
lights while on. The circuit keys, which pick one of five, have a bar lamp instead.

### Drive section (centre)

- **Drive** (0–10): how hard the circuit is pushed, from −6 dB to +36 dB into it.
- **Slam**: +20 dB more drive.
- **Circuit**: the five keys above.

In **Stereo M/S** the big Drive knob makes room for two knobs of the same size under a small
DRIVE heading:

![The drive section in M/S](screenshots/14-ms.png)

- **MID** is Drive itself (0–10): it drives the centre, and the sides too, through the offset.
- **SIDE** is **Side Drive** (−12 … +12 dB): an offset from Drive in dB for the sides. At 0 the
  sides are driven as hard as the centre; at +6 they get 6 dB more drive than the centre, at −6
  6 dB less. It sticks at 0 as you turn through it.

Switch Stereo back to L/R, Mid or Side and the single Drive knob returns; SIDE is not shown
there, because it has no effect.

### Into the circuit (top left)

- **Stereo**: what goes through the circuit.
  - **L/R**: left and right, each through its own circuit (normal stereo).
  - **Mid**: only the centre (L+R) is saturated. The sides stay clean, which keeps the stereo
    image steady.
  - **Side**: only the sides (L−R) are saturated. The sides get denser and the image wider;
    the centre (kick, bass, lead vocal) stays clean.
  - **M/S**: the centre and the sides each go through their own circuit. The centre is driven
    by Drive, the sides by Drive plus **Side Drive**, the offset in dB (see above). At Side
    Drive 0, material in the centre of the image sounds as in L/R; panned and wide material is
    driven less hard than in L/R (a signal panned hard left reaches each circuit at half its
    level, about 6 dB colder).
  - With mono input, this switch has no effect.
  - Host automation of Stereo recorded with a Umber that had no M/S setting needs
    re-recording: hosts store the switch as a fraction of its range, which now lands one
    position later (Mid plays as Side, Side as M/S). Sessions and presets are not affected.
- **Side Drive** (SIDE in M/S, −12 … +12 dB): the sides' offset from Drive in dB. Turn it up
  to make the sides denser and the image wider while the centre stays as it is; turn it down to
  keep the sides cleaner than the centre. Slam, Bias, Emphasis and the rest apply to both
  circuits. It exists only in M/S, so it is shown only there; the setting is kept when you
  switch to another mode and back.
- **Emphasis** (Lows ↔ Flat ↔ Highs): tilts the signal by up to 6 dB per side around 1 kHz
  before the circuit, and applies exactly the opposite tilt after it. The tone stays the same;
  what changes is which frequencies saturate first.
  - **Highs**: crunch and bite without muddy low end.
  - **Lows**: thick, warm bottom while the top stays clean.
- **Bias** (Cold ↔ 0 ↔ Hot): moves the circuit's operating point, like the bias trim on real
  hardware. Each circuit answers differently (see below). At 0 it is the circuit as designed.

### EQ (bottom left)

- **Low Cut** (Off–500 Hz, 12 dB/oct): removes lows *before* the circuit, so they do not drive
  it. **Weight** adds a resonant bump at the cutoff (it only works while Low Cut is on).
- **High Cut** (2 kHz–Off, 12 dB/oct): removes highs *after* the circuit, which tames fizz.
- **Tone** (Dark ↔ Flat ↔ Bright): a gentle tilt after the circuit, around 800 Hz.

### Output (right)

- **Mix**: dry to wet. The dry signal is latency-aligned and goes through the same resampling,
  so any blend is phase-coherent (no comb filtering).
- **Output** (±24 dB): final level trim.
- **Auto**: keeps the perceived loudness constant whatever Drive, Bias, Emphasis and circuit you
  choose (calibrated per circuit; typically within ±0.7 dB on full-range material). In M/S it
  compensates the centre and the sides separately, each for its own drive, so Side Drive does
  not change the loudness either (within ±0.7 dB as well, measured up to Drive 10 + Slam with
  Side Drive +12 and Bias and Emphasis at their extremes). It follows Drive as it moves. Coming down
  from a very hot setting on the same circuit, you may hear that circuit recover, as a real one does:
  Valve gives a short, low thump and Class A drops out for a moment. Turn Auto off if you want the
  level to rise as you drive.
- **Delta**: plays only what the circuit adds (processed minus dry). Use it to set Drive and
  Bias by ear, or to hear how the circuits differ. It is a listening switch: it is not saved in
  presets and is not undoable.
- **VU meter**: click it to switch between **Output** level (0 VU = −18 dBFS) and **Drive**
  level, the signal hitting the circuit (0 VU = −12 dBFS). The peak lamp lights at −0.1 dBFS.

### Header

Presets (the ‹ › arrows step through them; **SAVE** appears in the preset field when you have
changed a sound), **Bypass** (lit red while bypassed), **A/B** compare (A→B copies the current
setting to the other slot), undo and redo, and the **⚙ settings** menu: oversampling quality,
**Lock Mix**, and window size (75–200 %; you can also resize the plugin window in your host, which
keeps the proportions).

**Lock Mix** keeps the Mix knob where it is while you load presets or switch A/B, so browsing
sounds never changes your wet/dry balance. The small padlock next to MIX shows it, dim while off
and lit while on; click it to lock or unlock, as the ⚙ entry does. It is saved with the session.

## Studio view

**STUDIO** in the header shows the same controls on one flat screen: exact values on every
control, typed entry, and meters. **PANEL** brings the hardware face back. Your session remembers
its view, and new instances open in the view you chose last.

- **Circuit** (left): click a circuit, or use the arrow keys. The Drive card says in a sentence
  what the selected circuit is.
- **Drive** is the large value at the top; drag it or click it to type a value. **Slam** is next to it.
- In **Stereo M/S** the top splits into **MID** (Drive) and **SIDE** (Side Drive, the offset in
  dB), as on the panel:

  ![The studio view in M/S](screenshots/18-studio-ms.png)
- **Weight** is the small key at the end of the Low Cut bar.
- The meters show the input, the level hitting the circuit (after Drive and Slam) and the output.
  The bar is the average level, the line the recent peak, the number above the peak (red after a
  clip). Click the meters to reset the peaks.
- Every control: drag left/right or up/down (Shift for fine), double-click to reset, mouse wheel
  or arrow keys to step, and click the value to type one (e.g. "120 Hz", "+3", "Mid").

## What Bias does on each circuit

Measured with a 1 kHz tone at 0 dBFS, Drive at 0 dB. H2 is the second harmonic (even, "warm");
H3 is the third (odd, "edgy").

| Circuit | What the knob adjusts | Cold | Hot |
|---|---|---|---|
| **Reel** | Record amp grid bias | Strongly even (H2 +12 dB) | Near-symmetric, odd-dominant (H2 −12 dB) |
| **Desk** | Line-amp offset trim | Asymmetric clipping, strongly even | The same, mirrored (both sides add H2) |
| **Class A** | Emitter-current trim | Cleaner, softer | Much more H2, clips earlier and harder |
| **Valve** | Grid bias supply | More H2, towards cutoff | Less H2, the peaks clamp (more H3) |
| **Fuzz** | Power tube fixed bias | Starved: gates and sputters | Fuller, compresses earlier |

Bias moves smoothly while audio plays. You can automate it without thumps or clicks.

## Quality and CPU

The circuits run oversampled, which keeps their distortion from folding back as aliasing.

| Setting | Oversampling | CPU per stereo instance (48 kHz) |
|---|---|---|
| Eco | 2x | about 1.5–2.5 % of one core |
| Standard (default) | 4x | about 2.7–5 % |
| High | 8x | about 5–10 % |

**Offline render** (in the ⚙ settings menu) sets the oversampling for offline bounces: the same as
realtime, 8x or 16x. Switching quality crossfades, and the plugin's latency stays the same in
every mode, so your timing never shifts.

## Presets

There are 38 factory presets in seven categories, plus your own. Use **Save as** in the preset
menu to save one. User presets are plain files in `~/.config/Myzel Audio/Umber/Presets` (Linux).

Presets store the sound only. Quality, Bypass, Delta and the mix lock belong to the session. A preset or
session made before a control existed loads with that control at its default. The other way round, an
older Umber without M/S opens an M/S preset or session in Side mode and ignores Side Drive.

## Mouse and keyboard

| Action | Knobs |
|---|---|
| Drag up/down | Adjust (Shift for fine) |
| Double-click | Reset to default |
| Alt-, Ctrl- or Cmd-click | Type a value ("120 Hz", "Highs 4", "Cold 2.5", "−6 dB", …; any minus or dash sign works) |
| Right-click | A menu: **Type a value...**, and **<Name> in the manual** (keys: the manual entry only) |
| F1 | Over a control, or with it in keyboard focus: its tooltip grows into its section of this manual |
| Mouse wheel | Adjust (Shift for fine). Stereo moves one position per notch |
| Arrow keys, Page Up/Down, Home/End | Step, big step, minimum, maximum |

Hover over any control for a tooltip and its current value. The tooltip's last line names the control's section
of this manual, and **F1** grows the tooltip into that section, beside the control: **Esc**, its **×** or a click
anywhere else closes it (a click on another control still works that control), and **F1** again or **Full
manual ↗** opens this manual in your browser, at the version you have installed. Rest the pointer on another control and the card moves to it (or closes, where this manual has nothing on it, and that control's own tooltip shows); passing over controls on the way to the card does not move it. On macOS, and in any host that
keeps F1 for itself, use the right-click entry.

## Tips

- **Mix bus glue:** Reel or Desk, Drive 2–3, Auto on. Try **Mid** to keep the stereo image
  untouched.
- **Width without mud:** **Side** mode with Emphasis towards Highs.
- **Dense sides, steady centre:** **M/S** with Side Drive at +4 to +8 dB: both halves get the
  circuit's colour, the sides more of it.
- **Parallel crunch on drums:** Fuzz or Valve with Slam, Mix 25–40 %.
- **Bass that cuts through:** Emphasis to Highs, so only the top end gets grit while the
  fundamental stays clean.
- **Find the sweet spot fast:** turn on Delta, sweep Bias and Drive, then turn Delta off.

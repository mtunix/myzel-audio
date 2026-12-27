# Umber release notes

## 0.3.1

- **Auto keeps up with Drive.** With Auto on, the sound could burst by up to 17 dB when Drive jumped,
  Slam went on or a preset changed, because Auto arrived after the drive. It now follows Drive as it
  moves, and Side Drive, Bias and Emphasis too. Almost all of these bursts are gone; Class A can still
  start a few dB loud for a moment. Slow Drive moves hold their level more evenly.
- **Changing the circuit** no longer sends the old circuit's drive into the new one, which could burst
  as well.
- **High Cut and Low Cut switch on cleanly.** Switched on from Off, by hand or by a preset, High Cut
  nearly muted the sound for about 20 ms, and Low Cut let the lows through to the circuit for about 45
  ms.
- **What you may still hear:** coming down from a very hot setting on the same circuit, Valve gives a
  short, low thump and Class A drops out for a moment. That is the circuit recovering, as a real one
  does.
- **On a touch screen,** a second finger no longer takes over the knob or slider you are dragging.
- **Typed values** take a decimal comma ("2,5 kHz"). A comma before exactly three digits separates
  thousands ("1,000 Hz"). Text that says nothing leaves the control where it is; it used to set 0, Off
  or the first choice.
- **Units show once:** REAPER, and any other VST3 host that adds the unit itself, showed it twice in its
  own parameter list ("0.0 dB dB", "Off Hz").
- **Saving and opening sessions is safer.** Some hosts do it in the background; while you were editing,
  or with the window open, that could in rare cases crash the host.
- **On Linux, the host's keys work again** after a click into the window: Space starts and stops the
  song. Keys the plugin has no use for used to go nowhere.
- **LV2 on Linux:** in rare cases, adding or removing the plugin could crash the host. REAPER also
  showed every control you had not touched as 0 in its own parameter list; the sound was right.
  A second render now starts from silence, like the first: it could carry over the end of the one before.
- **Sessions and presets** load as before, and a setting that stands still sounds the same. What moves
  sounds different while it moves: automation of Drive, Slam, Side Drive, Bias or Emphasis with Auto on,
  a change of circuit or preset, and a filter switched on. After a big drop of Drive the level dips
  deeper for a moment than before, by about 1 to 3 dB from Drive 9 to 1 and by more with Slam. If you
  balanced such a spot by ear, listen to it again.

## 0.3.0

- **The manual in the plugin.** A tooltip's last line names the control's section of the manual.
  Press **F1** over a control, or right-click it › *<Name> in the manual*, and the tooltip grows into
  that section beside the control; **Full manual ↗**, or F1 again, opens the manual in your browser
  at the version you have installed. On macOS, and in hosts that keep F1 for themselves, use the
  right-click entry.
- Presets and sessions load as before.

## 0.2.1

- **Bypass holds in the LV2 version.** Switched on from the plugin's Bypass button, a host's
  Bypass control or a saved session, it used to turn itself off again at once. The host's own
  bypass worked before and still does.
- Presets and sessions load as before.

## 0.2.0

- **M/S stereo** with **Side Drive:** a fourth Stereo choice runs the centre and the sides through
  their own circuits, the sides driven by Drive plus Side Drive (−12 … +12 dB). The panel and the
  studio view show MID and SIDE knobs in M/S; Auto compensates each path, so Side Drive does not
  change the loudness.
  - A Stereo automation lane recorded with 0.1.0 plays one position later (Mid as Side, Side as
    M/S) and needs re-recording. Sessions and presets are not affected.
  - 0.1.0 opens an M/S preset or session in Side mode and ignores Side Drive.
- **Class A** stays exact when driven very hard: on rare hot samples its circuit solver no longer
  stops one or two steps short. Normal levels sound the same.
- **Umber Saturator** is the name hosts now list it under. File names and paths stay Umber:
  presets and sessions load as before.
- **The mix-lock padlock** next to MIX is always there, dim while the lock is off and lit while it
  is on; click it to lock or unlock.
- **Keys:** keys that switch something on and off have a round lamp that lights while on, without
  the key looking pressed in; the circuit keys keep a bar lamp. The keys are centred, and Tab moves
  through the panel column by column.
- **Tooltips** rewritten: each says what the control does to the sound.
- **Typed values** take any minus or dash sign ("−6 dB").

## 0.1.0: the first release

Umber's first release, in the Myzel Audio installers 0.1.0: an analog-modelled saturator with five
circuit-level models. How to use it: the [manual](MANUAL.md).

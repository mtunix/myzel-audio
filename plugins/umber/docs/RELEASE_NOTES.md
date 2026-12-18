# Umber release notes

## 0.3.0

- **The manual in the plugin.** A tooltip's last line names the control's section of the manual.
  Press **F1** over a control, or right-click it › *<Name> in the manual*, and the tooltip grows into
  that section beside the control; **Full manual ↗**, or F1 again, opens the manual in your browser
  at the version you have installed. On macOS, and in hosts that keep F1 for themselves, use the
  right-click entry.
- Presets and sessions load as before.

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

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

# Cerulean release notes

## 0.4.0

- **The manual in the plugin.** A tooltip's last line names the control's section of the manual.
  Press **F1** over a control, or right-click it › *<Name> in the manual*, and the tooltip grows into
  that section beside the control; **Full manual ↗**, or F1 again, opens the manual in your browser
  at the version you have installed. On macOS, and in hosts that keep F1 for themselves, use the
  right-click entry.
- Presets and sessions load as before.

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

## 0.3.0

- **Start Wet:** inserted on a return (FX) track, a new Cerulean starts with **Wet** and the mix
  lock on, when the host says the track is a return (the CLAP version, in hosts that report it).
  ⚙ › Start Wet chooses **Always** or **Never** instead. Saved sessions, duplicated instances and
  your host's default preset keep Wet as they were saved.
- **Bypass holds in the LV2 version.** Switched on from the plugin's Bypass button, a host's
  Bypass control or a saved session, it used to turn itself off again at once. The host's own
  bypass worked before and still does.
- Presets and sessions load as before.

## 0.2.0

- **Cerulean Reverb** is the name hosts now list it under. File names and paths stay Cerulean:
  presets and sessions load as before.
- **Duck shows what it does:** a slim strip right of the Duck key fills as Duck turns the reverb
  down (24 dB for the whole strip), dimmed while Duck is off.
- **Duck starts at 3 dB** (12 dB in 0.1.0), so a new instance ducks gently. Sessions keep the
  amount they were saved with.
- **Turning Sync off keeps the pre-delay:** Pre-delay becomes the note's length at the current
  tempo (at most 500 ms), and one undo brings back both. Sync switched by automation, a preset or
  A/B leaves Pre-delay as it was stored.
- **The mix-lock padlock** next to MIX is always there, dim while the lock is off and lit while it
  is on; click it, or Tab to it and press Space, to lock or unlock.
- **Keys:** keys that switch something on and off have a round lamp that lights while on, without
  the key looking pressed in; the algorithm keys keep a bar lamp. Short key labels sit lower, clear
  of the lamp.
- **Tooltips** rewritten: each says what the control does to the sound.
- **Advanced deck:** a knob's value bubble sits over the knob while you turn it.

## 0.1.0: the first release

Cerulean's first release, in the Myzel Audio installers 0.1.0: ten reverb algorithms, from rooms
and plates to clouds. How to use it: the [manual](MANUAL.md).

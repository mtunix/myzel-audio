# Cerulean release notes

## 0.4.1

- **A bad sample no longer silences Cerulean.** One broken sample (NaN or infinity) from a plugin before
  it muted the reverb until the host reset it. Such a sample now counts as silence.
- **The end of the reverb is reported in full.** Hosts ask a plugin how long it rings on, and may stop
  it after that. Cerulean gave too short a time for Echo with high Repeats (12.5 s where the last
  repeats took 21 s, in one measured case), for Nimbus with a short Decay, for Halo, with Low End turned
  well up, and with a long Pre-delay.
- **On a touch screen,** a second finger no longer takes over the knob, slider or handle you are
  dragging.
- **Shift during a drag** of the handles in the studio's tail display no longer makes the value jump.
- **BPM stays put while the host sets the tempo.** The greyed-out control could still be dragged.
- **Typed values** take a decimal comma ("1,5"), a printed minus ("−6 dB") and units ("0.5 s" for
  Pre-delay is 500 ms). A comma before exactly three digits separates thousands ("1,000 Hz"). Text that
  says nothing leaves the control where it is; it used to set 0, Off or the first choice.
- **Pre-delay and Duck Release** show whole milliseconds from 10 ms up, without stray decimals.
- **Units show once:** REAPER, and any other VST3 host that adds the unit itself, showed it twice in its
  own parameter list ("0.0 dB dB", "Off Hz").
- **Saving and opening sessions is safer.** Some hosts do it in the background; while you were editing,
  or with the window open, that could in rare cases crash the host.
- **On Linux, the host's keys work again** after a click into the window: Space starts and stops the
  song. Keys the plugin has no use for used to go nowhere.
- **LV2 on Linux:** in rare cases, adding or removing the plugin could crash the host. REAPER also
  showed every control you had not touched as 0 in its own parameter list; the sound was right.
  A second render now starts from silence, like the first: it could carry over the end of the one before.
- Presets and sessions load and sound as before. Only the reported length differs: a render that goes by
  it can come out longer, or up to 6 s shorter with Echo at low Repeats.

## 0.4.0

- **The manual in the plugin.** A tooltip's last line names the control's section of the manual.
  Press **F1** over a control, or right-click it › *<Name> in the manual*, and the tooltip grows into
  that section beside the control; **Full manual ↗**, or F1 again, opens the manual in your browser
  at the version you have installed. On macOS, and in hosts that keep F1 for themselves, use the
  right-click entry.
- Presets and sessions load as before.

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

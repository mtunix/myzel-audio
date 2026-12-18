# Mulberry release notes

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

- **Start Wet:** inserted on a return (FX) track, a new Mulberry starts with **Wet** and the mix
  lock on, when the host says the track is a return (the CLAP version, in hosts that report it).
  ⚙ › Start Wet chooses **Always** or **Never** instead. Saved sessions, duplicated instances and
  your host's default preset keep Wet as they were saved.
- **Bypass holds in the LV2 version.** Switched on from the plugin's Bypass button, a host's
  Bypass control or a saved session, it used to turn itself off again at once. The host's own
  bypass worked before and still does.
- Presets and sessions load as before.

## 0.2.0

- **Delta, the eighth machine:** a 1-bit delta codec around a memory of bits, like the early
  "ADM" rack delays. **Memory** (64k … 512k bits) sets how grainy long times get, **Adapt**
  (syllabic … instant) whether the grain breathes with the playing or crackles on attacks.
- **Clean's Reverse** replaces its pitch Shift (Param B): each echo plays backwards over its own
  length, and part way the echo and its reverse play together. With SYNC on and the song playing,
  the reversed stretches sit on the beat. The echo graph draws the reversed part as a ramp.
- **Drive** (0–10) now saturates the echoes before the machine records them, in a circuit that
  suits the machine: a console, a transistor stage or a valve. **Circuit** in the Advanced deck
  picks another. 0, the default, leaves the echoes clean; the level is made up as you drive.
- **CLEAR** (the key under Feedback) stops every echo at once, without a click: a runaway above
  100 %, an old machine still ringing out, the held loop. It is automatable, so a footswitch can
  clear the echoes from the host.
- **A machine starts from its own A and B:** choosing a machine with its key or in the studio list
  sets A and B to that machine's starting point, so a mild setting on one machine never lands as
  the extreme of the next. One undo brings back the old machine with its A and B. Automation,
  presets and A/B switch the machine alone.
- **Duck shows what it does:** a slim strip right of the Duck key fills as Duck turns the echoes
  down, dimmed while Duck is off. **Duck starts at 3 dB** (12 dB in 0.1.0); sessions keep their
  amount.
- **Turning SYNC off keeps the echo where it is:** Time becomes the length the read-out showed at
  the current tempo, and in Dual the right time likewise; Feel keeps its push or drag. One undo
  brings all of it back.
- **Pan rule** is now **Step Pan** (Pattern mode); only the name changed.
- **Mulberry Delay** is the name hosts now list it under. File names and paths stay Mulberry.
- **Keys, padlock, tooltips:** keys that switch something on and off have a round lamp; the
  mix-lock padlock is always there and clickable; the tooltips are rewritten, and A, B, Ⓜ and Time's follow the machine and
  the mode. A knob's value bubble sits over the knob in the Advanced deck.
- **52 factory presets** (47 in 0.1.0).

### Sessions from 0.1.0

- **Clean's B** was Shift and is now Reverse: a session saved with Shift off (B at its centre)
  opens half reversed, any other Shift as that much Reverse. Set B to Off for a forward echo. The
  factory presets are updated; your own presets are not.
- **Drive** was in dB (−12 … +24): sessions open at the matching setting, your own presets keep
  their old number (a +6 dB preset opens at Drive 6), and Drive automation lanes play back on the
  new scale.
- **Machine automation** recorded with 0.1.0 may land on a neighbouring machine, since the Machine
  choice gained Delta; re-record it. Sessions and presets keep their machine.

## 0.1.0: the first release

Mulberry's first release, in the Myzel Audio installers 0.1.0: an echo with seven delay machines,
each modelled from its medium. How to use it: the [manual](MANUAL.md).

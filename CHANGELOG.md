# Changelog

The Myzel Audio download: one installer per OS with every released plugin. Each plugin keeps its
own notes in full: [Cerulean](plugins/cerulean/docs/RELEASE_NOTES.md),
[Mulberry](plugins/mulberry/docs/RELEASE_NOTES.md), [Umber](plugins/umber/docs/RELEASE_NOTES.md),
[Halite](plugins/halite/docs/RELEASE_NOTES.md), [Calcite](plugins/calcite/docs/RELEASE_NOTES.md),
[Galena](plugins/galena/docs/RELEASE_NOTES.md).

## 0.4.0

Cerulean 0.4.0, Mulberry 0.4.0, Umber 0.3.0, Halite 0.3.0, Calcite 0.2.0, Galena 0.2.0.

- **Every plugin: the manual in the plugin.** Press **F1** over a control, or right-click it › *<Name>
  in the manual*, and its tooltip or help grows into the control's part of the manual, beside it;
  **Full manual ↗** opens the whole manual at the version you have installed.
- **Calcite:** Switch holds up to 16 references in slots, one panel each, with a Trim per slot and a
  **Reference** parameter to pick one; **Match** starts off; Listen steps with the **arrow keys**,
  and Space is your host's again.
- **Galena and Calcite** take the tools lane's shared amber, as in Halite.

Sessions and presets from 0.3.0 load as they were saved. In Calcite, an automation lane on Trim needs
moving to Trim 1.

## 0.3.0

Cerulean 0.3.0, Mulberry 0.3.0, Umber 0.2.1, Halite 0.2.1, Calcite 0.1.0, Galena 0.1.0.

- **Calcite, new:** a reference switch for the master bus, in two plugins. **Calcite Tap** goes last
  on a track holding a commercial reference, on the grid next to your song; **Calcite Switch** goes
  last on the master bus. One button plays the reference alone, without your mastering chain, in
  place of your mix, matched in loudness. Switch can also sit on any other track, for 20 ms of
  latency the host compensates. No Standalone: the pair only works inside a host.
  [Manual](plugins/calcite/docs/MANUAL.md)
- **Galena, new:** a clipper for making things louder. Learn brings the loudest peak to 0 dBFS with
  Input; pull the Ceiling down and it shaves the peaks off at exactly that level, in one of four
  modes (Hard, Soft, Smooth, Warm); Auto Gain takes Input and the Ceiling back off, so the peaks
  stay where they were. Oversampling up to 32×, set separately for playing and for rendering, and
  Delta to hear what the clip removes. [Manual](plugins/galena/docs/MANUAL.md)
- **Cerulean and Mulberry:** **Start Wet**: inserted on a return track, a new instance starts
  with Wet and the mix lock on (the CLAP version, in hosts that say which tracks are returns);
  ⚙ › Start Wet chooses Always or Never instead.
- **Halite:** the settings button is a gear (its old icon looked like a theme switch); Space
  presses the buttons; a knob's focus ring no longer runs through its value.
- **Every plugin, LV2:** Bypass holds when you switch it on from the plugin, a host's control or
  a saved session; it used to turn itself off again at once.

Sessions and presets from 0.2.0 load as they were saved.

## 0.2.0

Cerulean 0.2.0, Mulberry 0.2.0, Umber 0.2.0, Halite 0.2.0.

- **Mulberry:** an eighth machine, **Delta** (a 1-bit delta codec); **Reverse** on Clean in place
  of its pitch Shift; **Drive** into a circuit that suits the machine, with **Circuit** to pick
  another; **CLEAR** to stop every echo at once; each machine starts from its own A and B.
- **Umber:** an **M/S** stereo mode with **Side Drive**, the sides driven harder or softer than
  the centre; Class A exact when driven very hard.
- **Halite:** solo buttons on the band pills, band chips and whole-band dragging in the spectrum,
  Harsh figures in the totals, a click to reset the events sidebar, Focus renamed **Vowel Guard**
  (starting at 50 %).
- **Cerulean:** Duck's gain reduction on the panel; Sync off keeps the pre-delay.
- **Every plugin:** hosts list it with its type (Cerulean Reverb, Mulberry Delay, Umber Saturator,
  Halite De-Esser); rewritten tooltips; round lamps on on/off keys; the mix-lock padlock clickable
  on the panel. Duck starts at 3 dB in Cerulean and Mulberry.
- **Linux:** the plugins run on glibc 2.35 and newer (Ubuntu 22.04, Debian 12 and later; 0.1.0
  needed 2.39), with the C++ runtime built in.

**Before you open a 0.1.0 session** (the plugins are beta; details in each plugin's notes):

- Mulberry: a session using Clean opens with Reverse where Shift was (half reversed where Shift was
  off); set B to Off for a forward echo. Drive automation plays on the new 0–10 scale, and Machine
  automation lanes need re-recording.
- Umber: a Stereo automation lane plays one position later and needs re-recording.
- Sessions and presets otherwise load as they were saved.

## 0.1.0

The first release, a beta: Cerulean, Mulberry, Umber and Halite 0.1.0 in one installer per OS.

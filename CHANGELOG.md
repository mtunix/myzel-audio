# Changelog

The Myzel Audio download: one installer per OS with every released plugin. Each plugin keeps its
own notes in full: [Cerulean](plugins/cerulean/docs/RELEASE_NOTES.md),
[Mulberry](plugins/mulberry/docs/RELEASE_NOTES.md), [Umber](plugins/umber/docs/RELEASE_NOTES.md),
[Halite](plugins/halite/docs/RELEASE_NOTES.md).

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

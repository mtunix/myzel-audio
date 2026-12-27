# Changelog

The Myzel Audio download: one installer per OS with every released plugin. Each plugin keeps its
own notes in full: [Cerulean](plugins/cerulean/docs/RELEASE_NOTES.md),
[Mulberry](plugins/mulberry/docs/RELEASE_NOTES.md), [Umber](plugins/umber/docs/RELEASE_NOTES.md),
[Halite](plugins/halite/docs/RELEASE_NOTES.md), [Calcite](plugins/calcite/docs/RELEASE_NOTES.md),
[Galena](plugins/galena/docs/RELEASE_NOTES.md), [Basalt](plugins/basalt/docs/RELEASE_NOTES.md),
[Viridian](plugins/viridian/docs/RELEASE_NOTES.md), [Inkcap](plugins/inkcap/docs/RELEASE_NOTES.md),
[Agate](plugins/agate/docs/RELEASE_NOTES.md), [Spinel](plugins/spinel/docs/RELEASE_NOTES.md).

## 0.5.0

Cerulean 0.4.1, Mulberry 0.4.1, Umber 0.3.1, Halite 0.4.0, Calcite 0.2.1, Galena 0.2.1, Basalt 0.1.0, Viridian 0.1.0, Inkcap 0.1.0, Agate 0.1.0, Spinel 0.1.0.

Five new plugins, and a second way of working in Halite.

- **Basalt, new:** a compressor for anything from a vocal to the master bus. Six models behind the same
  controls (Clean, VCA, FET, Opto, Vari-mu, Upward), a Character section for some analogue colour, and
  **Learn**, which sets the threshold for the reduction you asked for.
  [Manual](plugins/basalt/docs/MANUAL.md)
- **Viridian, new:** an analogue EQ with five circuit models, from a passive valve EQ and console modules
  to a clean mastering parametric. The curve in the window is the curve you hear.
  [Manual](plugins/viridian/docs/MANUAL.md)
- **Inkcap, new:** a degrader. Six modules (Glitch, Warble, Crush, Bits, Hiss, Room) on two main knobs,
  **Damage** and **Chaos**. Everything random comes from a seed, so the same glitch lands on the same bar
  every time. [Manual](plugins/inkcap/docs/MANUAL.md)
- **Agate, new:** a sampler, the first instrument here. Drop a folder and it maps the files across the keys
  by pitch and loudness and loops what sustains; drop a loop and it cuts it into slices that follow your
  song's tempo. It reads SFZ, SoundFont, Decent Sampler and Bitwig multisamples.
  [Manual](plugins/agate/docs/MANUAL.md)
- **Spinel, new:** a vocal aligner. One on the lead, one on every double, play the part once, and the
  doubles start and end their words with the lead, live and in every render. No Standalone.
  [Manual](plugins/spinel/docs/MANUAL.md)
- **Halite:** **Blocks**, beside **Auto** (what Halite did so far): play the song once and Halite lays an
  editable block on every ess, each a steady cut with short fades, for the esses you would otherwise fix
  by hand. In Auto, Harsh no longer hangs on to a long breath.
- **Umber:** **Auto** keeps up with Drive, Slam and circuit changes, which could burst by up to 17 dB;
  High Cut and Low Cut switch on without a dropout.
- **Calcite:** with Switch on a track other than the master, the reference no longer breaks up in REAPER or drops out at a loop's
  wrap; a new Tap in a slot starts at its own level; a Tap you took out of its slot stays out.
- **Cerulean and Mulberry:** one broken sample (NaN or infinity) from another plugin no longer silences
  them, and they report how long they ring on in full, so a host does not cut the tail.
- **Galena, Halite and Cerulean:** a drag no longer jumps when you press Shift.
- **Every plugin:** units show once in hosts that add their own (REAPER showed "0.0 dB dB"); saving and
  opening sessions is safer in hosts that do it in the background; typed values take a decimal comma and
  a printed minus, and text that says nothing leaves a control where it is; a second finger on a touch screen no longer
  takes over a drag.
- **LV2:** REAPER shows a control's value before you have touched it, instead of 0; a render no longer carries over
  the end of the one before it; Mulberry's Reverse locks to the beat with Sync on; adding or removing a plugin no longer
  crashes the host in rare cases.

Sessions and presets from 0.4.0 load as they were saved. What sounds different:

- **Umber** where something moves: automation of Drive, Slam, Side Drive, Bias or Emphasis with Auto on, a
  change of circuit or preset, a filter switched on. A setting that stands still sounds the same.
- **Halite** with the Harsh band on in Voice: it lets go in steady noise longer than a second. An automated
  Stereo may change a few milliseconds earlier.
- **Cerulean** sounds the same, but reports another length: a render that goes by it can come out longer, or up to
  6 s shorter with Echo at low Repeats.
- **Mulberry** on Bucket with Compander on, in a host whose buffer is not a multiple of 32 samples: the echoes
  fade as they do at every other size.
- **Calcite:** a Tap you had taken out of its slot in 0.2.0 comes back once more; empty the slot again and save.

Typing "4,500" for a value in dB now means 4500 in Halite, Calcite and Galena, as in the other plugins: type "4,5".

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

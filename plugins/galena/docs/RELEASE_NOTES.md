# Galena release notes

## 0.2.1

- **Shift during a drag** of a Ceiling line no longer makes the value jump. Press it or let it go at any
  time: the drag goes on from where the line is.
- **On a touch screen,** a second finger no longer takes over the line or knob you are dragging.
- **Typed values:** in your host's parameter list, Mode takes its names in any case, and text that is no
  mode leaves it where it is instead of choosing Hard. A comma before exactly three digits now separates
  thousands, as in the other plugins, so type "4,5" or "4.500" for 4.5 dB, not "4,500".
- **Units show once:** REAPER, and any other VST3 host that adds the unit itself, showed it twice in its
  own parameter list ("0.0 dB dB").
- **Opening a session is safer** in hosts that do it in the background.
- **On Linux, the host's keys work again** after a click into the window: Space starts and stops the
  song. Keys the plugin has no use for used to go nowhere.
- **LV2 on Linux:** in rare cases, adding or removing the plugin could crash the host. REAPER also
  showed every control you had not touched as 0 in its own parameter list; the sound was right.
  A second render now starts from silence, like the first: it could carry over the end of the one before.
- Presets and sessions load as before.

## 0.2.0

- **The manual in the plugin.** Where the manual says more than a control's help card, the card ends
  in **Manual › F1**: press **F1** (or right-click the control › *<Name> in the manual*) and it grows
  into the control's part of the manual. **Full manual ↗**, or F1 again, opens it in your browser at
  the version you have installed.
- **Amber in place of blue:** Galena takes the colours every tools-lane plugin shares, Halite's amber.
- Presets and sessions load as before.

## 0.1.0: the first release

Galena is a clipper for making things louder: bring the loudest peaks to 0 dBFS with Input (or let
Learn set it), pull the Ceiling down and it shaves the peaks off at exactly that level, and Auto Gain
takes Input and the Ceiling back off, so the peaks stay where they were and the music gets denser.
How to use it: the [manual](MANUAL.md).

I built it for a friend who was looking for a nice soft clipper.

### What is in it

- **The Ceiling is a guarantee:** no sample of the signal after Input, before Auto Gain and Output,
  is ever above it, in any mode, at any oversampling factor, with either filter. A safety clip at
  the session's rate takes off what the oversampling filters ring past it. Sample peaks, not true
  peaks.
- **Four modes**, each a fixed curve that lands exactly on the Ceiling: **Hard**, a plain hard clip;
  **Soft** (the default), rounding the top 6 dB; **Smooth**, rounding the top 12 dB; **Warm**, Soft
  above and Smooth below, for even harmonics too. Mode changes crossfade over 20 ms.
- **Input** ±24 dB before the clip, and **Learn**: press it, play the loudest part, and Input is set
  so that peak sits at 0 dBFS (one undo step; nothing moves afterwards, so a render sounds as the
  playback did).
- **Auto Gain**, peak-matched: exactly −Ceiling − Input dB after the clip, so the output's peaks land
  where the input's were; with Output at 0 dB they stay at or under −Input dBFS. Off, Input is the
  drive. **Output** ±24 dB after it.
- **Delta:** hear only what the clip removes, at the main output's gain, Auto Gain included, so at a
  low Ceiling it is much louder than the output.
- **Oversampling** from Off to 32×, separately for playing (**Live**, 4× by default) and for offline
  renders (**Render**, 16× by default), with antialiased curves from 2× up and the oversampled rate
  capped at 1.6 MHz. **Filter:** Linear phase (94 samples of latency at 44.1 and 48 kHz) or Minimum
  phase (7 samples). The latency depends on the Filter only, so changing factors or rendering never
  moves anything in time.
- **Idle is identity:** with oversampling Off, nothing over the knee, the Ceiling and Output at
  0 dB and Auto Gain on (or Input at 0 dB), the output is the input, delayed by the latency, bit for
  bit (Hard, Soft and Smooth).
- **The workbench window,** freely resizable from 760 × 420, in a dark and a light theme: a
  scrolling scope with what the clip removes in colour and the Ceiling as two lines you drag, Clip and
  Out meters, the oversampling and the latency in the toolbar, and a help card on every control.
- **Presets:** your own, A/B and undo; no factory presets (the list holds Default). A preset carries
  the sound and the oversampling settings; Delta and Bypass stay as they are.

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2, Standalone | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2, clap-validator 0.4.1 on the CLAP (no failures; one warning, *Known issues*); the Standalone starts and runs. Needs glibc 2.35 or newer (the installer is built on Ubuntu 22.04). Tried in Reaper (VST3, CLAP) |
| Windows x64 | VST3, CLAP, Standalone | built by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU, Standalone | built by CI, unsigned; not yet tried in a host |

Mono or stereo in and out, no side chain. 44.1 to 192 kHz. Install with the Myzel Audio installer
for your system ([Installing](https://github.com/mtunix/myzel-audio#installing)).

### Measured

Through the plugin as a host drives it, at 44.1, 48 and 96 kHz, both filters, every factor and mode:

- zero samples over the Ceiling, on sine sweeps up to 24 dB over it, square waves, impulse trains,
  full-scale noise, music excerpts and an automated Ceiling and Input;
- aliasing before the safety clip, Hard, the worst of 1–15 kHz tones 12 dB over the Ceiling at
  48 kHz: −35.5 dB at 2×, −80.3 dB at 4×, −117.4 dB at 16×;
- with nothing over the knee, oversampled, the level within ±0.0072 dB to 20 kHz; at Off, bit for
  bit;
- Auto Gain exactly −Ceiling − Input dB within 0.000003 dB; every switch (Mode, factor, Filter,
  Auto Gain, Delta, Bypass) at least 97 dB under the programme, an Input sweep 89 dB;
- CPU at 48 kHz stereo on an Intel i9-12900K, Linear phase, Warm: about 1.15 % of one core at 4×,
  3.2 % at 16×; Minimum phase about half that.

### Known issues

- **Sample peak only:** inter-sample (true) peaks can pass the Ceiling. Put a true-peak limiter after
  Galena where a delivery needs one.
- **The safety clip aliases** where the oversampling filters overshoot the Ceiling: on a high tone
  hard-clipped 12 dB over it, −20.7 dB under the tone with Linear phase and −17.4 dB with Minimum
  phase at 44.1 and 48 kHz, at every factor from 2×.
- **Warm on heavy bass** leans on the safety clip, which then hard-clips some of that bass.
- **At the defaults** (Soft, Ceiling 0 dB) anything above −6 dBFS is already rounded; Hard leaves
  everything under the Ceiling alone.
- **Tried in one DAW only**, Reaper on Linux (VST3, CLAP). Windows and macOS are untested by hand.
- **Delta is loud at a low Ceiling:** it carries Auto Gain and is not clipped, so with peaks at
  0 dBFS after Input it passes the input's own peak below a Ceiling of about −6 dB (9.5 dB over it
  at −12 dB). The session saves it, as it saves Bypass.
- **Auto Gain does not measure:** it undoes Input and the Ceiling, so on a bus whose peaks stay under
  the Ceiling after Input it adds gain without clipping. Learn sets Input from the bus's peak.
- Many hosts take up a change of latency (the Filter) only at the next transport stop.
- **clap-validator** gives one warning, not a fault in Galena: a state of random bytes counts as
  loaded, because the CLAP wrapper cannot report that Galena ignored it.

### Credits and licences

- Galena is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The editor embeds **Inter** 4.1 (The Inter Project Authors) and **JetBrains Mono** 2.304 (The
  JetBrains Mono Project Authors), unmodified, under the SIL Open Font License 1.1.
- The gates run on four excerpts from **AlbumDB** (T. McKenzie, E. Moliner, A. Wright; the album
  *Extraordinary* by Tom McKenzie), CC BY 4.0 (`plugins/galena/tests/corpus/ATTRIBUTION.md`); none
  of this material is in the plugin.

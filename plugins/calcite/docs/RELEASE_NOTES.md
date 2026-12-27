# Calcite release notes

## 0.2.1

- **A new Tap in a slot starts at its own level.** With Match on, it used to start at the match of the
  Tap before it, which could be several dB too loud. Now its match glides in once it has been measured,
  after about half a second of sound; until then the difference shows a dash.
- **Any track in REAPER:** the reference no longer breaks up while the song plays. With Switch on a track other than the
  master it could be silent for a fifth of the time, and for half with small buffers. Tap now reports the same 20 ms of latency
  as Switch there, so update both plugins.
- **Loops on Any track:** the reference no longer drops out for 20 ms each time a loop wraps or you jump
  to another place. The mix and the reference both play their last 20 ms out first and stay in step.
- **Loops a little longer than 5.5 s** (at 48 kHz) play the reference to their end. It used to go silent
  for a moment at each wrap. A loop longer than that by no more than a few of your host's buffers can
  still lose a moment ([manual](MANUAL.md#limits-and-known-issues)).
- **A Tap you took out of its slot stays out** when you reopen the session. It used to come back.
- **The loudness reading survives a bad sample.** One broken sample (NaN or infinity) from another
  plugin stopped it for good, and Match with it.
- **On a touch screen,** a second finger no longer takes over the Trim you are dragging.
- **Typed Trims:** a comma before exactly three digits now separates thousands, as in the other plugins,
  so type "4,5" or "4.500" for 4.5 dB, not "4,500".
- **Units show once:** REAPER, and any other VST3 host that adds the unit itself, showed it twice in its
  own parameter list ("0.0 dB dB" on the Trims).
- **Saving and opening sessions is safer,** in Tap and Switch. Some hosts do it in the background; while
  you were editing, that could crash the host.
- **Menus** have the window's own colours and type, in Dark and Light.
- **On Linux, the host's keys work again** after a click into the window: Space starts and stops the
  song. Keys the plugin has no use for used to go nowhere.
- **LV2 on Linux:** in rare cases, adding or removing the plugin could crash the host. REAPER also
  showed every control you had not touched as 0 in its own parameter list; the sound was right.
- **Sessions** load with their slots, Trims and Match as saved. One from 0.2.0 or earlier does not say
  which slots you emptied by hand: a Tap that has no slot in it takes the first empty one when you open
  it. Empty that slot once more and save.

## 0.2.0

- **Reference slots:** Switch holds up to 16 references, one panel each (REF 1, REF 2, …). A new Tap
  takes the next empty slot by itself; the **⌄** on a panel chooses which Tap it plays. Past three,
  the window grows by a panel. Click between any two for the 20 ms crossfade. Each slot has its own
  **Trim**, and the new **Reference** parameter picks the slot Listen plays.
- **Match starts off:** a new Switch plays the reference at its own level until you switch Match on.
  The loudness difference shows either way.
- **Listen is on the arrow keys:** **→** steps from Mix to REF 1, REF 2 and on, **←** back, while
  Switch's window has keyboard focus. Space is your host's again (play and stop); to switch from
  anywhere, map the Listen parameter to a key.
- **The manual in the plugin.** A control's help ends in **Manual ›**: click it, press **F1** over the
  control, or right-click it › *<Name> in the manual*, and the help grows into a card with that
  control's part of the manual. **Full manual ↗**, or F1 again, opens it in your browser at the
  version you have installed.
- **The tools lane's amber** in place of Calcite's paler one, as in Halite and Galena.
- **A 0.1.0 session** opens with its reference and Trim in slot 1, and Match as it was saved. An
  automation lane on Trim needs moving to Trim 1.

## 0.1.0: the first release

Calcite is a reference switch for the master bus, made of two plugins: **Calcite Tap** on a
reference track in your project, **Calcite Switch** last on the master bus. One button plays the
reference alone, without your mastering chain, in place of your mix, matched in loudness. How to
use it: the [manual](MANUAL.md).

I built it for a friend who'd rather press one button than route his project to check a reference.

### What is in it

- **The reference stays on the grid.** It is an ordinary track in your project: it follows the
  transport, loops and seeks with your song, and you edit it with your host's tools. Tap hands its
  audio to Switch by song position, so it stays aligned even where the host processes tracks ahead
  of time (REAPER's anticipative processing) or jumps at a seek.
- **The reference skips your chain.** Tap outputs silence, so the reference never reaches the master
  bus; Switch plays it after your chain, in place of the mix. No routing, no mute.
- **Listen:** Mix or Reference, two large panels with their loudness; a 20 ms crossfade between
  them. Space toggles it while the window has focus; map the Listen parameter for a key anywhere.
- **Loudness match:** both sides measured all the time (BS.1770, the last 30 s of playback), the
  reference levelled to the mix between −24 and +6 dB, gliding so it never pumps. The difference is
  shown whether Match is on or off. **Trim** ±12 dB after it.
- **Several references:** a Tap on each reference track, each with a name; choose one in Switch.
  Up to 16 Taps at once on one computer; two Switches can read one Tap; Taps and Switches pair across
  plugin-host processes on the same computer.
- **Safe to bounce:** while the host renders offline, Switch passes the mix whatever Listen says.
- **On the master bus, or anywhere:** Switch belongs last on the master, with no latency. With your
  chain on a bus track instead, Placement (bottom right) set to Any track makes Switch work there for
  20 ms of latency, which the host compensates. A status, *Tap late*, says when Switch needs it.
- **Transparent on Mix:** Switch's output is its input bit for bit. On Reference with Match off and
  Trim at 0, it is the reference bit for bit.
- **Two small workbench windows,** freely resizable, in a dark and a light theme: Switch with the two
  panels, Reference, Match, Trim and a status line that says why when something is missing; Tap
  with its name, a lamp that says whether a Switch reads it, and a meter of what it sends.

### Formats and platforms

| System | Formats | State |
|---|---|---|
| Linux x86_64 | VST3, CLAP, LV2 | built and tested in this repository; pluginval passes at strictness 10 on the VST3 and the LV2 of both, clap-validator 0.4.1 on the CLAPs with no fault in Calcite (*Known issues*); tried in REAPER 7.85 |
| Windows x64 | VST3, CLAP | built by CI, unsigned; not yet tried in a host |
| macOS (Apple Silicon and Intel) | VST3, CLAP, AU | built by CI, unsigned; not yet tried in a host |

No Standalone: the pair only works inside a host. Mono or stereo in and out. 44.1 to 192 kHz.
Install with the Myzel Audio installer for your system
([Installing](https://github.com/mtunix/myzel-audio#installing)).

### Measured

- In REAPER 7.85 on Linux, anticipative processing on, two seeks during playback: every sample on
  Reference after the first 100 ms was the reference file's at its position, bit for bit.
- The loudness meter reads EBU Tech 3341's test signals 1 to 5 within 0.1 LU at 44.1, 48 and
  96 kHz; after 30 s the reference plays within 0.15 LU of the mix (gate 0.5 LU), on album masters
  and on synthetic programme.
- Every switch (Listen, the Tap, Match, Trim, Bypass) stays more than 95 dB under the programme.
- CPU at 48 kHz stereo on an Intel i9-12900K: Tap under 0.01 % of one core, Switch about 0.05 %
  on Mix and 0.08 % on Reference.

### Known issues

- **Hosts:** tried in REAPER on Linux only: Switch on the master bus, and on a plain track with Any
  track. Bitwig, Ardour and the rest, and Windows and macOS, are not tried yet. Sandboxed hosts (Flatpak on Linux, GarageBand on macOS) may keep the shared memory
  from the plugins: Switch then says *Unavailable* or *No Tap*.
- **Real-time bounces** (a host recording its own output live) are ordinary playback to Switch: set
  Listen to Mix first.
- **The reference plays early** by your mastering chain's latency (a few ms, up to about 100 ms with
  look-ahead and linear-phase plugins). Not heard as a jump between two songs.
- **Tap silences its track even when bypassed,** so the reference never slips into the mix; remove it
  to hear the track the ordinary way.
- **Listen is not saved:** a session always opens on Mix, on purpose.
- **clap-validator** reports, none of them a fault in Calcite: on Switch, three state checks that find
  Listen back on Mix after a reload (the point of not saving it); on Tap, one crash of the validator
  itself (a division by zero for a plugin with no parameters); on both, its denormal timing (it times
  its own making of denormal input against plugins that do almost nothing) and random bytes counting
  as a loaded state (the CLAP wrapper cannot report that the plugin ignored them).

### Credits and licences

- Calcite is free software under the GNU Affero General Public License v3 (`LICENSE`), built with
  [JUCE](https://juce.com) under its AGPLv3 option, with the CLAP extensions for JUCE.
- The windows embed **Inter** 4.1 (The Inter Project Authors) and **JetBrains Mono** 2.304 (The
  JetBrains Mono Project Authors), unmodified, under the SIL Open Font License 1.1.
- The loudness gate runs on two excerpts of album masters from **AlbumDB** (T. McKenzie, E. Moliner,
  A. Wright; the album *Extraordinary* by Tom McKenzie), CC BY 4.0
  (`plugins/calcite/tests/corpus/ATTRIBUTION.md`); none of this material is in the plugins.

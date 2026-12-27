# Agate Sampler manual

Agate is a sampler. Drop one sound and play it, loop it or cut it into slices; drop a folder and
Agate maps it across the keys for you: it finds each file's pitch, stacks the velocity layers by
loudness, loops what sustains and trims the silence. Everything it maps stays in view and editable
in one window: the key map, the groups and their zones, the waveform and the modulation.

It opens the libraries you already have (SFZ, SoundFont, Decent Sampler, Bitwig multisamples),
keeps a sample's speed at every pitch or follows the host's tempo with **Flex**, and sends groups
and zones to nine stereo outputs.

![Agate](screenshots/map-01-default-dark.png)

*The screenshots in this manual show the test instruments of Agate's snapshot tool, built from
openly licensed recordings (VSCO 2 Community Edition, the E-GMD drum recordings, NSynth notes) and
invented file names, not the factory library.*

To install it, use the Myzel Audio installer for your system: [Installing](https://github.com/mtunix/myzel-audio#installing). Your host lists it as **Agate Sampler**, an instrument.

## Quick start

### One sound

1. Insert Agate on an instrument track and open its window. A new instance is an empty instrument
   on the **Map**.
2. Drag one audio file (WAV, AIFF, FLAC or Ogg Vorbis) from your file manager onto the Map and
   release it over **Optimized**. Agate reads the file's pitch, trims the silence, loops it if it
   sustains and opens it in **Quick**.
3. Play. **Classic** plays the sound across the keys from its root key; the root, its fine tune and
   the loop are under the waveform.
4. To cut a drum loop into hits, choose **Slice**: Agate cuts it at its transients and puts one
   slice on each key from C1 up. **Sensitivity** finds more or fewer hits; drag a marker to move a
   cut, double-click the wave to add one.
5. Turn **Flex** on with **Follow tempo** and the loop plays at the host's tempo, its pitch kept.
6. Shape it in the control bar: **Pitch**, the **Filter** and the **Amp envelope**.

### A folder of samples

1. Drag a folder of multisamples (one file per note, perhaps several per note for velocity layers)
   onto the **Map**. Five cards appear while you drag: release it over **Optimized**.
2. Agate finds each file's root key (from the file's header, its name or its pitch, in that order),
   gives each root the keys up to the midpoints to its neighbours, stacks several files on one root
   into velocity layers by loudness, balances their levels, trims the silence and loops what
   sustains. A strip at the Map's top right shows the progress, with **Cancel**.
3. Play. Each zone lights on the Map while it sounds. The new group is selected in the sidebar,
   with its zones listed under its rules.
4. Click a zone to select it, then **Wave** to see its loop and move its markers; drag a zone's
   edges on the Map to change its keys or velocities. Every edit is one undo step.
5. Save it: click the instrument's name in the header, **Save as…**. Agate writes an `.agate` file,
   which refers to the samples where they are and never changes them.

### An instrument you already have

Drag an `.sfz`, `.sf2`, `.sf3`, `.dspreset`, `.dslibrary`, `.multisample` or `.agate` file onto the
Map, or open the **Browser** in the sidebar, find it and press Return. Agate converts it into an
instrument you can edit; what it could not carry over is reported (*Import*). The file itself is
never written to: **Save as…** gives the result an `.agate` of its own.

## The window

![Agate with the Advanced row open, light theme](screenshots/editor-04-advanced-light.png)

From the top: the **header**, the **display toolbar**, the display (one of four views on the left,
the **sidebar** or the view's own panel on the right, the **keyboard strip** under the view), the
**Advanced row** when it is open, the **control bar** and the **status line**.

### Header

From the left: the wordmark and version; the **instrument field** in the centre (‹ › step through
the instruments in its folder; click the name for the menu: the instruments to open, then Save
for a changed instrument of your own, Save as…, Rename… and Delete…, and last **Embed samples in
the session** (*Samples in the session*); a dot after the name means the instrument has changed
since it was opened or saved);
then **A/B** (right-click copies the instrument you hear to the other slot), **undo** and
**redo**, the **voices and memory** read-out and **⚙** (Theme, Window size, Help).

The read-out says how many voices play out of the instrument's limit and how much memory its
samples take now: `10 / 64 · 2.0 MB`. There is no Bypass: an instrument's bypass is the host's.

### Display toolbar

- **Quick · Map · Wave · Mod**, the four views (*Quick*, *The Map*, *The Wave view*,
  *The Mod view*).
- **The breadcrumb**, Instrument › group › zone: the group and the zone in focus. Each step is a
  button that sets *Edit at* to that level; "No zone" when no zone is in focus.
- **Zoom**, the view's range: the Map's keys and velocity zoom, the Wave view's time range, the
  Mod view's slot list, Quick's part of the sound. Hidden where a view has none.
- **Snap**: drags land on whole keys and an 8-step velocity grid on the Map, on zero crossings in
  the Wave view and on a sixteenth grid in Quick. Dimmed where a view does not use it.
- **The sidebar toggle** at the right end shows or hides the right column.

The view, the zooms, Snap and the sidebar are not undo steps; the session remembers them, and an
`.agate` file keeps its own view.

### The sidebar

The right column holds **Groups** (the groups, the rules of the group in focus and its zones:
*Groups and zones*) or the **Browser** (*The Browser*), chosen at its top. Groups is 280 px wide
by default: drag the sidebar's left edge to make it 240 to 480 px wide, double-click the edge to
reset it. The Browser is 360 px wide. The Wave and Mod views put their own panel here instead
(the zone inspector, the envelopes and LFOs); the sidebar toggle hides whichever is shown.

### Keyboard strip

Under the Map and Quick, the keys line up with the columns above them. Keys light while they play
(from MIDI, the host or the strip itself); key switches are in the second accent (orange), the
latched one outlined; a bar over the keys marks the instrument's playable range, and in Slice the
slices' keys. Middle C (MIDI note 60) is **C3**.

Click a key to play it: the lower on the key, the louder (15 % velocity at its top, 100 % at its
foot). Drag across the keys to play each one you cross. With the strip in keyboard focus, Left and
Right move between keys and Space or Return plays the focused one.

### Control bar

What the bar edits depends on **Edit at** (*Edit at*): the whole instrument, the selected groups
or the selected zones. From the left:

- **Edit at** (Instrument · Group · Zone) over the scope chip: the colour and name of what you
  edit, with one line on what that means.
- **Pitch:** **Tune** (Instrument) or **Fine** (Zone), and **Glide**.
- **Filter:** **1 · 2** chooses which of the two filters the bar shows; its type and slope; then
  **Cutoff** (the large knob), **Res** and **Drive**.
- **Amp envelope:** the envelope drawn from its four values, with **A**, **D**, **S** and **R**
  under it.
- **Macros:** as many of the eight as fit, each with the name the instrument gives it.
- **More** at the right end opens the Advanced row.

### Advanced row

Above the control bar when **More** is on: **Level** and **Pan** (at the Edit at level),
**Voices**, **Mode** (Poly, Mono, Legato), **Quality** (Draft, Standard, High), **Preload**,
**Output** and **MPE**. Every control: *Controls*. The session remembers whether it is open.

### Status line and help

On the left, the name of the control under the pointer (or in keyboard focus) and one sentence on
what it does; also an edit's outcome ("Loading", a drop's notes, what a save left out). On the
right, the view's summary (`Matrix · 9 of 24 slots · 1 bypassed`, `Flex · 95 → 120 BPM`) or the
instrument's state: the quality tier, the streaming underruns since the instrument loaded, and
whether every sample was found (`Standard · 0 underruns · all samples found`). While the Browser
previews a file, it says so.

A control's sentence ends in **Manual ›** and an **F1** key (only the key where the line is
short): click it, or press **F1**, and the sentence grows into a card beside the control with its
value, its sentence and its part of this manual (its section, or its row of a table). The links
under *See also* show related sections in the same card; **Full manual ↗**, or F1 again, opens the
section here in your browser. Escape, the ×, or a click anywhere else closes the card (the click
still works: a drag on a knob turns it); moving the pointer away does not. Rest the pointer on
another control and the card moves to it (or closes, where this manual has nothing on it). A
control's right-click menu offers the card too, and **⚙ › Help**'s **Manual ↗** opens this manual.

![The help card grown from the Cutoff knob](screenshots/manual-02-card-row-dark.png)

## Controls

The control bar and the Advanced row. **Tune**, **Glide**, **Mode**, **Quality**, the **Cutoff**
and **Resonance** of both filters, the amp envelope's **A D S R**, **Volume**, **Pan** and the
**Macros** are host parameters at the Instrument level (*Host parameters*); everything else is the
instrument's own data, saved in it.

| Control | Range | Default | What it does |
|---|---|---|---|
| **Edit at** | Instrument, Group, Zone | Instrument | What the control bar and the Advanced row's Level and Pan edit (*Edit at*) |
| **In focus** | | | The scope chip under Edit at: the group or zone the bar edits now, in its colour |
| **Tune** (Instrument) | −24 … +24 semitones, in cents | 0.00 st | Transposes the whole instrument. A host parameter |
| **Fine** (Zone) | −100 … +100 cents | 0 ct | Tunes the selected zones. At Group the Pitch knob is dimmed: a group has no pitch of its own |
| **Root key** | C-2 … G8 | from the drop | The key at which a zone plays at its recorded pitch. Set it in the Wave inspector, the zone list or Quick |
| **Glide** | Off, up to 5 s | Off | How long a note slides from the last one's pitch, in Mono and Legato. A host parameter; dimmed at Group and Zone |
| **Filter** (1 · 2) | 1, 2 | 1 | Which of the two filters the bar shows. They run one after the other |
| **Filter type** | Off, Low-pass, Band-pass, High-pass, Notch, Peak (12 or 24 dB/oct), Ladder | Off | The filter's kind, for the whole instrument at every Edit at level. Ladder is a 24 dB low-pass that saturates as it resonates |
| **Cutoff** | 20 Hz … 20 kHz; at Group and Zone ±120 semitones | 20 kHz; 0 st | Where the filter starts to cut. At Group and Zone an offset in semitones on top of the instrument's. A host parameter at Instrument |
| **Resonance** (Res) | 0 … 100 %; at Group and Zone ±100 % | 0 %; 0 % | How much the filter rings at its cutoff; on Peak, the bell's gain (up to +24 dB). A host parameter at Instrument |
| **Drive** | 0 … 100 %; at Group and Zone ±100 % | 0 % | Saturates each voice before the filters, oversampled; 0 skips it. Costs about four times a plain voice (*Quality and CPU*) |
| **Attack** (A) | 0 … 20 s; at Group and Zone ±20 s | 0 ms | How long a note takes to reach full level. A host parameter at Instrument |
| **Decay** (D) | 0 … 20 s; ±20 s | 500 ms | How long a held note takes to fall to the sustain level |
| **Sustain** (S) | 0 … 100 %; ±100 % | 100 % | The level a held note stays at, linear in amplitude |
| **Release** (R) | 0 … 20 s; ±20 s | 150 ms | How long a note takes to fade after its key is let go. Decay and release never run shorter than 2 ms, against clicks |
| **Amp envelope** | | | The envelope drawn from A, D, S and R at the Edit at level; the full envelope with its curves is Env 1 in the Mod view |
| **Macros** (1 … 8) | 0 … 100 % | 0 % | Eight host parameters the matrix routes to any target: automate one to move what it drives. The instrument names them (*The matrix*) |
| **More** | on, off | off | Shows the Advanced row |
| **Level**, **Volume** | Instrument −60 … +12 dB (−60 is silence); Group −96 … +12 dB; Zone −96 … +24 dB | 0 dB | At Instrument the Volume parameter on every output; at Group and Zone their level before it |
| **Pan** | L 100 … C … R 100 | C | Moves every voice, the selected groups' or zones'. The three add up. A host parameter at Instrument |
| **Voices** | 1 … 256 | 64 | How many voices the instrument plays at once before it takes one (*Groups and zones*, voice stealing). Part of the instrument, not a host parameter |
| **Mode** | Poly, Mono, Legato | Poly | Poly plays chords; Mono one note at a time, the last played; Legato glides between overlapping notes without a new attack. A host parameter |
| **Quality** | Draft, Standard, High | Standard | How cleanly samples are pitched (*Quality and CPU*). Applies to notes started after the change; offline renders always use the best |
| **Preload** | 8 k … 256 k frames | 32 k | How much of each sample's start stays in memory when the instrument streams from disk; an instrument under 1 GiB loads whole and does not stream (*Quality and CPU*, Memory). A setting of this computer, not of the instrument |
| **Output** | Main, Out 2 … Out 9; a zone also Group's | Main; Group's | The stereo output the selected group or zone plays through (*Outputs*) |
| **MPE** | Off, Lower zone, Upper zone, Both zones | Off | Expressive controllers that send each note on its own channel (*MPE and CLAP expression*) |

- **Every edit is one undo step:** a drag from press to release, a burst of wheel or arrow steps,
  a parameter's gesture or an edit of the instrument. Undo and redo take them back in the order you
  made them, parameters and instrument edits alike.
- **Host parameters** are automatable and stored in the instrument (an `.agate` keeps their values,
  Quality excepted). The rest of the instrument is not automatable: route a **Macro** to it.

### Edit at

The instrument holds the values; groups and zones add **offsets** on top of them, in the value's
own unit. **Edit at** chooses which the control bar shows and edits:

- **Instrument:** the host parameters (Tune, Glide, the filters' cutoff and resonance, the amp
  envelope, Volume and Pan) and the instrument's drive and filter types.
- **Group:** the offsets of the selected groups (the focus group's value is shown; a change moves
  every selected group). Cutoff in semitones, resonance and drive added, envelope times in seconds
  added, sustain added. Pitch and Glide are dimmed.
- **Zone:** the same offsets for the selected zones, and **Fine**.

A zone's value is the instrument's plus its group's offset plus its own: an instrument cutoff of
2 kHz, a group offset of +12 st and a zone offset of −12 st play at 2 kHz. Time offsets add
seconds, so a group can give its zones an attack the instrument does not have.

The scope chip names what you edit; the breadcrumb's steps in the toolbar set Edit at too. A
click on a zone (Map, zone list, Wave) puts it in focus. The filter type, the macros and Voices are
the instrument's at every level.

### Mouse and keyboard

| Action | Knobs and fields |
|---|---|
| Drag up or right | Adjust; Shift for fine |
| Mouse wheel, arrow keys | A step; Shift for fine |
| Double-click | Reset to default |
| Alt-, Ctrl- or Cmd-click, Return or a digit | Type a value (`-6`, `440 Hz`, `C3`, `250 ms`) |
| Right-click | Type a value…, Reset to default, *Name* in the manual, and where it has a matrix target, Add modulation to it |
| Delete or Backspace | Reset to default |
| Page Up / Down, Home / End | Big step, minimum, maximum |

A typed number without a unit takes the unit the field shows: `250` in a field showing ms is
250 ms, in one showing s is 250 s; a typed unit stands (`2 s` in a millisecond field is 2000 ms).
A comma works as the decimal point (`2,5`); before exactly three digits it separates thousands
(`1,000 Hz`).
A drag, or a burst of wheel or arrow steps, is one undo step.

**Ctrl/Cmd + Z** undoes, **Ctrl/Cmd + Shift + Z** (or Ctrl/Cmd + Y) redoes; Escape closes the
manual card, then a dialog or a menu. **Tab** moves through every control: the header, the toolbar,
the view, the right column, the keyboard strip, the Advanced row, the control bar. A view takes
the keyboard only by Tab, never by a click, so the keys keep playing what they did. **⚙ › Help**
sums this up.

## Quick

![Quick: a drum loop sliced at its transients, Flex following a 120 BPM host](screenshots/quick-01-slice-dark.png)

**Quick** is for one sound: the waveform large, how it plays, and two LFOs. Under it, it is an
ordinary instrument of one group, so **Open as instrument ›** shows the same sound on the Map with
nothing converted, and an instrument of one sound opens in Quick. An instrument of several sounds
or groups shows a message and *Show the Map ›* here.

The row at the top: the four **modes**, the sound's name, length, rate (and slice count), and the
**Flex** pill (*Flex*). Under the wave: the mode's settings, then the LFOs. Without a sound: "Drop
a sound here, or choose Record to capture one." A drop on Quick replaces the sound (Optimized in
Classic and One Shot, Slice in Slice), as two undo steps: clearing the old sound, then the drop.

Switching modes never loses anything: Slice keeps the plain sound aside and Classic keeps the
slices aside, so Slice → Classic → Slice gives back the same slices with their edits. Each switch
is one undo step.

The **waveform** draws the sound to its own peak (at most 24 dB up, so a quiet break still reads).
The **zoom** (toolbar: Whole, ½, ¼, ⅛) centres on the selected slice or the loop; the wheel scrolls.
The ruler counts bars and beats when the sound has a tempo, else seconds. Click a slice to select
it and hear it while the button is held; Return plays the selection, Left and Right walk the slices.

### Classic

The sound across the keys from its root key, held while the key is held. The wave shows **Start**,
**End** and the **loop** (the loop's crossfade in a stronger wash); drag any of them.

| Setting | Range | What it does |
|---|---|---|
| **Root** | C-2 … G8 | The key that plays the sound at its own pitch. Type a note (`F#2`) or drag |
| **Fine** | −100 … +100 ct | Tunes the sound in cents |
| **Loop** | Off, Forward, Reverse, Alternate | How the held sound repeats between the loop markers. Turned on with no loop set, it loops the sound's second half |
| **Crossfade** | 0 … 1 s, at most the loop's length | Blends the loop's end into its start so the seam does not click |

### One Shot

The sound plays from start to end whatever the key does, with fades. Classic and One Shot share the
sound: switching between them changes only this.

| Setting | Range | What it does |
|---|---|---|
| **Root** | C-2 … G8 | The key that plays the sound at its own pitch |
| **Fine** | −100 … +100 ct | Tunes the sound in cents |
| **Fade in**, **Fade out** | 0 … 4 s, inside the sound | Raised-cosine fades at the start and the end. Drag their square handles at the wave's top |
| **Direction** | Forward, Reverse | Plays the sound forwards, or backwards from its end |

### Slice

The sound cut into slices, one per key from the **Start key** up. Each slice is a zone of its own.

| Setting | Range | What it does |
|---|---|---|
| **Slice by** | Transients, Beats, Equal divisions, Manual | Where the markers go: at the hits, on a beat grid, in equal parts, or by hand. Manual keeps the markers as they are |
| **Sensitivity** (Transients) | 0 … 100 % | Higher finds quieter hits, lower keeps only the loudest. Applied when you let go |
| **Every** (Beats) | 1/4 … 1/32 | The note value a marker falls on, at the sound's tempo; markers move to a hit within 30 ms |
| **Slices** (Equal divisions) | 2 … 64 | How many equal parts |
| **Start key** | C-2 … G8 | The key of the first slice (default C1); the others follow upwards. A start that would push a slice past G8 is refused |
| **Keys** | Chromatic, White, Black | Which keys the slices take |
| **Playback** | Gate, To end | Gate stops a slice when its key is released; To end plays it out |
| **Fade in**, **Fade out** | 0 … 50 ms, each at most half the slice | Short fades at each slice's start and end, against clicks (defaults 1 ms and 5 ms) |

**By hand:** drag a marker to move it (Snap puts it on the sixteenth grid of the sound's tempo);
double-click the wave to add a marker; Alt-click a marker, use its right-click menu or press Delete
on the selected slice to remove one. Each is one undo step, and the method becomes Manual. A slice
keeps its own edits (level, pan, output, offsets, fine tune, Flex) when the set is cut again.

Each slice's tag names its number and key (`6 F1`). At most 128 slices; slices past G8 are left
out with a note. A fresh slice set has Flex off, set to follow the tempo the sound was found to
have (from its header, a "95 bpm" in its name, its length, else the host's; *Flex* has the rule).

### Record

Records the plugin's audio input into a new sound that lands in **Classic**.

| Setting | Range | What it does |
|---|---|---|
| **Record** | a button | Starts the take (or waits for the threshold); Stop ends it |
| **Start** | Now, Threshold | Now starts at once; Threshold waits for either channel to reach the threshold and keeps the 10 ms before it |
| **Threshold** | −90 … 0 dBFS | The input level that starts a take (default −40 dB) |
| **Longest take** | 1 … 300 s | A take stops by itself after this long (default 60 s) |
| **Input** | a meter, −60 … 0 dB | The level arriving at the input, with the threshold marked; under it what the recorder is doing ("Waiting for −40 dB", "Recording 3.2 s") |

- **The input is the plugin's second input, named Record**, which hosts leave off: turn it on in
  the host's routing for the track (in the Standalone, in its audio settings). With it off, Quick
  says so and Record does nothing.
- The take is a 32-bit float stereo WAV in a `Recordings` folder beside the instrument's `.agate`,
  or in `~/Music/Agate/Recordings/` for an instrument not saved yet. Its root key comes from its
  pitch (C3 when none is found, with a note). An instrument of one sound has it replaced; any
  other gets a new group "Recording".
- The take's memory is reserved when you press Record (60 s at 48 kHz stereo is 23 MB) and freed
  when it is written. A change of the host's sample rate ends the take there.

### The LFOs in Quick

Two rows, LFO 1 and LFO 2, each a slot of the matrix seen simply:

| Setting | Range | What it does |
|---|---|---|
| **Shape** | Sine, Triangle, Saw up, Saw down, Square, Sample and hold, Smooth random | The wave the LFO moves in |
| **Rate** | 0.01 … 100 Hz | How fast it moves; editing it here turns tempo sync off |
| **Target** | Off, Pitch, Cutoff, Level, Pan | What it moves; "· wheel" when the mod wheel scales it (the default for LFO 1 on Pitch: vibrato on the wheel) |
| **Amount** | ±24 st, ±96 st, ±24 dB, ±100 % | How far it moves its target, either way, in the target's unit |

Quick edits the first matrix slot whose source is that LFO, and adds one when you choose a target
and there is none. Everything else about the LFOs (delay, fade, sync, phase) and every other slot is
in the Mod view.

### Drag MIDI and Open as instrument

**Drag MIDI** (Slice): drag the button onto a track in your host and you get the slices' pattern
as a MIDI clip, one note per slice at its place in the sound (a type 0 MIDI file, 960 PPQ). Where
the host takes no file drops from plugins, drop it on the desktop first. A click only says to drag
it.

**Open as instrument ›** shows the same sound on the Map, its group selected: from there every
zone and rule is yours to edit. It changes nothing and is no undo step. The instrument opens in
Quick again as long as it holds one sound.

## The Map

![Dropping 12 files on the Map: the five targets](screenshots/map-06-drop-many-dark.png)

Every zone over the keys (across, the keyboard strip's own) and the velocities (up, 127 at the
top). A zone is a rectangle in its group's colour, its root key a tick at its foot; each group's
number sits on a chip at a free corner of its zones, every few zones. A zone **lights** while a
voice plays it. A zone whose sample is missing is hatched with a dashed edge.

- **Select:** click a zone (the smallest under the pointer); Shift, Ctrl or Cmd adds or removes; drag on
  an empty spot to select what the band touches; a click on an empty spot clears. The focus zone
  carries four handles and a chip with its root, fine tune, keys, velocities and name; the status
  line names the zone under the pointer.
- **Drag an edge** to change the selected zones' keys or velocities by the same amount; **drag
  inside** to move them (the root moves with the keys; Shift keeps one axis); **Alt-drag** copies
  them into their groups. With Snap, a velocity edge snaps to another zone's edge within 6 px, else
  to steps of 8. Keys are always whole.
- **Keys** (the Map in focus, by Tab): the arrows move the selected zones a key or a velocity step
  (Shift moves their upper edges instead), Page Up and Down move the focus, Ctrl/Cmd+A selects every
  zone, Return or a double-click plays the focus zone's root, Escape clears the selection.
- **Right-click:** *Stack the zones* (on the focus zone's keys, in equal velocity layers, the
  softest lowest), *Spread the zones* (across the keys to the midpoints between their roots, or a
  key each when they share one root), *Select the group's zones*, *Fit the zones*, *All keys*.
- **Zoom** (toolbar): All keys, Fit the zones, C0 – B6, C1 – B6, C1 – B4, C2 – B5, and Velocity ×1
  to ×8. A new session shows C0 – B6; an instrument you open shows the zoom it was saved with (All
  keys for one that never had one, the factory instruments among them). Ctrl or Cmd and the wheel zoom the keys by an octave at the pointer, Shift and
  the wheel scroll them, Alt and the wheel zoom the velocities, the wheel alone scrolls them.

Narrow zones lie over wide ones, so a layer under a wide zone stays visible and clickable. An
empty instrument says "Drop samples or a folder here, or send files from the Browser."

## Dropping files

Drag audio files or a folder onto the Map (from the file manager, a host that drags audio, or the
Browser) and five targets appear as cards, each saying what it will make ("12 keys", "1 key,
12 layers"). Release over one to map the files; release anywhere else and nothing happens. The
drop lands in a new group named after the files' folder, or fills the empty instrument's group,
as one undo step.

| Target | What it does | Analysis |
|---|---|---|
| **Chromatic** | One key per file from C1, in natural name order ("Kick 2" before "Kick 10"); each root is its key; the loops the file headers carry | none: the headers only |
| **Optimized** | Finds each file's root key, gives each root the keys up to the midpoints to its neighbours, stacks several files on one root into velocity layers by loudness, balances the stacks' levels to −12 LUFS keeping each stack's balance, trims silence, loops what sustains | root key, loudness, crop, loop |
| **Velocity stack** | Every file on one key (C3), split into velocity layers by loudness | loudness |
| **Slice** | One file cut at its transients, one slice per key from C1; an empty instrument opens in Quick's Slice | onsets |
| **Zone per note** | One long file of single notes split at each note, each zone on its own root key, repeated notes as velocity layers or round robin | onsets, then root key per note |

- **A folder** becomes its audio files, subfolders included, in natural order, at most 2048 (with a
  note). Slice and Zone per note take one file: for several, or a folder, they are dimmed.
- **An instrument file** dropped alone (an `.agate`, SFZ, SoundFont, Decent Sampler or Bitwig file)
  shows "Open *name*" and opens it on release, as the Browser does.
- **Under the cards**, the order the root key and the layers are read in: *File header › File name
  › Analysis* and *File header › File name › Loudness*.
- **The originals are never changed:** crops, loops and levels are the zones' own settings.
  Files Agate cannot read are skipped with a note.
- **Cancel** on the progress strip stops the drop: nothing is added and there is nothing to undo.
- A file dropped on **Quick** replaces its sound (*Quick*).

## Analysis

Agate analyses on drops, on *Send to* from the Browser and on demand in the Wave inspector, always
on a worker thread: the sound never stops, and a running analysis never blocks an edit. Every
result is an ordinary setting you can change, and a result whose setting you edited meanwhile is
left as you set it (the status line says how many). Results are cached on disk by each file's
fingerprint, so a file dropped again is not analysed again.

- **Root key and fine tune.** Three sources, tried in order: the file's header (a WAV `smpl` or
  `inst` chunk, an AIFF `INST`), its name (`C3`, `F#2`, `60`, `060`; a number next to a tempo, take
  or copy word is never a root, and a lone number needs a numbered set or the analysis to agree),
  then its pitch, tracked over the stable part of the note with an octave check. Libraries differ on
  which C is C3: with three or more files whose pitch is clear, the pitch decides which octave the
  names mean; with eight or more, also where the names are whole octaves off (the status line says so). So
  select the whole set for Find root, not a few of its zones. The fine tune
  comes from the header or the measured pitch. A file no source answers keeps C3 (or its current
  root on demand).
- **Velocity layers.** Files on one root are sorted by their loudness (integrated, weighted to the
  attack) and given velocity ranges in that order, softest lowest.
- **Auto-loop.** For a file that sustains (a stable part of at least 0.3 s whose level falls by at
  most 6 dB, and no longer tail after it), the loop that matches best near the end of the stable
  part, longer loops preferred, with a crossfade matched to how alike the two sides are
  (*Correlated*). A loop from the file's header wins; a decaying note (a piano, a guitar) is not
  looped. **Auto-loop** in the inspector, pressed again, takes the next candidate.
- **Crop.** The silence before and after the sound, by a threshold relative to the file's peak,
  with 1 ms fades. *Crop…* in the inspector can also write the audible part as a new file.
- **Normalise.** Sets a zone's level so it plays at −12 LUFS integrated (within 0.1 LU, up to
  +24 dB). Optimized gives each velocity stack one gain, from its loudest layer, so the layers keep
  their balance; *Normalise* in the inspector sets each selected zone on its own.
- **Slicing.** Transients by an onset detector (SuperFlux) at the chosen sensitivity, or beats and
  equal divisions snapped to hits within 30 ms.

How well it does, measured on recordings it was never tuned on: *Measured*. Organs and other
sounds whose strongest partial is an octave over their key may be placed an octave low
(*Limits and known issues*): check a drop's roots by ear.

## The Wave view

![The Wave view: a zone's loop, its seam and the Auto-loop candidates](screenshots/wave-01-loop-dark.png)

The zone in focus (from the Map, the zone list or the breadcrumb), its audio and every marker on
it; with no zone in focus, the last one shown. Under the waveform, the **loop seam** and the
**Auto-loop candidates**; on the right, the zone's **inspector**. Every edit is the shown zone's
alone and one undo step, named in the history ("Move loop end").

The waveform is drawn to the file's peak (at most 24 dB up); zoomed in past its bins it shows the
samples themselves. Every voice playing the zone draws its playhead as a dashed line.

- **Zoom and scroll:** Ctrl or Cmd with the wheel zooms at the pointer, the wheel scrolls, a drag
  on empty canvas pans, a double-click toggles the whole file and the zone. The toolbar's zoom
  reads the range shown ("0.7 – 3.0 s") and offers Whole file, The zone, The loop, Zoom in and
  Zoom out; + and − zoom, Home shows the whole file.

### Markers

All markers are in the accent colour, each with a chip that says where it is. Drag any of them
(Shift moves a fifth as far; Alt skips the snap). With **Snap** on, Start, End and the loop points
land on the nearest zero crossing within 8 px or 1 ms.

| Marker | What it does |
|---|---|
| **Start**, **End** | Where the zone starts and stops playing; outside them the file is dimmed |
| **Loop start**, **Loop end** | The loop, a light wash between them. A moved loop is taken at the next pass |
| **Loop** (the chip) | Drag the loop's chip to move the whole loop, its length kept |
| **Loop crossfade** | A stronger wash before the loop end, with a square handle at its foot: how long the loop's end fades into the audio before its start |
| **Fade in**, **Fade out** | Raised-cosine ramps with square handles at the top |
| **Anchor** | The triangle at the foot: the frame that lands on the beat under Flex's Follow tempo |

The rules keep the zone playable: at least 16 frames in the zone and in the loop, the loop inside
the zone, the crossfade no longer than the loop or the audio before it, the fades inside the zone.
From the keys (the waveform in focus, by Tab): Up and Down choose a marker, Left and Right move it
to the next zero crossing with Snap on (else a pixel; Shift a frame). A burst of keys is one undo
step.

### Loop seam and Auto-loop

**The loop seam** shows ±12 ms around the loop's end over the same around its start (dashed), the
crossfade shaded before the seam, and the **seam error**: how unlike the two sides are, in dB
(10·log10 of one minus their correlation over ±10 ms; lower is better). It is the measure Auto-loop ranks by. A zone without a loop says so.

**Auto-loop candidates** lists the loops the analysis found in the zone, best first, with their
seam errors; the loop in use is marked. Click one (or choose with Up and Down, which preview it on
the waveform, and press Return) to loop on it: forward, with the correlated crossfade, *Play to end
on release* kept. One undo step.

### The inspector

The zone's name with its file's rate and depth, then its settings, top to bottom. A missing or
changed sample is named under the title with **Relink…** (*Missing samples and relink*); the
actions are off while the zone has no audio.

| Setting | Range | What it does |
|---|---|---|
| **Root** | C-2 … G8 | The key at which the zone plays its audio at its own pitch |
| **Tune** | −100 … +100 ct | Fine tuning of the zone |
| **Keys** | lowest to highest key | The keys the zone plays on (note names or numbers) |
| **Velocity** | 1 … 127 | The softest to the hardest velocity the zone plays at |
| **Level** | −96 … +24 dB | The zone's level, on top of its group's |
| **Pan** | L 100 … R 100 | The zone's place, on top of its group's pan |
| **Output** | Group's, Main, Out 2 … Out 9 | The output the zone plays through, or its group's |
| **One shot** | on, off | Plays the zone from start to end whatever the key does, without its loop |
| **Loop** | Off, Forward, Alternate, Reverse | How the zone loops while the key is held; dimmed under One shot |
| **Crossfade** | 0 … 2 s, at most the loop's length | How long the loop's end fades into the audio before its start |
| **Crossfade shape** | Equal gain, Equal power, Correlated | Equal gain for material alike at both ends, equal power for unrelated, Correlated matched to the seam as Auto-loop measured it |
| **Play to end on release** | on, off | After the key is let go, the zone leaves its loop at the next pass and plays on to its end |
| **Snap to zero crossings** | on, off | The same switch as Snap in the toolbar |
| **Auto-loop** | a button | Finds a loop in the zone's sustain; pressed again it takes the next candidate ("Next loop") |
| **Crop** | To the audible part, To a new file | Cuts the zone to its audible part with 1 ms fades; or writes that part, fades baked in, as a WAV beside the instrument (`<name> Cropped/`) that the zone then plays. A sample inside a pack, a library or a SoundFont can only be cropped to its audible part |
| **Normalise** | a button | Sets the zone's level to −12 LUFS integrated |
| **Find root** | a button | Sets the root key and tuning from the file's header, its name or its pitch, in that order |

Flex, its type, Follow tempo and Speed are in the inspector too: *Flex*. The analysis buttons run
one job each in the background, with the progress on the button; one undo step when it lands.

## Groups and zones

![The Map, light theme: three groups in the sidebar, the rules and zones of the one in focus](screenshots/map-01-default-light.png)

An instrument is **groups** of **zones**. A zone is one region of one audio file on a range of keys
and velocities; a group holds zones and the **rules** that decide whether they play. The sidebar's
**Groups** mode lists them, top to bottom: the groups, the rules of the group in focus, the zones of
the selected groups.

| Column | What it shows | What it does |
|---|---|---|
| **Number** | The group's number and colour, as the Map draws its zones | A dot beside the name while one of its voices sounds |
| **Name** | The group's name | Double-click, F2 or Return renames it; right-click for Add group, Duplicate, Rename…, Delete, Mute, Solo |
| **Keys** | The keys its zones cover | Drag up or down to move every zone of the selected groups along the keyboard, roots and all |
| **Velocities** | The velocities its zones cover (from 300 px wide) | Drag up or down to move the selected groups' velocity ranges |
| **Mute** (M) | on, off | Silences the group, or every selected group if it is one of them |
| **Solo** (S) | on, off | Plays only the soloed groups |

- **Select:** click; Shift selects a run, Ctrl or Cmd adds or removes; the arrows move, Shift extends;
  Ctrl/Cmd+A selects all. **+** at the top adds an empty group after the one in focus; **Delete**
  removes the selected groups; **Ctrl/Cmd+D** duplicates them.
- **The order** of the groups is the order they are tried and numbered. A click on a column's
  header sorts the list's view (again reverses it), never the instrument.
- **Several groups selected:** a rule's change applies to every one of them (they all get the
  value chosen); a drag moves each by the same steps.
- **Voices:** beyond the instrument's **Voices**, or a group's **Voice limit**, Agate takes a voice
  in this order: released voices, the quietest first; then voices held longer than 50 ms, the
  quietest first; then the oldest. The taken voice fades out over 6 ms.

### Group rules

The group in focus's rules, under its name. **+ Rule** adds a key switch, a controller range, a
choke, or a round robin chain of the selected groups. Click a rule for its menu. A group plays
only when every rule it has passes.

| Rule | Values | What it does |
|---|---|---|
| **Trigger** | Note on, Release, First note only, Legato only | When the group plays: at the note-on, at the note's release (a release sample, played to its end), on the first note of a phrase, or only on a note played while another is held. *Release at key up, pedal or not* ignores the sustain pedal |
| **Key switch** | a key range; Last key pressed, While a key is held, While no key is held, Previous note | Plays the group while the switch is in force (*Key switches*) |
| **Controller range** | a CC and a range 0 … 127; up to four | Plays the group while that controller's value is inside the range |
| **Round robin** | Off, a chain; In order or At random; a position | Takes turns with the other groups of its chain (*Round robin*) |
| **Choke** | a class 1 … 16; the classes it is stopped by; a fade or its release | A note in this group's class stops the groups it chokes (*Choke*) |
| **Voice limit** | No limit, 1 … 256 | The most voices the group plays at once; beyond it, it takes its own (the order above) |
| **Output** | Main, Out 2 … Out 9 | The stereo output the group plays through (*Outputs*) |
| **Crossfade** | Equal power, Linear, Linear dB; moved by Velocity, Mod wheel, Expression, another CC, or a macro | How overlapping zones fade into each other and what moves between them. With a controller or a macro every layer of the key plays and the source morphs between them (the mod wheel across dynamic layers) |

Typed values (a key range, a controller's range, a voice limit) go through a small dialog. Key
switch, controller ranges and choke show only when set.

### Round robin

A **chain** of groups takes turns, one group per note: select the groups (two or more, up to 16)
and choose **+ Rule › Round robin chain**; they get positions 1, 2, 3 … in list order.

- **In order** cycles through the positions, counted per key, so a kick does not move the snare's
  turn. **At random** picks a position at random, never the one just played.
- Several groups may share a position (they play together). A note that reaches no group of the
  chain does not move it on.
- Imported instruments may also bring round robin among the zones of one group, and random
  ranges (SFZ's `lorand`, `hirand`); they play as imported.

### Key switches

A **key switch** is a key that selects groups instead of playing: an articulation switch. Give each
articulation's group a key-switch rule with its key (or range) and a mode:

- **Last key pressed:** the group plays while the last switch key pressed is in its range. It
  latches until another switch is pressed, and the instrument saves the latched one.
- **While a key is held**, **While no key is held:** the group plays while a key in its range is
  down, or while none is.
- **Previous note:** the group plays when the previous note's key was in its range (a legato
  articulation).

Switch keys never sound. The keyboard strip shows them in orange and outlines the latched one.

### Choke

A **choke** stops one group's notes when another's start: a closed hi-hat stops the open one, not
the other way round. A group has a **class** (1 … 16) and the classes it is **stopped by**. A note
that starts in a group of class *c* stops the sounding notes of every group stopped by *c*, over
6 ms, or into their release with *Stopped into its release*. A group stopped by its own class
chokes itself: each new open hi-hat stops the last one.

### Outputs

Agate has a stereo **Main** output and eight stereo auxiliaries, **Out 2** to **Out 9** (Out 2
counts Main as the first). A group plays through its **Output** (the rule, or the Advanced row at
Group); a zone through its group's, or its own (the Wave inspector, or the Advanced row at Zone).

- Hosts leave the auxiliaries off: turn them on in the host (in Reaper the plugin's I/O, in Bitwig
  the device's chains, in Ardour the plugin's outputs) to give each one its mixer channel. A CLAP
  host always gets all nine.
- **A zone routed to an output the host has off plays through Main**, so a kit is never silent for
  want of a routing. Turning the output on moves the sounding voices to it at the next block.
- Volume and the MIDI volume (CC 7, 11) apply to every output.

### Zones

The zones of the selected groups (with several groups shown, each row starts with its group's
number):

| Column | What it shows | What it does |
|---|---|---|
| **Name** | The zone's name, or its sample's; a missing sample with a crossed box and "(missing)" | Double-click or Return plays the zone at its root key; Delete removes the selected zones |
| **Root** | The zone's root key | Drag up or down to move the selected zones' roots together |
| **Keys** | The zone's key range | Drag up or down to move the selected zones along the keyboard, roots and all |
| **Velocities** | The zone's velocity range (from 290 px wide) | Drag up or down to move the selected zones' ranges together |

Click, Shift and Ctrl or Cmd select as in the groups list. A drag moves every selected zone by the same
steps (6 px a step, up raises), clamped so none leaves the keyboard or 1 … 127. The zone list, the
Map and the Wave view share one selection: a zone selected in one is the focus in all three.

## The Mod view

![The Mod view: the matrix and Envelope 2](screenshots/mod-01-matrix-dark.png)

The **matrix** on the left, one row per slot; on the right, the panel with the three **envelopes**
and four **LFOs** (tabs Env 1 … LFO 4), shown when the sidebar toggle is on. A slot whose source,
Via or target is an envelope or an LFO shows it in the panel when you click the row. The envelopes
and LFOs are the instrument's; groups and zones change them through the control bar's offsets.

### The matrix

Up to 24 slots, each **Source → Target × Amount**, scaled by a **Via**:

| Part | What it does |
|---|---|
| **Slot on** (the dot) | Switches the slot off and on without losing its settings; hollow while bypassed, the row dimmed |
| **Source** | What moves the target, with a small picture of it (an envelope's shape, an LFO's wave, the source's curve). Click to choose |
| **Target** | What the slot moves (*Targets*), for every voice or for one group (a swatch with the group's name). Click to choose |
| **Amount** | How far the source moves the target at its full value, in the target's unit, either way from the middle. Drag, scroll or type it; the travel is finer near zero |
| **Via** | A second source that scales the amount: the slot moves its target by the amount at Via's maximum and by *Amount at Via minimum* at its minimum |
| **Amount at Via minimum** | The amount while Via is lowest ("from +7.2 st"); shown only with a Via |
| **Slot menu** (⋯) | Invert the source, the source's curve (Linear, Slow start, Fast start, Switch), invert or remove Via, Applies to (all voices or one group), Duplicate, Clear |
| **Add slot** | Adds an empty slot at the end, up to 24 |

- **Add modulation:** right-click any knob or field in the control bar, the Advanced row, the Wave
  inspector or the Mod panel and choose *Add modulation to* its target: a new slot with that
  target opens here, selected. At Group or Zone the slot applies to the focus group. A macro has
  none (it is a source).
- A new instrument has three slots, at amount 0: Env 2 → Filter 1 cutoff, LFO 1 → Pitch via the mod
  wheel, Velocity → Filter 1 cutoff. Quick's LFOs edit the first slot of each LFO.
- Changing a slot's target keeps the amount's share of the target's limit.
- **Macros** carry the names the instrument gives them ("Macro 1 · Brightness"); rename them by
  saving them in the instrument (an imported library brings its own).
- The toolbar's zoom reads "9 of 24 slots" and jumps to a slot; the status line counts the
  bypassed ones.

### Sources

| Source | Range | Per |
|---|---|---|
| **Velocity**, **Release velocity** | 0 … 1 | note; release velocity is 0 until the key is let go |
| **Key** | −1 … +1 | note: (key − C3) / 60 |
| **Random** | 0 … 1 | note, drawn at the note-on |
| **Env 1**, **Env 2**, **Env 3** | 0 … 1 | voice |
| **LFO 1** … **LFO 4** | −1 … +1 | voice, or the instrument for a global LFO |
| **Pitch bend** | −1 … +1 | instrument |
| **Mod wheel** | 0 … 1 | instrument (CC 1, with CC 33 as its fine part) |
| **Aftertouch** | 0 … 1 | instrument (channel pressure) |
| **Note pressure** | 0 … 1 | note: poly aftertouch, MPE pressure or CLAP pressure |
| **Note slide** | 0 … 1, from 0.5 | note: MPE's CC 74 or CLAP brightness |
| **Note expression**, **Note vibrato** | 0 … 1 | note: CLAP's expression and vibrato |
| **CC** 0 … 127 | 0 … 1 | instrument |
| **Macro 1** … **8** | 0 … 1 | instrument; per note with CLAP per-note modulation |
| **Constant** | 1 | for an offset scaled by a Via |

Controllers are smoothed (5 ms, bend 2 ms, macros 10 ms), so a stepped CC does not zipper.

### Targets

Each target adds the slots' amounts, in its unit, to its value, and the result stays in its
range. Times and rates (*octaves*) multiply: +1 doubles, −1 halves; the read-out shows the factor
("×2.00").

| Target | Unit and limit | Result |
|---|---|---|
| **Pitch** | semitones, ±96 (cents under one) | — |
| **Sample select** | velocity steps, ±127 | picks another velocity layer at the note-on |
| **Sample start** | share of the reach, ±100 % | later start at the note-on; the reach is the zone, at most 20 s |
| **Loop position** | loop lengths, ±1 | moves the loop, at its next pass |
| **Loop length** | octaves, ±1 | ×0.5 … ×2 from the loop start, at the next pass |
| **Filter 1 cutoff**, **Filter 2 cutoff** | semitones, ±120 | 20 Hz … 20 kHz (at most 0.45 × the sample rate) |
| **Filter 1 resonance**, **Filter 2 resonance**, **Drive** | %, ±100 | 0 … 100 % |
| **Filter blend** | %, ±100 | how much of filter 2 is heard |
| **Amp level** | %, ±400 | gain 0 … ×4 |
| **Volume** | dB, ±96 | −96 … +24 dB |
| **Pan** | L/R, ±2 | L 100 … R 100 |
| **LFO 1 … 4 rate** | octaves, ±5 | 0.01 … 100 Hz |
| **LFO 1 … 4 depth** | %, ±200 | 0 … 2 |
| **Env 1 … 3 delay, attack, hold, decay, release** | octaves, ±5 | the stage's range |
| **Env 1 … 3 sustain** | %, ±100 | 0 … 100 % |
| **Glide** | octaves, ±5 | 0 … 5 s |
| **Flex speed** | octaves, ±2 | the zone's Speed times ¼ … 4 |

Key tracking of a filter is a slot: Key → Filter 1 cutoff at +60 st follows the keyboard 100 %.
Sample select and sample start take their sources at the note-on.

### Envelopes

Three envelopes, each delay, attack, hold, decay, sustain, release (DAHDSR). **Env 1** is the
amplitude: its attack, decay, sustain and release are the host's Amp Attack, Decay, Sustain and
Release (the control bar's A D S R), so dragging them is the parameter's gesture. Env 2 and Env 3
are free for the matrix.

| Control | Range | Default | What it does |
|---|---|---|---|
| **Delay** | 0 … 10 s | 0 | How long the envelope waits after the note starts |
| **Attack** | 0 … 20 s | 0 | How long it takes to rise to its peak |
| **Hold** | 0 … 10 s | 0 | How long it stays at its peak |
| **Decay** | 0 … 20 s | 500 ms | How long it takes to fall to the sustain level |
| **Sustain** | 0 … 100 % | Env 1 100 %; Env 2, 3 0 % | The level held while the key is down |
| **Release** | 0 … 20 s | 150 ms | How long it takes to fall to nothing after the key is let go |
| **Velocity** | 0 … 100 % | Env 1 100 %; Env 2, 3 0 % | How much softer notes lower the envelope; 0 % ignores velocity |
| **Attack curve** | Slow 100 % … Linear … Fast 100 % | Linear | Fast rises early and eases into the peak; Slow starts gently |
| **Decay curve**, **Release curve** | Slow 100 % … Linear … Fast 100 % | Fast 100 % | Fast falls early and eases in; at Fast 100 % the segment lands exactly on its end without a corner |
| **Velocity curve** (Env 1) | Square, Linear, SoundFont concave | Square | How a note's velocity becomes its level: Square is the common MIDI curve (half the velocity, −12 dB) |

The picture: each segment's time on a log scale, the level at velocity 64 dashed under it. Drag a
ring to set a time (and the sustain, with the decay's ring); drag a segment's dot to bend its
curve; Shift for fine, a double-click resets.

### LFOs

Four LFOs, each running per voice (from the note-on) or once for the whole instrument.

| Control | Range | Default | What it does |
|---|---|---|---|
| **Shape** | Sine, Triangle, Saw up, Saw down, Square, Sample and hold, Smooth random | Sine | The LFO's wave |
| **Rate mode** | Free, Sync | Free | Free runs in hertz; Sync follows the host's tempo in note values (120 BPM without one) |
| **Rate** | 0.01 … 100 Hz; 8 bars … 1/64, dotted, triplet | 5 Hz | How fast it cycles |
| **Runs** | Per voice, Global | Per voice | Per voice starts a new LFO with every note; Global runs one for the whole instrument |
| **Start** | Phase, Random | Phase | Each note's LFO starts at Phase, or anywhere in its cycle |
| **Phase** | 0 … 360° | 0° | Where in its cycle the LFO starts; dimmed for Random or Global |
| **Delay** | 0 … 10 s | 0 | How long the LFO stays silent after a note starts |
| **Fade** | 0 … 10 s | 0 | How long it takes to grow to full depth after its delay |

A global LFO's rate and depth take only instrument-wide sources (the wheel, a macro), since a
voice's source has no single value for it. The picture shows the delay, the fade and two cycles;
right-click it to modulate the rate or depth.

## Flex

**Flex** stretches a zone in time so its speed and its pitch move apart: a drum loop keeps its
tempo on every key, a phrase follows the song's tempo, a sustained note keeps its vibrato's speed.
It is per zone, and per slice in Quick's Slice (the Flex pill sets every slice).

| Setting | Range | Default | What it does |
|---|---|---|---|
| **Flex** | on, off | off | Keeps the zone at its own speed at every key; off, the zone plays as a sample does, faster as it goes up |
| **Flex type** | Rhythmic, Tonal | Rhythmic | Rhythmic keeps attacks tight (drums, slices, speech); Tonal is smoother on sustained notes and chords |
| **Follow tempo** | on, off | off | Plays the zone at the host's tempo instead of its own, its **anchor** on the beat |
| **Speed** | ½×, 1×, 2× | 1× | Half, the same or double speed, pitch kept; also a matrix target (*Flex speed*) |

- **The zone's tempo** comes from the file's header (an `acid` chunk), its name ("95 bpm"), its
  length, or the slice grid. From the length Agate takes a whole tempo between 70 and 180 BPM at which
  the loop is 1, 2, 4, 8 … bars long (another count only when it fits to the sample), the closest to
  120 BPM. A length alone cannot tell half from double time (a loop at 174 reads as 87) or three bars at
  120 from two at 80, so put the tempo in the name: a number there (`Kit Loop 96`) wins when the loop is
  about that many whole bars long. Quick's Flex pill shows it beside the host's: "95.0 BPM
  from its name → 120.0". Without a host tempo (a stopped host that sends none) the zone plays at
  its own tempo.
- **Each Flex voice costs about 1 % of a core**, ten times a plain voice. Agate plays at most
  16 Flex voices at once (part of the instrument), taking among them first when more are asked.
- **Flex adds no latency:** the stretcher's look-ahead is read ahead at the note-on, so a note
  starts with the same timing as without Flex (within 1 ms, measured; *Limits and known issues*).
  That read-ahead is work in the note-on's block: about 0.24 ms a Rhythmic voice and 0.67 ms a
  Tonal one on the development machine, so a chord of many Flex notes at a small buffer can take
  longer than the buffer lasts (*Limits and known issues*).
- **Off is untouched:** a zone with Flex off never passes through the stretcher.
- **Sample rates:** Flex works on files from 1024 Hz to 1048 kHz. A file whose header says anything
  else plays without Flex; the Wave inspector and Quick's status line say so.
- **Render Flex** writes the stretched zone as a new file beside the instrument, which the zone
  then plays as plain audio: no stretcher, no cost, for a zone whose tempo does not change. In
  0.1.0 the editor has no button for it (*Limits and known issues*).

The stretcher is Bungee (MPL-2.0). Nobody has listened to it in Agate yet: the measured figures
are in *Measured*.

## MPE and CLAP expression

- **MPE** (MIDI Polyphonic Expression) gives each note its own pitch bend, pressure and slide.
  Choose the zone your controller sends on in **MPE** (Advanced row): Lower zone (master channel
  1, notes on 2 and up), Upper zone (master 16, notes on 15 and down) or Both. A controller that
  announces its layout (an MPE configuration message) sets it for the session. Per note, the bend
  moves the note's pitch over ±48 semitones; pressure is the *Note pressure* source and CC 74 the
  *Note slide* source. MPE works in every format (VST3, CLAP, LV2 and the Standalone); it is tested
  with generated notes, not yet with a controller.
- **Without MPE**, Agate plays every channel, poly aftertouch is *Note pressure* for its key, and
  the channel bend moves every note by ±2 semitones.
- **CLAP:** in a CLAP host, note expressions reach each note: tuning moves its pitch, volume and
  pan its level and place, and pressure, brightness, expression and vibrato are matrix sources
  (*Note pressure*, *Note slide*, *Note expression*, *Note vibrato*). A host's per-note
  modulation of a macro moves that macro for that note alone. Chokes and note IDs are honoured, and
  Agate tells the host when each note ends. VST3 note expressions are not supported.
- **Pedals:** sustain (CC 64) and sostenuto (CC 66); CC 120 silences everything over 6 ms, CC 123
  releases every note. CC 7 and CC 11 set the volume and CC 10 the pan of every voice.

## The Browser

![The Browser: a folder of samples, three selected, one previewing](screenshots/sidebar-05-browser-dark.png)

The sidebar's second mode: find audio files and instruments, preview them, and load them or send
them to a drop target without dragging. Dragging between programs is unreliable on some Linux
hosts; the Browser always works.

| Part | What it does |
|---|---|
| **Places** | Your folders (a star; right-click to remove one), the factory library's folder, and Recent: the instruments and files you used lately |
| **Add place** (+ Place) | Adds the folder shown to your places, or asks for one |
| **Search** | Searches every place by name, type (`wav`, `sfz`, `instrument`) and root key (`C3`, `F#2`), 200 ms after the last key; empty goes back to the folder |
| **Up** | Opens the folder above this one (Backspace or Left too) |
| **Files** | Everything Agate opens, tagged by type: WAV, AIFF, FLAC, OGG; AGATE, PACK, SFZ, SF2, DS, MULTI. A dot marks a file the instrument plays. Click to select and preview; Shift, Ctrl and Cmd select more |
| **Type** | What the file is: audio or one of the instrument formats |
| **Root** | The root key from the file's header, its name or a cached analysis |
| **Length** | How long the audio plays |
| **Info line** | Length, rate, bit depth and channels, with where the root key and the tempo come from; an instrument's name, presets, groups and zones |
| **Add to** | Adds the selected audio files to the group in focus at their detected root keys (one undo step) |
| **Send to** | Maps the selected files through a drop target, with the same analysis as a drop (*Dropping files*). A click sends to the last target; the caret or a right-click on the files offers the five |

- **Return or a double-click** opens a folder, loads an instrument (asking first when yours has
  unsaved changes, which a new instrument you have not touched never has; a bank or library with
  several asks which), or adds an audio file to the group in focus.
- **Drag** files from the list onto the Map or Quick as from the file manager; past the window it
  becomes an ordinary file drag for the host or the desktop.
- The list, the info lines and the search run in the background: a folder of 10,000 files lists
  while you keep playing. Your places and the Browser's settings are yours, shared by every Agate
  window, not saved with the session.

### Preview

The strip under the files previews the selected file on a voice of its own, outside the
instrument's polyphony, through Main.

| Control | Range | What it does |
|---|---|---|
| **Preview** (play) | a button | Plays the selected file, or stops it. An instrument previews its middle-C zone |
| **Level** | −60 … 0 dB | How loud previews play, whatever the instrument's volume (default −12 dB) |
| **Auto-preview** | on, off | Plays each file as you select it with the keys too |
| **Host tempo** | on, off | Plays a file that has a tempo at the host's tempo, through Flex |
| **Last key** | on, off | Plays the preview at the key you last played instead of its own pitch |

The strip shows the audio file selected or previewing as its waveform, read in the background
(the Wave view's peaks, cached), and its name until the waveform is ready; an instrument shows its
name. A new click, a stop or the host's transport stopping ends the preview. The status line says
what is previewing. The preview never takes or changes a voice of the instrument, and offline renders
play none.

## Formats

### Import

Agate opens these, converts them into an instrument and reports what it could not carry over:

| Format | What comes across |
|---|---|
| **SFZ** (`.sfz`) | The SFZ v1 opcodes and the v2 and ARIA ones free libraries use: mapping, loops, envelopes, filters, rules, key switches, round robin, chokes, controller modulation, `#include` and `#define` |
| **SoundFont** (`.sf2`, `.sf3`) | One preset per instrument (a bank asks which), its zones as groups, generators and modulators mapped to the engine; SF3's Ogg Vorbis samples |
| **Bitwig multisample** (`.multisample`) | Everything the format holds: zones, groups, loops, keys and velocities |
| **Decent Sampler** (`.dspreset`, `.dslibrary`) | Mapping, groups, envelopes, round robin, outputs, key and controller rules; not its own interface, effects or modulators |
| **Agate** (`.agate`, `.agatepack`) | Everything |
| **Audio** (WAV, AIFF, FLAC, Ogg Vorbis) | A drop or a Browser load: root key and loop from the WAV `smpl` and `inst` chunks or the AIFF `MARK` and `INST`, tempo from `acid` |

- **The load report:** anything the importer could not map exactly is listed, grouped and counted
  ("`width`: approximated by pan, 12 regions"): approximated, unsupported (effects, wavetables,
  per-voice EQ, SFZ's v2 LFOs and envelopes), or an error. Nothing unknown is dropped silently.
- **Where a source's groups differ** in something Agate keeps per instrument (an envelope, a
  filter), the importer splits them into one group per combination, named "Strings · 2", "· 3",
  and gives each its offsets.
- **An import is never overwritten:** its file stays as it was; **Save as…** makes an `.agate`.
- Not supported: Logic's `.exs` (planned) and Kontakt's `.nki` (closed and encrypted, never).

### Export

So nothing made in Agate is locked in, the instrument can be written as an **SFZ** (one `.sfz`
beside the samples, or with the samples collected into `<Name> Samples/`) or a **Bitwig
multisample**. Before anything is written, a report lists what the format cannot hold: in SFZ the
drive, parallel filters and the blend, the fourth LFO, matrix slots without an SFZ form, MPE and the
macros' host automation (each macro becomes a MIDI CC); in a multisample everything but the
mapping and the loops. A sample whose file has changed since the instrument found it is left out
and reported, never shipped under the instrument's name.

In 0.1.0 the editor has no command for export (*Limits and known issues*).

### Packs

An **`.agatepack`** is one file holding one or more instruments with their samples (a zip, stored,
not compressed), for sharing. Agate plays samples straight from the pack without unpacking it; a
pack another tool compressed is unpacked once into the cache. The factory library is one. Packs
above 4 GB or 65,535 files are refused (save as a folder instead), and so is any pack whose file
names try to leave it or that Windows could not unpack. Writing a pack has no command in the
0.1.0 editor.

### Missing samples and relink

An `.agate` refers to each sample three ways: by a path relative to the `.agate`, by its absolute
path, and by a fingerprint of its contents (its size and a hash of its first and last 64 KB). On
loading, Agate looks at the relative path, then the absolute one, then the folder moves it
learnt before, then your relink folders, and takes a file only when its fingerprint matches.

- **An instrument always loads.** A zone whose sample is not found is silent and marked (hatched
  on the Map, crossed in the zone list, named in the Wave inspector) and the status line counts
  the missing samples. Saving keeps the original references.
- **Relink** opens wherever a missing sample shows: the status line's count, the Map's and the
  zone list's menus (*Relink n missing samples…*), and **Relink…** on the Wave view's note and in
  its inspector. It lists up to four folders to search (those you searched before, the
  instrument's own and your Browser places); **Add folder** adds one, **Remove** leaves one out.
  **Search** looks through them and every folder inside them, with its progress on the button and
  Stop to cancel (nothing changes then). A file of the same name and size whose fingerprint matches
  is taken; a renamed file is found by its size and fingerprint. Everything found is fixed at once,
  every zone of every sample, as one undo step.
- **A file of the same name whose contents differ** (re-recorded, trimmed) is listed, never taken
  silently: its **Use** takes it, one undo step. **Close**, Escape or a click beside the card ends
  relink, and stops a search still running without changing anything.
- Agate learns a move (`/old/lib/` became `/media/disk/lib/`) and tries it first next time; the
  folders and the moves are remembered on this computer, never in the session.
- **A changed sample**, found where it was but with other contents, is marked *changed* and not
  played until you accept it.
- **Opening the instrument from where its samples are** finds them by their relative paths.

### Samples in the session

A host session holds the instrument (its `.agate` text and where it came from) but not, by default,
its audio: it refers to the samples as an `.agate` does.

- **Embed samples in the session**, the last item of the instrument field's menu, is an instrument
  setting, off by default: ticked, every save of the session carries the samples, so the project
  opens on another computer with nothing to relink. Turning it on or off is a step you can undo,
  and an instrument saved with it on keeps it. The samples are unpacked into Agate's cache when the
  session opens.
- **It applies to every save**, presets included: no plugin format lets Agate tell a project save
  from a preset save. A large instrument makes every save as large.
- **A save that leaves a sample out** (missing, changed or unreadable at its path) still saves,
  referring to that sample's file, and a note names the samples left out (up to four, then "and
  n more"), with **Relink…** while samples are missing. Relink them and save again to embed them.
- **A/B's other slot** is not embedded: it keeps its instrument as text, and switching to it finds
  its samples by their paths. The first switch with embedding on says so, once a window.
- **LV2 hosts** store the state as text, a third larger.
- **No size warning:** Agate does not warn when the embedded audio grows large; a piano of
  700 MB makes every save 700 MB (*Limits and known issues*).
- **LV2 sessions** keep absolute sample paths, as the other formats do (JUCE's LV2 support does not
  let Agate store a path the host relocates); a moved session finds its samples by fingerprint.

## Instruments as presets

Agate's presets are instruments: the instrument field in the header opens, steps through and saves
`.agate` files, with their samples referred to, not copied.

- **Your instruments** are in `~/.config/Myzel Audio/Agate/Instruments` on Linux (the user
  application data folder elsewhere: `%APPDATA%` on Windows, `~/Library` on macOS); the
  **factory library** (*The factory library* below), a separate download, goes in `~/.config/Myzel Audio/Agate/Factory`
  (`$XDG_CONFIG_HOME` in place of `~/.config` when it is set). The Browser's factory place lists
  the pack there and opens its instruments from it; unzip it in the same folder for its
  instruments to show in this menu too, as read-only factory instruments. ‹ › step through the
  folder of the instrument you have.
- **The header** shows the instrument's name: its file's, or the one it has inside a pack or bank;
  *Untitled* for one never saved. A dot after it marks changes that are not saved.
- **Save** writes the `.agate` the instrument came from; **Save as…** a new one in your folder;
  **Rename…** and **Delete…** act on your own. An imported instrument has no Save: Save as… gives it
  an `.agate`.
- **What an instrument stores:** its groups, zones, rules, matrix, envelopes, LFOs, macro names and
  every host parameter but Quality (the machine's choice, kept with the session). Opening one sets
  the parameters as a preset does.
- **Opening an instrument clears the undo history** and keeps the view it was saved in (one sound
  opens in Quick).
- **A/B** keeps two instruments to compare: click to switch, right-click to copy the one you hear
  to the other slot. The session keeps both. Only the slot you hear has its samples embedded.
- **The session** stores the instrument, every parameter, A/B, the view, the selection and the
  zooms. Theme and window size are yours, not the session's.

### The factory library

Seventeen instruments built only from recordings their authors dedicated to the public domain
(CC0 1.0), in one `.agatepack` of about 243 MB. It is a separate download beside the
installers of a release; the installers do not include it. Each instrument is mapped, trimmed, looped and levelled by
Agate's own analysis, so a chord at full velocity peaks near −3 dBFS.

| Instrument | Category | Source |
|---|---|---|
| Osiris Piano | Piano | Osiris Piano (Versilian Studios, Karoryfer Samples) |
| Harpsichord | Keys | VCSL (Versilian Studios) |
| Chamber Organ | Keys | VS Chamber Orchestra 2 CE |
| Vibraphone, Marimba, Glockenspiel | Mallets | VCSL |
| Concert Harp | Strings | VCSL |
| Chamber Strings | Strings | VS Chamber Orchestra 2 CE |
| Flute, Clarinet | Winds | VS Chamber Orchestra 2 CE |
| French Horn, Trumpet | Brass | VS Chamber Orchestra 2 CE |
| Vocal Ah | Choir & Pad | Karoryfer Samples' legato vocal tutorial |
| Cosmonaut Pad | Choir & Pad | Karoryfer Samples' Caveman Cosmonaut |
| Studio Kit | Drums | Virtuosity Drums (Versilian Studios, Karoryfer Samples) |
| Hand Percussion | Percussion | VCSL |
| Kit Loop 96 | Loops | the Studio Kit, played by Agate and sliced in Quick |

The Chamber Organ plays its source's written pitch, which sounds an octave below the key in its
lower half (a 16-foot stop, as an organ is played); in its upper half it sounds at the key. The
pack's `Licences/ATTRIBUTION.md` credits every source.

## Host parameters

22, in the host's order. They are the instrument's own values (Edit at Instrument); groups and
zones add their offsets. Zone and group settings are instrument data, not parameters: automate them
through a macro.

| # | Parameter | Range | Default |
|---|---|---|---|
| 1 | **Volume** | −60 … +12 dB; −60 is silence | 0 dB |
| 2 | **Pan** | L 100 … C … R 100 | C |
| 3 | **Tune** | −24 … +24 semitones, 1 cent steps | 0.00 st |
| 4 | **Glide** | Off, up to 5 s | Off |
| 5 | **Poly Mode** | Poly, Mono, Legato | Poly |
| 6–13 | **Macro 1** … **Macro 8** | 0 … 100 % | 0 % |
| 14 | **Filter 1 Cutoff** | 20 Hz … 20 kHz | 20 kHz |
| 15 | **Filter 1 Resonance** | 0 … 100 % | 0 % |
| 16 | **Filter 2 Cutoff** | 20 Hz … 20 kHz | 20 kHz |
| 17 | **Filter 2 Resonance** | 0 … 100 % | 0 % |
| 18 | **Amp Attack** | 0 … 20 s | 0 ms |
| 19 | **Amp Decay** | 0 … 20 s | 500 ms |
| 20 | **Amp Sustain** | 0 … 100 % | 100 % |
| 21 | **Amp Release** | 0 … 20 s | 150 ms |
| 22 | **Quality** | Draft, Standard, High | Standard |

- **Quality** is saved with the session but not in instruments or A/B.
- A change reaches the sound at the next 16-sample step, gains glide over about 1 ms; a Poly Mode
  change fades out (6 ms) the voices the new mode does not allow; Quality applies to later notes.
- No bypass and no voice-count parameter: the host's bypass is the bypass, and Voices belongs to the
  instrument.
- VST3 hosts may list many hidden MIDI controller parameters besides these; they are how VST3 sends
  controllers and are not Agate's.

## Quality and CPU

**Quality** decides how a sample is pitched. Every tier plays a zone at its root, at the host's
sample rate, bit for bit as the file is. They differ in how cleanly a sample is played higher or
lower:

| Tier | What it does | Use |
|---|---|---|
| **Draft** | Linear interpolation: about −23 dB of aliasing and a slight dull top (−2.4 dB) | many voices on a weak computer |
| **Standard** (default) | A 16-tap windowed sinc, alias-free up to about a semitone up at 48 kHz; above that −47 dB | playing |
| **High** | The same, with longer kernels above a semitone: −127 dB | mixing |
| **Render** | Longer still (−136 dB); used for every note whenever the host renders offline | never chosen: automatic |

**CPU**, measured at 48 kHz on one fast core of the development machine, per voice
in % of one core: a Standard voice with two 24 dB filters and three envelopes about **0.1 %** at
its root or lower, 0.19 % an octave up, 0.28 % two octaves up; **64 such voices 6.2 %**. Drive,
the ladder filter and High above a semitone up cost more: in an early run on a busy machine (so
not a gated figure) about 0.45 %, 0.27 % and, two octaves up, 0.65 % a voice. A **Flex** voice
about 0.7 % (Rhythmic) to 0.9 % (Tonal) at its root; off the root it also makes the half-sample
copy the player reads, and costs about 0.86 % and 1.10 % a semitone up, 1.6 % and 2.1 % an octave
up. Streaming 64 voices from disk took the loader about 44 % of a core besides, with the processor
at 0.95 GHz under the power-saving governor (the figure falls as the clock rises). The Standard
voice is within its budget; a Tonal Flex voice off its root is 2–4 % over its own, and 10 % for a 96 kHz file (*Measured*).

**Memory:** an instrument whose samples take under 1 GiB in memory loads them whole (*Load into
RAM*, on, with no control in 0.1.0): nothing streams, and memory holds every sample twice (the
player reads a second, half-sample-shifted copy for clean pitching). The factory piano takes about
710 MB this way. A larger instrument streams: each sample keeps its first 32 k frames (**Preload**)
and its loop in memory, twice, and the rest comes from disk; the status line says so. A streaming
voice that runs out of data fades out over 2 ms and the status line counts an underrun; when the
host renders offline it waits for the disk instead. More preload is safer on a slow disk; the
header's read-out shows what the samples take.

**The editor** draws only what changes: about 0.2 % to 1.1 % of a core at 200 % display scale with
64 voices playing (the Wave view with its playheads the most), and nothing while nothing plays
(measured on a virtual display, not a desktop). Close it when you do not need it: the sound does
not depend on it.

## Settings, themes and window size

**⚙ › Theme:** Dark (the default), Light, or System, which follows your desktop's dark mode where
the desktop publishes it (on a Linux desktop that does not, System shows Light). Every open Agate
window follows a theme change.

**Resizing:** drag the window's corner to any size from 960 × 600 to 3840 × 2400, in any
proportion. **⚙ › Window size** offers S (1000 × 600), M (1200 × 720, the default), L (1440 × 864)
and XL (1680 × 1008). The text stays the same size; the display takes the room. Lower than 640 px,
the header, the control bar and the status line get more compact.

Theme, window size, **Preload**, your Browser places and the relink memory are yours, not the
session's: they apply to every Agate window and are stored in `~/.config/Myzel Audio/Agate/` on
Linux.

**Accessibility:** every control is reachable by Tab, carries its name and help sentence for
screen readers and reports its state; the scope's controls say their scope ("Edit at: Instrument").
The Map, the waveform and the matrix take the keyboard as their sections say. Agate has not been
tried with a screen reader yet.

## Tips

- **A one-shot drum kit:** drop the folder on **Chromatic** (one hit per key from C1), give each
  hi-hat group a choke (*Choke*), and send the kick and the snare to their own outputs.
- **Velocity layers named badly:** drop them on **Velocity stack** one key at a time, or select
  the zones of one key on the Map and use *Stack the zones*.
- **Round robins as separate files:** drop each take set into its own group, select the groups
  and choose *Round robin chain*.
- **A drum loop at the song's tempo:** drop it on Quick in Slice, turn Flex on with Follow tempo,
  and drag **Drag MIDI** onto a track to get its pattern.
- **Dynamic layers under the mod wheel:** set the group's **Crossfade** to move with the mod wheel
  and give the layers overlapping velocity ranges.
- **Vibrato on the wheel:** the default LFO 1 slot already goes to Pitch via the mod wheel: set its
  amount to +20 ct.
- **Filter key tracking:** add a slot Key → Filter 1 cutoff at +60 st.
- **On a laptop:** Quality Draft while you play, and the host's offline render uses the best tier
  anyway.
- **Moving a project to another computer:** save the instrument beside its samples (or as a
  pack), and open it from there; or embed the samples in the session (*Samples in the session*).
- **Linux hosts that will not drop files** onto plugins: use the Browser's *Send to*.

## Technical details

### Signal flow

Per voice:

```
sample ─ player (pitch, tier, loop, fades) ─ [Flex] ─ drive (2×) ─ filter 1 ─ filter 2 ─ gains, Env 1 ─ pan ─┐
                                                                                                          ├─ output bus ─ Volume ─ out
the other voices on that bus ──────────────────────────────────────────────────────────────────────────────┘
```

- **One ratio:** pitch and sample-rate conversion are one pass, `2^(semitones/12) · file rate /
  host rate`. Up to a ratio of about 1.07 (48 kHz; 1.0 at 44.1 kHz, 1.45 at 96 kHz) the player
  reads a half-band upsampled copy of the file made at load, whose even samples are the file
  itself, so a zone at its root is bit-exact at every tier; above it, a sinc scaled to the ratio,
  its stretch capped at three octaves up. A voice crossing the boundary crossfades the two over
  16 samples, with a semitone of hysteresis.
- **Events** are sample-accurate; control values (modulation, filter coefficients, envelope rates)
  update on a fixed 16-sample grid counted from the start, gains glide per sample. The output
  does not depend on the host's block size.
- **Drive:** `tanh (d·x) / tanh d`, at twice the rate with first-order antiderivative antialiasing.
- **Filters:** zero-delay-feedback state-variable filters (12 dB one stage, 24 dB two), within
  0.01 dB of their bilinear design to 0.45 × the sample rate; the ladder four one-poles with a tanh
  at its input.
- **Envelopes** are exact segments that land on their target at the set time; Env 1 passes a
  0.5 ms two-pole smoother, and its decay and release are at least 2 ms.
- **Every fade is a raised cosine:** a note-on away from the file's start ramps in over 2 ms, a
  taken voice fades over 6 ms, a filter type change crossfades over 5 ms, drive on and off over
  2 ms.
- **Memory and streaming:** an instrument under 1 GiB (both copies) is held whole. Above that,
  each sample's head and loop are resident and a loader pool (2 to 4 threads, shared by every
  Agate instance) fills a ring per streaming voice. The audio thread never waits, allocates or
  locks.

### Measured

Agate's own measurement tool and tests, through the engine and the plugin as a host drives them, at
44.1, 48 and 96 kHz unless noted.

| What | Measured |
|---|---|
| Identity: a zone at its root, filters off, full sustain | Bit-exact to the file in all 1,242 rows, through the engine and the plugin, at every tier |
| Aliasing, the worst spur (48 kHz host) | at or under a semitone up −131.8 dB every tier but Draft; above it Standard −45.6 dB, High −127.3 dB, Render −135.8 dB |
| Passband to 20 kHz | Standard ±0.034 dB, High and Render within 0.00001 dB; Draft −2.4 dB |
| Clicks (the gate: −60 dB) | Note-on, release, steal, choke, mono re-trigger, legato hand-over, round robin, group crossfade: −66.9 dB or lower in all 126 rows |
| Loop seams | All 295 rows pass; a loop without crossfade seams as cleanly as the same loop baked into a file (1.000×). A crossfaded loop, also one moved by modulation, may measure up to 1 % rougher than the same passes baked into a file |
| Streaming | 0 underruns with 64, 128 and 256 voices from an SSD; a disk stalled for 3 s gives each voice it hits one clean fade |
| Determinism | Block sizes 1, 7, 64, 512 and random render all 18 outputs identically |
| In a host (REAPER 7.86 on Linux, an automated session) | VST3, CLAP and LV2 render the same audio, sample for sample at 48 kHz and within −170 dB at 44.1, 96 and 192 kHz; a saved project opens again with exactly the same sound |
| Flex | Transparency at Speed 1: 0.61 dB (Rhythmic), 0.09 dB (Tonal) spectral distance; drum onsets within 5 ms at 0.75–1.5× speed on ≥ 91.7 % of strong onsets, one outlier at 26.6 ms on one excerpt at 1.25×, one onset missed at 1.5×; a note starts within 1 ms of a plain voice, but 1.2–1.4 ms at +7 and +12 semitones (Rhythmic) |
| Root key, on recordings never used for tuning | NSynth pitch class 99.1 % (acoustic), 99.7 % (electronic), 99.6 % (synthetic); the exact note 93.2 % outside the sounds listed as ambiguous against 98 %, 85.6 % on NSynth electronic against 88 %; VSCO 94.1 % of confident results (the six loud organ notes an octave low) |
| Slicing (E-GMD drums, ±50 ms) | F-measure 0.938 |
| Auto-loop (VSCO sustained notes) | the first candidate passes the seam metrics on 88.3 %, one of the first three on 100 % |
| Velocity layers (VSCO) | the loudness order matches the labelled order on 41 of 41 pairs |
| Normalise | within 0.1 LU of −12 LUFS |
| Formats | import → export → import round trips for every format; 1,000 generated `.agate` documents save, load and save byte for byte; every parser fuzzed (truncated, bit-flipped, size-lied) without a crash; SoundFont against FluidSynth: 37 of 37 pitches, 119 of 123 levels |
| Relink | 24 of 24 samples found after a move, a rename (by fingerprint) and a folder move; a replaced file marked, not played; 10,000 files listed in 0.02 s |
| CPU, Standard budget voice (load 1.3–2.0) | 96.7 cycles a sample at half speed, 97.1 just above the root (budget 97.9), 187.1 an octave up (195.8), 271.8 two octaves up (342.6); 64 voices 6.20 % of a core against 6.4 %; just above the root is marginal (one valid run of four read 99.5) |
| CPU, Flex voice (load 1.4–1.6) | 0.69 % of a core (Rhythmic), 0.92 % (Tonal) at Speed 1 at the root, against 1 %; off the root, with the half-sample copy, Rhythmic within its budget everywhere (0.86 % a semitone up, 3.2 % two octaves up), Tonal 1.10 % a semitone up against 1.06 %, 2.06 % an octave up against 2 %, 4.10 % two octaves up against 4 %; sixteen Rhythmic voices started in one block take 3.84 ms of work in it against a goal of 1.5 ms, sixteen Tonal 10.7 ms |
| Browser (load 1.3) | 10,000 files listed with at most 17.2 ms between two frames against 20 ms; a preview sounds 12.6 ms after the click with its file out of the page cache, 33.7 ms at worst when its header was read for the info line, against 50 ms |

How each figure was taken: the plugin's `PLAN.md`, *Gates*, and the area notes under
`plugins/agate/src/` in the repository.

## Limits and known issues

- **Beta, and not yet judged by ear.** Agate 0.1.0 is a first release, measured but not yet listened to:
  nobody has gone through its renders, Flex or the analysis's loops by ear, played it from a MIDI
  keyboard or an MPE controller, or recorded into it. If something sounds wrong to you, it probably is. Reports are welcome:
  [issues](https://github.com/mtunix/myzel-audio/issues).
- **Not in the 0.1.0 editor:** export to SFZ or Bitwig multisample, writing an `.agatepack` and
  Render Flex. The engine and the file formats have them; the editor gets them in a later
  release.
- **Instrument settings without a control yet** (they come from imported instruments, and play as
  imported): the filters' routing (parallel) and blend, filter key tracking (use a matrix slot),
  the pitch-bend and MPE bend ranges (±2 and ±48 semitones), key and velocity crossfade widths,
  round robin among one group's zones, random ranges, a release sample's decay, note polyphony,
  the MIDI channel, bend, tempo and articulation rules, the Flex voice cap, and the order the root
  key is read in.
- **Octave errors in the root key:** the pitch analysis names the right note name (the pitch
  class) on 99 % or more of NSynth's notes, but the exact octave on 93.2 % of those it was not told
  to skip (the goal is 98 %), about one note in fifteen; on electronic sounds 85.6 % (goal 88 %).
  Organs are the clearest case: notes whose strongest partial is the octave over the key (the loud
  VSCO organ, some electronic organs) land an octave under the key an organist expects. Check the
  roots after an Optimized drop and move a wrong one by hand (select the zones, drag their Root in
  the zone list 12 steps).
- **Zone per note on orchestral recordings** finds the notes less reliably (F 0.887, the root right
  on 94.5 % on VSCO) than on single notes; check its result.
- **Flex** starts a note 1.2–1.4 ms late at +7 and +12 semitones (Rhythmic), against 1 ms, and on
  one test loop misplaces or misses a drum hit at 1.25× and 1.5× speed.
- **Loops under modulation:** where modulation moves a loop, the middle of its crossfade is typically
  1.4–3.5 dB quieter.
- **Tonal Flex off the root** costs 2–4 % more than its budget (1.10 % of a core a semitone up
  against 1.06 %, 2.06 % an octave up against 2 %), and 10 % more for a 96 kHz file at its root (2.2 % against 2 %); Rhythmic stays
  within it.
- **Many Flex notes at once:** starting a Flex note does its read-ahead in that block, about
  0.24 ms a Rhythmic and 0.67 ms a Tonal voice on the development machine. A chord of sixteen
  Rhythmic Flex notes takes about 3.9 ms of work in its first block, sixteen Tonal ones about
  11 ms, more than a 128-sample buffer lasts at 48 kHz (2.7 ms): such a chord can drop out at small
  buffer sizes; a larger buffer or fewer Flex zones in the chord avoids it.
- **SoundFont:** four of the test bank's 123 levels differ from FluidSynth's. ConvertWithMoss, the
  reference converter, has not been run against the importers; they are checked against
  hand-written expectations and FluidSynth.
- **LV2:** samples are referred to by absolute paths; a moved session relinks by fingerprint
  (*Samples in the session*). A host renaming its session folder (Ardour) has not been tried.
- **Sample moves on Windows and macOS** (other path separators, letter case) have not been tried by
  hand; on Linux every case passes.
- **Hosts:** pluginval passes at its strictest level on the VST3 and the LV2, clap-validator 0.4.1
  on the CLAP (no failures; one warning: a state of random bytes counts as loaded, the CLAP
  wrapper's report, while Agate keeps the instrument it had), and the Standalone starts and runs.
  In REAPER 7.86 on Linux an automated session has tested the VST3, the CLAP and the LV2: rendering,
  saving and reopening, automation (VST3 and CLAP), Follow tempo, the separate outputs, a folder dropped from the
  Browser, and undo. Other hosts have not been tried yet. The Windows and macOS builds are built and
  tested by CI, unsigned, and not yet tried in a host. Where dragging files from a host onto the
  window fails, use the Browser.
- **LV2 in REAPER:** REAPER cannot automate or modulate the parameters of LV2 plugins built like ours.
  Use the VST3 or the CLAP version there.
- **The Standalone's Record input** is off until you turn on an input in its audio settings.
- **Packs:** at most 4 GB and 65,535 files; no Zip64. The instruments menu lists a pack's
  instruments only once it is unzipped; the Browser opens them from the pack as it is.
- **Memory without a control:** Load into RAM (on, 1 GiB per instrument) has no control in 0.1.0;
  an instrument under the limit is held whole (*Quality and CPU*).
- **Embedding has no size warning:** with *Embed samples in the session* ticked, every save
  carries every sample, however large; Agate does not warn.
- **Not in Agate:** effects (Myzel Audio's other plugins are the effects), Logic `.exs` import
  (planned), Kontakt `.nki` (never), tags, ratings and online libraries in the Browser, VST3 note
  expressions, half-pedalling.
- **System theme** on a Linux desktop that does not publish its dark mode shows Light.

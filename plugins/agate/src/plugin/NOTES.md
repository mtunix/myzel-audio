# Hosting: buses, parameters, state, and what each format delivers

> Working notes kept by the AI agents that build Myzel Audio: research, design and measurements,
> not user documentation (that is each plugin's README and manual). The plan they cite is the
> plugin's `PLAN.md`; its decisions (*Settled N*) are in `DECISIONS.md` where the plugin has one.

Notes for Agate's processor layer (`src/plugin/`): how the plugin meets VST3, CLAP, LV2 and the
Standalone, its frozen parameters and how they combine with the instrument's groups and zones, the
session state, and what each host format and wrapper actually delivers to the processor (`PLAN.md`,
*Plugin metadata*, *Parameters*, *Expression*, *Formats*, *Open* 5 and 6). Product names appear only
here and in `PLAN.md`.

Status: M1 part a integrated (2026-12-03): the processor runs the engine with the real areas, the
session carries the instrument, and CLAP's note events reach the engine (*Built in M1*). The M0
scaffold and its measurements stay below (*Measured in M0*). Each statement says where it comes
from:

- **source**: read in the file named, in the versions under *Versions*;
- **measured**: run in this M0 pass (the tests, pluginval, the generated manifests, the CLAP probe
  under *Measured in M0*);
- **design**: Agate's own choice, with the alternative it rejects;
- **not verified**: looked for and not settled (a host's behaviour, mostly), listed at the end.

## Versions

- **JUCE 9.0.5** (root `CMakeLists.txt`, CPM). Its `juce_audio_plugin_client` has VST3, LV2, AU,
  AUv3, AAX, VST2, Unity and Standalone wrappers and **no CLAP wrapper** (source: the module's file
  list).
- **CLAP comes from clap-juce-extensions** at `6bde108` ("Request a parameter values rescan after
  loading state"), with CLAP **1.2.7** (`clap/version.h`) and clap-helpers from its submodules. The
  checkout in the CPM cache is clean (`git status`, measured). `cmake/MyzelPlugin.cmake` builds every
  plugin with `CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 64`.

## Sources

| Source | What it gives | Read |
|---|---|---|
| clap-juce-extensions `src/wrapper/clap-juce-wrapper.cpp` and `include/clap-juce-extensions/clap-juce-extensions.h` | the CLAP wrapper: ports, note ports, event handling, block splitting, state, render, transport; the processor-side capability interfaces | read: the extension list, `audioPortsInfo`, `notePortsInfo`, `defineAudioPorts`, `activate`, `process`, `process_clap_event`, `stateSave`/`stateLoad`, `renderSetMode`, `getPosition` |
| CLAP 1.2.7 headers: `events.h`, `plugin-features.h`, `ext/state-context.h`, `ext/thread-pool.h`, `ext/voice-info.h`, `ext/audio-ports*.h`; clap-helpers `plugin.hh` | event types and note-expression ranges, feature strings, what each extension asks of the plugin | read: the parts cited |
| JUCE `juce_audio_plugin_client_VST3.cpp` | bus info and flags, MIDI CC emulation, parameter queues, offline mode | read: `getBusInfo`, `getMidiControllerAssignment`, `processParameterChanges`, `addParameterChangeToMidiBuffer`, `setupProcessing`, `process` |
| JUCE `juce_VST3Common.h` (`juce_audio_processors_headless`) | VST3 event to MIDI conversion | read: `toMidiMessage` |
| JUCE `juce_VST3ClientExtensions.h` | `getPluginHasMainInput` | read |
| JUCE `juce_audio_plugin_client_LV2.cpp` | bus enabling, ttl generation, state store/retrieve, time and free-wheeling ports | read: `createProcessorInstance`, `store`, `retrieve`, `run`, `readNewInfo`, the ttl writer |
| JUCE `juce_MPEInstrument.*`, `juce_MPEZoneLayout.*` | MPE note tracking and zone layout messages | read: storage, locks, `processNextMidiEvent` |
| JUCE `juce_DragAndDrop_linux.cpp`, `juce_XWindowSystem_linux.cpp` | XDND drop target on X11 | read: the drop handlers and the MIME types |
| JUCE `JUCEUtils.cmake` | what `IS_SYNTH` changes (VST3 categories, LV2 class, AU type) | read: `_juce_get_vst3_category_string`, `_juce_configure_plugin_targets` defaults |
| JUCE `juce_AudioProcessorPlayer.cpp`, `juce_StandaloneFilterWindow.h` | the Standalone's play head | read: the `PlayHead` class |
| `common/plugin/PresetManager.*`, `AbCompare.h`, `SessionState.*`, `UiState.h`, `common/DESIGN.md` | what presets, A/B and session state do today | read |
| CLAP specification text on `state-context`, `thread-pool`, note dialects (in the headers' comments) | intent of each extension | read in the headers; the CLAP website not opened |
| LV2 state extension (`state:mapPath`, `state:makePath`, `state:freePath`), the LV2 Worker | what an LV2 sampler normally uses for paths and loading | record only (`PLAN.md`, *References*); the specification pages were not opened in this pass. What JUCE does is read from its source |

## Plugin metadata (built in M0)

| | Value | Evidence |
|---|---|---|
| Code | `Agte` (provisional until the name screen, `PLAN.md` *Open* 1) | `plugins/agate/CMakeLists.txt` |
| Type | `myzel_add_plugin(… INSTRUMENT)`: `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE` | `cmake/MyzelPlugin.cmake` |
| Name in hosts | "Agate Sampler" (`TYPE Sampler`: JUCE's `PLUGIN_NAME`); `PRODUCT_NAME`, file names, the CLAP ID, the LV2 URI, the Standalone's JACK and ALSA MIDI clients and every path stay "Agate" | measured: `moduleinfo.json` "Name", the CLAP descriptor, `dsp.ttl` `doap:name`, the Standalone's ALSA sequencer client |
| VST3 | `Instrument|Sampler` | measured: `moduleinfo.json` "Sub Categories": Instrument, Sampler |
| CLAP | `instrument sampler stereo`, all three defined in CLAP 1.2.7 `plugin-features.h` | measured: the probe reads `features: instrument sampler stereo` |
| LV2 | `lv2:InstrumentPlugin`; the input atom port supports `midi:MidiEvent`, `patch:Message`, `time:Position` | measured: `dsp.ttl` |
| AU (macOS) | `aumu` (JUCE's `kAudioUnitType_MusicDevice` for `IS_SYNTH`); CI's auval step picks `aumu` for a plugin whose CMake says `INSTRUMENT` | source: `JUCEUtils.cmake`; CI not yet run |
| Version | 0.1.0 | `project()` |

`INSTRUMENT` leaves effects exactly as they were: after the change, Halite's 473 build statements in
`build-dev/build.ninja` (compile flags, defines, link lines) and its generated `JuceLibraryCode`
files are identical to the ones before, once the path of JUCE's shared `juce_lv2_helper` is
normalised (JUCE builds that helper once, in the first plugin's directory, which is now Agate's
instead of Basalt's); the same holds for Cerulean, Inkcap, Mulberry, Umber and Viridian, and for
Basalt apart from that helper (measured: before and after snapshots of `build.ninja`).

## Buses

| Bus | Direction | Layout | Default | Purpose |
|---|---|---|---|---|
| **Record** | in | stereo | off | the recorder's input (Quick's Record mode, M2) |
| **Main** | out | stereo | on | everything not assigned elsewhere |
| **Out 2 … Out 9** | out | stereo | off | auxiliary outputs, assignable per group and zone |

`isBusesLayoutSupported` accepts exactly: one input bus and nine output buses; Main stereo; Record
off or stereo; each aux off or stereo. Mono Main is refused (**design**: a sampler pans and plays
stereo files, and a mono host track is rare; summing L+R into a mono Main is the rejected
alternative, easy to add later without breaking anything). The names are frozen with the bus order
(hosts store routing by index and show the names): "Out 2" counts Main as output 1, the way the zone
inspector's output menu will read (Main, Out 2 … Out 9).

**Record is never a main input** (**design**, measured): a main input on an instrument invites a host
to route the track's own audio into it. The processor overrides clap-juce-extensions'
`isInputMain (0)` (the wrapper marks input 0 main by default, source) and returns a
`VST3ClientExtensions` whose `getPluginHasMainInput()` is false, so VST3 reports Record as `kAux`
(source: `getBusInfo`). LV2 cannot follow: JUCE's ttl writer always writes
`pg:mainInput plug:input_group_1` when any input bus exists (source; measured in `dsp.ttl`).

### How each format shows the buses

| Format | What the host sees | Evidence |
|---|---|---|
| VST3 | ten audio buses; Main `kDefaultActive`, Record and the auxes not. On `activateBus` JUCE applies the host's whole requested layout if `isBusesLayoutSupported` accepts it, else tries every bus enabled; a bus the processor refuses to switch is fed silence (input) or ignored (output), so a host that disables Main hears nothing rather than breaking the plugin | source |
| CLAP | **every port, always active**: the wrapper's `init()` sets every bus to its default layout (`defineAudioPorts`), it implements neither `audio-ports-activation` nor `configurable-audio-ports`, so a CLAP host always gets 9 stereo outputs and the stereo Record input. Main is the only port flagged main; Main and Record are an in-place pair | source; measured: the probe lists the ten ports, `audio-ports-activation/2: no` |
| LV2 | the LV2 wrapper calls `enableAllBuses()` when it instantiates the plugin: 20 audio ports (2 in, 18 out); Record and Out 2 … 9 carry `lv2:connectionOptional`; one port group per bus with the bus's name | source; measured: `dsp.ttl` |
| Standalone | the default layout: Main only, Record off (so no audio input yet) | source |

**What the engine gets (M1).** JUCE's buffer holds the enabled buses' channels in order: Main L/R,
then each enabled aux's pair; input channels share the first channels, so Record's audio arrives in
Main's two channels. The recorder reads Record (M2: `captureRecordInput`, through
`getChannelIndexInProcessBlockBuffer (true, 0, ch)`) at the start of `processBlock`, **before** the
engine writes Main; the engine clears every output channel it does not write
(`../dsp/build/NOTES.md`, *Record*). Under CLAP every aux is always
there; under VST3 a disabled aux has no channels.

**A zone routed to a disabled aux plays through Main** (**design**): a kit whose host has not switched
on Out 4 is still heard, never silent. The rejected alternative (silence, as some samplers do) loses
sound without telling the user; the zone inspector marks the fallback instead (M4).

**Record in the Standalone** (M2): with Record off the Standalone has no audio input; whether JUCE's
Standalone then offers input devices, and whether it mutes the input by default, is not verified for
9.0.5. M2 keeps the bus off there too (**provisional**, `../dsp/build/NOTES.md`, *Not done*): Quick's
Record then fails with "the Record input is off" until the Standalone's settings switch it on.

## Parameters

Frozen from **M0**, not M1 as `PLAN.md` *Parameters* says: the IDs, their order, names, ranges,
mappings, defaults, units and choice lists are pinned by `tests/ParameterTests.cpp`, whose expected
values are written out by hand, so any change fails loudly (checked by changing a default and a
choice name: four checks failed, measured). Version hint 1 for all.

| # | ID | Name | Range | Default | Mapping | Read-out | In `.agate` |
|---|---|---|---|---|---|---|---|
| 1 | `volume` | Volume | −60 … +12 dB; −60 is silence | 0 dB | linear, 0.01 dB | `−∞ dB`, `-6.5 dB`, `+3.0 dB` | yes |
| 2 | `pan` | Pan | −100 … +100 | 0 | linear, 0.01 | `L 25`, `C`, `R 25` | yes |
| 3 | `tune` | Tune | −24 … +24 semitones | 0 | linear, 0.01 st (1 cent) | `+1.50 st`; typed cents `-50 ct` | yes |
| 4 | `glide` | Glide | 0 … 5000 ms; 0 is Off | Off | skewed, 200 ms at half the travel | `Off`, `120 ms`, `2.50 s` | yes |
| 5 | `polyMode` | Poly Mode | Poly, Mono, Legato | Poly | choice | | yes |
| 6–13 | `macro1` … `macro8` | Macro 1 … 8 | 0 … 100 % | 0 % | linear, 0.01 % | `50 %` | yes |
| 14 | `filter1Cutoff` | Filter 1 Cutoff | 20 Hz … 20 kHz | 20 kHz | equal travel per octave | `440 Hz`, `2.50 kHz` | yes |
| 15 | `filter1Resonance` | Filter 1 Resonance | 0 … 100 % | 0 % | linear | | yes |
| 16 | `filter2Cutoff` | Filter 2 Cutoff | 20 Hz … 20 kHz | 20 kHz | per octave | | yes |
| 17 | `filter2Resonance` | Filter 2 Resonance | 0 … 100 % | 0 % | linear | | yes |
| 18 | `ampAttack` | Amp Attack | 0 … 20 s | 0 ms | skewed, 300 ms at half the travel | `0 ms`, `0.50 ms`, `2.0 ms`, `1.50 s` | yes |
| 19 | `ampDecay` | Amp Decay | 0 … 20 s | 500 ms | skewed, 300 ms at half | | yes |
| 20 | `ampSustain` | Amp Sustain | 0 … 100 % (linear amplitude) | 100 % | linear | | yes |
| 21 | `ampRelease` | Amp Release | 0 … 20 s | 150 ms | skewed, 300 ms at half | | yes |
| 22 | `quality` | Quality | Draft, Standard, High | Standard | choice | | **no** |

- **Exact identity values** (gate 1): Volume 0 dB, Pan 0, Tune 0, Glide Off, Attack 0 and Sustain 100
  are exact as defaults, as typed text and (Pan, Tune) at half the travel (tested).
  `params::volumeGain` returns exactly 1 at 0 dB and 0 at the bottom, so the engine can skip the
  multiply and stay bit-exact. Read-outs never show the identity value for a value that is not it
  (`+0.01 dB`, `R 0.3`), and every read-out parses back to itself (clap-validator's
  `param-conversions`, *Validated in M5*): `-59.99 dB` above the floor, `L 0.04` near centre, and a
  time under 0.005 ms reads as the finest step, `0.01 ms`.
- **Skewed times** use JUCE's skew (`setSkewForCentre`): value = max · x^(1/skew), skew =
  ln 0.5 / ln(centre / max), so 0 is reachable exactly and short times get most of the travel.
  The rejected alternative, Basalt's pure log ranges, cannot reach 0, which Attack and Glide need.
- **No polyphony-cap parameter** (**design**): the cap (default 64, 1 … 256) and the Flex cap
  (default 16) are instrument data in the `.agate`: they belong to the instrument (a drum kit and a
  piano need different caps), automating a voice count has no musical use, and hosts would show it
  as an automation lane. Rejected: a host parameter.
- **No bypass parameter**: an instrument's bypass is the host's (`PLAN.md`, *UI*); JUCE's VST3
  wrapper adds its own hidden bypass when the processor has none.
- **Quality is the machine's choice, not the instrument's**: it is saved with the session but not in
  `.agate` files or A/B (`params::instrumentParameterIds()`). A change applies to voices started
  after it; a sounding voice keeps its tier (switching kernels mid-note would click). While the host
  renders offline (`isNonRealtime()`), new voices use the Render tier whatever Quality says.
- **VST3 adds hidden parameters**: for a MIDI-input plugin JUCE defines
  `JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS 1`, which adds 16 × 130 hidden parameters (128 CCs,
  channel pressure, pitch bend per channel) so that hosts can send controllers through `IMidiMapping`
  (source). They are not Agate's and never appear in its state.

Typed text goes through the shared readers (`common/plugin/TypedNumber.h`, issue #107); the read-outs repeat
Basalt's.

## How the parameters combine with groups and zones

The host parameters **are the instrument's own values** (the Instrument scope of the control bar's
*Edit at*); groups and zones add **offsets** on top. How each one enters the voice or the buses is
stated once, in the engine's notes: `../dsp/engine/NOTES.md`, *Global parameters* (the table),
with *Offsets*, *Envelopes*, *Filters*, *Gains and pan* and *Mono, legato, glide*. Where a
parameter's range or default fixes an engine value (ENV 1's attack, decay, sustain and release;
Glide's 0 … 5 s), the frozen parameter decides and the engine's notes follow it. Loading an
`.agate` sets the parameters from its `globals` the way a preset does (one undo step, host
gestures, *State*). The rejected alternative, parameters as pure offsets over values stored only in
the instrument, gives every knob two meanings (the file's value and the host's offset) and makes the
Instrument-scope knobs something other than what the host automates.

In short: Volume is a gain on every output bus after the voices; Pan adds to every voice's pan (not
a bus balance); Tune adds to every voice's pitch; Glide, Poly Mode and the amp ADSR set the voice
behaviour; the macros are matrix sources; filter cutoff and resonance are the values the offsets
and the matrix add to; Quality picks the tier for voices started after it (Render while offline).
The engine reads them once per block, as one snapshot of the atomics, and they enter at the
block's first tick (16 samples).

Identity (gate 1) needs, from the parameters: Volume 0 dB (gain skipped), Pan C with zone and group
pan 0 (gains exactly 1, 1), Tune 0 with the zone at its root (ratio exactly fileRate/hostRate),
Attack 0 and Sustain 100 % (the envelope exactly 1 from the first sample), both filters Off.

## State

The session state is the APVTS tree as binary XML (`sessionState`, as every sibling):

```
AgateState  stateVersion=1
  PARAM id=… value=…        × 22, plain values
  Instrument                the instrument document; no properties for a new session
    document=…              the .agate JSON text (M1)
    documentPath=…          the .agate it was last loaded from or saved to (M1)
  UI                        presets and A/B (M3, (i)): presetName, presetIsUser, presetFile, abActive,
                            PresetBaseline, SlotA and SlotB (each with its Instrument); once the presets are made
```

- **Frozen:** the root tag `AgateState`, the child type `Instrument`, `stateVersion` 1 (tested).
- **Restore rules** (tested): a foreign root tag, garbage or no data is ignored; a missing
  parameter gets its default, not the instance's current value; a value that is not finite gets the
  default; a session without an `Instrument` child gets an empty one; an `Instrument` child is kept
  **as it is**, whatever it holds; a reloaded session saves the same bytes.
- **Versions:** `stateVersion` describes the `PARAM` children only, and a save always writes this
  build's. The document inside `Instrument` carries its own `version` and `minReaderVersion`
  (`../formats/NOTES.md`, *Compatibility*), so a newer document survives being saved by an older
  build and is still recognised as newer afterwards.
- **M1 fills `Instrument`** with the `.agate` JSON text and its path (`../formats/NOTES.md`, *Host
  session state*): one serialiser for files, presets, A/B and sessions. In the session the
  parameters' truth is the `PARAM` children; the document's `globals` are written for files and
  presets. With *Embed samples* on, the state becomes a stored zip whose first entry is this same
  blob, followed by the samples (same section); off, the session never holds audio.
- **Sample paths in a session:** neither JUCE's VST3 nor the CLAP wrapper nor JUCE's LV2 wrapper
  tells the plugin where the host keeps the project (source: none of the three passes a project
  path; CLAP's draft `resource-directory`, a host-provided folder for the plugin's files, is not
  implemented by the wrapper, and `project-location` carries only the track's position in the
  project, not a path), so a
  session's relative paths are relative to the `.agate` file the instrument was loaded from or last
  saved to, and every sample also keeps its absolute path and fingerprint (`PLAN.md`, *Formats*).
- **Threads:** `getStateInformation` and `setStateInformation` run on the host's main or a
  background thread, never the audio thread (CLAP: the wrapper takes `stateInformationLock`,
  source); M1 builds the new engine state off the audio thread and hands it over lock-free. A save starts from
  `SessionSnapshot`'s published copy, never the live tree the message thread writes (issue #84; `common/DESIGN.md`,
  *Presets, A/B, session*), and a restore off the message thread leaves that tree to it (issue #101; *Restoring on any
  thread* there).
- *(M1, as built)* `setStateInformation` restores the parameters and the `Instrument` child as
  before, then hands the child's `document` and `documentPath` to the instrument host, which reads
  and locates on its worker and publishes on the message thread (*Built in M1*). The document text
  is stored as it came: a reloaded session saves the same bytes (tested with an instrument,
  `[integration][state]`). Edits and file loads rewrite the child: the parameters' values are
  written into the document's `globals` and its generator stamp is set, and only then is it
  serialised (`formats::session::store`).
- **Key-switch latch:** the key switch latched in mode *last* is saved with the instrument
  (`../formats/NOTES.md`, `voice.keySwitch.latched`). The audio thread publishes it, with the
  key-switch epoch of the snapshot it belongs to, in one atomic (`EngineTelemetry::keySwitch`) at
  each change; the instrument host reads it there, under its own lock, never the audio thread's.
  Until the engine has taken a snapshot of the host's current epoch, the latch is the one that
  snapshot sets (the document's, else its default). `getStateInformation` writes it into the copy of
  the `Instrument` child it returns when it differs from the document's, and only when that document
  is the host's current instrument: the processor keeps the host's data revision the child was
  written from, so a load still being read, or a refused one, is never overwritten. The live child
  stays as it is, so a reloaded session saves the same bytes. Saving an `.agate` file and every edit
  (`InstrumentHost::asEdit`) carry the played latch; an edit that changes the key-switch keys drops
  it (the engine takes the new default). Each load (session, file) starts a new epoch, so the engine
  latches the document's switch at its next block start, and `reset()` keeps it
  (`../dsp/engine/NOTES.md`, *The latch across loads*). Rejected: rewriting the live child when a key
  switch arrives (the audio thread cannot, and a message-thread poll leaves a window in which a
  save misses the latch). Tested: `[integration][state]`.

## What each format delivers

### (a) CLAP: note expressions, per-note modulation, note IDs, voice info

**As built today, none of it reaches the processor** (source, measured):

- The note port supports only `CLAP_NOTE_DIALECT_MIDI` (measured: dialects `0x2`), so a host that
  respects the dialect sends MIDI. The port is named "JUCE Note Input" by the wrapper (hard-coded).
- `CLAP_EVENT_NOTE_ON/OFF` become `MidiMessage::noteOn/noteOff` on channel + 1: the **note ID and
  port are dropped** and the double velocity is rounded to 7 bits (`MidiMessage`'s float
  constructor). `CLAP_EVENT_NOTE_EXPRESSION` and `CLAP_EVENT_NOTE_CHOKE` fall into the `default:`
  branch and are **dropped**. `CLAP_EVENT_MIDI` passes its three bytes through unchanged.
- `voice-info` is off (the processor does not implement `supportsVoiceInfo`).

**What the wrapper allows, and what Agate does in M1** (source; the interface is
`clap_juce_audio_processor_capabilities`, which the processor already inherits):

1. `supportsNoteDialectClap (true)` → the note port adds `CLAP_NOTE_DIALECT_CLAP` and prefers it
   (`prefersNoteDialectClap` defaults to the same). Hosts that honour dialects then send CLAP note
   events instead of MIDI notes.
2. `supportsDirectEvent (CLAP_CORE_EVENT_SPACE_ID, type)` true for `NOTE_ON`, `NOTE_OFF`,
   `NOTE_CHOKE` and `NOTE_EXPRESSION` → the wrapper calls `handleDirectEvent (header, sampleOffset)`
   **on the audio thread, before the `processBlock` of the sub-block that contains the event**; the
   event's offset in that sub-block is `header->time − sampleOffset`. Everything else (`MIDI`,
   parameters, transport) keeps the wrapper's path. Agate pushes the direct events into a
   fixed-capacity, pre-allocated queue (audio thread only, no lock) and `processBlock` merges it with
   the `MidiBuffer` by sample offset into one internal event stream. VST3, LV2 and the Standalone feed
   the same stream from MIDI alone, so the engine has one input format.
3. **Note IDs:** with (2), each voice keeps the host's `note_id` (−1 for MIDI notes); expressions and
   chokes match by note ID, else by key, channel and port, with −1 as the wildcard (CLAP `events.h`).
4. **Expressions** (CLAP 1.2.7 ranges): volume 0 < x ≤ 4 as a gain (plain = 20 · log x dB), pan 0 … 1
   (0.5 centre), tuning −120 … +120 semitones, vibrato, expression, brightness and pressure 0 … 1.
   They become matrix sources (`PLAN.md`, *Engine*: "CLAP note expressions"); tuning also adds to the
   voice's pitch and pan to its pan (`noteTuning` above). An expression that arrives with its note-on
   applies from the first sample (the spec's rule); later ones are smoothed per voice.
5. **Note end:** with the CLAP dialect, Agate reports `CLAP_EVENT_NOTE_END` when a voice finishes
   (`supportsOutboundEvents` → `addOutboundEventsToQueue (out, midiBuffer, sampleOffset)`, called
   after each sub-block). Required for polyphonic modulation, and how hosts know a voice has ended.
6. **Per-note modulation:** a parameter that implements `clap_juce_parameter_capabilities` with
   `supportsPolyphonicModulation()` gets `applyPolyphonicModulation (note_id, port, channel, key,
   amount)` on the audio thread; monophonic modulation through `applyMonophonicModulation (amount)`.
   For Agate: the 8 macros (the only parameters that reach zone settings) accept both; the amounts go
   into per-voice slots that the matrix adds to the macro's value. The event's time is not passed,
   only its sub-block (next item).
7. **Voice info:** `supportsVoiceInfo()` true and `voiceInfoGet` reporting the instrument's voice cap
   as both count and capacity, with `CLAP_VOICE_INFO_SUPPORTS_OVERLAPPING_NOTES` (one key can sound
   twice: release triggers, one-shots, unison layers); `voiceInfoChanged()` from the message thread
   when the cap changes.

**Timing of parameter events in CLAP** (source, not measured): the wrapper splits the host's block
only at `PARAM_VALUE`, `PARAM_MOD` and `TRANSPORT` events at least 64 samples past the current split
point, rounds the sub-block up to a multiple of 64 samples, and handles every event earlier than the
sub-block's end **before** that sub-block runs. A parameter event therefore applies at the start of
the sub-block that contains it, up to that sub-block's length early (as read: an event at sample 200
of a block lands at sample 0, in a 256-sample sub-block), not within 64 samples as the wrapper's
comment suggests. Note and MIDI events keep their exact offsets. VST3 is coarser for parameters: JUCE
takes only the **last** point of each parameter's queue per block (source); MIDI CC emulation keeps
every point with its offset.

### (b) MPE and poly aftertouch

| Path | MPE (per-channel notes, bend, pressure, CC74; RPN 6 zone messages) | Poly aftertouch | Evidence |
|---|---|---|---|
| LV2 | raw MIDI from the atom sequence: complete | MIDI `0xAn`, complete | source |
| CLAP, MIDI dialect | `CLAP_EVENT_MIDI` bytes unchanged: complete. `supportsMPE()` true adds `CLAP_NOTE_DIALECT_MIDI_MPE` to the note port | complete | source |
| CLAP, CLAP dialect | per-note tuning, pressure and brightness arrive as note expressions (a), which carry the same information | `NOTE_EXPRESSION` pressure | source |
| VST3 | notes keep their channel; per-channel bend, channel pressure and CCs (CC74, the RPN CCs) arrive through the emulated CC parameters with their sample offsets, **if the host sends them through `IMidiMapping`**; bend at 14 bits, pressure and CCs at 7. VST3 note expressions are dropped (`toMidiMessage` returns nothing for them) | `kPolyPressureEvent` → `aftertouchChange`, 7 bits | source; host behaviour not verified |
| Standalone | MIDI devices, raw: complete | complete | source |

**JUCE's `MPEInstrument` and `MPESynthesiser` are not used on the audio thread** (source): every call
takes a `CriticalSection`, notes are stored in an `Array<MPENote>` that allocates on the first
`add`, and changes go out through a `ListenerList`. Agate decodes MPE itself (M1, `src/dsp/engine`):
fixed arrays per channel for bend, pressure and CC74, note-to-channel tracking in the voice table.
`MPEZoneLayout::processNextMidiEvent` parses the RPN 6 zone messages without allocating (its
`MidiRPNDetector` keeps a fixed `ChannelState states[16]`; listeners are called only if added) and may
be used for that part.

**MPE settings are instrument data** (the engine notes' `mpe`: off, lower, upper, both, and
`mpeBend`, default 48 semitones), and an MPE configuration message (RPN 6) that arrives overrides
them for the session; the processor passes it to the engine (Settled in `PLAN.md`: an instrument
made for MPE opens ready for it, and a controller that announces its zones still wins). Rejected:
MPE as a session setting because it describes the player's controller rather than the sound. `supportsMPE()` returns true from M1 (tested), now that the
decoder exists; M0 returned false so that no host sent MPE to a plugin that ignored it.

### (c) LV2: paths and the Worker (`PLAN.md`, *Open* 6)

JUCE's LV2 wrapper **cannot** do either (source):

- `store()` writes the whole `getStateInformation` block as one base64 `atom:String` under a JUCE URI
  with `LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE`; `retrieve()` reads it back. Both **ignore the
  `features` argument**, so `state:mapPath`, `state:makePath` and `state:freePath` never reach the
  plugin, and the plugin cannot tell an absolute path from one inside the session.
- `extension_data` offers only `state:interface` (and JUCE's own recall feature); there is no
  `worker:interface`, and the ttl requires only `urid:map`, `opts:options` and
  `bufs:boundedBlockLength` (measured in `dsp.ttl`). Loading therefore runs on Agate's own threads
  (the loader pool, `PLAN.md` *Streaming*), as it does in every other format.

Answer to *Open* 6: **the fingerprint relink is the answer for LV2**, and the manual says so. Patching
JUCE's wrapper to pass `mapPath` through is the rejected alternative (a fork to carry across JUCE
updates, for one format). The case to test in M3 stays Ardour moving or renaming a session folder.

### (d) CLAP state context (project vs preset)

**Not available** (source, measured): the wrapper implements `clap.state` but not
`clap.state-context` (the probe: `state-context/2: no`), and JUCE's VST3 wrapper passes no state type
either. `getStateInformation` cannot tell a project save from a host preset save in any format.
Consequence for *Embed samples in the session* (`PLAN.md`, *Formats*): when on, it applies to every
state the host asks for, host presets included; the option's text says so. Upstream support would
need a new processor callback in clap-juce-extensions (clap-helpers already has
`stateContextSave/Load` virtuals); proposed as a small contribution, not a dependency.

### (e) CLAP thread pool

**Not available** (source, measured): the wrapper does not implement `clap.thread-pool` (probe: no).
A plugin could fetch the host's `clap_host_thread_pool` through `getExtension`, but the host's
`request_exec` calls back the plugin's `exec`, which the wrapper does not provide. Agate's voices
render on the audio thread (the performance budget is set for one core: `PLAN.md`), and its loader
and analysis threads are its own, outside the host's pool.

### (f) Auxiliary outputs

Covered under *Buses*: VST3 off by default and switchable by the host; CLAP always all on; LV2 all
ports present, the auxes and Record `connectionOptional`; Standalone Main only. A host that never
enables an aux still hears every zone through Main.

### (g) Tempo, transport, offline render

| Format | Tempo and position (`getPlayHead()->getPosition()` in `processBlock`) | Offline render (`isNonRealtime()`) |
|---|---|---|
| VST3 | from `ProcessContext`: tempo when `kTempoValid`, playing, PPQ when its flag is valid | `processMode == kOffline`, set in `setupProcessing` and on every `process` call |
| CLAP | from `clap_event_transport` (the process's transport, and `CLAP_EVENT_TRANSPORT` mid-block, where the wrapper splits): tempo, time signature, beats and seconds positions, playing, recording, loop | `clap.render`: `set_mode` → `setNonRealtime (mode != CLAP_RENDER_REALTIME)` (probe: `render: yes`) |
| LV2 | from `time:Position` atoms when the host sends them; between them JUCE advances the last position by the block length; the position in quarter notes comes from our patch (`common/DESIGN.md`) | the `lv2:freeWheeling` port, read on every `run` |
| Standalone | JUCE's `AudioProcessorPlayer` play head: time in samples, never playing, no tempo | never |

(source, all rows.) For Flex's *Follow tempo* (M2): when the play head has no tempo (Standalone, an
LV2 host that sends no `time:Position`), a Flex zone plays at its own tempo (the tempo factor 1, so
Speed and the matrix alone set its rate; `../dsp/flex/NOTES.md`, *As built in M2*). For the
Render tier: read `isNonRealtime()` at note-on (*Parameters*). **Offline and streaming**
(`../dsp/stream/NOTES.md`, *Underrun*): while non-real-time, a voice whose ring runs dry waits for
its data instead of fading out, because the host is not waiting on the sound card; real-time
playback never waits.

### (h) File drops on Linux (note only)

JUCE's X11 peer is an XDND target (source): it sets `XdndAware` on its window, accepts
`text/uri-list`, `text/plain` and `UTF8_STRING`, and for a URI list strips `file://`, unescapes each
line and hands the list to `FileDragAndDropTarget::filesDropped` (non-file URIs come through as text).
Whether a drag reaches a plugin editor embedded in a host's window depends on the source and on the
host's window nesting, not on JUCE (not verified). `PLAN.md` already plans the browser's *Send to* as
the way round Ardour's GTK drag; M4 tests drops from a file manager into Ardour, Bitwig, Reaper,
Carla and Zrythm.

### (i) Presets that are files: what `common/plugin` needs

Today a preset is a snapshot of parameter values plus named state-tree properties
(`PresetFormat::parameterIds`, `stateProperties`), factory presets are compiled-in value lists, user
presets are XML files with `.xml` in `<app data>/Myzel Audio/<Plugin>/Presets`, and `isModified()`
compares snapshots (source). An Agate preset is an instrument: a document with groups and zones that
references audio files. The file-backed kind, as a backward-compatible extension (every sibling's
presets and sessions unchanged):

1. **`PresetFormat::document`** (optional): the state-tree child that is part of the sound
   (`Instrument`), the file extension (`.agate`), and a codec: `read (File) → snapshot` and
   `write (snapshot, File) → Result` (JSON with relative paths computed against the destination).
   Without it, `.xml` and today's behaviour.
2. **`capture()`** adds a deep copy of the document child; **`apply()`** replaces it inside the same
   undo transaction as the parameters (the child swap goes through the undo manager), then calls
   `presetApplied()`, where Agate rebuilds the engine's instrument off the audio thread and starts
   the sample loads. A load never blocks the message thread on disk.
3. **`isModified()`** compares parameters as today, and the document by a revision number the host
   bumps on every edit (`PresetHost::documentRevision()`), not by deep comparison of a large tree.
4. **Factory instruments come from a folder** (the content pack, `PLAN.md` *Content*), read-only,
   beside the user folder; `FactorySnapshot` stays for compiled presets.
5. **Scanning reads headers only** (name, category, the info line) and parses a document on load;
   a folder of thousands of instruments lists without parsing each.
6. **Saving** offers *Save* (over the file the instrument came from) and *Save as* anywhere, since an
   instrument often lives beside its samples; the user folder is the default place.
7. **A/B** stores the document with the parameters (`SlotA`/`SlotB` in the UI state), so a session
   with A/B holds up to three documents, never audio.
8. **Mix lock:** Agate has no mix (`lockableIds` empty; `canLockMix()` false).
9. Agate's own UI-state key for the current instrument file's path, beside `presetName`.

**As built (M3, 2026-12-19)**, the kit side in `common/DESIGN.md`, *Presets, A/B, session*; Agate's
in `Presets.{h,cpp}` beside this file. Where it differs from the points above, the reason follows.

1. `PresetFormat::document` is a `PresetDocument`: `childType` `Instrument`, `fileExtension`
   `.agate`, `userFolderName`, `factoryFolder`, and three functions: `readHeader (File)`, `read (File,
   snapshot&) → Result` on the kit's reader thread, `write (File) → Result`. **Deviation:** `write`
   takes no snapshot; it is Agate's own `saveInstrumentFile`, which writes the instrument as played
   (the latched key switch, an edit still being located: Settled 35), newer than any snapshot the
   state tree holds. The kit never writes a sound that is not the live one (rename moves the file).
2. `presets::readPreset` reads the file (≤ 64 MiB) and parses it once for its `globals`, which become
   the snapshot's parameters (21: Quality stays the machine's choice); the `Instrument` child holds the
   file's text **verbatim** with the file as `documentPath`, so the instrument host's read reports what
   the file holds (clamps, unknown keys), as for a session. The kit swaps the child through one
   undoable action; `presetDocumentChanging` and `presetDocumentChanged` call the processor's
   `beginInstrumentChildChange` and `instrumentChildChanged`, which hand the child to
   `InstrumentHost::loadSessionDocument`: parsed and located on the host's worker, the parameters
   keeping the preset's values, the processor's document revision updated as `setStateInformation`
   does. Nothing in a load touches disk on the message thread. **Deviation (Settled 34):** a preset
   is a document load, so the history is cleared once it applies (`InstrumentBuilder::instrumentLoaded`):
   the swap is undoable only while the load is pending. `presetApplied` is not used: undo and redo
   must rebuild too, and it runs only after a load. Since the M3 review an undo or a redo over a
   rebuild in flight refuses whole (Settled 50): `PresetHost::presetDocumentBusy()` is
   `InstrumentHost::isLoading()`, the swap's `undo` and repeated `perform` refuse while it is true,
   and a `DocumentGate` action opens every load's transaction so a redo refuses before any
   parameter moves (an undo meets the swap first, as the last action); JUCE then clears the history,
   as Settled 34 asks. Before, an undo during the load swapped the child back while the host's
   worker was still building the loaded document, which then applied over the undone one.
   Tested in `AgateTests_presetkit` (a stand-in host, both directions).
3. `documentRevision()` is the XXH64 of the child's text, computed again only after a
   `ValueTree::Listener` on the state saw the child change (any thread: an atomic flag). A content
   hash rather than an edit counter, so the baseline in the session's UI state (`PresetBaseline`)
   still matches after a reload, and an edit undone to the same text reads as unmodified **when
   the text is what this version writes** (an `.agate` saved by this Agate, Settled 62): a file
   written by another version or by hand is read verbatim, and the first save or edit rewrites it
   in this version's form, so undoing that edit gives other bytes and the instrument reads as
   modified until saved. Known cases: a key switch latched since the load is written into the
   saved state's copy of the document (*State*), so after a reload such an instrument reads as
   modified; a sound applied without a baseline (`setInstrumentData`) reads as modified, since there is
   none to match. A new instance has no baseline either: while its `Instrument` child holds no text
   (`documentIsNew()`) and every parameter is at its default, it reads as unmodified (Settled 116); an
   edit undone back to no zones has text, so it reads as modified. The hash is
   computed on the message thread when the flag is set (about 1 ms per MB of document text,
   **not measured** separately; a 20,000-zone document is 1.3 MB).
4. **Factory folder:** `presets::factoryDirectory()`, `<app data>/Myzel Audio/Agate/Factory` unless
   `setFactoryDirectoryOverride` points elsewhere (tests), read when the presets are made. Factory files
   cannot be saved over (Save as). `<app data>` is `~/.config` on Linux (`$XDG_CONFIG_HOME` when set),
   `%APPDATA%` on Windows, `~/Library` on macOS. The content pack goes there as it is: the Browser's
   Factory place lists it and opens its instruments in place, but the instrument menu lists `.agate`
   files only (`PresetManager::scanDocuments`), so they show there once the pack is unzipped beside it
   (M5; `AgateTests "[factory]"` tests both). Per user only: a system-wide folder would need a second
   search root here and in the Browser.
5. `presets::readHeader` reads 4 KiB, then 64 KiB if `meta` has not ended, and pulls `category`,
   `author` and `description`'s first line through the formats' JSON reader; the name is the file's.
   A head that is not `"format": "agate"` is not listed; a meta past 64 KiB lists without one.
   Measured (2026-12-19, `AgateTests "[presets]"`): a 1.3 MB instrument of 20,000 zones lists from its
   first 4,096 bytes; 1,000 instruments of 159 kB list in 22 ms from the page cache and in 612 and
   690 ms out of it (`posix_fadvise DONTNEED`, two runs, load average about 4.7), on the message thread
   when the presets are made. The header read never allocated more than 4 × its input over 20,433
   truncated, bit-flipped and randomly damaged heads (`[presets][fuzz]`).
6. *Save* is `saveCurrent()` over `presetFile`, *Save as* `saveAs (File)` anywhere (the extension
   added), `saveUserPreset (name)` into the user folder. **Decision:** the user folder is
   `<app data>/Myzel Audio/Agate/Instruments`, not `Presets`: the files are instruments, which the UI
   names so, and no `.xml` parameter preset will ever share the folder. Rejected: `Presets`, the
   siblings' name.
7. A/B as specified; measured: a session with two instruments in A/B holds their three documents
   and nothing else (35.6 kB against 40.4 kB of the documents as escaped XML plus 8 kB; each sample
   alone is 72 kB).
8. As specified: `lockableIds` empty.
9. **Deviation:** the current file is the kit's UI-state key `presetFile`, not Agate's own: the kit's
   Save and its current-entry lookup (names repeat across folders) need it. The session's `UI` child
   (`presets::uiState`) appears the first time the presets are made.

`AgateProcessor::getPresets()` makes them on first use (the editor, M4), so an instance a host only
plays never scans a folder. The processor's own `loadInstrumentFile` stays as before (globals as
gestures, the child rewritten); the M4 editor opens files through `Presets::manager().loadFile` so
the preset field, the baseline and A/B follow. *(M3 integration)* The codec reads **every instrument
format** through `formats::importInstrument`: an import's child is the converted document with the
source file as its path, and its write refuses a file that is not `.agate`, so Save never
overwrites an `.sfz` or a bank (*Save as* gives it a file). One instrument of several (a bank's
preset, a library's, a pack's) cannot be named by a `File`, so `AgateProcessor::openInstrument
(file, item, name)` loads it through the host and, once it has applied, names it with `setOpened (name)`:
no file, so Save refuses until *Save as*, and a baseline, so it reads as unmodified until edited (Settled
117). A load that fails keeps the name of the instrument that stays. Known limit: a kit read still in flight when
such a load starts can apply after it (the newest request wins inside each path, not across them); M4's single
open command goes through one path. Rejected: an item encoded in a pseudo-path (`bank.sf2#12`) that the kit's
`loadFile` would pass on (every `File` call on it would then lie). Agate has no `ParameterUndoRecorder` until M4
wires one history for every edit (`OPERATIONS.md`), so a preset's parameter changes are not undo steps yet. Tests:
`AgateTests "[presets]"` (this side, through the processor), `AgateTests_presetkit` (the kit: the golden text and
the document kind on a stand-in codec).

## Answers to `PLAN.md` *Open* 5 and *Open* 6

- **Open 5 (CLAP per-note modulation and note expressions):** JUCE 9.0.5 has no CLAP of its own;
  clap-juce-extensions at `6bde108` exposes enough, but only when the processor asks: the CLAP note
  dialect, direct handling of note on, off, choke and expression events with their note IDs,
  outbound note-end events, polyphonic and monophonic parameter modulation on parameters that opt
  in, and voice info (items 1–7 under (a)). Out of the box it drops note IDs, expressions and chokes.
  So CLAP gets note expressions and per-note macro modulation in M1, and **MPE carries expression in
  every format** (LV2, VST3 through the CC emulation, CLAP's MIDI dialect, the Standalone), as the
  plan's fallback says. VST3 note expressions are dropped by JUCE and stay out of scope.
- **Open 6 (LV2 sample paths):** JUCE's LV2 wrapper passes no state features and has no Worker, so
  `state:mapPath` is out of reach without a fork; the fingerprint relink is the answer for LV2 (c).

## Built in M1

The integration of M1 part a (2026-12-03). **Design** unless marked; the provisional choices are
listed at the end of this section with the alternative each rejects.

**Processor** (`PluginProcessor`):

- **Engine:** created in the constructor with `makeEngineParts()`; `prepareToPlay` prepares it at
  the host rate and block size (under the engine lock it shares with the instrument host's snapshot
  builds), `reset` resets it, `processBlock` calls `Engine::process` once per block. Before
  `prepareToPlay`, or with no samples, the buffer is cleared.
- **Events:** one stream per block, `maxEventsPerBlock` (8192) pre-allocated: MIDI through the
  engine's `MidiDecoder` (MPE included) merged by sample offset with the CLAP direct events queued
  since the last block (`maxDirectEvents`, 2048, a fixed array, audio thread only). At equal
  offsets MIDI goes first, so an MPE controller sent with its note-on is in place for it; an event
  past either capacity is dropped and counted (`droppedEvents()`).
- **Parameters:** the 22 read once per block into `HostParameters` with the engine notes' mappings
  (Volume dB, Pan %/100, Tune st, Glide ms/1000, Poly Mode → `VoiceMode`, Macros %/100 plus the CLAP
  monophonic offset, Cutoff Hz, Resonance %/100, Amp times ms/1000, Sustain %/100, Quality →
  Draft, Standard, High, and Render whenever `isNonRealtime()`).
- **Buses:** each enabled stereo output bus becomes one of the engine's `OutputBuses` through
  `getChannelIndexInProcessBlockBuffer`; a zone routed to a disabled bus plays through Main (the
  engine's rule). Record's input channels are Main's in the shared buffer; the recorder reads them
  first (M2), then the engine overwrites them.
- **Transport:** tempo, PPQ position, time signature and playing from the play head, when it has
  them, per block.
- **Tail and latency:** latency 0 (no look-ahead anywhere in the engine). Tail: Amp Release plus the
  longest ENV 1 release offset any group or zone adds, at least 2 ms (the engine's end fade),
  recomputed per call; 0.15 s for a new session (tested). One-shot zones that outlast their
  release are not counted (a one-shot plays to its end whatever the release says; a host that
  stops processing after the tail cuts it).
- **CLAP** (a): `supportsNoteExpressions`, `supportsDirectEvent` for `NOTE_ON`, `NOTE_OFF`,
  `NOTE_CHOKE`, `NOTE_EXPRESSION`; the wrapper then offers and prefers the CLAP dialect (source:
  `supportsNoteDialectClap`'s default). A note-on needs its key and channel (no wildcards), and a
  velocity of 0 plays at 1/127, as MIDI's quietest note-on; note-off and choke take wildcards (a
  note-off by note ID with key and channel −1 ends that note; it ended nothing before the M1b review).
  `addOutboundEventsToQueue` sends `CLAP_EVENT_NOTE_END` for each of `Engine::noteEnds()` at its
  time plus the sub-block's offset; `voiceInfoGet` reports the instrument's voice cap as count and
  capacity with overlapping notes, and `voiceInfoChanged()` follows each applied instrument.
- **Per-note macros:** `MacroParameter` (the 8 macros) implements `clap_juce_parameter_capabilities`
  with monophonic and polyphonic modulation. Polyphonic modulation becomes a `noteMacro` event at
  the start of the coming sub-block (the wrapper passes no time); monophonic modulation is an atomic
  offset added to the macro's value. The wrapper routes a modulation with note ID −1 as monophonic
  even when it names a key (source), so per-key modulation without a note ID reaches every note.

**Instrument host** (`InstrumentHost`, one per processor):

- Three ways in: the session's document (`setStateInformation`, any thread), an `.agate` file
  (`loadInstrumentFile`: a preset, so its `globals` then set the parameters, one gesture each), and
  an edit (`setInstrumentData`: the whole `Instrument`; the session's document follows it). Saving
  (`saveInstrumentFile`) writes the parameters into `globals`, rebases the sample paths on the new
  file and makes that file the document's path. *(M2 review, Settled 34, 35)* It refuses while a
  load is pending, and otherwise writes the pending edit (`InstrumentHost::pendingEdit()`): a sample
  the worker has not located yet is located by its absolute path, so its relative path is written.
- **Threads:** a worker thread ("Agate instrument") reads documents and locates samples (formats'
  search, then each found file's header for frames, rate and channels); a 25 ms message-thread
  timer applies finished jobs, delivers the store's finished loads, rebuilds and publishes the
  snapshot, and runs `collectGarbage()`. Both start in the constructor and stop in its destructor
  (timer first, then the worker, before the engine goes): pluginval's open-close cycles leave
  nothing running. The store is process-wide (`../dsp/stream/NOTES.md`, *Store*); its callbacks
  reach a host through a weak token, so a load finishing after its instance closed does nothing.
- **Order:** each post has a revision; a job that is no longer the newest when it finishes never
  sounds. A failed read keeps the current instrument and reports why (`loadReport()`); missing or
  undecodable samples leave their zones silent and marked `missing`, the rest plays (tested).
- **Snapshots** are built and published on the message thread: once when the job applies (with
  whatever samples are ready: heads stream in) and again as each sample's load completes, until all
  are ready or failed (`isSettled()`).
- **Offline render** *(M1b review)*: a bounce started right after a load rendered silence until the
  message thread had run, which a host busy on it never guarantees. While `isNonRealtime()`,
  `processBlock` calls `settle()` first: under the host's lock it applies finished jobs, delivers
  the store's loads, publishes snapshots and collects garbage until the instrument is settled
  (polling at 1 ms while the worker or the loader still runs), so the first block plays the newest
  instrument whole. The host's state sits behind one lock (`hostLock`); its accessors return copies;
  listeners and load notices are delivered on the message thread only. Rejected: waiting for the
  message thread from the render thread (a host that renders on its message thread would never
  return).
- **Hosts without a message loop** (none known among the targets; the tests service the host by
  hand) would read the document but never publish it in real time; offline they settle as above.
- **Shutdown** waits up to 10 s each for the instrument worker and the loader's threads to leave a
  read in progress: a stalled network file can hold the host's unload that long.

**Tests** (`AgateTests`): `[integration]` (identity through the processor at 16, 24 and 32-bit,
resident and streaming, blocks 7, 64, 512, bit-exact; the session round trip with an instrument; an
`.agate` opened from a moved folder with its globals; a missing sample; CLAP tuning at the note-on,
choke with note end, per-note macro modulation; an offline render right after a load, unserviced,
equal to a settled one to the bit), `[demo]` (below), `[realtime]` (no allocation with
an instrument playing, resident and streaming, CLAP events and modulation in every block).

**Demo** (`tests/DemoTests.cpp`): an instrument built in code from the six VSCO excerpts (an
ensemble group of three looped zones on channel 1, a trumpet with two velocity layers on channel 2
routed to the disabled Out 2, a one-shot upright piano on channel 3; files at 44.1 kHz, host at
48 kHz), playing a 12.6 s phrase with a bend. Asserted: finite, peak below 0 dBFS and above
−26 dBFS, sound in every second, exact silence from 13.9 s, no voice left, no underrun; offline
streaming equal to resident to the bit; blocks 7, 64, 333 equal to 512 to the bit. Measured
(2026-12-03): peak −7.7 dBFS, RMS −22 to −26 dBFS per second over the phrase. `AGATE_DEMO_WAV=<path>`
keeps the render as a 24-bit WAV.

**Provisional choices** (M1 report): per-note macro modulation at the sub-block start (rejected:
none, the wrapper passes no time); CLAP note-on velocity 0 → 1/127 (rejected: dropping the note);
MIDI before CLAP events at equal offsets (rejected: arrival order); the process-wide store as a weak
singleton (rejected: a static store, *Threads*); snapshots built on the message thread (rejected:
on the worker, which would need the engine's build to be thread-safe against `prepare`); an edit
reusing the located samples' headers (rejected: re-reading every header per edit); the tail
formula above (rejected: the longest one-shot, which is unbounded for long files).

## Built in M2: the builder and the record path

- **`InstrumentBuilder`** (`getBuilder()`, made on first use, destroyed before the instrument host):
  drops, Quick's modes and slicing, Record and Drag MIDI as operations on the instrument, each one
  undo step on its `juce::UndoManager`; the analysis through one process-wide service
  (`../dsp/build/NOTES.md`, *In the plugin*).
- **Record path:** `prepareToPlay` gives the recorder the rate (a take in progress at another rate
  ends); `processBlock` hands it the Record input before the engine runs; `isRecordInputOn()` says
  whether the host feeds the bus (`../dsp/build/NOTES.md`, *Record*). Tested in `AgateTests
  "[build][processor]"`.
- **Host tempo:** `getHostTempo()`, the last block's, for Slice's tempo, Drag MIDI and Render Flex.
- *(Integration, 2026-12-18)* **Every call the editor makes**, with its threads, cancel and undo:
  `OPERATIONS.md` beside this file. The builder also runs the zone jobs (Find root key, Auto-loop,
  Crop, Normalise), Crop to new file, Render Flex and Live Flex, and `deliverPending()` where no
  message loop runs.
- *(Integration)* **The latest data.** `getInstrumentData()` returns `InstrumentHost::latestInstrument()`:
  the newest posted edit while its new samples are still being located, else the applied instrument.
  Before, it returned the applied one, so an operation committed right after a drop built on the
  instrument without the drop and would have undone it (found by the M2 demo).
- *(M3 integration)* **Loads of every format, relink, the browser's calls**: `OPERATIONS.md`, *Loads,
  relink and the browser*. A drop of one instrument file opens it; `relink` and `acceptRelinkOffer`
  are builder operations; the builder's analysis has the browser's disk cache behind it.
- *(Integration)* **Flex in the plugin:** `makeEngineParts()` builds the Flex factory, so Bungee is in
  every format's binary (its MPL-2.0 text and NOTICE paragraph since M1).
- *(M4)* **The on-screen keyboard's notes:** `playEditorNote (key, velocity, on)` queues a note for the
  next block (an SPSC FIFO of 64, drained at the block's start). A note-on is refused (false) when the FIFO is
  full; a note-off never is: past a full FIFO it sets a bit in a 128-bit set (two atomics) the block drains after
  the FIFO, so no key is left sounding. The editor counts the keys it holds and lets them go when it closes
  (`src/ui/DESIGN.md`, *The editor model*).
- *(M4)* **Preload's write:** `setPreloadFrames` applies at once and writes the settings file on the builder's
  I/O thread (`Browser::writeSettingsFile`: an in-process mutex, then the named inter-process lock, read-modify-write),
  never on the message thread.
- *(M4 integration)* **A file opened through the presets path** (the preset field, the Browser's Open, an
  instrument-file drop) applies its `ui` at the document swap (`Presets` keeps each read file's
  `uistate::openingUi` until then), as the host's file source does; a one-sound import opens in Quick.

## Gates (the hosting share)

What each `PLAN.md` gate asks of the processor layer, and where it stands.

| Gate | Hosting check | M0 |
|---|---|---|
| 1 Identity | the exact parameter values (Volume 0 dB → gain exactly 1 and skipped, Pan C → 1 and 1, Tune 0, Attack 0, Sustain 100 %); with no voice, every output channel is +0.0 bit for bit, whatever was in the buffer (Record's input included) | **passing**: `[parameters]` "the identity's values are exact"; `[silence]`: every layout (Record off/on × auxes none, two, all), noise in every channel, notes, bend, pressure and CCs arriving, rates 44.1–192 kHz, blocks 1, 7, 64, 512, 4096, every parameter at both ends |
| 7 Determinism | the MIDI stream reaches the engine with exact sample offsets in every format (source: VST3 events and CC emulation, CLAP MIDI and direct events, LV2 atom times); the engine is block-size independent because the CLAP wrapper splits host blocks (*(a)*, timing). Parameters are not sample-accurate in any JUCE format (VST3: last point per block; CLAP: sub-block start), so the gate runs with **static parameters** and MIDI only | M1: **passing** through the processor, `[demo][determinism]`: the demo at blocks 7, 64, 333 equals 512 to the bit |
| 11 State | save, move, reload; M0: round trip to the bit at both ends of every range and at a middle value, a reloaded session saves the same bytes, the instrument document kept untouched (a nested tree with properties), a missing instrument or parameter, foreign, garbage, empty and non-finite state | **passing**: `[state]`, 7 cases |
| Real-time (CLAUDE.md) | no allocation in `processBlock`: operator new counted on the calling thread over 200 blocks of 1 … 4096 samples with notes and random automation, in four layouts; the counter itself is checked to count | **passing**: `[realtime]`, 0 allocations |
| Buses (*Plugin metadata*) | the accepted and refused layouts above; pluginval at strictness 10 (bus listing, enabling all, disabling non-main, restoring the default) | **passing**: `[buses]`; pluginval VST3 and LV2 SUCCESS |
| 12 Perf | the processor's own cost per block (event merge, bus clearing) is part of M1's per-voice budget | M1 |

## Measured in M0

- `build-dev/plugins/agate/tests/AgateTests`: 24 test cases, 868 assertions, all passing;
  `ctest --test-dir build-dev/plugins/agate`: 24/24.
- `xvfb-run -a tools/pluginval.sh agate build-dev 10 vst3,lv2`: VST3 SUCCESS, LV2 SUCCESS, about 26 s
  for both. pluginval lists Inputs "Stereo", Outputs nine "Stereo", main bus 0 in and 2 out channels.
- `dsp.ttl`: `a lv2:InstrumentPlugin`; 20 audio ports, Record and Out 2 … 9 `connectionOptional`;
  port groups named Record, Main, Out 2 … Out 9; `pg:mainInput plug:input_group_1`.
- `moduleinfo.json`: Sub Categories Instrument, Sampler.
- The CLAP probe (a 111-line host written for this pass, kept outside the repository): it loads
  `Agate.clap`, prints the descriptor, asks for 20 extensions, lists the ports and note ports, and
  processes one 256-sample block with a CLAP note-on (note ID 42), a tuning expression and a choke.
  Result: features `instrument sampler stereo`; extensions present: audio-ports, note-ports, state,
  render, params, latency, tail, note-name, track-info, gui, timer-support; absent: state-context,
  thread-pool, voice-info, audio-ports-activation, configurable-audio-ports, audio-ports-config,
  preset-load, remote-controls, param-indication; input port 0 "Record" (2 ch, not main, in-place
  pair with Main), output ports "Main" (main) and "Out 2" … "Out 9"; note input dialects MIDI only;
  22 parameters; process status CONTINUE with a peak of 0 over all 18 output channels.

## Measured in M1

The integration, 2026-12-03, `build-dev` (Linux, GCC, Release, LTO off):

- `AgateTests`: 33 test cases, 5071 assertions, all passing; `ctest --test-dir
  build-dev/plugins/agate -j 4`: 302/302 (every area's suite with it), 32.5 s.
- `xvfb-run -a tools/pluginval.sh agate build-dev 10 vst3,lv2`: VST3 SUCCESS, LV2 SUCCESS, 27 s.
- `AgateTests_flex` (Bungee): passes; the library compiles without a warning.
- The demo render (*Built in M1*): peak −7.7 dBFS, exact silence after the releases, no underrun.
- Not measured here: the CLAP build in a CLAP host (the tests call the processor's CLAP entry points
  directly; the wrapper's dispatch is read from source), Windows and macOS (CI).

## Validated in M5

2026-12-19, `build-validate` (Linux, GCC 13, Release, LTO off), the M5 tree with the parallel agents'
changes of the day; the machine a desktop under the `powersave` governor (its USB-C ports read
"Discharging"; it has no battery), load average 4–7. Nothing here is a cycle figure.

**clap-validator 0.4.1** (free-audio, tag `0.4.1`, commit `152b982`, built from source with
`cargo install --locked`; `tools/clap_validator.sh` does the same on first use). Every test, each in
its own process (`--jobs 2`), and once more `--in-process`: **44 run, 35 passed, 0 failed, 1 warning,
8 skipped**, from the build folder and from the installed `~/.clap/Agate.clap` alike.

- **`param-conversions` failed on the first run** (measured), twice over:
  1. Read-outs that did not parse back to themselves: `0.00 ms` (Attack, Decay, Release, Glide under
     0.005 ms) parsed to 0 and read `0 ms` (Glide `Off`); `-60.0 dB` for −59.99 parsed to silence;
     `L 0.0` for a pan of −0.04 parsed to centre. Fixed in `Parameters.cpp` (**design**): the time
     read-out shows a non-zero time under the finest step as that step, `0.01 ms`, off by at most
     0.01 ms (half a sample at 48 kHz); Volume and Pan take a second decimal where one decimal would
     land on the floor or the centre (both move in 0.01 steps, so two decimals are exact). Rejected:
     two significant digits below 0.01 ms (`0.0042 ms`), exact but a number below one sample that
     means nothing to read, and a rule whose decimals at the 0.005 boundary depend on float rounding.
  2. **The CLAP wrapper garbles non-ASCII typed text** (source, measured): clap-juce-extensions'
     `paramsTextToValue` hands the host's UTF-8 to `getValueForText` as a `const char*`, which
     `juce::String` reads one byte per character, so `-∞ dB` (and a typed `−3` with U+2212) arrived
     as Latin-1 and parsed as nothing: the parameter jumped to its current value instead (Volume's
     floor came back as 0 dB). Agate's value-from-text now decodes such text once more as UTF-8
     (`decodedText` in `common/plugin/TypedNumber.h`: every character ≤ U+00FF, one above U+007F, and the bytes valid UTF-8) before
     parsing (**design**). Rejected: ASCII read-outs (`-inf dB`) in every format for one wrapper's
     quirk, and a patch to the wrapper (shared by every plugin, `cmake/patches/`). Basalt's and
     Calcite's parameters use the same characters and the same wrapper: not checked here.
  `tests/ParameterTests.cpp` "every read-out parses back to itself" runs the validator's check on its
  own points (i / 99) and on 20,001 more, through the wrapper's byte path too; without the repair it
  fails on Volume's `-∞ dB` (checked).
- **`state-invalid-random` warns** that 3 × 1 MB of random bytes loaded "successfully": the wrapper's
  `stateLoad` returns true whenever it read a non-empty stream, because JUCE's `setStateInformation`
  returns nothing (source: "JUCE has no way to report an unstream error"). CLAP's `ext/state.h` asks
  `load` to return true only when the state was restored; Agate cannot say so through the wrapper.
  What Agate does with such bytes is Gate 11's: a damaged state leaves the instrument as it was
  (`[state]`), and the validator saw no crash.
- **Skipped** (8): the preset-discovery factory (3; the wrapper has none), 64-bit audio (2; JUCE's
  float processor), `audio-ports-activation`, `audio-ports-config`, `configurable-audio-ports` (3; the
  wrapper implements none, *How each format shows the buses*).
- **An assertion-logging build** (Release with `JUCE_LOG_ASSERTIONS=1`) under the validator logs only
  the wrapper's own assertions: its `FIXME("Handle bypass and deactivated states")` in `process`, the
  parameter-event cookie checks (the validator's `param-set-no-cookies` sends null cookies, which
  CLAP allows and the wrapper then looks up by ID), and `juce::String`'s non-ASCII check in the
  wrapper's text path (item 2). None from Agate's code.

**pluginval 1.0.4, strictness 10**, VST3 and LV2, in a scratch `HOME`: SUCCESS both, 28 s, from the
build folder, from the installed `~/.vst3` and `~/.lv2`, and for the assertion-logging build with no
assertion logged.

**Package** (`tools/package.sh agate build-validate`): `Agate-0.1.0-linux-x86_64.tar.gz`, 43 MB (LTO
off), with the four formats, `LICENSE`, `NOTICE` (Bungee's paragraph), `LICENSES.txt` (Bungee, Eigen
and PFFFT, the MPL-2.0 text), `README.md` and `docs/MANUAL.md`. Its `install.sh` into a scratch `HOME`
puts `~/.vst3/Agate.vst3`, `~/.lv2/Agate.lv2`, `~/.clap/Agate.clap` and `~/.local/bin/Agate`, the
folders the root README names for a user install; pluginval and clap-validator pass from there;
`install.sh --remove` leaves only the empty folders and the settings file the plugin wrote (user data,
kept as every sibling's).

**The Standalone** (installed, and the assertion-logging build), started under `xvfb-run` with a
scratch `HOME` and `XDG_RUNTIME_DIR` (no audio server, so no device), the empty instrument it opens
with: alive after 10 s, nothing on stdout or stderr, no assertion; it quits on SIGTERM (status 143,
JUCE's default handler).

**Real-time with the editor open** (`tests/RealtimeEditorTests.cpp`, `[editor][realtime][paced]`):
64 zones, one 4 s stereo 24-bit file each, streaming (`loadIntoRam` off, the 32k-frame head), all 64
keys every 3 s with overlapping releases, CC 1 and the processor's blocks of 256 on a thread of their
own paced at 48 kHz for 20 s, while the calling thread plays the message thread: the editor's frame
clock (`animateFrame`), a full paint (`createComponentSnapshot`) per frame, a view change every 2 s
through Map, Wave, Mod and Quick, Volume and Filter 1 automated, the host's `service()`. Measured:
3,750 blocks, 0 late, 923–1,017 editor frames, 64 voices at once, 0 underruns, **0 allocations, 0
mutex locks and 0 try-locks on the audio thread**. Locks are counted by interposing glibc's
`pthread_mutex_lock` and `pthread_mutex_trylock` in `AgateTests` (they count only on a thread that
asks; elsewhere the check reads 0), and a self-check sees a `std::mutex` and a `juce::CriticalSection`.
The message loop is not pumped (`JUCE_MODAL_LOOPS_PERMITTED=0` in the tests), so the editor's
`Timer`s and posted messages do not run there; the snapshot tool's self-test runs those under xvfb.
**RealtimeSanitizer** (Gate 6) needs Clang ≥ 20: not installed on this machine, not run.

**CI, read and not pushed** (`.github/workflows/ci.yml`): CI last built Agate at M1 (green on Linux,
Windows and macOS until 2026-12-19); everything from M2 on has never run there. Found by reading:
unqualified `ssize_t` casts (JUCE defines `juce::ssize_t` on Windows only, outside the global
namespace) in `SoundFont.cpp`, `SoundFontReader.cpp`, `analysis/AudioFile.cpp` and `BrowserInfo.cpp`, now
`std::ptrdiff_t`; the snapshot tool's `setenv` (POSIX only) is left out on Windows, where the user
folders do not follow the environment. The UI self-test step's 3000 × 2000 screen is enough: the self-test passes there (its
3840 × 2400 check lays out the editor, it does not need the window on screen).

## Proposed changes to `PLAN.md`

Applied in the M0 integration (2026-12-02); item 8's engine fix is made in the engine's notes
(*Global parameters*), and MPE stays instrument data with the RPN 6 override.

1. ***Parameters*:** "IDs frozen at M1" becomes **frozen at M0** (this file, *Parameters*: the table of
   22 with ranges, defaults and mappings); no polyphony-cap and no bypass parameter; Quality is saved
   with the session but not in instruments or A/B. A *Settled* entry for the set.
2. ***Plugin metadata*:** the buses' names (Record, Main, Out 2 … Out 9); Record is not a main input
   (CLAP, VST3; LV2's ttl cannot say so); in CLAP every port is always active; mono Main refused; a
   zone routed to a disabled aux plays through Main. CLAP features `instrument sampler stereo`
   checked against CLAP 1.2.7.
3. ***Formats*:** remove "CLAP's `state-context` lets project saves embed and preset saves not": the
   wrapper has no state context (d); *Embed samples* applies to every save. LV2: *Open* 6 answered
   (c), the fingerprint relink is the answer and the manual says so.
4. ***Expression*:** *Open* 5 answered (a), (b): CLAP note expressions, note IDs, chokes, note end,
   per-note macro modulation and voice info through the wrapper's capability interface (M1); MPE
   decoded by Agate (JUCE's `MPEInstrument` locks and allocates); MPE settings are instrument data,
   overridden for the session by an incoming RPN 6; VST3 note
   expressions are out of scope.
5. ***Gates*, 7 Determinism:** with static parameters (automation is per block in JUCE's VST3 and per
   sub-block in the CLAP wrapper).
6. ***Shared infrastructure*:** `INSTRUMENT` exists (Agate did it, *Open* 4 closed; Ochre uses it);
   CI's auval uses `aumu` for instruments. The preset manager's file-backed kind is specified in (i)
   (M3). The text parsers Agate and Basalt share are in `common/plugin/TypedNumber.h` (issue #107).
7. ***Streaming*:** while the host renders offline, a voice may wait for its data instead of fading
   (g); real-time never waits.
8. ***Engine*:** Volume is a gain per output bus after the mix; Pan adds to every voice's pan (the
   engine notes' *Global parameters* row "bus gain and balance" for Pan contradicts their *Outputs*
   section and should go); the combination table under *How the parameters combine*. MPE: the engine
   notes keep it as instrument data with an RPN 6 override; worth a decision whether it should be a
   session setting instead (it describes the controller, not the sound).
9. ***Performance budget*:** no host thread pool in CLAP through the wrapper (e): the budget stays one
   core.

## Not verified

- How Bitwig, Reaper, Ardour, Carla and Zrythm treat a CLAP instrument with nine always-active
  outputs and a non-main stereo input; whether they send MPE to a CLAP note port that advertises the
  MPE dialect; whether VST3 hosts send per-channel MPE controllers through `IMidiMapping`.
- The CLAP sub-block timing above is read from the source, not measured with a processor that logs
  its block sizes.
- The LV2 state and Worker specifications themselves (record only); JUCE's behaviour is from its
  source.
- File drops into an embedded editor under X11 in each host.
- The Standalone's input muting and options dialog in JUCE 9.0.5 (for Record, M2).
- auval on macOS with `aumu` (CI has not run this change).

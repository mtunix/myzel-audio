# Return-track detection

Research for [issue #12](https://github.com/mtunix/myzel-audio/issues/12): can Cerulean and
Mulberry learn that they sit on a return (send) or bus track, so they can start fully wet there?
Research only; building the behaviour is a follow-up issue (sketch at the end).

**Built** 2026-12-11 in issue #12 as recommended, the spike (#21) still open: `common/DESIGN.md`,
*Start Wet*. One correction to *Extra code* below: `getExtension()` returns the extension but not the
host pointer its `get()` needs, so the processors do not derive from the capabilities class; the
helper keeps the host the wrapper hands out during construction (`clapHostStatic`) and asks one
message-loop turn after the first `prepareToPlay` (LV2 and AU prepare before they restore).

Researched 2026-12-03 against the dependencies the root `CMakeLists.txt` pins: JUCE 9.0.5,
clap-juce-extensions `6bde108`, which bundles CLAP 1.2.7 and clap-helpers. Local paths below are
relative to those checkouts (`~/.cache/CPM/juce/6c6f/`, `~/.cache/CPM/clap-juce-extensions/c01a/`).
Each claim links its source. A claim marked *inference* was not verified from a source.

Formats built (`cmake/MyzelPlugin.cmake:73-75`): VST3, LV2, Standalone and CLAP on every OS, plus
AU on Apple.

## Short answer

Only CLAP has a track-type signal: the `track-info` extension's flags
`CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK`, `IS_FOR_BUS` and `IS_FOR_MASTER`. VST3 and AU tell a plugin
the track's name (and, in VST3, colour and index), never its type. LV2 and the Standalone tell it
nothing. No host documents which CLAP flags it sets. JUCE 9 forwards name and colour only;
clap-juce-extensions drops the flags.

| Format | Track type? | API | When it arrives | JUCE 9 / clap-juce-extensions today |
|---|---|---|---|---|
| CLAP | yes: return, bus, master flags | host extension `clap.track-info/1` (`clap_host_track_info::get`), plugin extension `clap_plugin_track_info::changed` | plugin pulls it whenever it likes from `init()` on; host calls `changed()` on every change; no order against `state.load` | wrapper forwards name and colour to `updateTrackProperties` only on `changed()`, never at `init()`; flags dropped |
| VST3 | no: name, colour, index, UID, index namespace, plugin location | `Vst::ChannelContext::IInfoListener::setChannelContextInfos` on the edit controller | host pushes it any time from *Initialized* on, UI thread; no order against `setState` | name and colour to `updateTrackProperties`; other keys dropped |
| AU (v2, v3) | no: a display string | `kAudioUnitProperty_ContextName` / `AUAudioUnit.contextName` | host sets it after initialisation (developer report) and on rename | name to `updateTrackProperties` |
| LV2 | no | none in the LV2 spec or Ardour's extensions | never | nothing |
| Standalone | no (there is no track) | none | never | nothing |

## Per format

### CLAP

The extension, in `clap-libs/clap/include/clap/ext/track-info.h`
([upstream](https://github.com/free-audio/clap/blob/1.2.7/include/clap/ext/track-info.h)):

- IDs `CLAP_EXT_TRACK_INFO` = `"clap.track-info/1"` (line 11) and `CLAP_EXT_TRACK_INFO_COMPAT` =
  `"clap.track-info.draft/1"` (line 15, "may be removed in 2026"). A plugin asks for both;
  clap-helpers does (`clap-libs/clap-helpers/include/clap/helpers/host-proxy.hxx:28-30`).
- Flags (lines 21-34): `CLAP_TRACK_INFO_HAS_TRACK_NAME`, `HAS_TRACK_COLOR`, `HAS_AUDIO_CHANNEL`,
  `CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK` (commented "This plugin is on a return track, initialize
  with wet 100%"), `CLAP_TRACK_INFO_IS_FOR_BUS`, `CLAP_TRACK_INFO_IS_FOR_MASTER`.
- The header's purpose (lines 7-9): "useful when the plugin is created, to initialize some
  parameters (mix, dry, wet)". This issue is the extension's stated use case.
- `clap_host_track_info::get (host, clap_track_info_t*)` (line 61) and
  `clap_plugin_track_info::changed (plugin)` (line 54), both `[main-thread]`.

When: the plugin may not call the host in `create_plugin`
(`clap-libs/clap/include/clap/factory/plugin-factory.h:31`, "The plugin is not allowed to use the
host callbacks in the create method"); from `init()` on it has "complete access to the host and
host extensions" (`plugin.h:46-53`). `activate()` is `[main-thread & !active]` (`plugin.h:67`), so
the first `prepareToPlay` is also a legal point to ask. CLAP specifies no order between `init`,
`state.load` and `activate`, and nothing tells a fresh instance from a restored one except that
no `state.load` has happened yet.

### VST3

`pluginterfaces/vst/ivstchannelcontextinfo.h` in JUCE's bundled VST 3.8.0 SDK
(`modules/juce_audio_processors_headless/format_types/VST3_SDK/`;
[Steinberg reference](https://steinbergmedia.github.io/vst3_doc/vstinterfaces/namespaceSteinberg_1_1Vst_1_1ChannelContext.html)):

- `IInfoListener::setChannelContextInfos (IAttributeList*)` (line 160), optional, extends
  `IEditController`, since 3.6.5. Thread and state note: "[UI-thread & (Initialized | Connected |
  Setup Done | Activated | Processing)]" (line 159). "As soon as the plug-in provides this
  IInfoListener interface, the host will call setChannelContextInfos for each change" (lines
  50-51).
- Keys (lines 214-260): `kChannelUIDKey`, `kChannelRuntimeIDKey`, `kChannelNameKey`,
  `kChannelColorKey`, `kChannelIndexKey`, `kChannelIndexNamespaceOrderKey`,
  `kChannelIndexNamespaceKey` (examples "Input", "Output", "Channel"), `kChannelImageKey`,
  `kChannelPluginLocationKey`.
- `kChannelPluginLocationKey` takes `ChannelPluginLocation` (lines 170-175): `kPreVolumeFader`,
  `kPostVolumeFader`, `kUsedAsPanner`. It is the slot position within a channel, not the channel's
  type. No source found says any host sets it.
- No key gives the channel type. `kChannelIndexNamespaceKey` could in principle name an "FX" or
  "Group" namespace in Cubase; no source documents the values any host sends (*unverified*).

When: any time after `initialize`, before or after `setState`, `setActive` or processing.

### AU

- `kAudioUnitProperty_ContextName`, bridged to `AUAudioUnit.contextName` (macOS 10.11): "Information
  about the host context in which the audio unit is connected, for display in the audio unit's
  view. For example—a host could set 'track 3' as the context"
  ([Apple](https://developer.apple.com/documentation/audiotoolbox/auaudiounit/contextname)). A
  display string; no track type.
- When: "arrives just after initialisation and updates on rename" in Logic Pro, GarageBand and
  Live 12.2.7; Logic and GarageBand send the track name, Live sends `<device name>/<track name>`
  ([developer report, Sineless #172, 2026-10-18](https://github.com/orizonaudio/Sineless/issues/172)).

### LV2

No LV2 extension carries a track name or type. The core extensions
([lv2plug.in/ns](https://lv2plug.in/ns/)) cover options, state, time, units, presets and the
like; Ardour's own extensions (`lv2_extensions.h`:
[doxygen](https://ardour.org/files/doxygen/lv2__extensions_8h.html)) are inline display,
automation, licence, routing, midnam, bank/patch and export. JUCE's LV2 wrapper
(`modules/juce_audio_plugin_client/juce_audio_plugin_client_LV2.cpp`) never calls
`updateTrackProperties`; it reads `LV2_OPTIONS__options` for buffer sizes and the UI scale factor
only (lines 1502, 1845).

### Standalone

There is no track. JUCE's Standalone wrapper (`juce_audio_plugin_client_Standalone.cpp`,
`Standalone/`) never calls `updateTrackProperties`.

## Hosts

What a plugin learns per host and format. "–" means the host does not load the format.

| Host | CLAP | VST3 | AU | LV2 |
|---|---|---|---|---|
| Reaper | name, colour, channel count, and `IS_FOR_MASTER` on the master track; never `IS_FOR_RETURN_TRACK` or `IS_FOR_BUS` (surveyed 2026-12-27 in 7.86 on Linux, below); since 7.29 ([whatsnew](https://www.reaper.fm/whatsnew.txt): "CLAP: support reporting track name, color, other info to plugins") | name, GUID, colour, index since 5.962 (same file: "VST3: support notifying plug-ins of track title, GUID, color, and index via IInfoListener interface") | name since 7.17 (same file: "AU: provide track name context info for plugins that request it") | loaded since 6.24 (same file: "FX: add LV2 plug-in support"); nothing |
| Bitwig Studio | track-info since 5.1 ([5.1.3 notes](https://downloads.bitwig.com/5.1.3/Release-Notes-5.1.3.html): "CLAP plug-ins: Added missing track info implementation"); which flags: undocumented | track info sent ([4.3.5 notes](https://downloads.bitwig.com/4.3.5/Release-Notes-4.3.5.html): "VST3: crash with plugins using track info, on tracks with very long name") | – (*inference*) | – (*inference*) |
| Ableton Live | – (no CLAP in the [Live 12 release notes](https://www.ableton.com/en/release-notes/live-12/); Ableton forum [request thread](https://forum.ableton.com/viewtopic.php?p=1823301)) | name, index, colour since 10.1.2 ([Live 10 notes](https://www.ableton.com/en/release-notes/live-10/): "Added support for the IInfoListener interface in VST3 plug-ins. Supported properties include Live's track name, track index and track color"); name and colour come in separate calls ([nih-plug PR #260](https://github.com/robbert-vdh/nih-plug/pull/260)) | `<device>/<track>` ([Sineless #172](https://github.com/orizonaudio/Sineless/issues/172)) | – |
| Logic Pro | – | – | track name ([Sineless #172](https://github.com/orizonaudio/Sineless/issues/172); an older [JUCE forum thread](https://forum.juce.com/t/anyway-for-a-juce-plugin-to-detect-get-track-name-color-from-host-daw/17504) says Logic 10.3.1 did not set it) | – |
| Cubase / Nuendo | – ([CDM on Cubase 15](https://cdm.link/cubase-15/): "they didn't add CLAP plug-in support") | Steinberg's own interface; works in Cubase per a [JUCE forum post](https://forum.juce.com/t/plugin-add-support-for-channel-number-and-channel-category-in-vst3/33766) (2019); which keys beyond name and colour: undocumented | – (*inference*) | – |
| FL Studio | loaded since FL Studio 2024 ([changelog](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/WhatsNew.htm), 21.2.99 Beta 2: "17071 Added preliminary support for CLAP plugins"); name and colour, fixed in 24.2.99 Beta 4 (same changelog: "19621 Wrapper: the CLAP version of FabFilter Pro-Q 4 doesn't show track names", "19639 … doesn't show the correct track color"); which flags: undocumented | name, colour per third-party developers ([nih-plug PR #260](https://github.com/robbert-vdh/nih-plug/pull/260)); not in Image-Line's changelog | loaded on macOS (same changelog: "20418 Can't type into edit fields in 3rd party plugins (AU/VST/CLAP)"); name: unverified | – |

**Surveyed: REAPER 7.86, Linux, 2026-12-27** (the diagnostic build of *Surveying a host*, new instances inserted by script):

| Track | Flags |
|---|---|
| ordinary, and one inside a folder | `HAS_TRACK_NAME`, `HAS_TRACK_COLOR`, `HAS_AUDIO_CHANNEL` |
| one that only receives a send | the same |
| folder (group) | the same |
| master | the same and `IS_FOR_MASTER`, the name empty |

- **The track info comes late.** At `activate` `get()` answers with no flags and no name. `changed()` follows 65 to 200 ms after it, except for
  the first instance of the session, which had it at once. Start Wet decides a turn after the first `prepareToPlay`, so before that. In
  REAPER nothing is lost, as it flags no returns. In a host that does and is as late, Start Wet would miss the flag: look for this in Bitwig.
- **Reopening a project:** `activate`, then `state.load`, then the first main-thread turn, then `changed()`. Wet was left alone each time.
- **A rename and a move to another track** each bring a `changed()` with the new name.

Notes:

- No host documents setting `CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK` or `IS_FOR_BUS`. Bitwig
  co-authored CLAP and has FX tracks, so it is the likeliest host to set the return flag
  (*inference*). Reaper has no return-track type (any track can receive sends) and FL Studio has
  no dedicated return tracks, so they cannot set it meaningfully (Reaper: surveyed; FL Studio: *inference*).
- One developer reports that over CLAP the Reaper track name never arrives
  ([bambi #13](https://github.com/Looderso/bambi/issues/13)), against another who saw it
  ([nih-plug PR #260](https://github.com/robbert-vdh/nih-plug/pull/260), "REAPER CLAP shows track
  info"). It arrives in 7.86, but after `activate`.
- Reaper also exposes its own API to plugins (CLAP: `cockos.reaper_extension` since 6.71, per
  [whatsnew](https://www.reaper.fm/whatsnew.txt)), through which a plugin could inspect its track's
  routing. Reaper-only; not considered further.
- The six hosts that matter for VST3 and AU give a name at best, so detection on VST3 and AU would
  rest on a name heuristic. Default names for return tracks (Live "A Reverb", Cubase "FX 1-…",
  Logic "Aux 1") are *inference*, and users rename them; Reaper has no default at all.

## JUCE 9 and clap-juce-extensions today

JUCE 9.0.5:

- `AudioProcessor::TrackProperties` (`modules/juce_audio_processors_headless/processors/juce_AudioProcessor.h:1360-1368`,
  [upstream](https://github.com/juce-framework/JUCE/blob/9.0.5/modules/juce_audio_processors_headless/processors/juce_AudioProcessor.h#L1360)):
  `std::optional<String> name` and `std::optional<uint32> colourARGB`, "other properties may be
  added in the future". `virtual void updateTrackProperties (const TrackProperties&)` (line 1383),
  message thread, "entirely up to the host when and how often".
- Changes since JUCE 8: the fields became `std::optional` in 8.0.5, and `colour` became
  `colourARGB` in 8.0.9 (`BREAKING_CHANGES.md:1022`, `:1336`). JUCE 9 adds no track-type field.
- VST3: `JuceVST3EditController` implements `IInfoListener` (`juce_audio_plugin_client_VST3.cpp:841`);
  `setChannelContextInfos` (lines 1141-1171) reads `kChannelNameKey` and `kChannelColorKey` only
  and calls `updateTrackProperties` directly on the message thread, otherwise via `callAsync`.
- AU v2: the wrapper listens to `kAudioUnitProperty_ContextName` from construction
  (`juce_audio_plugin_client_AU_1.mm:183`) and forwards the name (lines 2659-2668). AUv3:
  `setContextName` (`juce_audio_plugin_client_AUv3.mm:464-472`) does the same.
- LV2, Standalone: nothing.

clap-juce-extensions `6bde108`:

- `trackInfoChanged()` (`src/wrapper/clap-juce-wrapper.cpp:1216-1240`,
  [upstream](https://github.com/free-audio/clap-juce-extensions/blob/6bde108329ff9fc24404b79b8b397261a75cf6a8/src/wrapper/clap-juce-wrapper.cpp#L1216))
  calls `trackInfoGet`, copies name and colour into `TrackProperties` and calls
  `updateTrackProperties`. The `IS_FOR_*` flags and the channel info are dropped.
- `init()` (lines 547-557) does not query track info. The wrapper asks only when the host calls
  `changed()`, so a host that reports track info once and never calls `changed()` leaves the
  processor without it.
- A processor that derives from `clap_juce_extensions::clap_juce_audio_processor_capabilities` can
  call `getExtension (name)` (`include/clap-juce-extensions/clap-juce-extensions.h:340-347`), which
  goes to `host->get_extension` (wrapper lines 493-495). During construction it reaches the host
  through `clapHostStatic` (wrapper lines 2647-2650), but that is inside `create_plugin`, where
  CLAP forbids host calls. `clap_properties::is_clap` (header line 51) tells the processor it runs
  as CLAP.

Extra code the feature needs:

| Need | Extra code |
|---|---|
| CLAP flags in the processor | Derive the processor (Cerulean, Mulberry; via a shared helper in `common/plugin/`) from `clap_juce_audio_processor_capabilities`, link `clap_juce_extensions` into the shared targets, and call `clap_host_track_info::get` (asking for both extension IDs) on the main thread. No change to the cached clap-juce-extensions needed. |
| A point to ask | The first `prepareToPlay` when `is_clap` (CLAP `activate`, main thread), and `updateTrackProperties` (reached from the host's `changed()`; read the flags there via `getExtension`). Upstreaming a flags field or an `init()` query to clap-juce-extensions is optional. |
| VST3 keys beyond name and colour | A custom `IInfoListener` via `VST3ClientExtensions::queryIEditController` (`juce_VST3ClientExtensions.h:67`); JUCE prefers the user's interface but asserts in debug (`juce_audio_plugin_client_VST3.cpp:371-389`). Not worth it: no key gives the type. |
| AU, LV2, Standalone | Nothing to add; there is no type to read. |

## Session restore never changes Wet

The maintainer's rule. No format orders track info against state restore, so the design cannot
rely on order. It keeps the rule with one latch per instance:

1. `setStateInformation` sets a `stateRestored` flag (session load, duplicate, or a host's default
   preset alike) before it restores the tree.
2. The start-Wet decision runs once per instance, at the first `prepareToPlay`. If
   `stateRestored` is set, it does nothing and never runs again. Otherwise it reads the track
   info (CLAP) or the preference, and may turn Wet on.
3. Later track-info changes (`changed()`, a rename, moving the instance) never touch Wet.

Both orders hold:

- **Restore first, track info later:** the latch is set; nothing changes.
- **Decision first, restore later** (a host that activates before it loads state): Wet may be
  turned on, then the restore writes the saved Wet over it, because the session tree carries every
  parameter (`common/plugin/SessionState.h:22-28`). The restored value wins. The cost: the host sees
  one parameter edit while the session loads and may mark the project modified (*inference*).
  The follow-up must check this in each CLAP host.

Failures fall on the safe side: a host that calls `setStateInformation` on a fresh insert (a
user's default preset in Logic or Reaper, a duplicate) just gets no automatic Wet.

Presets: loading a preset sets Wet and Mix unless the mix lock is on
(`plugins/cerulean/docs/MANUAL.md:104-107`, `plugins/mulberry/docs/MANUAL.md:116-117`). Turning
Wet on alone would be undone by the first preset browse; the automatic start should turn the mix
lock on with it, which is what the manual already advises on a send.

## Options

| Option | Coverage | Risk |
|---|---|---|
| Track-type detection | CLAP only, and only in hosts that set the flag; none documented (Bitwig likeliest) | small code, standard behaviour (the CLAP header asks for exactly this); does nothing in Live, Logic, Cubase |
| Name heuristic | VST3 and AU hosts that send a name | default names unverified and renamed by users; Reaper has none; a track named "FX" or "Verb" on an instrument would start wet; silent wrong guesses |
| ⚙ preference, "start new instances Wet" | every format, every host | the user decides once per plugin; wrong for someone who uses the same plugin on inserts and sends |
| Nothing | – | users keep pressing Wet on sends |

## Recommendation

A combination: CLAP track-type detection plus one ⚙ preference, both behind the fresh-instance
latch, and no name heuristic.

The ⚙ menu gets **Start Wet** with three choices, stored per plugin and shared by every instance
(the `<plugin>.settings` file the view preference already uses, `common/ui/ViewMode.h:25-29`):

- **On return tracks** (default): Wet and the mix lock on when the CLAP host flags
  `IS_FOR_RETURN_TRACK`; otherwise nothing.
- **Always**: every new instance starts Wet with the mix lock on, in every format.
- **Never**.

`IS_FOR_BUS` and `IS_FOR_MASTER` stay unused: a reverb on a group bus is an insert, not a send.

Before building, a spike confirms which CLAP hosts set the flag; if none sets it, "On return
tracks" collapses to the preference alone.

## Follow-up issue sketch

**Title:** common: Start Wet on new instances on a return track, or always (⚙ Start Wet)

**Summary:** Cerulean and Mulberry start fully wet, with the mix lock on, when a new instance is
created on a CLAP return track, or always when the user chooses so in ⚙. A session restore never
changes Wet. Research: `docs/research/return-track-detection.md`.

**Desired behaviour:**

- ⚙ menu item **Start Wet**: On return tracks (default) / Always / Never; stored per plugin in the
  settings file, shared by all instances.
- On a new instance (no `setStateInformation` before the first `prepareToPlay`): if Always, or if
  On return tracks and the CLAP host reports `CLAP_TRACK_INFO_IS_FOR_RETURN_TRACK`, turn Wet and
  the mix lock on.
- A shared helper in `common/plugin/` holds the latch and the CLAP query; the processors call it.
- Session restore, duplicate, host default preset, later track-info changes: Wet untouched.
- The automatic change creates no plugin undo step and does not mark the preset modified.

**Acceptance criteria:**

- [ ] Spike: a logging build records the `clap_track_info` flags on return, group, master and
      normal tracks in Bitwig, Reaper and FL Studio; the research doc's host table is updated
- [ ] New CLAP instance on a flagged return track starts Wet with the mix lock on
- [ ] Always: a new instance in any format starts Wet with the mix lock on
- [ ] Tests: restore-before and restore-after orders both leave the saved Wet (processor-level
      test that drives `setStateInformation` and `prepareToPlay` in both orders)
- [ ] Reopening a saved session in Bitwig and Reaper (CLAP) leaves Wet as saved and the project
      unmodified
- [ ] `MANUAL.md` (both plugins), `common/DESIGN.md` (⚙ menu), and the plugins' `DESIGN.md` UI
      state keys updated
- [ ] pluginval passes for both plugins

**Out of scope:** name heuristics, other plugins, VST3 channel-context keys beyond name and colour.

## Surveying a host

Which flags a host sets, and when, is still open (#21). A diagnostic build logs it (#53). Build it
on the system the host runs on, with the tools [DEVELOPMENT.md](../../DEVELOPMENT.md#building)
lists (CMake, Ninja, a C++20 compiler; on Windows run it from the *x64 Native Tools Command Prompt
for VS*, which has Ninja and the compiler on its path). FL Studio has no Linux build, so survey it on
Windows or macOS.

```sh
cmake -S . -B build-survey -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_ENABLE_LTO=OFF \
      -DMYZEL_PLUGINS=cerulean -DMYZEL_LOG_TRACK_INFO=ON
cmake --build build-survey --target Cerulean_CLAP
```

CMake warns that the option is on: this build is never released. The plugin is
`build-survey/plugins/cerulean/Cerulean_artefacts/Release/CLAP/Cerulean.clap` (a folder on macOS:
copy it with `cp -R`). Put it where the installer put the released one, replacing it (two copies
with the same ID and the host may load either); the folders are in the root README's
[install tables](../../README.md#installing):

| | CLAP folder |
|---|---|
| Linux | `~/.clap` (installed for you) or `/usr/lib/clap` (for everyone) |
| macOS | `/Library/Audio/Plug-Ins/CLAP` |
| Windows | `C:\Program Files\Common Files\CLAP` |

Rescan plugins in the host. Afterwards, reinstall the release to put the normal plugin back. Mulberry
logs the same way (`-DMYZEL_PLUGINS=mulberry`, `--target Mulberry_CLAP`).

In the host, insert a new Cerulean on a normal (audio) track, a return (FX) track, a group (folder,
bus) track and the master track. Then save the project, close it and reopen it, and move one instance
to another track. Every CLAP instance appends to `~/myzel-track-info.log` (the user's home folder;
on Windows `%USERPROFILE%`, on macOS `/Users/<name>`), one line per event:

```
2026-12-11 10:15:02.123  Cerulean #a3f2.3  activate  flags 0x09 HAS_TRACK_NAME|IS_FOR_RETURN_TRACK  name "FX 1"  via clap.track-info/1
```

- `after-init`: the first main-thread turn after the instance was created (CLAP forbids asking
  earlier); the line also names the host and its version.
- `state.load`: the host restored a state (`setStateInformation`); a session, a duplicate or a
  default preset.
- `activate`: the first `prepareToPlay`.
- `changed`: the host's `clap_plugin_track_info::changed()`, which clap-juce-extensions passes on as
  `updateTrackProperties`; the plugin asks the host again there. A `changed()` whose `get()` fails
  never reaches the plugin.
- `decide: …`: Start Wet's decision, a turn after the first `prepareToPlay`, with its outcome
  (`Wet 100 %, mix locked`, `not a return track, dry`, `Start Wet is Never, dry`, or `session
  restored, Wet left alone`); with ⚙ Start Wet on *On return tracks*, the flags on that line are
  what the decision read.

Each line holds what the host answers at that moment: the flags in hex and by name, the track name
and which ID answered (`clap.track-info/1` or the draft `clap.track-info.draft/1`), or `no
track-info extension`, or `get() returned false`. Lines are written in the order the events happen
on the main thread, so `state.load` before `after-init` means the host loaded the state before its
event loop turned. An event called off the main thread is asked and written on its next turn, and says
so. An instance is `#<process>.<n>`: hosts that sandbox plugins run them in several processes, each
counting from 1. Note the track each instance sits on: the log does not know. Each line is appended
in one write, so on Linux and macOS instances in several processes keep their lines whole (Windows
seeks to the end before it writes, so two lines in the same instant may rarely collide). Tests built
with the option log into their scratch folder, not the home folder.

## Claims not verified from a primary source

- Which `CLAP_TRACK_INFO_IS_FOR_*` flags Bitwig and FL Studio set (no source; Bitwig
  setting the return flag is *inference*).
- FL Studio implementing VST3 `IInfoListener` (third-party claim only) and setting the AU context
  name.
- Cubase/Nuendo implementing `IInfoListener` (2019 JUCE forum post; no Steinberg host doc), and
  the values Cubase sends for `kChannelIndexNamespaceKey` and `kChannelPluginLocationKey`.
- Logic setting `kAudioUnitProperty_ContextName` today and its timing (one developer report,
  2026-10-18; an older forum post says Logic 10.3.1 did not).
- Ableton Live not hosting CLAP (absence from Live 12 release notes and an open forum request; no
  Ableton statement).
- Bitwig not hosting AU or LV2, and Cubase not hosting AU.
- Default return-track names in Live, Cubase and Logic.
- A host marking a project modified when a plugin turns Wet on during session load.

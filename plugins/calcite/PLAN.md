# Calcite: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `HISTORY.md` (full
status entries). Each section moved there keeps a stub heading here.

> Plugin pair: **Calcite Tap** and **Calcite Switch** (name provisional, unscreened, *Open* 1) ·
> Vendor: **Myzel Audio** · A utility of the **third lane** (the tools), after
> [Halite](../halite), [Basalt](../basalt) and [Galena](../galena)

A one-button reference switch for the master bus. Put a commercial track on its own track in the
project, on the grid next to your song. **Calcite Tap** on that track takes its audio and keeps it
off the master bus. **Calcite Switch**, last on the master bus, has one button: press it and you
hear the reference **alone, without your mastering chain**, in place of your mix. Press it again
and you are back on the mix. References sit beside Mix in slots, each one click away: room for
three, the window widening for each one more, up to sixteen (*Settled* 42). With Match on, each
plays at the mix's loudness, so the comparison is about tone and balance, not about which one is
louder.

- **The reference never touches the mastering chain.** Tap outputs silence, so the reference
  reaches the master bus only through Switch, after the chain.
- **The reference stays on the grid.** It is an ordinary track: it follows the transport, loops,
  seeks and the arrangement in sync with the song, and you edit it with the DAW's own tools.
- **One button.** Everything else (crossfade, render safety) works without being set; the loudness
  match is one switch (off by default, *Settled* 41).

## Why a pair

A plugin only sees the audio that reaches it. A plugin at the end of the master chain cannot reach
back past the plugins before it, and no plugin format gives a plugin the DAW's mixer (solo, mute,
routing). So the reference is taken where it is still clean, on its own track, and handed to the
end of the master chain through memory the two plugins share. Muting the mix is then a matter of
Switch replacing its own input, which needs no access to the mixer.

The commercial tools of this kind (ADPTR Metric AB, Mastering The Mix REFERENCE; *References*)
load the reference files inside the plugin. Calcite keeps them on the grid instead; that is the
reason to build it.

## The lane, applied

- **Name** is a mineral: calcite. Clear calcite (Iceland spar) is birefringent: look through it
  and you see two images side by side, the mix and the reference. Calcite was on the lane's list
  of ideas (`../halite/PLAN.md`).
- **One style, the workbench:** the Navy canvas and the lane palette (*Settled* 51), free resizing; a small window.
- **Measured against the task:** the switch, the handover between the plugins and the loudness
  match are gated (*Gates*).
- **When idle:** with the button on Mix, Switch's output is bit-identical to its input. Tap's
  output is always silence (by design, not idle behaviour).

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as the siblings |
| Framework | **JUCE 9**, C++20, CMake + CPM, Catch2, from the repository root (`plugins/calcite`) |
| Platforms | **Linux first.** Windows and macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2. No Standalone: a pair split across a host is the whole point (Agreed 10) |
| Use | A/B against a reference track while mixing and mastering (Agreed 1) |
| Plugins | **Two plugins from one folder**, Tap and Switch, sharing the code (Agreed 7) |
| Handover | Tap → Switch through lock-free OS shared memory, keyed by timeline position (Agreed 15, 16; *The handover*) |
| Reference path | Tap outputs silence; Switch plays the reference in place of the mix (Agreed 2, 3) |
| Loudness match | **Off by default** (*Settled* 41), gain on the reference only (Agreed 5, 12) |
| Switching | Equal-power crossfade, 20 ms, between any two of Mix and the reference slots (Agreed 6, *Settled* 42, 47) |
| Offline render | Switch passes the mix whatever the button (Agreed 9) |
| Latency | Both report 0 with Switch on the master bus, the default. The reference skips the chain's latency and plays slightly early (*Latency*). Placement Any track: Switch reports 20 ms (*Placement*, Agreed 21), and so do the Taps in its slots (*Settled* 62) |
| Stereo | Mono or stereo on both; a mono Tap feeds both sides of Switch |
| MIDI | None |
| Presets | None. The shared state code only (session restore); nothing worth a preset |
| UI | Workbench, one small window each: Switch's panels, Mix and the slots, the lane palette (*UI*, Agreed 19, *Settled* 48, 51; `src/ui/DESIGN.md`) |

## The two plugins

### Calcite Tap (on the reference track)

- Last insert on the reference track. It sees the track's audio **before the fader and pan**: the
  fader does not change what Switch plays (Switch has its own Trim).
- Writes every block into its FIFO, then **outputs silence**. The track stays routed to the master
  bus as usual; no routing changes, no mute.
- **Name:** a text field, default "Reference", shown on Switch's slot and in its menus (two of one name: Settled 21, 31).
- **Status lamp:** Linked (a Switch is reading), Waiting (no Switch has read in the last second).
- Holds a random **link ID** in its state, so a reloaded session finds the same pairing.

### Calcite Switch (last on the master bus)

| Control | Range and behaviour |
|---|---|
| **Listen** (the panels) | **Mix** (default) or **Reference**, the slot `reference` names. A host parameter, so a controller button or a key mapped in the host toggles Mix and that slot. Not stored in the state: a session always opens on Mix |
| **Reference** | **Ref 1** (default) … **Ref 16**: the slot Listen plays. A click on a slot's panel sets it and Listen. Stored (*Settled* 43) |
| **Slots** | Each holds one Tap: a Tap Switch has not met before fills the first empty slot (*Settled* 57); a slot's menu (its panel's caret) chooses another Tap or none. Three are always shown; a Tap in a later slot shows it and widens the window (*Settled* 42, 45, 50) |
| **Match** | Off (default) or on: loudness match of every slot to the mix (*Loudness match*; *Settled* 41) |
| **Trim 1 … 16** | −12 … +12 dB, default 0, on that slot's reference after the match (*Settled* 44) |
| **Bypass** | The host's; Switch then passes the mix |
| **Placement** (the status line's right end) | **Master bus** (default, no latency) or **Any track** (20 ms of latency, so its Tap may run beside it: *Placement*). Session state, not a parameter |

- **Status line**, for the slot `reference` names: Linked to "Reference" · No signal (the Tap is there but its track did not run:
  muted, frozen, bypassed or suspended by the host) · Tap late (the Tap runs, but after Switch: Switch
  on a plain track; points at Placement) · No Tap · Rate mismatch (the Tap runs at
  another sample rate) · Rendering: mix passed · Unavailable (the system refused the shared
  memory).
- **Every slot is read and measured all the time**, whatever is heard, so its match is ready the
  moment it is chosen (*Settled* 46).
- With a reference chosen and no signal, Switch plays silence, not the mix, so a missing
  reference is heard as missing, and the status says why.
- The master chain keeps running while the reference plays, so compressors and limiters are
  settled when you switch back.

### Parameter IDs

Frozen at 1.0: Switch `listen` (bool), `reference` (choice, Ref 1 … 16), `match` (bool), `trim1` …
`trim16` (dB), `bypass`; Tap: none (the name and link ID are state). Each slot's Tap is state
(`referenceId1` … `referenceId16`), not a parameter, and so are Placement (`anyTrack`, Agreed 21) and the
Taps that hold no slot any more (`unplacedTaps`, *Settled* 57).
Renamed before 1.0 (*Settled* 44): 0.3.0's `trim` and `referenceId` load as Ref 1's.

## The handover

```
Reference track:  … ─ [Tap] ─ silence ─→ master bus
                         │
                         └─ ring keyed by timeline position (OS shared memory) ─┐
                                                                                ▼
Master bus:  sum ─ EQ ─ Comp ─ Limiter ─ … ─ [Switch] ─ out
                                                │
                               Listen = Mix:    the mix
                               Listen = Ref k:  slot k's ring → its match gain → its trim
                               (20 ms equal-power crossfade between any two)
```

Agreed 15–17, from the host study (*Host study (M0)*); the details are `src/dsp/NOTES.md`.

- **Keyed by timeline position.** Tap writes each block at the playhead position the host gives
  it (`timeInSamples`) into a ring indexed by position. Switch, while the transport plays, reads
  exactly the samples for its own positions, so the reference lines up with the grid whatever the
  host renders ahead, discards at a seek, splits or loops. A sample the ring does not hold for that
  position (not written yet, overwritten, or written by a Tap since replaced) plays as silence.
- **Stopped, or no position from the host:** stream order, each side counting its own samples,
  as a FIFO; underrun plays silence, a stale read skips to the newest fill. The reference track is
  silent there anyway; this keeps a live input on the Tap's track audible.
- **Shared memory, always.** Tap and Switch are separate binaries and share no C++ static. The
  registry of Taps and their rings live in one named OS segment per user (`shm_open` on Linux and
  macOS, `CreateFileMapping` on Windows), so a Tap and a Switch in different processes (a sandboxed
  plugin host) pair as well as two in one.
- **Bounds.** Each ring holds 2¹⁸ frames (5.5 s at 48 kHz, 1.4 s at 192 kHz; REAPER's render
  measured up to 0.62 s ahead). A Tap that goes away leaves its slot to the next one; every sample
  carries its Tap's epoch, so nothing stale is ever played.
- **Real-time safe.** Every slot has one writer (its Tap's audio thread) and any number of readers
  (two Switches each read on their own); a per-sample seqlock, atomics only, everything allocated
  before the audio threads run.

## Host study (M0)

Measured 2026-12-10 with a throwaway probe pair (VST3; each block logs role, process, thread,
monotonic time, playhead position, stream count and block size into a POSIX shared-memory ring)
in **REAPER 7.85, Linux**, a portable copy run headless (xvfb) with a startup Lua script: a "mix"
track and a "reference" track each playing a 20 s file, the probe Tap last on the reference track,
the probe Switch on the master, 48 kHz, 256-sample blocks. Probe and runs:
`/tmp/claude-1000/s/669049789381/scratchpad/` (`probe/`, `run_reaper.sh`, `analyse.py`,
`offset.py`, `runs/`; scratch, not kept).

| Run | Process | Threads (Tap / Switch) | Tap ahead of Switch (stream) | Stream index − playhead, Tap / Switch |
|---|---|---|---|---|
| Default (anticipative FX on), play 6 s | one | 16 / 1 | 11 008 … 11 264 samples (≈ 230 ms) | 1 792 / 0 |
| Reference track armed and monitored (real-time path) | one | 7 / 1 | 0: strict T, S, T, S per cycle | 0 / 0 |
| Offline render (42230) | one | 25 / 3 | 512 … 29 696 (≈ 0.62 s) | 1 536 / 256 |
| Play with two seeks (to 12 s, then 5 s) | one | 25 / 1 | 10 240 → 19 712 → 29 440 | per segment 1 024 / 0, −471 808 / −482 304, −32 896 / −52 864 |

What it shows:

1. **One process** in REAPER's default (no bridging) on Linux. Every block size 256, no splits.
2. **Anticipative FX renders the reference track ≈ 200 ms ahead** of the master on worker
   threads; the master runs on one thread. Tap always runs before Switch for the same timeline
   position: no underrun in any run. In render the lead reaches 0.62 s.
3. **Stream order does not line up with the timeline.** At a transport start or a seek REAPER
   discards the blocks it rendered ahead for the old position, but Tap has already pushed them:
   the reference plays 1 792 samples (37 ms) off from the first play, and every seek adds a
   render-ahead (≈ 10 000 samples) to the offset and to the FIFO's fill, until it overruns.
   *The handover*'s "both sides still line up sample for sample" is wrong for REAPER.
4. **Two binaries do not share a C++ static.** Tap and Switch are separate shared libraries
   (`.vst3`, `.clap`, `.lv2` each), loaded `RTLD_LOCAL`; a "process-wide registry" in either one's
   statics is invisible to the other. The probe met through a named shared-memory segment, which
   works the same across processes.

Not measured here (not installed): Bitwig (its plug-in hosting modes), Ardour, REAPER's
dedicated-process bridging. They join the M1 DAW runs.

**Proposals from the study** (2026-12-10, confirmed by the user the same day as Agreed 15–17):

15. **The handover is keyed by timeline position.** Tap writes each block with its playhead
    position (`timeInSamples`) into a ring indexed by position (2 s at the session rate, chunk tags
    under a seqlock); Switch, while the transport plays, reads exactly the samples for its own
    positions, and silence where the ring holds another position (not yet written, or overwritten).
    Blocks without a position or with the transport stopped fall back to stream order (the
    reference track is silent there anyway). Handles render-ahead, seeks, loops longer than the
    ring's lead and offline render. Alternative: stream order, flushed at every transport start
    and seek (still off by whatever the host discards, as the default run shows).
16. **Shared memory from v1, not only across processes.** The registry and the rings live in a
    named OS segment (`shm_open` / `CreateFileMapping`), per user. That is the only way two
    binaries meet even in one process, so the cross-process case (*Open* 2) comes with it: a Tap in
    a sandboxed plugin host still pairs. Switch lists only Taps whose process is alive. Alternative:
    the segment name includes the process ID (one process only, as the plan first said).
17. **The Handover gate** gets a seek-and-loop case with render-ahead up to 1 s and checks
    alignment against the playhead position, not against stream order.

## Loudness match

- **Measures all of them** continuously: the mix at Switch's input (after the mastering chain, what
  you hear on Mix) and each slot's reference from its ring, whatever is being listened to.
- **BS.1770 loudness**, K-weighted, gated as integrated loudness, over a **sliding window of the
  last 30 s of playback** (Agreed 12). Short-term (3 s) would ride the gain with the music; the
  whole song would never adapt when you move to another section.
- **The gain** goes on the reference only, each slot its own: match = mix LUFS − reference LUFS, limited to −24 …
  +6 dB, smoothed over 2 s so it never pumps. Silence on either side (stopped transport, a gap)
  holds the last gain; a new Tap in a slot starts without one (*Settled* 54).
- **Read-outs:** both loudness figures and the gain applied ("Ref −4.3 dB").
- K-weighting at every session rate (the filter coefficients per rate, not Umber's 48 kHz
  constants); verified against EBU Tech 3341's test signals.

## Latency

Both plugins report 0 latency with Switch on Master bus. The mastering chain's own latency (linear-phase EQs, look-ahead
limiters, oversampling) delays the mix but not the reference, so the reference plays early by
that amount: a few ms, up to about 100 ms. When you switch between two different songs, that is
not audible as a jump. Compensating it would need the chain's latency, which plugins are not told
(*Open* 3).

## Placement

Agreed 21, after REAPER on the user's machine (2026-12-10, *DAW runs*). The handover needs Tap to have
written a position before Switch reads it. On the master bus the host guarantees that: the master waits
for every track that feeds it. On a plain track (a mix-bus folder, say) nothing in the host's routing
ties Switch to the reference track, and REAPER renders the two side by side, Switch first: every read
came 0.12 ms too early and nothing played.

- **Master bus** (the default): no latency, as before. A Tap that runs but has not reached Switch's
  positions for 0.25 s on end says **Tap late** in Switch's status line, naming Any track.
- **Any track** (Placement, a drop-down at the right end of Switch's status line, Agreed 22): Switch reports a latency of **20 ms, or the host's largest block if
  that is longer**, delays the mix by it and reads the reference that far back. The host's delay
  compensation keeps the project aligned; Tap then only has to run within that time of Switch, beside
  it or after it. The reference stays sample-aligned with the delayed mix, also across a loop's wrap, a
  seek and a stop: both first play the last 20 ms from before it (*Settled* 56).
- **Its Taps report the same latency** (*Settled* 62). REAPER runs a track ahead by the latency its plugins report, so Switch's
  delay alone cancelled itself there; with the same latency both tracks run equally far ahead. Tap's output is silence, so it
  costs nothing. The project is delayed by no more than before.
- A change dips the output for 10 ms, swaps the delay in silence and comes back (the click gate).
- Saved in the session, per Switch: the latency belongs to where that Switch sits.

## Render safety

Exporting with the button left on Reference would bounce the commercial track instead of your
master. **During offline rendering (`isNonRealtime()`) Switch passes the mix whatever the button**
(Agreed 9), and the status shows *Rendering: mix passed*. Tap outputs silence there too, so the
reference never reaches a bounce. Real-time bounces (hosts that record the output live) are not
caught; the manual says so.

## UI

Workbench kit (`common/ui/workbench/`, common/DESIGN.md, *Workbench*); the details are
`src/ui/DESIGN.md`. Chosen by the user on the mock canvas, Agreed 18 and 19.

- **Switch** (420 × 240 and up with three slots, free resize; each slot more one panel wider): Listen
  as panels side by side, **MIX** and **REF 1** … **REF 3** (and on), each with its loudness, a slot with its Tap's name, its lamp and a caret for
  its menu, the one heard lit in the accent; under each slot its match figure (shown even while Match
  is off) and its Trim, under Mix the Match switch; the status line (*Settled* 48).
- **Tap** (320 × 140 and up): the name field, the status lamp, a meter of what is being sent.
- **Accent:** the lane's amber (*Settled* 51, superseding Agreed 18's pale amber; common/DESIGN.md,
  *Workbench*, *Lane palette*).
- Keyboard: Left and Right step through Mix and the slots holding a Tap, while the editor has focus;
  Space is left to the host's transport (*Settled* 40, 49). A global hotkey is the host's job (mapping the `listen` parameter).

## Performance budget

Tap: a FIFO write, ≤ 0.05 % of a core at 48 kHz stereo. Switch: a read and a K-weighted meter per
filled slot, the mix's meter, a crossfade, ≤ 0.2 % with three slots filled; each slot more about 0.03 %
(*Settled* 46). Editor: the workbench budget (Halite Settled 117).

## Measurement and quality gates

| Gate | Pass |
|---|---|
| **Identity** | Listen = Mix: Switch's output bit-identical to its input, Match on or off |
| **Reference fidelity** | Listen = Reference, Match off, Trim 0, test host with Tap and Switch in one cycle: Switch's output bit-identical to Tap's input, in every slot |
| **Tap silence** | Tap's output exactly 0, every block, every state |
| **Handover** | Mismatched block sizes per side (1 … 4096, random), Tap rendering ahead by up to 1 s, seeks and loops, Tap skipped for some cycles, Switch skipped for some cycles: the reference stays sample-aligned with the playhead position, missing samples give silence, nothing stale is played; stopped, stream order with the same bounds |
| **Clicks** | Listen toggles, a slot's Tap changed, a switch between any two slots and one mid-fade, Match on/off, Trim, Bypass, Placement, a loop's wrap on Any track: no step above −60 dB relative to the programme (Basalt's click method) |
| **Placement** | Switch run before its Tap: Master bus plays nothing and says Tap late; Any track plays the reference bit for bit, its delay back, and the mix delayed by exactly that; latency 0 or the delay, kept in the session |
| **Loudness** | EBU Tech 3341 cases within ±0.1 LU at 44.1, 48, 96 kHz; matched levels within ±0.5 LU after 30 s on the committed excerpts |
| **Render safety** | Non-realtime: Switch outputs the mix with Listen = Reference |
| **Pairing** | Several Taps, renamed, removed, re-added; session save and restore re-pairs by link ID; two Switches reading one Tap (each gets its own read position or the second shows "In use", decided in M1) |
| **Realtime** | No allocation, lock or system call on either audio thread (the repo's test helpers) |
| **Perf** | *Performance budget* |

**DAW runs** (manual, recorded in this file): Reaper (anticipative FX on and off, separate-process
option), Bitwig (each plugin-hosting mode), Ardour; Ableton Live and others when on Windows/macOS.

- **REAPER 7, Linux, the user's machine, a real audio device, 48 kHz** (2026-12-10, after M3; a
  diagnostic build logging every block): Tap and Switch on **two plain tracks**: both rendered by the
  anticipative workers (17 and 19 threads), Switch reading every position 0.12 ms before Tap wrote it,
  0 of ≈ 5 000 reads found anything (Switch said No signal). **Switch on the master:** one thread,
  every read ≈ 197 ms after Tap's write, the reference plays. Led to *Placement*.

## Milestones

| Phase | Deliverable |
|---|---|
| **M0: Scaffold + study** | `myzel_add_plugin()` extended (or called twice) for two plugins from one folder; both with `GENERIC_EDITOR`; parameters; Catch2; pluginval VST3 and LV2 for both; root CMake, CI, `CLAUDE.md`. **Host study:** which DAWs on Linux run Tap and Switch in one process, in which modes, and whether Reaper's anticipative processing and Bitwig's block splitting behave as *The handover* assumes; decides *Open* 2. Name screen (*Open* 1) |
| **M1: Handover + DSP** | Registry, FIFO, pairing, state, status; Switch's crossfade, loudness match, trim, render safety; `src/dsp/NOTES.md`; every gate; the DAW runs |
| **M2: UI** | Mock canvas (accent, layout), then both editors on the workbench kit; `src/ui/DESIGN.md`; snapshot tool and self-test; screenshots |
| **M3: Ship** | Manual (with the one-process requirement, real-time bounce warning, "Tap last on the track"), release notes, README, tarball, `installer/plugins.tsv`, clap-validator, CI on three platforms |

Where each step stands, one line each; the full entries, with every measured number, are in HISTORY.md (*Milestones*).

- **M0 done 2026-12-10**
- **M1 done 2026-12-10**
- **M2 done 2026-12-10.**
- **M3 done locally 2026-12-10**
- **Placement, after M3, 2026-12-10**
- **Release preparation (2026-12-10):**
- **CI on Windows (#54), 2026-12-11:**
- **Generation widened (#61), 2026-12-13**
- **Released in Myzel Audio 0.3.0, 2026-12-14**
- **Listen on the arrow keys (#62), 2026-12-14**
- **Match off by default (#64), 2026-12-14**
- **Reference slots (#63), 2026-12-15**
- **F1 grows Switch's help into its manual section, Tap's ⚙ › Manual ↗ (#74), 2026-12-16: built, awaiting the maintainer's look at the cards.**
- **Five bugs fixed (#84, #86, #87, #88, #89), 2026-12-25: *Settled* 54–59, to confirm; not tried in a host.**
- **Loops slightly longer than the ring (#97), 2026-12-27: *Settled* 61, to confirm; tried in REAPER the same day.**
- **Any track without gaps in REAPER, 2026-12-27: *Settled* 62, to confirm; tried in REAPER.**

## Plugin metadata

- **Codes:** `ClTp` (Tap), `ClSw` (Switch), unused by the siblings; provisional with the name.
- **Host names:** "Calcite Tap", "Calcite Switch".
- **VST3:** `Fx|Tools` (both). **CLAP:** `audio-effect`, `utility`, `mono`, `stereo`.
  **LV2:** `lv2:UtilityPlugin`.
- **Buses:** Tap: input mono or stereo, output the same (silent). Switch: input and output the
  same, mono or stereo.
- **Version:** 0.1.0 for the first release.

## References

- ADPTR Audio, **Metric AB**; Mastering The Mix, **REFERENCE**: reference comparison plugins
  that load the references as files inside the plugin, with level matching. What exists, not a
  target; product pages to be read before the release text.
- ITU-R BS.1770-5 (loudness, K-weighting, gating); EBU R 128 and EBU Tech 3341 (meter conformance
  test signals).
- `../umber/src/dsp/chain/Loudness.h`: K-weighted loudness at 48 kHz (offline), a starting point.

## Agreed

Moved to `DECISIONS.md` (*Agreed*), numbered as before.

## Settled

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. **The name** (provisional): the web screen and the registers by hand are in the local
   `LEGAL.md` (*Calcite*). Fallbacks: Selenite, Spar.
2. **Across processes.** Settled by Agreed 16 (shared memory is the only mechanism). Still open:
   the timing in a sandboxed host (Bitwig), not measured on this machine.
3. **Latency compensation** of the reference (it plays early by the chain's latency). Options: a
   manual Offset in ms; a third, optional "Calcite Tap" at the head of the master chain that lets
   Switch measure the chain's delay by correlation. Not in v1 unless the DAW runs show it matters.
4. **More than A/B, later:** a mono or side-only listen, band solo. Not in v1. (Quick-compare of
   several references in a row: the slots, #63.)

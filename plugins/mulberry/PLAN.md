# Mulberry: Project Plan

Beside this plan, read on demand: `DECISIONS.md` (the decision log, *Settled N*), `REFERENCES.md`
(sources), `HISTORY.md` (full status entries). Each section moved there keeps a stub
heading here.

> Plugin: **Mulberry** · Vendor: **Myzel Audio** · Sibling of [Umber](../umber) and
> [Cerulean](../cerulean)

An open-source echo: eight delay machines, each modelled on how its medium actually works (ideal
memory, an early rack digital delay, a bucket-brigade chip, a 1-bit delta codec, an oil-can drum, a
magnetic drum, a tape-loop echo and a studio tape deck), four ways to route them (Single, Dual, Ping-Pong, Pattern), tempo sync with
groove, and the family's hardware-style panel.

The capability target is the *category* of studio echo plugins like Soundtoys EchoBoy: one plugin
that covers clean digital repeats, warm tape, murky analog and lo-fi, with rhythmic modes and a
saturation that lives inside the feedback loop. The machines, names, look and presets are our own.
We don't use "Soundtoys", "EchoBoy" or any hardware name (Space Echo, Echoplex, Memory Man,
Tel-Ray, Echorec …) in the product, presets or marketing; they appear in this plan and in the `NOTES.md`
files only as behaviour references.

**What makes it ours.** A generic echo with style presets gets close to many machines; Mulberry
models fewer machines, but models the medium:

- the tape machines run a real **transport**: the tape moves at a speed with inertia and flutter,
  and heads read where the tape *is*, so pitch follows exactly v(t)/v(t′) (record vs playback
  instant), head losses follow the actual tape speed, and every repeat is re-recorded through
  magnetic hysteresis;
- the bucket brigade is **clocked** like the chip: it samples through its own anti-aliasing
  filters at clock instants and gets darker and grittier as the clock slows for longer times;
- the rack delay **converts**: its own sample rate, gain-ranging converter and reconstruction, and
  each repeat is re-quantised.

**Every machine changes time the way its hardware does.** The tape loop changes motor speed and
everything already on the tape bends in pitch; the deck slides its head; the BBD changes clock;
the rack delay jumps and crossfades. Only Clean lets you choose. Time, Feedback, Drive and Wobble
mean the same everywhere and sound like the machine.

## Decisions

| Topic | Decision |
|---|---|
| Licence | **AGPLv3**, as Umber and Cerulean (JUCE open-source licence) |
| Framework | **JUCE 9** (9.0.5), C++20, CMake + CPM, Catch2, from the repository root (`plugins/mulberry`, `myzel_add_plugin()`) |
| Platforms | **Linux first.** Windows/macOS from CI, unsigned |
| Formats | VST3, CLAP, LV2, Standalone. AU later with macOS |
| DSP approach | **Physically informed medium models.** Each machine models its medium's mechanism (transport, clocked sampling, conversion, charge storage) from published models where they exist, and from first principles plus listening where they don't (the oil can). No captures, no convolution, no neural models |
| Sample rate | Host rate. All times and every machine constant are in physical units (ms, Hz, ips, clock Hz), so behaviour is the same from 44.1 to 192 kHz. Clocked machines (Bucket, Rack, Delta) run their own clock domain inside |
| Oversampling | Only around the nonlinear record stage *inside* the loop (2×, polyphase IIR halfbands, per sample). Its latency is subtracted from the loop delay, so it never reaches the plugin's latency |
| Latency | **Zero**, always (as Cerulean): it is played through on inserts |
| Quality modes | **None.** Each machine runs at one setting within its CPU budget |
| Channel layouts | Mono → mono, mono → stereo, stereo → stereo |
| MIDI | None in v1.0. Hold, Clear and the machine are automatable, so footswitches go through host automation; presets are host programs |
| Distribution | Tarball (`tools/package.sh mulberry`), as the siblings |
| UI | Two views over one model, from the shared kit: the **panel** (family grammar, a deep mulberry panel) and the **studio** view |

## Controls

| Control | Behaviour |
|---|---|
| **Time** (hero knob) | 1 ms – 4 s, log taper, or a note value with Sync. In Pattern mode it is the pattern length. Every machine glides or jumps in its own way (table below) |
| **Sync** (key under Time) | Note values 1/64 … 1/1, each straight, dotted and triplet (21 positions). Synced times above 4 s fold down an octave, and the read-out says so. Turning Sync off with the editor's key sets Time (and in Dual the right time) to the folded note length at the tempo in use first, and Feel to the ms offset it gave synced (its fraction of a 1/64 note, clamped to ±30 ms), as one undo step (2026-12, issue #8); automation, presets, A/B and undo never write the times or Feel |
| **Tap** (key under Time) | Two or more taps set Time (free, in ms) and turn Sync off, as hardware does. Average of the last four intervals; a 2 s pause starts over. A UI action, not a parameter |
| **Hold** (key under Time) | Infinite repeat: the input to the loop is cut and the current loop plays on, losslessly, while you play over it. Latching (momentary in Advanced) |
| **Clear** (key under Feedback) | Empties the echoes at once (issue #32, 2026-12-09): each press, the rising edge of a momentary parameter, fades every echo (the live slot, a slot ringing out, the Hold loop) and the loop's input out over 20 ms, empties the memory, then fades the input back in. The dry signal never moves; what you play next echoes as usual, so holding it is not a mute. Hold keeps its state: held, it holds the silence after the clear. A performance control, automatable for a footswitch (Signal flow) |
| **Feedback** | 0 – 120 %. Up to 100 % every echo trail decays: the machine's own loss and saturation take a little off each pass. Above 100 % the loop gains on each pass and self-oscillates (the dub runaway), until the machine's own saturation holds it: tape squashes, the BBD grits up, the rack converter clips. The scale marks 100 – 120 % as RUN, engraved and hatched, not in the caution colour (that stays Bypass only, `common/DESIGN.md`) |
| **Drive** | 0–10, default 0: drives a fitted saturation circuit in front of the loop (Desk, Class A or Valve: the machine's, or the one Circuit picks under Advanced), with a fixed make-up so the echo keeps its loudness. Drive 0 leaves the echoes clean. The loop never sees it: every repeat goes through the machine's own record stage at its nominal level (Drive stage, below; issue #25) |
| **Wobble** | Transport or clock instability, 0 (perfect) … default (the machine's nominal spec) … max (worn out). Each machine maps it to its own physical source (table below); rate and shape in Advanced |
| **Diffuse** | In-loop allpass smear: each repeat blurs more, until the trail is a wash |
| **Low Cut / High Cut** | In the loop (12 dB/oct, Off–1 kHz / 1 kHz–Off): the first echo is filtered once, every repeat again, so repeats thin out and darken |
| **Machine** | 8 illuminated keys of one width: electronic (4) over mechanical (4) (`MachineInfo::kind`). A key also sets Param A and B to the machine's defaults (next row) |
| **Param A / Param B** | Two character knobs per machine; legends relabel with the machine (Cerulean's `KnobScale`). Choosing another machine in the editor (a panel key, the studio list, mouse or keyboard) sets the machine, then A and B to that machine's defaults (`MachineInfo::defaultA` / `defaultB`: the gates' settings, stepped controls on a position's centre), as one undo step with a gesture per parameter; the machine in use changes nothing (2026-12, issue #27). Automation, presets, A/B and host programs set the machine alone and never write A or B; undo and redo restore the step as a whole. Double-click and Delete return A and B to the machine in use's defaults, not the parameters' 50 % (half reversed on Clean), in both views (2026-12-06, issue #10; `src/ui/DESIGN.md`) |
| **Mode** | 4-position switch: Single, Dual, Ping-Pong, Pattern |
| **Ⓜ (mode knob)** | Relabels with the mode: Width (Single, Ping-Pong), Right time (Dual), Steps (Pattern) |
| **Mix** | Cerulean's pedal law: dry stays full to 50 %, then fades |
| **Output** | ±24 dB |
| **Duck** (key) | Wet ducks under the dry input and blooms back (Cerulean's detector). Amount (default −3 dB; 12 dB until beta feedback, 2026-12, and still set by the factory presets voiced with Duck on), threshold, release in Advanced. The panel shows the live gain reduction in a slim strip beside the key, as Cerulean's (2026-12, issue #30; `src/ui/DESIGN.md`) |
| **Wet** (key) | Kill dry, for send/return use |
| **Echo map** | Glass window: the repeats drawn from the parameters (time, level, pan, groove) over a beat grid, with the live wet level. In Pattern mode it is the step editor |

**Advanced deck** (Cerulean's mechanism): TIME (Groove, Feel), STEREO (Width, Cross-feed, Step
Pan), MOTION (Wobble rate, Wobble shape), MACHINE (Noise, Circuit, Trails), DUCK (amount,
threshold, release), TEMPO (BPM fallback), HOLD (mode).

- **Groove**: swing 50 – 75 % on even repeats (Single, Ping-Pong) and even steps (Pattern).
- **Feel**: pushes or drags every echo by ±30 ms (or ±1/64 note when synced).
- **Step Pan**: where Pattern's steps sit (Centre, Alternate, Sweep, Scatter) × Width. Named so
  it doesn't read as a pan law (2026-12, issue #31; PAN in the studio, `src/ui/DESIGN.md`); the
  ID stays `panRule`, its choices unchanged.
- **Noise**: the machine's *constant* noise floor (hiss, BBD noise, clock bleed, hum), default
  **0**. Signal-dependent artefacts (tape modulation noise, re-quantisation grain, compander
  breathing) are part of the machine and always on. So at Noise 0, silence in gives exact silence
  out.
- **Circuit** (issue #40, 2026-12-07): the Drive circuit, what Drive saturates. By machine (the
  default) takes the machine's (`drive::circuitFor`, Drive stage below) and follows machine
  changes; Desk, Class A and Valve override it for every machine. One parameter for the plugin
  (`driveCircuit`), not remembered per machine: automatable, in sessions, presets, A/B and undo.
  A machine change (keys, studio list, automation, a preset's or slot's machine) never writes it.
  It does nothing at Drive 0.
- **Trails** on by default: on Mulberry's Bypass, machine change and preset change, the old
  echoes ring out (Cerulean's engine slots). A ringing-out engine has its feedback capped at
  95 %, so a runaway left behind by a machine or preset change dies out.

Header bar (shared): presets, Bypass, A/B, undo/redo, PANEL | STUDIO, ⚙ (mix lock, Start Wet, size).
Start Wet (On return tracks / Always / Never) starts a new instance Wet with the mix lock on, on a
CLAP return track or always; the user's setting, never applied to a restored session (issue #12,
2026-12-11, `common/DESIGN.md`).
Bypass, Hold, Clear and BPM are performance controls: not in presets, A/B or undo.

### Parameter IDs

Frozen from M1, Cerulean's rules: switching machine or mode never moves a knob, with one
exception: a machine chosen in the editor sets Param A/B to its defaults (Controls, issue #27).
Automation, presets, A/B, undo/redo and host programs never move one as a side effect (undo and
redo replay the editor's step as a whole). Param A/B and Ⓜ are shared normalised parameters,
mapped per machine/mode, so automation lanes stay put. Pattern step levels are `step1` …
`step16` (automatable). Dual has its own `timeRight` / `noteRight`. `drive` kept its ID when it
went from −12 … +24 dB to 0–10 (issue #25, while beta): sessions (state version 2) and their A/B
slots convert on load, knob = (dB + 6) / 4.2 clamped to 0 … 10; automation lanes and user presets
do not (Deviations 33). `driveCircuit` was added after the beta's first sessions (issue #40):
a session, preset or A/B slot without it loads By machine, so it sounds as before. Every
parameter a session does not mention loads at its default, not at the instance's value
(`addMissingDefaults`, as Galena and Halite); the state version stays 2. `clear` was added after
`step16` (issue #32), so no parameter moved; a session always loads it off, even one saved while it
was held (the processor writes 0 into the state before restoring it), so loading never clears.

## Modes: one tap plan

Every mode compiles to a **tap plan** (`TapPlan`, a pure function, unit tested): up to two lines,
up to 16 read heads per line (delay, gain, pan), and where each line's feedback comes from and goes
to. The machines only know lines and heads, so every mode works on every machine.

| Mode | Lines | Heads | Feedback |
|---|---|---|---|
| **Single** | L, R (stereo input keeps its image; Width 0 = mono echo) | 1 at Time; with Groove, 2 (at Time·(1+g) and 2·Time, loop length 2·Time) | each line into itself |
| **Dual** | L at Time, R at Right time | 1 each | into itself, plus Cross-feed into the other |
| **Ping-Pong** | input (summed) into L | 1 each at Time | L → R → L; Width sets the bounce's pan spread |
| **Pattern** | L, R | Steps (1–16) evenly over Time, each with its level; Groove swings even steps; Step Pan (centre, alternate, sweep, scatter) × Width | from the end of the pattern (Time) |

- The Loop machine's own three heads are a head set too, and the Drum's four (at quarters of
  Time); in Pattern mode the pattern replaces them (Param A dims, like Umber's Weight LED). The
  Drum's Swell spreads the feedback over all four heads, its shares still summing to 1.
- Groove in Single mode makes the loop 2·Time long, so repeats degrade per pair rather than per
  echo. It sounds right and is noted in the manual.
- **Transports follow the hardware:** a stereo machine has one transport (or clock) for both
  lines, so L and R wobble together. Dual mode is two machines with two transports, decorrelated.
  Noise is independent per line.

## Signal flow

```
in ─► duck detector (dry) ──────────────────────────────────────────────────────────────┐
in ─► Drive stage (fitted circuit per machine, 8× residual, make-up; 39 samples) ───────────┤
   ─► TapPlan input routing ─► (+) ─► Low/High Cut ─► MACHINE: record stage (↑2× · nonlinear · ↓2×)
                                ▲      ─► medium (transport / clock / converter) ─► heads ─► playback
                                │                                                          │
                                └─ × Feedback ◄─ Diffuser ◄─ DC block ◄────────────────────┤
   heads (output reads 39 samples earlier) ─► pan/levels (TapPlan) ─► Hold capture/loop ─► Duck gain ◄┘
   ─► Mix (pedal law vs dry, or Wet) ─► Output ─► Bypass (Trails) ─► out
```

- **Engine slots, not engines per machine.** Delay memory dominates (12 s per line at up to
  192 kHz, about 18 MB per slot), so two slots are allocated in `prepareToPlay` and each holds
  whichever machine is live or ringing out. Every machine is pre-constructed and borrows a slot's
  memory; nothing allocates on the audio thread.
- **Machine, A and B together.** An editor machine change writes Machine, A and B one after
  another, and its undo and redo replay them: the editor brackets the writes, in the undo history
  too (`MulberryProcessor::beginMachineChange`, a seqlock counter), and the processor takes the
  three only from a read no bracket overlapped, otherwise the last three it read together, for
  at most 100 ms in a row (a bracket left open never freezes them; `prepareToPlay` forgets the
  last three, so a fresh start takes the parameters as they are until it reads three together;
  a read a bracket overlapped is never held). So wherever the audio blocks
  fall, the new slot starts at the new machine's A and B (a machine snaps its settings on a
  slot's first block: no ramp, no inertia) and the slot ringing out keeps its own; Machine is
  written first, so even an unbracketed read never gives the old machine the new A and B.
  Lock-free: the audio thread never waits (`tests/MachineChangeTests.cpp`).
- **Hold** captures the last loop length of each line into a hold buffer and plays it as an exact
  sample loop with a 20 ms equal-power seam. Recirculating through an interpolator would lose
  treble on every pass (Cerulean's float-glide lesson), so Hold never does that. Engaged before
  anything is recorded (just after a Clear), it holds silence.
- **Clear** (issue #32): the processor counts the Clear parameter's rising edges with a parameter
  listener (on whichever thread sets it, atomics only), so a press shorter than a block, or a
  host's on and off inside one, still clears; `ChainSettings::clearGeneration` carries the count.
  A new count fades the wet output (after Hold, before Duck) and the loop's input (after the
  Drive stage) out over 20 ms, smoothstep-eased; at the next 32-sample sub-block the chain
  empties itself: the live slot's machine and loop reset (a machine forgets its memory without
  touching it, `MirroredRing::restart`) and the slot sleeps until input arrives, a slot ringing
  out or fading stops without a reset (`startSlot` resets it before it plays again), a slot
  waiting to take over starts fresh, and the Hold looper forgets its recording. Then both fade
  back in over 20 ms. No allocation, and nothing measurable on the block it lands in at 48, 96
  or 192 kHz (`[clear][.perf]`; clearing the looper's and a ringing tape slot's memory instead
  took 1.7 ms at 192 kHz). A second press during the fades restarts the fade-out from where it
  is. `getTailLengthSeconds()` is unchanged.
- **Stability:** every loop element has |H| ≤ 1 and slope ≤ 1 except the Feedback gain itself.
  Where a loop takes from several heads (Loop's head sum) or mixes lines (Dual's Cross-feed), the
  feedback weights sum to at most 1, and Clean's Reverse reads only the output (the loop stays
  forward), so Feedback alone sets the loop gain. Up to 100 % the loop is contractive and trails always decay.
  Above that the machine's saturation bounds the level: every machine's record stage is a
  limiter at large signals, Clean's included (gate below). DC block (≥ 10 Hz) is always in the
  loop, so a runaway can't creep into DC.
- **Determinism:** all noise and random modulation use seeded PRNGs, reset in `prepareToPlay`;
  offline renders are bit-identical. Transport positions are double precision and rebased
  periodically, so hours-long sessions don't lose precision.
- **Denormals:** FTZ/DAZ plus flushing in loop states, as the siblings.
- `getTailLengthSeconds()` follows Time, synced at the last tempo played, and Feedback (infinite above
  100 % and during Hold).
- **Bad input:** a NaN or infinite input sample reads as 0 (Deviations 51).

### Drive stage (decided 2026-12-07, issue #25; built 2026-12-07, `src/dsp/drive/NOTES.md`)

Beta feedback: with the full make-up (1/Drive after the loop) a playing-level hit came back 7–11 dB
quieter at +24 dB than at 0, so Drive sounded tame. A half make-up with a HOT switch was built and
rolled back (sound and usability not satisfying). Plan and gates on the issue. The listening kit
(fitted stage / Umber's full circuits / the machine's own stage, every machine, Drive 0–10) settled
it on 2026-12-07: **the fitted stage, with the circuit per machine below**; its findings are folded
in here and listed under *Listening kit* at the end of this section.

- **Drive 0–10, as Umber:** knob × 4.2 − 6 dB into the circuit (−6 … +36 dB); the read-out has one
  decimal and no unit. Old sessions convert on load (knob = (dB + 6) / 4.2, clamped); presets are
  rewritten (Sun Slap 2.4, Hot Tape 4.3, the other three 2.9, then by ear). **Default 0, like the
  dry signal** (decided 2026-12-07): the stage's output fades from its input to the full stage over
  knob 0 → 1 (y = x + w · (stage(x) − x), w = min(knob, 1)), so Drive 0 passes the input
  unchanged (the −6 dB in and the +6 dB make-up cancel; null below −120 dB) and the 5 Hz DC block
  and any colour start above 0. The make-up tables are calibrated with the fade in.
- **Where:** `in ─► Drive stage ─► make-up ─► TapPlan routing ─► loop`, wet path only. The
  machines' record stages run at their nominal level (today's Drive 0) and the make-up after the
  loop goes, so the loop, Feedback above 100 %, the runaway and Hold no longer depend on Drive.
- **The stage is x + residual**, as Clean's limiter: DC block(x + post(shape(pre(x)) − pre(x))),
  post = 1/pre, the residual at 8× through Clean's linear-phase half-bands, its fixed delay taken
  from the head delays. The DC block sits after the sum (kit: 5 Hz, first order): on the residual
  alone it stops the residual cancelling the input at heavy drive, and the lows leak through
  unsaturated (−12 dB at 40 Hz with 10 Hz). So small signals see a 5 Hz high-pass instead of
  passing bit-exactly; silence and zero latency hold. As built: the stage is 39 samples late at
  every setting (Drive 0 included, then a pure delay), and the chain reads every output head 39
  samples earlier, so the echo lands on Time; the feedback taps stay, so the loop keeps its
  period. The read floors at the sinc's 6-sample minimum, so echoes closer than 45 samples to the
  input clamp (Deviations 29).
- **Fitted models, not Umber's circuits.** The full circuits would add 2.7–4.5 % of a core per
  instance at 4× (more at 8×), with Newton solves costing more on hard-driven samples; inside an
  echo most of their memory is not heard. Each fitted model is a pre-filter, a static shaper from
  the circuit's curve and a post-filter; Valve and Class A add one slow bias state (a hit squashes
  and recovers). Target ≤ 0.6 % for the stereo stage: the curve tabulated, only the residual at
  8× (the kit's per-sample `pow()` at full 8× cost about 3 %).
- **Circuit per machine:** Desk (Clean, Rack, Delta, Reel), Class A (Bucket, Loop), Valve (Oil Can,
  Drum). Fuzz and Umber's Reel are not used. **The Circuit parameter overrides it** (decided
  2026-12-07, issue #40; Controls, Advanced deck): By machine (the default) or Desk, Class A,
  Valve, written to `ChainSettings::driveCircuit` each block (choice − 1,
  `params::driveCircuitSetting`; −1 is By machine). `drive::circuitInUse` resolves choice and machine for
  the chain and the UI, `drive::circuitLabel` names the circuits: one table, `circuitFor`. The
  stage, its fits and its make-up tables are unchanged; a change by automation crossfades the
  two circuits over 20 ms, as a machine change's does. Every factory preset is on By machine;
  per-preset circuits wait for the listening pass on the Drive presets. Not done: None or Fuzz
  choices, per-machine memory of the choice, per-machine make-up tables.
- **Make-up:** a fixed table per circuit over the knob (0.5 steps), a function of Drive alone,
  gliding through two one-poles in series. **Calibrated on a mix of pink noise and transients**
  (decided 2026-12-07): each point is the mean, in dB, of the make-up that holds the K-weighted
  loudness of −18 dBFS RMS pink noise (Umber's Auto gain) and the one that holds the RMS of a
  −6 dBFS snare-like hit (150 ms, τ 40 ms) through the stage. Calibrated on pink alone, the hit came
  back 1.6–7.8 dB hot at Drive 10; the mean splits that error, so at high Drive sustained material
  gets a little quieter and hits a little louder.
- **Fits:** `MulberryFit` builds the reference circuits from the `common/` stages with Umber's
  component values copied and cited (Mulberry does not depend on Umber; the fits are a snapshot)
  and writes a checked-in tables header. Umber's K-weighted loudness meter moves to `common/dsp/`
  (Umber's tables regenerate to the digit). The fit matches the loudness curve as well as the
  harmonics: fitted on tones alone, Desk grew a ×43 shelf under 53 Hz and pink noise saturated at
  Drive 0.
- **Gates (first targets):** fit vs reference at −12 / 0 / +12 dBFS, 100 Hz / 1 kHz / 5 kHz: THD
  ±2 dB, H2/H3 ±3 dB, loudness curve ±0.5 dB, Valve's squash ±0.5 dB and recovery ±30 %. Loudness
  over Drive 0–10 on every machine, pink noise and the −6 dBFS snare-like hit each: ±1 dB up to
  Drive 5, ±3.5 dB at Drive 10, the measured figures per machine recorded here (these replace the
  Drive compensation gate; the kit's figures halved estimate Valve about ±1 dB, Desk and Class A
  about ±2.5 dB, Rack and Bucket up to about ±3.4 dB, their own stages squeezing pink further).
  Drive 0 nulls against the stage off. Aliasing −80 dBc at Drive 10 (as built: at Drive 5,
  Deviations 31). Drive 0 → 10 jump crest ≤ −60 dB (as built: no worse than the same level step as
  an input ramp, Deviations 32). Loop gates unchanged; budgets raised by the stage's measured
  cost; goldens re-recorded.
- **Order:** a listening kit first (each machine × fitted stage / full circuit / own stage with a
  loudness table, Drive 0 / 2.5 / 5 / 7.5 / 10) decides the mapping, the default and whether the
  fits hold up; then the fit tool, the stage, gates and presets, docs.
- **Rejected:** the full circuits (cost); circuits inside the loop (stability rule, cost per line,
  saturation compounding per repeat); a signal-following make-up (pumps, chases runaways); the
  HOT switch (tried).
- **Listening kit (2026-12-07).** Worktree `build-wt/drive-kit`, never merged: renders, README and
  `report.md` in its `kit-renders/`, the `MulberryKit` plugin with Kit Variant and Kit Circuit
  parameters. Prototype fits (48 kHz, settled tones, 192 kHz reference):
  - Valve meets the first targets (THD within 1.1 dB, H2/H3 3.1, gain 0.4, squash and recovery
    about 0.5 dB).
  - Desk is close at 1 and 5 kHz, up to 4.4 dB off in THD at 100 Hz.
  - Class A is weakest: up to 3.3 dB too dirty from 0 to +18 dBFS, and Umber's Class A blocks
    (silent for over 100 ms after a +18 dBFS hit) where the fit dips about 4 dB. Step 1 gives it
    more structure if the gates need it.
  - Loudness through the chain: pink noise within ±0.7 dB up to Drive 7.5 on most machines
    (Rack and Bucket −0.8 to −1.5 dB at Drive 10, their own stages squeezing further). **Open:** the
    −6 dBFS snare-like hit comes back 1.6–7.8 dB hot at Drive 10 in every variant, Umber's circuits
    included: a pink-calibrated static make-up over-compensates punchy material, so the ±1.5 dB hit
    gate can't pass as written. Settled the same day: make-up calibrated on the pink/hit mean,
    gates widened as above, default Drive 0.

## The machines

| # | Machine | Medium | Time change | Wobble source | Param A | Param B | Nonlinearity |
|---|---|---|---|---|---|---|---|
| 1 | **Clean** | Ideal memory | Glide or crossfade (Param A) | Sine LFO (chorus) | Glide (crossfade ↔ tape glide) | Reverse (forward ↔ every repeat reversed, 0 = off) | Padé soft clip, ADAA |
| 2 | **Rack** | Early rack DDL: own clock, gain-ranging converter | Jump with crossfade | Sine LFO on the address | Bits (8 – 16) | Rate (bandwidth 6 – 20 kHz) | Front-end op-amp, converter clip (ADAA) |
| 3 | **Bucket** | BBD chain + compander | Clock change (pitch glide, darker when longer) | Triangle LFO on the clock | Chip (1024 / 2048 / 4096 / 8192 stages) | Compander (none ↔ full) | Charge transfer + op-amp |
| 4 | **Oil Can** | Electrostatic drum, pickup brushes, charge leakage | Drum speed (belt slip glide) | Drum rotation, non-sinusoidal + random | Brushes (one ↔ smeared cluster) | Oil (fresh ↔ old: leakage, aperture) | Tube record amp |
| 5 | **Loop** | Tape loop, erase + record + 3 playback heads | Capstan speed with inertia (all echoes bend) | Transport: capstan, pinch roller, splice, wow, scrape | Heads (7 combinations) | Wear (dropouts, loss, erase residue) | Record amp + hysteresis, 2× |
| 6 | **Reel** | Studio deck at a fixed speed | Head slide with inertia (tone stays put) | Transport: heavy reels, low flutter | Speed (7.5 / 15 / 30 ips) | Bias (under ↔ over) | Record amp + hysteresis, 2× |
| 7 | **Drum** | Magnetic drum, record + 4 playback heads, contact-free | Drum speed (a heavy flywheel: a slow glide) | Drum eccentricity, motor pulley, drift | Heads (15 combinations) | Swell (feedback from the playing heads ↔ all four) | Valve record amp + hysteresis |
| 8 | **Delta** | 1-bit adaptive delta modulator around a bit memory | Clock change (pitch glide, grainier when longer) | Sine LFO on the clock + drift | Memory (64k / 128k / 256k / 512k bits) | Adapt (syllabic CVSD ↔ instant Jayant) | Front-end op-amp, slope overload, integrator rails |

Default machine: **Reel**, Single, 1/8D synced (a studio slap-to-echo starting point). Each machine
gets a `NOTES.md` (topology, references, tuning decisions, measurements) as in the siblings. The
table's numbers are the Machine parameter's indices (frozen); the panel and the studio list show
the machines in their own order (Clean, Rack, Bucket, Delta, Oil Can, Drum, Loop, Reel).

### Clean

- Reads with an interpolator chosen to meet the transparency gate. Cubic Lagrange is not enough:
  at a half-sample fraction it is −0.5 dB at 10 kHz and −3.3 dB at 16 kHz *per pass* (48 kHz),
  which compounds at high feedback. Candidate: an 8-tap Kaiser-windowed sinc table.
- **Glide** blends the two ways to change time: 0 crossfades between two read heads (40 ms, no
  pitch), 1 is a tape transport glide (Cerulean Echo's inertia model).
- **Reverse** (decided 2026-12-06, issue #10; built 2026-12-06, `machines/clean/NOTES.md`):
  each repeat plays the last window of the memory backwards. It replaces the pitch Shift, whose
  grains smeared every attack more with each repeat (the issue's diagnosis). Chosen by ear from
  the listening kit (`build-listen/reverse/`, prototype in the `wt/reverse` worktree):
  - **Every repeat reversed.** Only the output reads run backwards; the feedback reads and the
    loop stay forward. So the loop gain, the echo-time gates, Feedback above 100 % and the
    stability rule are untouched, and the output windows may be equal power. Rejected: repeats
    alternating reversed and forward (the reversed signal fed back, as on pedal reverse modes;
    its windows must then sum to 1 or the loop grows: +0.56 dB/s at 100 % with equal power).
  - **Windows.** A read's window is its own delay (fraction × line Time, so Dual's right time and
    Pattern's steps reverse over their own lengths); its read delay runs 0 → 2 × window, exactly
    one sample per sample backwards, so the reads neither resample nor alias. A window's length
    is latched at its start: a Time change takes effect at the next window, so reversed reads
    never jump or bend. With SYNC and a playing transport the windows lock to the host's beat
    grid; otherwise they run free.
  - **Seams:** consecutive windows crossfade over 20 ms (equal power, smoothstep-eased): the old
    window runs on past its end while the new one fades in, so the second read exists only during
    the seam. Rejected: two heads half a window apart with sine windows (no seams, but every note
    swells and doubles, and +0.5 % CPU).
  - **B is a continuous blend**, equal power: 0 is forward (an exact bypass: no reversed reads at
    all), the middle is the forward echo with its reversed twin (−3 dB each), 1 every repeat
    reversed.
  - A reversed repeat fills the window after the one it was played in: a note on the beat swells
    into the next window boundary, so an echo no longer sits exactly one Time after its note.
  - **Cost:** the prototype added 0.25 % (Clean Single 1.84 %, budget 2 %) with both heads read
    on every sample. Built, the second read exists only in the seam, at B 1 the forward share of
    an output read is not read, and two lines on one transport share each read's kernel
    (`MirroredRing::readPair`): Single 1.53 % at B 1, 1.63 % at B 0.5; Pattern 16 adds +1.48 % at
    B 0.5, within its 2 % allowance for Reverse part way (Performance budget, Deviations 28).
  - **Gates:** B 0 bit-identical to the forward Clean (17 renders over rates, modes, Glide, the
    runaway and Hold; Clean's goldens, recorded at B 0.7, re-recorded); at B 1 a decaying burst
    comes back reversed on every repeat, each repeat's energy Feedback² × the last (±0.1 dB); the
    100 % loop gain unchanged (within 0.01 dB/s); seam crest; with SYNC, window ends on the beat
    grid within a sample, through a tempo change, and again one seam after a jump.
  - **Hold** (settled when building): the held loop plays what you hear, so with B up it holds
    the reversed sound. The looper captures the wet output; nothing in it knows about Reverse.
  - **Built with it:** Clean's grain voice is gone (Halo keeps `common/dsp/GrainVoice.h`); every
    Clean preset's and `MachineInfo`'s B is 0 (forward); Octave Stairs, Fifth Ladder and Octave
    Shimmer became Backwards, Mirror and Reverse Bloom; B reads Off, nn % or Reverse; the
    processor passes the host grid (`ChainSettings` → `MachineSettings`: grid valid, ppq, tempo).
    The echo map and the studio's graph draw each reversed share as a swell into the next window
    boundary beside the forward spike (`src/ui/DESIGN.md`, Echo map); double-click and Delete
    return A and B to the machine's defaults (B's parameter default, 50 %, is half reversed).

### Rack (early digital delay)

- Analog front end → anti-aliasing filter (cutoff = Rate) → **sampled at the unit's own clock**
  (2.4 × bandwidth) through the shared `ClockedDomain` → gain-ranging ADC (Bits of mantissa, four
  6 dB gain steps chosen syllabically from a peak detector with hold, so the noise floor rides
  the signal) → memory → DAC with zero-order hold (sinc droop) → reconstruction filter.
- Each repeat is converted again, so grain accumulates down the trail, as on the hardware.
- Time change jumps the memory length with a 10 ms crossfade; the units of the era did not glide.

### Bucket (bucket-brigade delay)

- Holters & Parker's combined model: the input anti-aliasing and output reconstruction filters
  are in parallel modal form, the BBD's sample-and-hold happens at exact clock instants computed
  from the filter states, and the held steps feed the output filter's modes. No host-rate
  interpolation, and the device's own aliasing and clock images come out as on the chip.
- Clock = stages / (2 · Time). **Chip** picks the stage count: for the same Time, more stages
  mean a higher clock, so brighter and cleaner. Long times on a short chip get dark and gritty,
  as on the pedals. The clock is capped at 200 kHz; below a chip's minimum time the effective
  stage count shrinks.
- Charge-transfer nonlinearity and insertion loss after Raffel & Smith; a small per-stage leakage
  gives each pass a loss that grows with the stage count.
- **Compander**: 2:1 compressor before and 1:2 expander after the chain, with an NE570-style
  full-wave detector. The BBD's loss between them makes the expansion mistrack: breathing and
  attack overshoot, increasing with the knob.
- Wobble is the classic triangle LFO on the clock: vibrato/chorus on the repeats.

### Oil Can (electrostatic drum)

There is **no published model** of oil-can delays (searched for this plan: DAFx and AES archives,
2026-11). The model is built from the mechanism, as described in the original 1959
electrostatic-delay patent, which `NOTES.md` cites:

- A rotating drum stores the signal as charge, written by a brush and read by pickups downstream.
  Charge **leaks** through the oil with dwell time: longer delays are quieter and softer.
- The brush contact width is an **aperture**: a sinc-like high-frequency loss that scales with the
  drum's surface speed (the same maths as tape gap loss).
- Capacitive coupling: a high-pass on write and read.
- **Brushes** spreads one pickup into a cluster of up to five over a short arc (≤ 15 % of Time):
  the smeared, chorused wash these units are known for.
- **Oil** moves leakage, aperture and belt slip together from a fresh unit to a tired one.
- Wobble: the drum rotation rate with its harmonics (a slipping belt makes it non-sinusoidal) plus
  random drift. The default depth is large: that warble is the sound.

Voiced by ear and against the mechanism, never against a capture (as Cerulean, there is no
reference unit).

### Loop (tape-loop echo)

- **Transport:** capstan speed v = d / Time with second-order inertia (motor + flywheel). Changing
  Time changes the motor speed, so every echo in flight bends, as on the three-head machines. Speed
  never reaches 0.
- **Heads read where the tape is.** The tape position P(t) = ∫v is stored per sample next to the
  audio. A head at distance d finds the sample where P = P(now) − d (an incremental search,
  O(1) amortised) and reads there. Pitch is then exactly v(t)/v(t′), with t′ the record instant.
  A variable read delay gets that ratio only to first order.
- **Wow and flutter**, as a sum of physical components (after Arnardottir, Abel & Smith's
  decomposition of the measured trajectory into capstan and pinch-wheel parts plus drift).
  Capstan eccentricity and pinch roller are periodic at their rotation rates, which scale with
  speed. The splice passes once per loop. There is slow random wow, and scrape flutter (band-limited
  speed noise that becomes modulation noise). Wobble scales the set.
- **Record path** at 2×: record amp, pre-emphasis, Jiles–Atherton hysteresis (Umber's validated
  Reel core, moved to `common/`), de-emphasis. Every repeat is re-recorded, so loud trails
  compress and lose top, as on tape.
- **Playback losses** after Bertram: gap loss sin(πg/λ)/(πg/λ), Wallace spacing loss e^(−2πd/λ),
  thickness loss, and the head bump, all evaluated at the **instantaneous** speed (λ = v/f).
  Longer echoes, slower tape, darker repeats. Losses follow speed within the machine's physical
  range (head-1 times ≈ 50 – 1000 ms) and hold beyond it.
- **Heads**: three playback heads at d, 2d, 3d; Time is head 1. The seven combinations of the
  classic mode selector; feedback comes from the *sum of active heads*, which gives the dense
  rhythmic build-ups of those machines.
- **Wear**: dropouts from a fixed wear map indexed by *loop position*, so a bad spot comes round
  every loop pass. Also more spacing loss, a weaker erase head (a faint ghost of the previous pass),
  and more wow.

### Reel (studio tape deck)

- Same transport, record path and loss code as Loop, voiced as a studio deck: heavy reels, low
  flutter, slow wow, one playback head.
- **Speed** picks 7.5 / 15 / 30 ips: head bump frequency, HF loss, hiss spectrum and the record
  EQ follow it.
- **Bias** moves the Jiles–Atherton loop (k, c) from under-biased (gritty, brighter, more
  hysteresis) through nominal to over-biased (cleaner, duller), the mapping Umber's Reel notes
  document.
- **Time slides the head** along the tape at constant speed, as movable-head machines did. The
  tone stays put across the whole Time range. The slide has inertia, so a change glides in pitch.

### Drum (magnetic drum)

- A heavy drum with an oxide-coated rim, an erase head, a record head and four playback heads
  spaced evenly up to Time: the plan reads them at 1/4 … 4/4 of Time (Deviations 24). Time sets
  the motor speed; the drum is its own flywheel, so a change glides slowly and bends every echo
  on it.
- The heads never touch the oxide: spacing loss dominates, so short times are clear and long
  times dark (Bertram's losses at the instantaneous speed, as the tape machines).
- **Heads**: every combination of the four (15 positions); the playing heads feed back equally.
- **Swell**: the feedback moves from the playing heads to all four heads equally, the dense,
  swelling regeneration of these units. The shares sum to 1, so Feedback alone sets the loop gain.
- Record path: a valve record amp, the Jiles–Atherton core and the de-emphasis at 8×, as Loop.
- Wobble: drum eccentricity once per turn, the motor pulley, slow drift. Flutter target 0.15 %.

Added after M4 (it was planned for M6), on the tape machines' code: no new DSP block.

### Delta (adaptive delta modulation; decided 2026-12-09, issue #34, DSP built 2026-12-09, `machines/delta/NOTES.md`)

Built: the machine, its tests and gates, `MulberryMeasure delta`, the goldens (Measured status,
Delta); then the panel's 4 × 2 keys, the studio list, tooltips, five presets, MANUAL,
`src/ui/DESIGN.md` and screenshots (Deviations 48). The manager's decisions on the prototype's
spec (2026-12-09) are in the bullets below and in Deviations 41–48.

The fourth electronic machine, so the panel's top row holds four keys and every machine key is
67 px (4 × 2, one width; the layout otherwise stays). Approved by the owner after the research
below; the build follows the issue's scope (Python prototype first, `machines/delta/` with its
`NOTES.md`, tests and gate, presets, studio list, MANUAL, panel, `src/ui/DESIGN.md`, screenshots).
Machine index 7, appended as the Drum was (Deviations 27); `MachineInfo`'s three-electronic
`static_assert` becomes four.

- **The hardware class:** a 1-bit adaptive delta modulator (ADM / CVSD) around a bit memory, as in
  DeltaLab's Effectron "ADM" rack delays (16 kHz bandwidth, 85–90 dB dynamic range at every delay,
  E&MM 1983) and the CVSD speech chips (MC3417/18, HC-55516). The codec is fully specified in the
  literature, so the model is the mechanism itself; no DAFx or AES model of a delta-modulation
  *delay* was found (searched 2026-12-09).
- **Not the PT2399.** The low-cost pedal echo chip's converter is undocumented: its datasheet
  shows integrators and a comparator but names no scheme, and Electric Druid infers "a
  Sigma-Delta type of ADC/DAC … probably a 1-bit delay". Delta-sigma overloads on amplitude and
  shapes its noise upward; delta modulation overloads on slope. Modelling the PT2399 would be
  guesswork against the DSP approach, so Delta is the documented ADM, not "the pedal chip".
- **Signal flow:** op-amp front end (rails, ADAA residual, as Rack) → pre-filter → encoder at the
  clock (compare the input with the integrator → 1 bit; the step adapts; leaky integrator) → bit
  memory of fixed size → decoder (the same adaptation and integrator) → output low-pass.
- **Time changes the clock:** clock = memory bits / Time, as both the Effectron's delay knob and
  the PT2399 sweep a VCO, so a Time change bends the pitch (a 60 ms glide). Clock capped at 2 MHz:
  below a memory's shortest time (64k 32.8 ms … 512k 262 ms) fewer bits are used, as Bucket's
  stages, and a Time change there moves the taps with a 10 ms crossfade, as Rack's jumps. A
  Memory change steps the clock and refills the taps at Time (Deviations 47). The feedback taps'
  share of the loop's other delays (the Drive stage's lead, the diffuser) follows the gliding
  clock, so a Time change does not jump them (it did by 843 bits on 256k, 300 → 450 ms).
- **Its own law with Time:** halving the clock costs about 9 dB of granular-noise SNR (SNR ∝
  f_clock³) and halves the steepest slope it can follow (slope ≤ step × f_clock). Longer times get
  grainier fast and lose loud highs to slope overload; Bucket instead darkens with images.
- **Param A, MEMORY:** 64k / 128k / 256k / 512k bits (four steps, as Bucket's Chip). More memory,
  a higher clock for the same Time: cleaner. 512k at 300 ms is about 1.7 MHz, 64k at 4 s 16 kHz
  (broken up by design).
- **Param B, ADAPT:** syllabic (CVSD: a 3-bit run detector, the MC3417's, charges a syllabic
  filter of 2048 bits, so the noise floor breathes with the playing) ↔ instant (Jayant's
  one-bit-memory multipliers, the step changing every bit: edgy, crackly transients). Built as two
  step generators in parallel, weighted by ADAPT (decided 2026-12-09); the ends are exactly the two
  codecs, and the read-out snaps to Syllabic / Instant at 0.5 % / 99.5 %. The codec's rule, per bit
  (`machines/delta/NOTES.md`): `v_c ← β_s·v_c + charge` on a run of three (0 below θ), `v_j ←
  clamp(P·v_j, θ, V_MAX)` on a coincidence, `Q·v_j` otherwise (0 below θ), `step = δ_min +
  (1 − a)·v_c + a·v_j`, `y ← β_i·y + b·step`; θ = charge = (1 − e^(−1/2048))/16.
- **The codec's constants are per bit** (a digital CVSD whose time constants follow its clock as
  Time sweeps it), a voicing choice against the chips' fixed ones: N_SYL 2048 bits is 1 ms at
  2 MHz, 2.9 ms at the default 699 kHz, 125 ms at 16.4 kHz (the MC3418 sheet: 6–50 ms in voice
  codecs; CMX639 5 ms); N_INT 8000 bits is 4–490 ms (CMX639 1 ms); run length 3 where the MC3418
  sheet recommends 4 from 32 kHz up. Chosen by the echo time at low clocks and the codec coming to
  rest at idle (the prototype).
- **Every repeat is re-encoded**, so grain and slope distortion build down the trail. Above 100 %
  the runaway is held by slope limiting and the integrators' rails: a soft triangle-like drone.
- **Wobble:** a sine LFO on the clock plus slow drift (a regular modulation, as the electronic
  machines' tooltips say).
- **Decode at write time.** The decoder depends only on the bit sequence, so decoding as the bits
  are written and reading the decoded values at fixed bit positions is exactly equivalent (one
  clock drives write and read, so the offset is the memory length). The heads read fixed
  positions as Bucket's taps read fixed stages; Pattern's 16 heads need no decoders of their own.
- **Clocked domain at every clock** (decided 2026-12-09, Deviations 41): Holters–Parker per tick,
  no crossover and no CIC. The pre-filter's modes are sampled at each tick, the output filter's
  modes stepped per tick over the decoded staircase and stored with the bits (every fourth bit),
  so a read steps at most three bits and evaluates at the host instant. Matches an independent
  Python reference to −151.5 dB and a 64x brute force to −147 dB.
- **Noise and silence (decided 2026-12-09):** at silence a delta modulator idles by ± its minimum
  step. That idle pattern belongs to the Noise floor: at Noise 0 silence in gives exact silence
  out, so the Silence gate holds unchanged. The signal-dependent grain and breathing are part of
  the machine and always on.
- **Cost:** budget 3 % (Rack's), and 4 % at the 2 MHz cap as Delta's upper bound (decided
  2026-12-09: a cap that missed it would be lowered). Measured 2.21 % stereo Single at the
  defaults (699 kHz), 3.76 % at the cap; Pattern 16 adds 1.38 % (each head steps the output modes
  from its checkpoint), 1.63 % at the cap. The tick factors move by series, not exps; the loop's
  normalisation is tabulated; the two lines' ticks run interleaved (`machines/delta/NOTES.md`).
- **Memory** (decided 2026-12-09, Deviations 43): Delta borrows the slot's memory, grown to
  2 × 512k + 70000 bits per line for the decoded values and the mode checkpoints.
- **Distinct from the other electronic machines:** Clean has no artefacts; Rack's quantisation
  grain is steady and band-limited by Rate; Bucket darkens with aliasing images and compander
  pumping; Delta's faults depend on how fast the signal moves, and its noise breathes with it.
- **Set aside:** a CCD line (charge packets as a BBD: Holters–Parker with another transfer
  efficiency, so Bucket again); magnetostrictive and ultrasonic lines (delays of a few ms fixed by
  the medium's length, a 1 s echo would need kilometres of wire, Time cannot change as the
  hardware does, and the sound is a dispersive spring, not an echo).
- **References** (checked 2026-12-09: the MC3417/MC3418 data sheet, the CMX639 FAQ, Jayant 1970's
  bibliographic data; from memory, so marked in `NOTES.md`: Jayant's P and Q, Greefkes–Riemens,
  Jayant & Noll, Steele, the HC-55516):
  N. S. Jayant, *Adaptive Delta Modulation with a One-Bit Memory*, Bell Syst. Tech. J. 49(3),
  321–342, 1970; J. A. Greefkes, K. Riemens, *Code Modulation with Digitally Controlled Companding
  for Speech Transmission*, Philips Tech. Rev. 31, 1970 (CVSD); N. S. Jayant, P. Noll, *Digital
  Coding of Waveforms*, Prentice-Hall 1984, ch. 8; R. Steele, *Delta Modulation Systems*, Pentech
  1975; the Motorola MC3417/MC3418 data sheet (arcarc.xmission.com/archive/Tech/Datasheets/MC3418.pdf),
  CML's CMX639 (cmlmicro.com/products/cvsd-voice-codec/), the HC-55516 data sheet; the Effectron reviews (Electronics & Music Maker
  1983, ADM-64: muzines.co.uk/articles/deltalab-effectron-adm-64/6009; Home & Studio Recording
  1984: muzines.co.uk/articles/deltalab-effectron-digital-delays/4204) and catalogue
  (preservationsound.com/wp-content/uploads/2011/03/EffectronCatalog.pdf); the PT2399 data sheet
  and Electric Druid's fits (electricdruid.net/useful-design-equations-for-the-pt2399/: delay ≈
  683.21 / clock MHz ms, 342 ms at 2 MHz, 44K RAM).

## Shared DSP building blocks

New in Mulberry (`src/dsp/common/`), each unit tested:

- `Transport`: speed target with second-order inertia; wow/flutter components with frequencies
  tied to speed; seeded.
- `TapeHeads`: position-tracked reads (P ring, incremental search, fractional read), exact
  Doppler.
- `ClockedDomain`: Holters–Parker sampling at arbitrary clock instants from modal filter states,
  zero-order-hold reconstruction into modal output filters. Shared by Bucket and Rack; moved to
  `common/dsp/` for Inkcap's Bits (goldens bit-identical).
- `TapeLosses`: gap/spacing/thickness loss and head bump as low-order filters fitted per speed
  (table over speed, interpolated), checked against the closed forms. Moved to `common/dsp/`
  with `TapeCore` for Inkcap's Crush (goldens bit-identical).
- `Oversampler2x`: per-sample polyphase IIR halfband pair for in-loop nonlinear stages, with its
  group delay reported to the loop. Moved to `common/dsp/` for Viridian (goldens bit-identical).
- `TapPlan`, `HoldLooper`, `Interpolators` (Lagrange, windowed sinc).

Moved to `common/dsp/` from the siblings when Mulberry first needs them, so both plugins keep
using one copy. Each move must leave the sibling's golden files **bit-identical** (full gate):
Cerulean's fractional delay line, diffusers, envelope follower (Duck), note-value maps and the
granular pitch shifter (Halo's alone since Clean's Reverse replaced Shift); Umber's Jiles–Atherton core and TPT/bilinear loss sections. Cerulean's Echo
keeps its own simpler wow/flutter; adopting `Transport` would be an intended sound change, decided
separately.

## References

Moved to `REFERENCES.md`.

## Performance budget

At 48 kHz, stereo, Single mode, one core: **≤ 2 %** Clean, **≤ 3 %** Rack and Delta, **≤ 4 %** Bucket and Oil
Can, **≤ 5 %** Loop and Drum, **≤ 6 %** Reel (hysteresis at 2×). Pattern mode with 16 heads adds at most
1.5 %; with Clean's Reverse part way at most 2 %, since every output read is then read both forward
and reversed (decided 2026-12-06, issue #10). While two slots overlap (a trail ringing out) the sum may reach 2× the budget, for as long
as the trail lasts. A `[.perf]` test reports it. Delta's cost follows its clock, so its upper bound is
recorded too: **≤ 4 %** Single at the 2 MHz cap (Time short enough that 256k and 512k run there;
decided 2026-12-09, measured 3.76 %), Pattern adding 1.63 % there. The budgets are at Drive 0, where the Drive
stage rests (0.006 %); above 0 each rises by 1.4 % (the stage measures 1.0–1.3 %, Deviations 34).

## Measurement and quality gates

`tools/measure` (`MulberryMeasure`) renders through the real chain and checks these, one table per
machine; each gate is a function in `tests/support/GateRows.h` that states its limits once, with
each machine's settings in `gateOptions()`, and the machines' tests run the same functions
(`tests/support/GateCases.h`, Deviations 50).

- **Time:** Clean at Wobble 0 lands the first echo within ±0.1 sample of Time (free and synced,
  44.1 – 192 kHz); the other machines' *mean* echo time within ±0.1 % of Time (Delta's from a noise
  burst, not a click: Deviations 45).
- **Clean transparency:** per-pass loss ≤ 0.1 dB to 10 kHz and ≤ 0.5 dB at 16 kHz (48 kHz), at
  any fractional delay.
- **Per-repeat loss:** level per octave band over the first 8 repeats, per machine; must match
  each model's predicted loop loss within 0.2 dB (as Cerulean's Echo measures its Repeats).
- **Drive loudness:** the first echo against Drive 0, over Drive 0 / 2.5 / 5 / 7.5 / 10, for
  −18 dBFS pink noise (K-weighted) and the −6 dBFS snare-like hit (RMS): ±1 dB up to Drive 5,
  widening to ±3.5 dB at Drive 10, on every machine × circuit (21) in the full run and the
  machines' tests; `MulberryMeasure all --quick` checks the machine's own circuit. Drive 0 → 10 in
  a jump adds no click of its own (Deviations 32), on the machine's own circuit. Circuit changed
  by automation mid-echo, through all six ordered pairs of circuits, at Drive 5
  and 10 on every machine: no click of its own (third-difference crest ≤ −60 dB, or the steady
  floor, measured as the jump: −60 dBFS 330 Hz against the steady renders and the same make-up
  steps as gain crossfades). The loop does not depend on Drive: the per-repeat step at Drive 10
  against 0 within ±0.05 dB.
- **Flutter:** AES6 weighted peak flutter on 3150 Hz, per machine, within ±20 % of its target at
  default Wobble (targets set in voicing, first guesses: Reel 0.05 %, Loop 0.25 %, Oil Can 1 %,
  Drum 0.15 %);
  exactly 0 at Wobble 0 (below 1e-4 %; Delta below 5e-4 %, its codec's grain: Deviations 44).
- **Doppler:** with sinusoidal speed modulation, the Loop's instantaneous playback frequency
  matches v(t)/v(t′) within 1e-5 (against a Python reference).
- **Tape losses:** fitted filters within 0.3 dB of the closed forms to 16 kHz over the speed range.
- **Bucket:** matches an independent Python implementation of Holters & Parker sample for sample
  (≤ −100 dB error), and a brute-force reference at 64× rate for aliasing and clock images.
  **Delta** likewise: its Python reference in the hardware order (encoder, bit memory, a second
  decoder) and a 64× brute force.
- **Glides:** a 300 → 450 ms Time jump: 3rd-difference crest ≤ −60 dB (no click) on every machine.
- **Aliasing:** 7 kHz at −1 dBFS, Drive 0 and 5, 44.1 kHz: alias products below −80 dBc on Clean,
  Oil Can, Drum, Loop and Reel, at Drive 5 on every circuit in the full run (the machine's own
  with `--quick`). Bucket, Rack and Delta alias *as devices*: their output must match the 64×
  reference within 1 dB, so the implementation adds none of its own.
- **Stability:** every machine × mode × parameter corner, Feedback ≤ 100 %: trail energy strictly
  decays. Feedback 120 %, 0 dBFS square in for 60 s: peak ≤ +20 dBFS, no NaN/Inf (Deviations 30).
  **Runaway:** at 120 % from a single click, every machine builds into a steady self-oscillation
  within 10 s (no blow-up, no collapse), and pulling Feedback back to 90 % lets it decay.
- **Hold:** 60 s held, every octave band within ±0.5 dB, pitch unchanged, seam below −60 dB.
- **Clear** (issue #32, `MulberryTests "[clear]"`): on every machine at its starting A and B, a
  runaway at 120 % from a click, 10 s on, falls below −120 dBFS within 50 ms of Clear; under a
  held 330 Hz tone at 50 % Feedback the 3rd-difference crest through Clear stays within the glide
  gate (−60 dB or the steady crest + 3 dB) and the echoes come back; the dry signal passes exactly
  while the memory is empty; Clear during Hold and during a ring-out silences both.
- **Silence:** Noise 0 → silence in gives exact silence out once trails end; no CPU spike as trails
  decay (denormal test).
- **Sample-rate invariance:** per-repeat band losses within 0.3 dB and flutter within 5 % across
  44.1 / 48 / 96 / 192 kHz.

Plus the family gates: no clicks or zipper noise under fast automation (including machine, mode
and tempo changes and Hold); block sizes 1 – 4096 and variable; all three layouts; state
round-trip; bit-identical offline renders; pluginval at strictness 10; golden files per
machine × mode; Reaper, Bitwig and Ardour on Linux.

## Voicing process (per machine)

1. Prototype in Python/NumPy: the medium model, plus an independent reference implementation of
   any published model it uses (as Umber's validation references).
2. Port to C++; compare against the prototype sample for sample where the model is
   deterministic, statistically where it is not (seeded noise aside).
3. Measure: the gates above, THD vs level, per-repeat spectra, flutter.
4. Listen *through feedback rides*: vocals (slap and throws), guitar (played through it), drums,
   synths, a full mix, and dub runaways (ride Feedback past 100 % and back). Tune physical
   constants (head spacing, stage counts, filter corners, leakage), never ad-hoc EQ.
5. Lock with golden files; write the machine's factory presets.

## UI: same family, a darker fruit

The shared kit (`common/ui/`, `common/DESIGN.md`) as-is: header, knobs, keys, deck, two views,
presets, A/B, undo, mix lock, scaling. New for Mulberry:

- **Palette:** a deep **mulberry** (dark purple-red, the ripe fruit) powder coat with pale
  silkscreen and one **leaf green** accent (the mulberry leaf) for things that are on. Caution
  (Bypass) is **amber**, as Cerulean's: it never means "on" and is far from the green. Umber is
  brown, Cerulean blue, Mulberry purple: siblings that differ at a glance. Final values and the
  contrast checks (legend ≥ 7:1, dim legend ≥ 4.5:1 on the panel) in M4, in `Theme`.
- **Echo map** in the glass window: the repeats as spikes over a beat grid (two lanes in stereo
  modes, groove offsets visible), levels from Feedback and the machine's per-pass loss, the live
  wet level behind. In Pattern mode, drag the steps. Pure functions in `EchoModel.h`, as
  Cerulean's `TailModel.h`.
- Relabelling legends for Param A/B (machine) and Ⓜ (mode).

Indicative layout (base 1088 × 580; the exact grid is decided in M4 and recorded in
`src/ui/DESIGN.md`):

```
 0 ┌──────────────────────────────────────────────────────────────────────────────────────────┐
   │ MULBERRY v0.1 ‹ [CATEGORY › Preset name • SAVE ▾] › BYPASS │ A B A→B │ ↶ ↷ │ PANEL|STUDIO ⚙ │
50 ├────────────────────────────────────┬──────────────────────────┬──────────────────────────┤
   │ FEEDBACK  DRIVE   WOBBLE  DIFFUSE  │       TIME (Ø196)        │ ┌ echo map ─────────────┐ │
   │                                    │                          │ │ █  ▆  ▅  ▃  ▂  ▁  ·   │ │
   │ [CLEAR]                            │  [SYNC]  [TAP]  [HOLD]   │ └───────────────────────┘ │
   │ LOW CUT HIGH CUT  Ⓐ PARAM Ⓑ PARAM  │ ──────── MACHINE ─────── │  MODE ◐      Ⓜ WIDTH     │
   │                                    │ [CLN][RACK][BUCK][DELTA] │  MIX         OUTPUT      │
   │                                    │ [OIL][DRUM][LOOP][REEL]  │  [DUCK]      [WET]       │
   │ ───────────────────────── ▭ ADVANCED ▾ ─────────────────────────────────────────────────  │
580└────────────────────────────────────┴──────────────────────────┴──────────────────────────┘
```

The left block is 4 × 2 (one column more than the siblings, smaller knobs): the top row is the
loop, the bottom row its colour. That trade-off is the first thing to check at M4.

**Studio view:** the machine list with taglines, an echo graph with handles (Time; Feedback as
the trail's slope; Pattern steps), cards for Loop, Machine, Stereo, Time and Duck, and meters IN /
WET / OUT / DUCK. Same parameters, typed values ("1/8D", "375 ms", "reverse").

## Presets

About 40 (52 as built, Deviations 21 and 48), by use: Utility (Init), Slapback, Tape Echoes,
Analog, Digital & Lo-Fi, Rhythmic, Dub & Runaway, Ambient & Diffuse. Every machine at least 4,
every mode at least 3. Voiced on vocals, guitar, synths and drums. Same format and manager as the siblings.

## Milestones

| Phase | Deliverable |
|---|---|
| ✅ **M0: Scaffold** | `plugins/mulberry` via `myzel_add_plugin()` (code `Mlby`), root CMake and `CLAUDE.md` table entries, generic editor, Catch2, pluginval. Frozen parameter layout. Shared-code moves into `common/dsp/` with both siblings' goldens bit-identical |
| ✅ **M1: Frame + measurement** | Full chain: TapPlan (all four modes), sync/tap/groove/feel, loop filters, diffuser, duck, pedal-law mix, Wet, Hold looper, engine slots with Trails, mono/stereo layouts. `tools/measure` (times, per-repeat bands, AES6 flutter, THD, aliasing, glide crest). **Clean** end to end, meeting the gates |
| ✅ **M2: Tape** | `Transport`, `TapeHeads`, `TapeLosses`, 2× record path with the shared JA core; **Loop** and **Reel** validated against Python references (Doppler, losses), flutter calibrated, golden files |
| ✅ **M3: Circuits and drums** | `ClockedDomain`; **Bucket** validated against an independent Holters–Parker implementation; **Rack**; **Oil Can** voiced; perf pass to the budget |
| ✅ **M4: UI** | Panel, echo map with the Pattern editor, Advanced deck, studio view, ~40 presets, screenshots |
| **M5: Ship v1.0** | **Drum**, the magnetic-drum echo (four heads, Swell; brought forward from M6), manual, Linux tarball, CI on all three platforms, listening pass, first release |
| **M6: Later** | MIDI tap/Hold/Clear, a host-automatable tap, AU |

## Measured status

`MulberryMeasure` (tools/measure) prints every gate per machine; the gates also run as tests
(`tests/support/GateCases.h` over the rows of `tests/support/GateRows.h`, instantiated by each
machine's tests). Details per machine in its `NOTES.md`.

The full entries, with every measured number, are in `HISTORY.md` (*Measured status*):

- Clean (M1, 2026-11-11)
- Drive stage (2026-12-07, issue #25, `MulberryMeasure --quick`, `MulberryFit report`, 48 kHz stereo)
- Drive circuits (2026-12-07, issue #40, `MulberryMeasure` full run, 48 kHz stereo)
- Every machine (M3, gates closed 2026-11-11, `MulberryMeasure`, 48 kHz stereo)
- Drum (M5, 2026-11-14, `MulberryMeasure drum`, 48 kHz stereo)
- Delta (2026-12-09, issue #34, `MulberryMeasure delta`, `MulberryTests_delta -s`, 48 kHz stereo)
- Clean Reverse (2026-12-06, issue #10, `MulberryTests_clean "[reverse]"`, 48 kHz stereo)
- Clear (2026-12-09, issue #32, `MulberryTests "[clear]"`, 48 kHz stereo)
- F1 grows the Tip into its manual section (2026-12-16, issue #75; built, awaiting the maintainer's look at the
  cards and the host check)
- UI and presets (M4)
- M5 (partial)

## Deviations from this plan

Moved to `DECISIONS.md` (*Deviations from this plan*), numbered as before: *Deviations N* is entry N
there. Where an entry and a section above disagree, the entry is what the code does; search it for
the area you touch (`grep -n`). New deviations are appended there.

## Repository layout

```
plugins/mulberry/
  CMakeLists.txt       project() + myzel_add_plugin(Mulberry …)
  src/plugin/          Processor, parameters, state
  src/dsp/             EchoParams, TapPlan, Machine interface, MachineInfo (each machine's spec, below)
  src/dsp/common/      Transport, TapeHeads, TapeRecord, HoldLooper, ClockedLoop, OpAmpFrontEnd (Oversampler2x, Interpolators,
                       ClockedDomain, TapeLosses and TapeCore now in common/dsp/)
  src/dsp/chain/       EchoChain: routing, loop filters, diffuser, duck, mix, hold, slots
  src/dsp/drive/       the Drive stage: Circuit, fitted circuits, shaper tables, generated DriveTables.h, NOTES.md
  src/dsp/machines/    clean/, rack/, bucket/, delta/, oilcan/, drum/, loop/, reel/ (each with a NOTES.md)
  src/ui/              Theme, EchoModel, EchoMap (with the Pattern editor), MachineFace, panels, DESIGN.md
  tests/               unit, tap plan, stability, golden, perf; tests/machines/<m>/ with Python refs;
                       tests/drive/ (the Drive stage alone)
  tools/               measure/, ui_snapshot/, fit/ (MulberryFit: Drive fits and make-up)
  docs/                MANUAL.md, screenshots
```

**One spec per machine** (issue #69). What a machine is lives in two tables, one entry each, and
callers read them instead of switching on the machine: `src/dsp/MachineInfo.h` (`machineInfos`,
JUCE-free: names, legends, steps, defaults, kind, CPU budget, Drive circuit, the echo map's loss
per pass, its own heads and Reverse) and `src/ui/MachineFace.h` (`machineFaces`: its tip, and Param
A and B's scale marks, read-outs and tips; Drive's Circuit sentence is built from `circuitFor`).
Only `MachineFactory` switches on the machine, to construct its DSP. A ninth machine touches:
the `Machine` enum (appended, `numMachines`), an entry in each table and a place in
`machineOrder`, a case in `MachineFactory`, its folder under `src/dsp/machines/` and
`tests/machines/` (and the machine list in `tests/CMakeLists.txt`), its gate settings in
`tests/support/GateRows.h`, its golden files, at least four factory presets, and the panel's key
grid (four electronic over four mechanical today, a `static_assert` in `MachineInfo.h`).
`MachineSpecTests` checks the two tables against each other, the Circuit sentence and the presets.

## Settled (2026-11-11)

Moved to `DECISIONS.md` (*Settled*), numbered as before: *Settled N* is entry N there. Where an
entry and a section above disagree, the entry rules; search it for the area you touch (`grep -n`).
New decisions are appended there.

## Open

1. ~~Panel grid~~: decided at M4, 4 × 2 kept (Deviations 22, src/ui/DESIGN.md).
2. **Listening pass** (M5): every machine and preset on vocals, guitar, synths and drums (the
   Drum's constants and its five presets included: set by the gates, not yet by ear).
3. **Windows and macOS** are in the CI matrix but have not been built yet.
4. **Drive stage** (issue #25, Signal flow): built 2026-12-07 (fitted stage, circuit per
   machine, mix-calibrated make-up, default 0). Decided 2026-12-07: Reel's aliasing at Drive 5
   kept (Deviations 31), the stage's 1.1 % accepted (34), Reel's trail allowance 1 dB (37), the
   square bound +20 dBFS (30), a richer fit model (35, done; Desk's THD and loudness curve and
   Class A's H3 and curve still miss). Open: Rack's ±4 dB at Drive 10 (38, set without asking),
   and a listening pass on the five presets that use Drive. The Circuit choice (issue #40) is
   built; agreed: Bucket on Desk ±4.5 dB (39) and the two aliasing exceptions (40).
5. **Delta** (issue #34, closed): researched, approved and built 2026-12-09 (The machines, Delta;
   Deviations 41–48, all agreed or decided), committed e186949; its five presets approved by ear
   the same day; the codec's voicing constants kept by ear against the MC3418 sheet's (run
   length 3 vs 4 bits, syllabic 2.9 ms vs 6–50 ms; `machines/delta/NOTES.md`). Open: trails at
   exactly 100 % at low clocks (49).

# Agate's factory content pack

Agate's factory instruments (`PLAN.md`, *Content*; `src/formats/NOTES.md`, *Content*): a small library
built **only from CC0 recordings**, packed into one `.agatepack` that is a separate download, never in
the installer and never committed. This folder holds what makes it, reproducibly:

| File | What |
|---|---|
| `factory.py` | the driver: fetch the sources at pinned commits, map each instrument, write the specs, run `AgateContent`, write the pack's README and ATTRIBUTION |
| `main.cpp` | `AgateContent`: Agate's own analysis (root key, loudness, crop, auto-loop), document writer, pack writer and processor, from a spec to the pack and its checks |
| `sources.lock.tsv` | every file the pack is made from: source, path, size, git blob SHA-1, SHA-256 (licence files included) |

## Commands

```sh
cmake --build build --target AgateContent
python3 -I plugins/agate/tools/content/factory.py list  --cache .cache/agate/content
python3 -I plugins/agate/tools/content/factory.py all   --cache .cache/agate/content \
        --tool build/plugins/agate/tools/AgateContent [--prune] [--resume]
build/plugins/agate/tools/AgateContent check ".cache/agate/content/out/Agate Factory.agatepack" \
        .cache/agate/content/specs .cache/agate/content/out .cache/agate/listening/content
```

`all` is `fetch` (the sources), `specs` (one JSON per instrument) and `build` (each instrument, the
Quick loop, the pack, the check). `--prune` fetches each instrument's samples just before it is built
and deletes them after, and deletes the staged FLACs once packed: the whole run then needs about the
largest instrument's sources plus the pack twice on disk (about 0.6 GB). `--resume` keeps the stage
and skips the instruments already built in it (a run stopped by the disk floor goes on from there).
`check` alone re-checks a built pack and re-renders the demos (about 3 s). The cache holds `src/` (downloads),
`specs/`, `stage/` (the built `.agate` files and `reports/<slug>.build.json`, one row per sample),
`out/Agate Factory.agatepack` and `out/check.tsv`; the demo renders go to
`.cache/agate/listening/content/` beside the cache.

A rebuild writes the same documents byte for byte (ids drawn from each instrument's slug, the Quick
loop's too) and the same FLACs; only `stage/` keeps the building machine's paths, which the pack drops.

## Sources

CC0 1.0 only (`DECISIONS.md` for the content rule; the licence of each was read at its pinned commit,
and `fetch` refuses a licence file that is not the CC0 1.0 legal code):

| Key | Repository at commit | What it gives |
|---|---|---|
| `vcsl` | `sgossner/VCSL` `c1ea7bcc3c73` | harpsichord, vibraphone, marimba, glockenspiel, concert harp, hand percussion |
| `vsco`, `vsco-sfz` | `sgossner/VSCO-2-CE` `440300901dfe` (samples), `6dd651d55dde` (branch SFZ, the mappings) | chamber organ, the string sections, flute, clarinet, French horn, trumpet |
| `osiris` | `sfzinstruments/Osiris_Piano` `18c6afccb60c` | the piano |
| `vocal` | `sfzinstruments/legato_vocal_tutorial` `fac6461ee4c7` | the sung *a* |
| `cosmonaut` | `sfzinstruments/karoryfer.caveman-cosmonaut` `9de9bcfcbc6d` | the pad (a Unitra B-11 transistor organ, every stop) |
| `virtuosity` | `sfzinstruments/virtuosity_drums` `9f04cf9a7345` | the drum kit (and through it the Quick loop) |

VCSL has no bowed strings, winds or brass (its tree, measured at that commit), so those come from VSCO
2 CE, CC0 1.0 as well (its readme asks for credit and that the samples are not sold on their own: the
free pack honours both). Salamander Grand Piano (CC BY 3.0) is not used: the pack is CC0 only.

## Selection rule

1. One instrument per slot of `PLAN.md` *Content* (piano; keys; mallets; strings; winds; brass; choir
   or pad; drums; percussion; a sliced loop for Quick), a second where the slot has one of clearly
   different use (organ beside harpsichord, harp beside bowed strings, a synth pad beside the voice):
   17 instruments.
2. The articulation that plays without key switches: sustain for sustaining instruments, the plain
   hit for percussion.
3. At most three velocity layers (four for drums), at most two round robins (four claps), one
   microphone position (the source program's first, or its single-mic program), the source's own
   sampling density (no notes made up).
4. Roots: the source's own mapping, its SFZ `pitch_keycenter` (VSCO, Osiris, the voice, the pad), or
   the file name's note in the source's convention (VCSL: C3 = 60 for the keyboard-range
   instruments, C4 = 60 for the harp), or the General MIDI drum key for unpitched ones. Agate's
   pitch tracker checks each one (the build report's `detectedKey`); the convention of each VCSL
   instrument is the one the tracker agrees with on almost every zone. Two sources disagree with the
   tracker by an octave on every zone, checked by spectrum: the voice sings an octave below its
   program's keycenter (`vowel_a_eb3`: fundamental 79 Hz, Eb2), so its roots go down an octave (the
   spec's `transpose`, −12) and a key plays the pitch it names. The organ's roots stay the source's
   (an organ is played from the written key), but its registration does not sound one octave
   throughout: measured on the packed FLACs (0.5–1.5 s, against the strongest peak), the
   sub-octave is absent in the lower samples (`Rode_Man3Open_13` at key 48: 65.5 Hz at −72 dB, the
   key's 131 Hz and a mixture's 196 and 327 Hz the partials; samples 01 and 07 −55 and −73 dB, 25
   −24 dB) and dominant in the upper ones (roots 72 and 84: −5.6 and −0.3 dB, the strongest partial
   an octave below the key). The listening pass decides the upper half's octave.
7. **What a source region says is carried, or the build stops:** its `tune` becomes the zone's fine
   tune (the voice's program tunes 14 of its 20 samples by +15 to +50 cents); its
   `loop_mode=one_shot` the zone's one-shot (Osiris's undamped top keys play on after key up); an
   opcode that moves pitch and is not carried (`transpose`, `pitch`, `pitch_keytrack` other than
   100, bend ranges) stops the build. A region's own `ampeg_release` is not carried: the piano
   uses one release for the instrument (1150 ms, longer than the source's per-key 0.55–0.85 s in
   the middle; the listening pass judges it). Key ranges a source overlaps
   and masks with `note_polyphony=1` (Osiris's E1 and F1 both on key 41) are trimmed so each
   shared key goes to the nearer root: Agate would sound both.
5. Keys: each root up to the midpoint with its neighbours, the outer ones a fifth beyond the
   sampled range (source SFZ ranges are kept as they are, overlaps trimmed (7); the string sections
   are split cellos to E2, violas to E3, violins above, in Agate's naming, C3 = 60).
6. Velocities: even layers over 1–127 for file-name mappings; the source SFZ's ranges otherwise.

## Processing

Every sample through Agate's own analysis (`src/dsp/analysis/`): **crop** at −60 dB below the file's
peak (−70 for drums and percussion) with 1 ms raised-cosine fades at zero crossings; for sustaining
instruments **auto-loop**: of the tracker's eight ranked candidates the first whose seam metrics pass
(step ≤ 1 and jump ≤ 1, `src/dsp/analysis/NOTES.md`, *Auto-loop*), else rank 0 and the zone is
reported. A looped file ends 512 frames after its loop's end (never played: the loop runs through the
release), which is most of the size saving. The result is FLAC at the source's bit depth (16 or 24)
and rate, measured again as written: the loop's seam metrics are taken on the FLAC, not the source.

## Levels

Each instrument's Volume (its `globals.volume`) is set so a chord at velocity 127 (its `chord` keys,
held 2 s), or the demo phrase where that peaks higher (the drums and percussion), peaks at −3 dBFS;
the check fails any instrument whose chord or demo peaks at −1 dBFS or above.

The zones start at their source levels (VSCO's region `volume`; a level beyond the engine's −96…+24 dB
is held at its edge: VSCO's soft violas, +28). Then the layer rule: on each key, the velocity layers
from soft to loud must not get quieter at a boundary (each layer's loudness plus its zone level,
0.5 LU slack). The loudness is the attack's for a sample that is not looped, and the held note's for
a looped one (K-weighted, 0.5 to 2 s from the file's start): a slow-onset sustain is heard at its
held level, and the attack measure had left the clarinet's middle layer 3.4 dB over its top one at key 76
(K-weighted, 1.5–3 s; measured in the M5 review). VSCO's programs boost their soft layers for an SFZ player's velocity tracking and
overshoot (the clarinet's soft layer +20 dB against the middle one's +13), and a few recordings are
out of order on their own (VCSL's vibraphone, two Virtuosity cymbals): a layer louder than the one
above it is turned down to that one's loudness, top down, so the loudest layer and the balance
across keys stay the source's. The build report lists what it found and how many it levelled.

## Size

Budget: the pack ≤ 300 MB, FLAC inside (`src/formats/NOTES.md`, *`.agatepack`*: a pack keeps its
samples' bytes; FLAC streams and seeks to the frame, `src/dsp/stream/NOTES.md`). The build refuses
a pack over budget. If a fetch would leave the disk under 8 GB free it stops: shrink the set by
dropping an instrument from `build_set` and say so in `src/formats/NOTES.md`, *Content*.

## The check

`AgateContent check` opens every instrument **from the pack** through the processor (as the Browser
does, read in place) and fails it when: a zone's sample is missing; a load report item is an error;
the groups, zones, roots, key or velocity ranges differ from the spec (the source mapping, a
`transpose` applied), or its fine tune or one-shot does; two zones of one group sound together on
a key and velocity without taking turns (round robin); a zone
asked to loop has none; the chord at velocity 127 or the demo peaks at −1 dBFS or above; the demo
underruns. It
writes `out/check.tsv` (CPU per instrument: the render thread's CPU time inside `processBlock` over
the demo's length, resident samples, 48 kHz, blocks of 256, with the load average; void as a cycle
figure above a load average of 2, and informational in any case: the thread is not pinned, Settled 23)
and one demo phrase per instrument to the listening folder. The build also reports each pitched
zone's tuning against the pitch tracker where the tracker names the same pitch class (`tuneWorstCents`,
and every zone over 25 cents, for the listening pass); that is a report, not a check, since a few
recordings are tuned off by themselves.

Not explained: the Studio Kit renders about 0.5 dB quieter from the pack (chord −3.65, demo
−3.47 dBFS) than from the stage it was calibrated on (−3.0), with byte-identical documents and FLACs;
Hand Percussion differs by 0.03 dB, every pitched instrument by 0.01 dB or less. Both kits are
one-shots with round robins, so a round-robin start that differs between the two load paths is the
likely cause, not verified.

## Install

The pack goes, as it is, into the factory folder, `<app data>/Myzel Audio/Agate/Factory/`:

| System | Folder |
|---|---|
| Linux | `~/.config/Myzel Audio/Agate/Factory/` (`$XDG_CONFIG_HOME` in place of `~/.config` when set) |
| Windows | `%APPDATA%\Myzel Audio\Agate\Factory\` |
| macOS | `~/Library/Myzel Audio/Agate/Factory/` |

The Browser's *Factory* place lists it and opens each instrument from it, read in place. The
instruments menu lists `.agate` files only, so the pack's instruments appear there once unzipped into
the same folder (an ordinary stored zip; the documents find their samples beside them). Both are
tested: `AgateTests "[factory]"`.

# Agate test corpora

Agate's analysis jobs (`src/dsp/analysis/NOTES.md`) are measured against labelled, openly
licensed material in two tiers, as Halite's and Basalt's:

| | Committed tier | Full tier |
|---|---|---|
| Where | `plugins/agate/tests/corpus/` | `.cache/agate/corpus/` at the repository root (gitignored), or `$AGATE_CORPUS_DIR` |
| What | 18 excerpts: 9 NSynth notes (6 for pitch, a 3-velocity stack), 6 VSCO 2 CE notes (4 sustained, 1 piano, the low layer under one sustained note), 3 E-GMD drum loops of 6 s with their note-ons | the NSynth test split (4096 notes), 86 E-GMD renders, 213 VSCO 2 CE samples |
| Used by | CI and every test that runs by default | the analysis gates (Gate 9), run locally |
| Size | 2.0 MB | 1.1 GB on disk (0.35 GB NSynth archive, 0.30 GB of E-GMD members, 0.45 GB of VSCO files transferred) |
| Licence | CC BY 4.0 and CC0 1.0, [`ATTRIBUTION.md`](../../tests/corpus/ATTRIBUTION.md), a line in the root `NOTICE` | the same; never committed or shipped |

CI never downloads anything.

## Sources

Every licence was read at its source on 2026-12-02.

| Source | What Agate uses | Licence | Record |
|---|---|---|---|
| **NSynth** (Engel et al. 2017): 4 s notes of acoustic, electronic and synthetic instruments, 16 kHz, labelled with MIDI key, velocity, family, source and qualities | the test split: 4096 notes of 53 instruments, every velocity of 25, 50, 75, 100, 127 | CC BY 4.0 (the dataset page) | [magenta.tensorflow.org/datasets/nsynth](https://magenta.tensorflow.org/datasets/nsynth); archive pinned by SHA-256 in `fetch.py` |
| **E-GMD** 1.0.0 (Callender, Hawthorne, Engel 2020): 444 h of human drum performances re-recorded on 43 kits of a Roland TD-17, each with its MIDI file, aligned within 2 ms (the dataset page) | 86 renders: test and validation splits, beats in 4/4 of at most 40 s, two per kit | CC BY 4.0 (the dataset page and the archive's `LICENSE`) | [magenta.tensorflow.org/datasets/e-gmd](https://magenta.tensorflow.org/datasets/e-gmd); metadata CSV pinned by SHA-256, members checked by CRC-32 |
| **VSCO 2 CE** (Versilian Studios, Ivy Audio): an orchestral sample library with SFZ mappings | 213 samples of 21 instruments (sustains, two pianos, mallets, harp), each with its SFZ root key | CC0 1.0 (the repository's `LICENSE`) | [github.com/sgossner/VSCO-2-CE](https://github.com/sgossner/VSCO-2-CE), pinned commits; each file checked against its git blob SHA-1 |

The NSynth page says the dataset's instruments are not shared between its splits; the test split
was chosen because it is the smallest archive (350 MB) and holds every family and source.

**Not used, and why** (checked 2026-12-02):

- *Böck's onset dataset* (the SuperFlux paper's "Böck" set, 321 files of mixed origin): no licence
  permitting redistribution was found in this run (not verified further).
- *IDMT-SMT-Drums*, *ENST-Drums*: non-commercial or no-derivatives terms (Basalt's survey,
  `plugins/basalt/tools/corpus/README.md`). *MDB Drums*: its licence was not checked at its source in
  this run.
- *Groove MIDI Dataset* (CC BY 4.0) has audio too, but only from one kit; E-GMD is the same
  performances on 43 kits.
- *Salamander Grand Piano* (`PLAN.md`, *Content*): a candidate for the factory pack, not for
  labelled tests; its licence is checked with the content in M5.

**Label caveats** (measured in M0, `src/dsp/analysis/NOTES.md`, *Corpus*): NSynth notes are
peak-normalised, so its velocity labels say nothing about loudness and layer order is tested on
VSCO's low and high layers; NSynth labels the key pressed, which for some patches is an octave off
the sounding pitch (the pitch gate's label audit); three E-GMD renders of two performances
(`drummer7/eval_session/7`, `drummer8/eval_session/9`) run about 50 ms behind their MIDI, so the
excerpts leave those performances out and the slicing gate audits every render's lag.

**Gaps.** NSynth is 16 kHz: nothing above 8 kHz, and keys above 108 do not fit. E-GMD is drums
from one module family (sampled kits, no acoustic room recordings, no electronic loops with
sidechain or effects). VSCO 2 CE's notes are tuned close to their keys; it says nothing about
detuned or vintage material. No sung notes.

## Fetching

```sh
python3 -I plugins/agate/tools/corpus/fetch.py --dry-run      # what it would fetch
python3 -I plugins/agate/tools/corpus/fetch.py                # nsynth, egmd, vsco (or name them)
python3 -I plugins/agate/tools/corpus/make_excerpts.py --out plugins/agate/tests/corpus
```

`fetch.py` checks free space before each step and keeps at least 20 GiB free, resumes the NSynth
download, skips members and files already present and verified, and deletes the NSynth archive
after extraction unless `--keep-archives`. E-GMD members are read out of the 96 GB zip with HTTP
range requests (`remotezip.py`, copied from Basalt, which copied it from Halite). The same sources
give byte-identical excerpts.

## Manifests and the split

`fetch.py` writes `manifest/<source>.tsv` in the cache (tab-separated, a header row, paths
relative to the cache). Every choice is a rule over metadata, never over listening or an analysis
run, and each source is split into a **tune** half (for developing and setting constants) and a
**holdout** half (Gate 9 only):

| Manifest | Rows | Split by | Tune / holdout | Roles |
|---|---|---|---|---|
| `nsynth.tsv` | 4096 notes | instrument, alternating in SHA-256 order through the (family, source) strata | 27 / 26 instruments, 2169 / 1927 notes | `pitch` (all), `layers` (an (instrument, key) with ≥ 3 velocities), `loop` (no `fast_decay`, `percussive` or `tempo-synced` quality) |
| `egmd.tsv` | 86 renders | kit and performance: each split in halves, a render taken only when both fall in the same half | 22 / 21 kits, two renders per kit | `onsets` |
| `vsco.tsv` | 213 samples | SFZ instrument, alternating in SHA-256 order | 11 / 10 instruments | `pitch` (all), `loop` (sustained instruments) |

Columns: NSynth `id, audio, instrument, family, source, pitch, cents, velocity, qualities, roles,
split, rate`; E-GMD `id, audio, midi, kit, performance, style, bpm, duration, roles, split, rate`;
VSCO `id, audio, instrument, pitch, cents, layer, roles, split` (`pitch` is the SFZ
`pitch_keycenter`, `cents` its `tune`, `layer` the lowest or highest velocity region at that key).

The committed tier is cut from the **tune** half only, so the holdout half never appears in CI.

## Files

| File | Does |
|---|---|
| `fetch.py` | the sources, the rules that choose from them, the manifests |
| `make_excerpts.py` | the committed tier from the full tier |
| `midi.py` | note-on times of a Standard MIDI File through its tempo map |
| `remotezip.py` | members of a remote zip through HTTP range requests |

Needs `python3`, `numpy` (excerpts only), `ffmpeg` and `ffprobe` (excerpts only).

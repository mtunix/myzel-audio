# Test excerpts: attribution

Agate's committed test excerpts, the material of its CI tests for the analysis jobs (root key,
velocity layers, auto-loop, slicing). They are test material only: never shipped in a plugin, a
package or the factory content. Each file is a cut from one of three public sources, under that
source's licence:

| Files | Source | Licence |
|---|---|---|
| `nsynth-*` | NSynth | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `egmd-*` and their `.onsets.tsv` | E-GMD | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `vsco-*` | VSCO 2 Community Edition | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |

## Sources

- **NSynth** (the dataset page's citation): Jesse Engel, Cinjon Resnick, Adam Roberts, Sander
  Dieleman, Douglas Eck, Karen Simonyan, Mohammad Norouzi, *Neural Audio Synthesis of Musical Notes
  with WaveNet Autoencoders*, 2017, arXiv:1704.01279. Dataset:
  https://magenta.tensorflow.org/datasets/nsynth, "made available by Google Inc. under a Creative
  Commons Attribution 4.0 International (CC BY 4.0) license" (the dataset page, read 2026-12-02).
  Used: the test split, `nsynth-test.jsonwav.tar.gz` (16-bit WAV, 16 kHz, 4 s per note).
- **E-GMD**, version 1.0.0 (the dataset page's citation): Lee Callender, Curtis Hawthorne, Jesse
  Engel, *Improving Perceptual Quality of Drum Transcription with the Expanded Groove MIDI
  Dataset*, 2020, arXiv:2004.00188. Dataset: https://magenta.tensorflow.org/datasets/e-gmd, "made
  available by Google LLC under a Creative Commons Attribution 4.0 International (CC BY 4.0)
  License" (the dataset page, and the `LICENSE` file inside `e-gmd-v1.0.0.zip`, read 2026-12-02).
  Human drum performances of the Groove MIDI Dataset re-recorded on a Roland TD-17 module with 43
  kits; the page states each recording is aligned within 2 ms of its MIDI file.
- **VSCO 2 Community Edition**, by Versilian Studios (Sam Gossner) and Simon Dalzell (Ivy Audio),
  https://github.com/sgossner/VSCO-2-CE, commit `440300901dfe9275fd84e0b7763af1f8443ae62e`
  (samples) and `6dd651d55dde97fd4028699be9d4481f26917891` (the SFZ mappings, branch `SFZ`).
  Licence: CC0 1.0 Universal (the repository's `LICENSE`). Its `Readme.txt` asks, without making
  it a condition, that the samples not be sold on their own and that Versilian Studios / Sam
  Gossner and Ivy Audio / Simon Dalzell be credited with a link to the VSCO: CE homepage,
  http://vis.versilstudios.net/vsco-community.html; this file does both.

## What was changed

- **NSynth:** whole notes, re-encoded losslessly as FLAC; samples unchanged.
- **VSCO 2 CE:** the first 3 s of each sample, the two channels summed and halved to mono, a 5 ms
  raised-cosine fade out; FLAC at the source rate and bit depth. The file keeps the sample's own
  name after the `vsco-` prefix, since the name is part of what the tests read.
- **E-GMD:** the first 6 s of each render, a 5 ms raised-cosine fade out; FLAC at the source rate
  and bit depth (mono, as distributed). `<file>.onsets.tsv` lists the MIDI file's note-ons inside
  the excerpt: time in seconds from the excerpt's start, MIDI note, velocity.
- Nothing is resampled, normalised or dithered.

Made by `plugins/agate/tools/corpus/make_excerpts.py` from the full tier fetched by `fetch.py`;
`excerpts.tsv` lists each file with its role, source member, the source's SHA-256, where it was
cut, rate, bit depth and label (sounding MIDI key and the mapping's cents for pitch material,
velocity for NSynth, the kit for E-GMD).

## Labels

- **Pitch:** NSynth's `pitch` field (MIDI key, A4 = 69); VSCO's root key from the library's own SFZ
  mapping (`pitch_keycenter`, with `tune` in cents, 0 for every file here).
- **Layers:** NSynth's `velocity` field (25, 75, 127 of one instrument and key; NSynth notes are
  peak-normalised, so this is velocity, not level); VSCO's lowest and highest velocity layer at
  one key (`v1` below `v3`), from the SFZ mapping.
- **Onsets:** E-GMD's MIDI note-ons, which mark when each hit was played, not an annotation of
  the audio; the page gives the alignment as within 2 ms. Two performances measured about 50 ms off are
  never cut (`make_excerpts.py`, `EGMD_MISALIGNED`).

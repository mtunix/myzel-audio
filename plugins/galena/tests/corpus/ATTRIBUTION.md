# Test excerpts: attribution

Galena's committed test excerpts (PLAN.md, *Test material*: drums, bass, a full mix, a vocal), the
material of its gates and goldens on recorded audio and of its listening kit. Each is a copy of one
of Basalt's committed excerpts (`../../../basalt/tests/corpus`), byte for byte (the SHA-256 in
`manifest.tsv` is the FLAC file's), cut by Basalt from a public dataset released under the
[Creative Commons Attribution 4.0 International licence](https://creativecommons.org/licenses/by/4.0/)
(CC BY 4.0). The excerpts are distributed under the same licence. They are test material only:
never shipped in a plugin or package.

## Source

- **AlbumDB**: Thomas McKenzie, Eloi Moliner, Alec Wright, *AlbumDB: A multitrack dataset of a
  ten-song album with stereo and immersive 7.1.4 masters*, version 1.0, Zenodo, 2026,
  https://doi.org/10.5281/zenodo.19683001, CC BY 4.0; described in their paper at the AES 160th
  Convention, Copenhagen, May 2026. The album is *Extraordinary* by Tom McKenzie (indie rock and
  folk). Used: `stems_raw.zip` (the recorded tracks with no mixing or processing; the record says
  the only changes are temporal edits and removal of silences) and `masters_stereo.zip`.

## What was changed

As Basalt's (`../../../basalt/tests/corpus/ATTRIBUTION.md`, made by
`plugins/basalt/tools/corpus/make_excerpts.py`):

- **Cut** to 5 s, with a 5 ms raised-cosine fade in and out. The four Extraordinary stems share
  one window and stay in time with each other.
- **Not resampled, not normalised, no gain:** 44.1 kHz, 16-bit, sample values unchanged outside
  the fades.
- **Channels:** stereo where the source's two channels differ; mono sources stay mono.
- **Format:** FLAC (lossless), from the sources' WAV.

`excerpts.tsv` names each source file and its SHA-256 (Basalt's rows), and `manifest.tsv` the
excerpts' levels and the FLAC files' SHA-256.

## Excerpts

| File | Category | Source recording | Cut from (s) | Length (s) | Channels |
|---|---|---|---|---|---|
| `albumdb-extraordinary-overheads` | overheads (the drums) | AlbumDB 1.0, `stems_raw/01 Extraordinary/drums_overheads.wav` | 52.300 | 5.000 | 2 |
| `albumdb-extraordinary-bass` | bass | AlbumDB 1.0, `stems_raw/01 Extraordinary/bass.wav` | 52.300 | 5.000 | 1 |
| `albumdb-extraordinary-vocal` | vocal | AlbumDB 1.0, `stems_raw/01 Extraordinary/vox_lead.wav` | 52.300 | 5.000 | 1 |
| `albumdb-it-aint-easy-mix` | mix-open (the full mix) | AlbumDB 1.0, `masters_stereo/10 - It Ain't Easy (To Mend A Heart).wav` | 30.000 | 5.000 | 2 |

*Category:* `mix-open` is the album's master with the highest crest factor, cut from the body of its
song: the material a clipper has the most to take from.

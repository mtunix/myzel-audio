# Test excerpts: attribution

Calcite's committed test excerpts, the programme material of its loudness gate (`tests/LoudnessTests.cpp`).
Each is a short cut of a stereo master from a public dataset released under the
[Creative Commons Attribution 4.0 International licence](https://creativecommons.org/licenses/by/4.0/)
(CC BY 4.0). The excerpts are distributed under the same licence. They are test material only:
never shipped in a plugin or package.

## Source

- **AlbumDB**: Thomas McKenzie, Eloi Moliner, Alec Wright, *AlbumDB: A multitrack dataset of a
  ten-song album with stereo and immersive 7.1.4 masters*, version 1.0, Zenodo, 2026,
  https://doi.org/10.5281/zenodo.19683001, CC BY 4.0; described in their paper at the AES 160th
  Convention, Copenhagen, May 2026. The album is *Extraordinary* by Tom McKenzie (indie rock and
  folk). Used: `masters_stereo.zip`.

## What was changed

The same files as Basalt's (`plugins/basalt/tests/corpus`, made by its `tools/corpus/make_excerpts.py`),
byte for byte:

- **Cut** to 5 s, with a 5 ms raised-cosine fade in and out, from the body of each song.
- **Not resampled, not normalised, no gain:** 44.1 kHz, 16-bit, stereo. Sample values are unchanged
  outside the fades.
- **Format:** FLAC (lossless), from the source's WAV.

## Excerpts

| File | Source recording | Cut from (s) | Length (s) | SHA-256 |
|---|---|---|---|---|
| `albumdb-it-aint-easy-mix.flac` | AlbumDB 1.0, `masters_stereo/10 - It Ain't Easy (To Mend A Heart).wav` | 30.000 | 5.000 | `8d8aea10cea60df47bd1bc8e89ed1b98c5ad7cc1150d2193fea4b7dbe6cb0add` |
| `albumdb-diva-mix.flac` | AlbumDB 1.0, `masters_stereo/05 - Diva.wav` | 133.600 | 5.000 | `75f9e7e95a0686dde26bd078f902513b1a64fcdc3518eff6ce0212c4d876a769` |

The album's open master (the highest crest factor) and its dense one (the lowest).

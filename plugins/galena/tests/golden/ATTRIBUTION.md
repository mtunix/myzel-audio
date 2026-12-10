# Golden renders: attribution

The eight `.f32` files here are Galena's golden renders (`tests/GoldenTests.cpp`, the determinism
gate in `tests/support/GateDeterminism.cpp`). Each is an adaptation of one of the committed test
excerpts (`../corpus/ATTRIBUTION.md`), whose source is released under the
[Creative Commons Attribution 4.0 International licence](https://creativecommons.org/licenses/by/4.0/)
(CC BY 4.0), and is distributed under the same licence. They are test material only: never shipped
in a plugin or package.

## Source

- **AlbumDB**: Thomas McKenzie, Eloi Moliner, Alec Wright, *AlbumDB: A multitrack dataset of a
  ten-song album with stereo and immersive 7.1.4 masters*, version 1.0, Zenodo, 2026,
  https://doi.org/10.5281/zenodo.19683001, CC BY 4.0. The excerpts `albumdb-extraordinary-overheads`,
  `-bass`, `-vocal` and `albumdb-it-aint-easy-mix`.

## What was changed

- **Cut** as the committed excerpts (`../corpus/ATTRIBUTION.md`).
- **Processed:** each excerpt normalised to a 0 dBFS peak and run through Galena's processor
  (recorded in M1, 2026-12-10) at a −9 dB Ceiling with Auto Gain on, one mode per file, 4× with
  Linear or 16× with Minimum phase, as the file's name says; mono excerpts on both channels.
- **Cut again:** 0.75 s of the left output from 3.5 s of the input (the latency removed), stored as
  raw 32-bit float, mono, at the excerpt's rate (44.1 kHz).

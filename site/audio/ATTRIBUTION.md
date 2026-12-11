# Audio demos: attribution

The website's demos (`<plugin>/*.mp3`, made by `tools/demos/make.py`) are processed from short
cuts of two public datasets, both under the
[Creative Commons Attribution 4.0 International licence](https://creativecommons.org/licenses/by/4.0/)
(CC BY 4.0). The demos are distributed under the same licence.

| Demo | Source | Window |
|---|---|---|
| `cerulean` | AlbumDB, “Karma”, raw stem `keys_piano` | 96.00–106.75 s, 3.25 s of silence added |
| `mulberry` | Guitar-TECHS, `P3_music/audio/micamp/micamp_11.wav` | 0.00–6.40 s, 5.60 s of silence added |
| `umber` | AlbumDB, “Extraordinary”, raw stems `drums_kick`, `drums_snare`, `drums_overheads`, `bass` | 50.00–62.00 s |
| `halite` | AlbumDB, “Extraordinary”, raw stem `vox_lead` | 40.00–52.00 s |
| `galena` | AlbumDB, “No More Mr Nice Guy”, raw stems `drums_kick`, `drums_snare`, `drums_overheads`, `bass` | 30.00–42.00 s |

## Sources

- **AlbumDB**: Thomas McKenzie, Eloi Moliner, Alec Wright, *AlbumDB: A multitrack dataset of a
  ten-song album with stereo and immersive 7.1.4 masters*, version 1.0, Zenodo, 2026,
  https://doi.org/10.5281/zenodo.19683001, CC BY 4.0. The album is *Extraordinary* by Tom
  McKenzie. Used: `stems_raw.zip`.
- **Guitar-TECHS**: Hegel Emmanuel Pedroza Villalobos, Termeh Taheri, Wallace Abreu, Ryan Corey,
  Iran R. Roman, *Guitar-TECHS: An Electric Guitar Dataset Covering Techniques, Musical Excerpts,
  Chords and Scales Using a Diverse Array of Hardware*, Zenodo record 14963133, 2025,
  https://zenodo.org/records/14963133, CC BY 4.0. Used: `P3_music.zip`, the miked amplifier.

## What was changed

Each window cut with 10 ms fades; the Umber and Galena stems balanced against each other by
loudness and summed; mono sources doubled to two channels; the whole set to −18 LUFS (Galena's to
−20 LUFS, so its peaks stay under full scale), then rendered through the plugin named by its folder
with the settings `tools/demos/<plugin>.json` lists. Every version is loudness-matched to −16 LUFS
(lowered together where a version would peak above −1 dBFS), except Umber's and Galena's Delta and
Halite's Removed, which keep the dry's gain (Removed raised 12 dB, Galena's Delta lowered 9 dB).
The last second fades out.
Encoded as MP3.

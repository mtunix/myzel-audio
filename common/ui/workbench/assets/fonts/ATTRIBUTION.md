# Fonts

The workbench kit bundles two typefaces as JUCE binary data (`MyzelWorkbenchAssets`, `common/CMakeLists.txt`),
embedded by every plugin that links the kit (Halite, Galena, Calcite). JetBrains Mono Regular is not in this folder:
it is the shared kit's one copy (`common/ui/assets/fonts`, `MyzelUiAssets`, with its licence in that folder's
`OFL.txt`), which every plugin embeds once. Both typefaces are under the SIL Open Font License 1.1; `OFL.txt` holds
both licences with their copyright lines. The files are byte-for-byte the official release files, unmodified; they are not sold on
their own and keep their reserved font names.

| File | Typeface | Release | Source | SHA-256 |
|---|---|---|---|---|
| `Inter-Regular.ttf` | Inter Regular | Inter 4.1 (2024-11-15) | https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip, `extras/ttf/` | `40d692fce188e4471e2b3cba937be967878f631ad3ebbbdcd587687c7ebe0c82` |
| `Inter-Medium.ttf` | Inter Medium | Inter 4.1 | as above | `97ad806f526e41546d46365bb3a393145f75b7b1568913db74549ad8b8dba872` |
| `Inter-SemiBold.ttf` | Inter SemiBold | Inter 4.1 | as above | `78a843fade9d4612a5567302fb595b56976eb5fcebf4fea5a5912d638bafcde3` |
| `JetBrainsMono-Regular.ttf` (in `common/ui/assets/fonts`) | JetBrains Mono Regular | JetBrains Mono 2.304 (2023-01-14) | https://github.com/JetBrains/JetBrainsMono/releases/download/v2.304/JetBrainsMono-2.304.zip, `fonts/ttf/` | `a0bf60ef0f83c5ed4d7a75d45838548b1f6873372dfac88f71804491898d138f` |
| `JetBrainsMono-Medium.ttf` | JetBrains Mono Medium | JetBrains Mono 2.304 | as above | `31c92d01a8a08528b718a43addf0ad3df0af2ca4b7b3290a452f70f358e14d3d` |

Archives: `Inter-4.1.zip` SHA-256 `9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e`,
`JetBrainsMono-2.304.zip` SHA-256 `6f6376c6ed2960ea8a963cd7387ec9d76e3f629125bc33d1fdcd7eb7012f7bbf`.
JetBrains Mono Medium is the same bytes as Inkcap's (`plugins/inkcap/src/ui/assets/fonts`); no binary links both.

- Inter: Copyright (c) 2016 The Inter Project Authors (https://github.com/rsms/inter).
- JetBrains Mono: Copyright 2020 The JetBrains Mono Project Authors (https://github.com/JetBrains/JetBrainsMono).

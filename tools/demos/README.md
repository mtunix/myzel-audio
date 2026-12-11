# Audio demos

The website's listening demos: per plugin, one short passage rendered through several settings.
On the site every version of a demo plays at once with all but one muted, so a click switches
sound instantly at the same beat; one volume slider, remembered across visits, sets every demo. The files are generated once and committed (`site/audio/`);
regenerate them when a plugin's sound changes enough that they no longer tell the truth.

```sh
cmake -S . -B build-dev -DMYZEL_BUILD_DEMOS=ON
cmake --build build-dev --target CeruleanDemo MulberryDemo UmberDemo HaliteDemo GalenaDemo
python3 -I tools/demos/make.py build-dev                # every demo
python3 -I tools/demos/make.py build-dev umber          # one
tools/site.sh build-site && python3 -m http.server -d build-site   # listen
```

Needs NumPy, `ffmpeg` with libmp3lame, and the corpus caches the sources come from
(`~/.cache/myzel`, or `$MYZEL_CACHE`): Basalt's (`plugins/basalt/tools/corpus/fetch.sh
albumdb-stems guitar-techs`).

## How a demo is made

`<plugin>.json` describes one demo:

| Key | |
|---|---|
| `title`, `credit` | shown above and under the player; `credit` is the source's attribution |
| `source.parts` | files under the cache, each balanced to its own `lufs` over the window, then summed |
| `source.start`, `length`, `pad` | the window in seconds, and silence appended (for tails and repeats) |
| `source.level` | the input level in LUFS the plugin sees (−18, a usual mixing level; Galena's −20, so its peaks stay under full scale) |
| `versions[]` | `label`, and `dry: true` or a factory `preset` and/or `params` |
| `params` | parameter ID → value: numbers in the parameter's units, strings as its choice or text (`"Valve"`, `"Removed"`), booleans |
| `events` | `{ "at": s, "params": {…} }` sets, `{ "ramp": id, "from": s, "to": s, "start": v, "end": v }` sweeps |
| `match`, `gain` | `match: false` keeps the version at the dry's gain (plus `gain` dB), for Delta or Removed |
| `note` | a line under the player for that version; defaults to the preset's name |

`make.py` cuts the source, and `<Name>Demo` (`Render.cpp`, built per plugin with a spec) runs each
version through the plugin's own processor, offline (`isNonRealtime`, so Umber and Galena use their
render oversampling), after a second of silence so parameter smoothing has settled, with the latency
taken out so every version lines up with the dry to the sample. `make.py` then matches every
version's integrated loudness to −16 LUFS (louder must not win the comparison), lowers the whole
demo together if a version would peak above −1 dBFS, fades the last second so the loop wraps
quietly, and writes `site/audio/<plugin>/<nn>.mp3` (LAME V2) and `site/audio/demos.json`.

## Sources

Chosen by measurement over the cached stems, not by ear: drums and bass where every part plays,
a piano phrase that ends in silence so the tails ring out, a sung lead line with the most
sibilant frames, and an electric guitar phrase cut before its next bar so the repeats stand alone.
All are CC BY 4.0; `site/audio/ATTRIBUTION.md` names them.

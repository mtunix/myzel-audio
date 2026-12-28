# Audio demos

The website's listening demos: per plugin, one short passage rendered through several settings.
On the site every version of a demo plays at once with all but one muted, so a click switches
sound instantly at the same beat; one volume slider, remembered across visits, sets every demo. The files are generated once and committed (`site/audio/`);
regenerate them when a plugin's sound changes enough that they no longer tell the truth.

```sh
cmake -S . -B build-dev -DMYZEL_BUILD_DEMOS=ON
cmake --build build-dev --target {Cerulean,Mulberry,Umber,Viridian,Halite,Galena,Basalt,Agate,Spinel}Demo
python3 -I tools/demos/make.py build-dev                # every demo
python3 -I tools/demos/make.py build-dev umber          # one
tools/site.sh build-site && python3 -m http.server -d build-site   # listen
```

Needs NumPy, `ffmpeg` with libmp3lame, and the corpus caches the sources come from
(`~/.cache/myzel`, or `$MYZEL_CACHE`): Basalt's (`plugins/basalt/tools/corpus/fetch.sh
albumdb-stems albumdb-doubles guitar-techs`), and Agate's factory pack
(`agate-content/out/Agate Factory.agatepack`, `plugins/agate/tools/content/README.md`).

## How a demo is made

`<plugin>.json` describes one demo:

| Key | |
|---|---|
| `title`, `credit` | shown above and under the player; `credit` is the source's attribution |
| `source.parts` | files under the cache, each balanced to its own `lufs` over the window, then summed |
| `source.start`, `length`, `pad` | the window in seconds, and silence appended (for tails and repeats) |
| `source.tracks` | the parts stay apart, one mono track each, with an optional `pan` (−1 … 1) for the mix (Spinel) |
| `source.level` | the input level in LUFS the plugin sees (−18, a usual mixing level; Galena's −20, so its peaks stay under full scale) |
| `versions[]` | `label`, and `dry: true` or a factory `preset` and/or `params` |
| `params` | parameter ID → value: numbers in the parameter's units, strings as its choice or text (`"Valve"`, `"Removed"`), booleans. Viridian's band controls store knob positions, so they take text (`"80 Hz"`) over an `Init` preset |
| `events` | `{ "at": s, "params": {…} }` sets, `{ "ramp": id, "from": s, "to": s, "start": v, "end": v }` sweeps |
| `match`, `gain` | `match: false` keeps the version at the dry's gain (plus `gain` dB), for Delta or Removed |
| `pack`, `bpm`, `notes`, `versions[].instrument` | Agate: the notes `[key, start, length, velocity]` in beats, played by an instrument of the pack; `source` then has only `rate` and `length` |
| `versions[].doublesOnly` | Spinel: the lead left out of the mix |
| `note` | a line under the player for that version; defaults to the preset's name |

`make.py` cuts the source, and `<Name>Demo` (`Main.cpp`, built per plugin with a spec, with
`Effect.cpp` or the plugin's own renderer) runs each
version through the plugin's own processor, offline (`isNonRealtime`, so Umber and Galena use their
render oversampling), after a second of silence so parameter smoothing has settled, with the latency
taken out so every version lines up with the dry to the sample. `make.py` then matches every
version's integrated loudness to −16 LUFS (louder must not win the comparison), lowers the whole
demo together if a version would peak above −1 dBFS, fades the last second so the loop wraps
quietly, and writes `site/audio/<plugin>/<nn>.mp3` (LAME V2) and `site/audio/demos.json`.

`Agate.cpp` loads each version's instrument and plays it the notes. `Spinel.cpp` puts one instance on
the lead and one on each double, plays the window once with Learn on, then again to record it;
*As sung* is the same with Spinel bypassed.

## Sources

Chosen by measurement over the cached stems, not by ear: drums and bass where every part plays,
a piano phrase that ends in silence so the tails ring out, a sung lead line with the most
sibilant frames, an electric guitar phrase cut before its next bar so the repeats stand alone, and for Spinel the
passage where a singer's two real doubles stray furthest from the lead: 35 of the 103 matched points
lie more than 30 ms off it as sung, 7 of 86 once aligned at 80 %.
All are CC BY 4.0 but Agate's instruments (CC0); `site/audio/ATTRIBUTION.md` names them.

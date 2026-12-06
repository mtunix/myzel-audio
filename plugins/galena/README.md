# Galena Clipper

A clipper by **Myzel Audio** for making things louder. Pull the **Ceiling** down and Galena shaves
the peaks off at exactly that level; leave **Auto Gain** on and it turns the result back up by the
same amount, so the peaks stay where they were and the music gets denser.

**Status: in development (M0 scaffold).** The plugin builds in every format with its frozen
parameter set, its buses, its oversampling state and the preset manager, on JUCE's generic editor.
The chain is the input through Output and Bypass, with no latency: the clip, Auto Gain, Delta and
the oversampling arrive in M1. The plan, the modes and every gate: [PLAN.md](PLAN.md).

Formats: VST3, CLAP, LV2, Standalone (Linux first; Windows/macOS build unsigned in CI).
Licence: AGPLv3. Third plugin of the tools lane after [Halite](../halite) and [Basalt](../basalt);
sibling of [Umber](../umber), [Cerulean](../cerulean), [Mulberry](../mulberry),
[Viridian](../viridian) and [Inkcap](../inkcap).

## Controls

Frozen from M0 (PLAN.md, *Controls* and *Parameter IDs*), in the host's order:

**Ceiling** (0 … −24 dB, default 0, 0.1 dB steps) · **Mode** (Hard, Soft, Smooth, Warm; default
Soft) · **Auto Gain** (on) · **Output** (±24 dB, 0.1 dB steps) · **Delta** (off) · **Bypass**.

**Oversampling** is state, not a parameter, so hosts cannot automate it: **Live** (Off, 2×, 4×, 8×,
16×, 32×; default 4×), **Render** (the same; default 16×) and **Filter** (Linear phase, Minimum
phase). It is saved with the session and in user presets. Delta and Bypass are in neither presets
nor the undo history.

Presets: user presets, A/B and undo; no factory presets, the list holds Default.

Buses: **Input** and **Output**, mono or stereo, the same on both; no side chain.

## Building

From the repository root (see [DEVELOPMENT.md](../../DEVELOPMENT.md)):

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS=galena
cmake --build build
```

Plugins land in `build/plugins/galena/Galena_artefacts/Release/` (VST3, LV2, CLAP, Standalone).

## Testing

```sh
ctest --test-dir build/plugins/galena --output-on-failure        # every Galena suite
build/plugins/galena/tests/GalenaTests                            # parameters, buses, state, presets, chain, allocation
build/plugins/galena/tests/GalenaTests "[parameters]"             # the frozen IDs, order, host names, ranges, steps, defaults, choices, read-outs
build/plugins/galena/tests/GalenaTests "[buses]"                  # mono -> mono, stereo -> stereo, no side chain
build/plugins/galena/tests/GalenaTests "[identity]"               # at the defaults the input bit for bit, every layout, rate and block size 1 … 4096
build/plugins/galena/tests/GalenaTests "[state]"                  # session round trips, the oversampling state, the UI state, foreign, damaged and older state, restores off the message thread
build/plugins/galena/tests/GalenaTests "[presets]"                # Default only; user presets and A/B carry the oversampling state, not Delta or Bypass
build/plugins/galena/tests/GalenaTests "[latency]"                # the reported latency (0 until M1) at every rate and filter, after a restore or a Filter change
build/plugins/galena/tests/GalenaTests "[realtime]"               # no allocation in processBlock while every parameter moves
xvfb-run -a tools/pluginval.sh galena build 10 vst3,lv2            # pluginval, strictness 10, VST3 and LV2
```

## Licence

AGPLv3. See [LICENSE](../../LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option.

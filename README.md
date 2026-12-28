# Myzel Audio

[![Latest release](https://img.shields.io/github/v/release/mtunix/myzel-audio?display_name=release&label=latest)](https://github.com/mtunix/myzel-audio/releases/latest)
[![Licence: AGPLv3](https://img.shields.io/github/license/mtunix/myzel-audio)](LICENSE)
[![CI](https://github.com/mtunix/myzel-audio/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mtunix/myzel-audio/actions/workflows/ci.yml)

**Free, open-source audio plugins for Linux, Windows and macOS:** reverb, delay, saturation, EQ,
a compressor, a de-esser, a clipper, a vocal aligner, a sampler and a reference A/B switch for
your DAW. VST3, CLAP and Standalone everywhere (Calcite and Spinel: no Standalone), plus LV2 on Linux and AU
on macOS.
No account, no licence key.

[![Myzel Audio: Cerulean Reverb, Umber Saturator, Mulberry Delay, Viridian EQ, Agate Sampler, Halite De-Esser, Basalt Compressor, Galena Clipper, Calcite Switch and Spinel](docs/brand/social-preview.png)](#the-plugins)

**[Download for your system](https://github.com/mtunix/myzel-audio/releases/latest)** ·
[Website](https://mtunix.github.io/myzel-audio/) · [How to install](#installing) ·
[Buy me a Ko-fi](https://ko-fi.com/mtunix)

Runs on 64-bit Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, current Fedora and
Arch), macOS 11 or later (Apple Silicon and Intel) and Windows 10 and 11 (x64). Tested in Ardour, Reaper,
Cubase and Logic Pro; the four plugins new in 0.5.0 (Basalt, Viridian, Agate, Spinel) so far only in
Reaper on Linux, all but Spinel by scripts alone.

**Made with AI.** AI coding agents write the code and most of the docs; I decide what each plugin
should be, check it and listen to it. Details under [AI usage](#ai-usage).

> **Beta.** Until a plugin reaches 1.0, its parameters, presets and sound may change from one
> release to the next, and a saved session or its automation may not come back the same. Don't
> rely on them in projects you need to reopen exactly.
>
> Found a bug, or missing something? [Open an issue](https://github.com/mtunix/myzel-audio/issues/new/choose):
> during the beta, reports help more than anything.

## The plugins

- **[Cerulean Reverb](plugins/cerulean)**: ten reverbs, from natural rooms and a bright plate to a
  dripping spring, a dark cloud that never quite ends, rising shimmer, swelling notes, vowels in the
  tail and a wobbly tape echo smearing into a plate. Freeze turns any of them into a pad you can
  play over. [Manual](plugins/cerulean/docs/MANUAL.md)
- **[Umber Saturator](plugins/umber)**: five saturation circuits modelled part by part (tape,
  console, Class A, valve, fuzz). [Manual](plugins/umber/docs/MANUAL.md)
- **[Mulberry Delay](plugins/mulberry)**: eight delays modelled on real hardware, from a
  bucket-brigade chip and a 1-bit codec to an oil-can drum, a tape loop and a studio tape deck. Each
  one darkens, wobbles and runs into feedback differently. [Manual](plugins/mulberry/docs/MANUAL.md)
- **[Viridian EQ](plugins/viridian)**: an analogue EQ with five circuit models, from a passive valve
  EQ and console modules to a clean mastering parametric, each with its own amplifier stages, plus
  transformers where the original has them. [Manual](plugins/viridian/docs/MANUAL.md)
- **[Halite De-Esser](plugins/halite)**: a de-esser that compares each ess to the rest of the voice
  instead of a fixed treble level, so quiet and loud lines get treated the same. A second band
  handles harshness in the upper mids. With **Blocks** it listens to the song once and lays a cut on
  every ess, which you can then correct by hand. [Manual](plugins/halite/docs/MANUAL.md)
- **[Basalt Compressor](plugins/basalt)**: a compressor for anything from a vocal to the master bus.
  Six models (Clean, VCA, FET, Opto, Vari-mu, Upward) that each behave like that kind of hardware, a
  Character section for some analogue colour, and Learn, which sets the threshold for you.
  [Manual](plugins/basalt/docs/MANUAL.md)
- **[Galena Clipper](plugins/galena)**: a clipper for drums, buses and the master. Pull the Ceiling
  down and pick one of four shapes, from hard to soft; Learn sets the input level for you.
  [Manual](plugins/galena/docs/MANUAL.md)
- **[Agate Sampler](plugins/agate)**: drop a folder of samples on it and it lays them out across the
  keys, works out each file's pitch, sorts the velocity layers and loops the ones that sustain. Or drop
  one loop, slice it and play it at the song's tempo. A free library of 17 instruments is a separate
  download beside the installers. [Manual](plugins/agate/docs/MANUAL.md)
- **[Spinel Vocal Aligner](plugins/spinel)**: lines up doubled vocals. Put it on the lead and on each
  double, play the part once, and the doubles start and end their words with the lead, live, with no
  rendered files. [Manual](plugins/spinel/docs/MANUAL.md)
- **[Calcite Tap and Switch](plugins/calcite)**: compare your mix to a reference track with one
  button. You hear the reference instead of your mix, without your mastering chain on it, and with
  Match on at the same loudness. [Manual](plugins/calcite/docs/MANUAL.md)

Every plugin has a resizable window; all but Calcite have undo/redo, and all but Calcite and Spinel
also have presets and A/B slots to compare two settings, with factory presets in all but Galena and
Agate. Cerulean, Umber, Mulberry and Viridian pair a hardware-style panel with a flat studio view
showing exact values.

**[Listen to them on the website](https://mtunix.github.io/myzel-audio/#cerulean):** one audio clip
each for every plugin but Calcite, through several settings.

## Why these exist

For years I kept dual-booting Windows (and having it install unwanted updates ...) only for music. Eventually I didn't want to deal with it anymore and moved my music making over to Linux. Most of the plugins I'd relied on for years (Soundtoys, FabFilter, iZotope etc.) didn't come with me, because there are no Linux releases. So I started building my own. They're the tools I am missing, built properly, plus a few that friends asked for.

This is also how I'm learning audio programming. I'm a software engineer, but I'd done very little DSP before this, and these plugins are where I'm learning it. Since I'm building them for myself anyway, I might as well share them. They're free and open source, Linux is supported as fully as Windows and macOS. No annoying login/registration or dongle.

If something sounds wrong to you, or doesn't work in your setup, please [open an issue](https://github.com/mtunix/myzel-audio/issues/new/choose). I'm still learning and can't cover all possible setups. Reports help me more than anything to make these robust plugins.

## AI usage

These plugins are built together with AI agents. AI agents (Claude) write the code: the DSP, the interfaces, the tests, the build and the installers. They also draft most of the documentation, including the research and measurement notes beside the code. Many commits name Claude as co-author, but not every commit it worked on does.

My part: I decide what each plugin should be and how it should sound, steer the research, check the measurements, listen to every change, and choose what ships. I don't read every line the agents write, I looked into DSP code mostly. I judge most of the code by what it does: its tests, user interface, its agreement with independent simulations, and how it sounds.

Nothing ships just because the AI says it works:

- **Umber's five circuits are each checked against a separate simulation of the same netlist**,
  written in Python (SciPy) apart from the C++ code. Results, and how to rerun them:

  | Circuit | Reference | Agreement |
  |---|---|---|
  | Reel | tape core integrated with SciPy's DOP853, record amp solved by root finding | fundamental within 0.006 dB ([notes](plugins/umber/src/dsp/models/reel/NOTES.md#validation-independent-python-reference), [script](plugins/umber/tests/models/reel/validation/reel_reference.py)) |
  | Desk | both transformers and the line amp as one continuous ODE at 4 MHz | THD within 0.02 points, H3 within 0.01 dB ([notes](plugins/umber/src/dsp/models/desk/NOTES.md#validation), [scripts](plugins/umber/src/dsp/models/desk/reference)) |
  | Class A | hand-written nodal equations, SciPy's Radau | 0.002 dB from 2 Hz to 40 kHz, THD within 0.01 points ([notes](plugins/umber/src/dsp/models/classa/NOTES.md#validation-independent-python-reference), [script](plugins/umber/src/dsp/models/classa/validation/reference.py)) |
  | Valve | the netlist as a stiff ODE, exact Koren triode equations | error −92 dB up to 0 dBFS, harmonics within 0.1 dB ([notes](plugins/umber/src/dsp/models/valve/NOTES.md#validation-against-an-independent-reference), [script](plugins/umber/tests/models/valve/reference/validate_valve.py)) |
  | Fuzz | the netlist as a DAE, exact Koren equations | error −89 dB at 0 dBFS, harmonics within 0.1 dB ([notes](plugins/umber/src/dsp/models/fuzz/NOTES.md#validation-against-an-independent-reference), [script](plugins/umber/tests/models/fuzz/reference/validate_fuzz.py)) |

- **Mulberry:** three machines have parts checked against Python references: the bucket-brigade
  chip ([notes](plugins/mulberry/src/dsp/machines/bucket/NOTES.md#validation)), the delta codec
  ([notes](plugins/mulberry/src/dsp/machines/delta/NOTES.md#validation)), and the tape loop's
  losses and Doppler ([scripts](plugins/mulberry/tests/machines/loop/validation)). The other
  five are checked by measurement only: echo time, loss per repeat, flutter, distortion,
  aliasing and runaway, the same gates for all eight.
- Each plugin has its own test suite and passes pluginval at strictness 10. All but two
  also have golden files that catch any unintended change in sound. Calcite has none: it switches
  between your mix and a reference, and its tests check both come through bit for bit when no
  level match is applied. Spinel has none either: its tests check that it plays the recording sample
  for sample between its joins.
- Releases are built by CI, with checksums and build attestations.
- I listen to everything before it releases. You can listen to some audio, too: the
  [website's demos](https://mtunix.github.io/myzel-audio/#cerulean).

The `NOTES.md` and `MEASURED.md` files beside the code are the agents' working records: research,
design and measurements. They cite each plugin's plan (`PLAN.md`, beside its README) and its
decisions (*Settled N*, in `DECISIONS.md` where the plugin has one). The agents' instructions are
in [CLAUDE.md](CLAUDE.md).

## Installing

Download the installer for your system from the
[latest release](https://github.com/mtunix/myzel-audio/releases/latest). It lists every plugin
with what is already installed: tick what to install or update, tick what to remove. Your
presets and settings are never touched.

The installers are not signed: I have no paid Apple or Microsoft certificate. Each file comes
with a build attestation, so you can check it was built by this repository's CI:
`gh attestation verify <file> --repo mtunix/myzel-audio` (needs [GitHub CLI](https://cli.github.com)
2.49 or newer; older ones answer "unknown command"). Or check only that the download is intact, by its
SHA-256 sum: put `SHA256SUMS` from the release beside it and run
`sha256sum -c SHA256SUMS --ignore-missing`.

### Linux

Built on Ubuntu 22.04; it needs glibc 2.35 or newer (Ubuntu 22.04, Debian 12 and newer, current
Fedora and Arch). The installer tells you if your system is older.

```sh
chmod +x MyzelAudio-<version>-linux-x86_64.run
./MyzelAudio-<version>-linux-x86_64.run
```

It asks whether to install for you only (no root) or for everyone, then shows the list.

| | For you | For everyone |
|---|---|---|
| VST3 | `~/.vst3` | `/usr/local/lib/vst3` |
| CLAP | `~/.clap` | `/usr/lib/clap` |
| LV2 | `~/.lv2` | `/usr/local/lib/lv2` |
| Standalone | `~/.local/bin`, with a menu entry | `/usr/local/bin`, with a menu entry |

Without a desktop it asks in the terminal.

In REAPER take the VST3 or the CLAP: it cannot automate or modulate the parameters of LV2 plugins like these.

<details>
<summary>Scripted installs and removal</summary>

```sh
./MyzelAudio-….run -- --list                                   # what is installed, changes nothing
./MyzelAudio-….run -- --plugins cerulean,umber --formats vst3,clap --yes
./MyzelAudio-….run -- --remove umber                           # add --system for the system-wide copy
~/.local/share/myzel-audio/setup.sh --remove umber              # the same, without the download
```

</details>

### macOS

The macOS installer is tested on GitHub's macOS machines and by hand on a Mac. If something goes
wrong, an [install report](https://github.com/mtunix/myzel-audio/issues/new?template=macos-install-report.yml)
helps a lot.

1. Open `MyzelAudio-<version>-macos-universal.pkg`. macOS says it can't verify the developer;
   click **Done**.
2. Open **System Settings → Privacy & Security**, scroll down to the message about the installer
   and click **Open Anyway**, then enter your password.

   Or, in Terminal, before step 1: `xattr -d com.apple.quarantine ~/Downloads/MyzelAudio-*.pkg`
3. Tick the plugins and formats in the list, then **Install**. Rescan plugins in your host.

You only do this once per download: the plugins themselves load without any warning.

| | Installed to |
|---|---|
| AU | `/Library/Audio/Plug-Ins/Components` |
| VST3 | `/Library/Audio/Plug-Ins/VST3` |
| CLAP | `/Library/Audio/Plug-Ins/CLAP` |
| Standalone | `/Applications/Myzel Audio` |

To remove plugins: run the installer again and tick them under *Remove*, or in Terminal
`sudo "/Library/Application Support/Myzel Audio/uninstall.sh" [plugin…]` (all if none named).

### Windows

1. Run `MyzelAudio-<version>-windows-x64-setup.exe`. Windows shows "Windows protected your PC":
   click **More info**, then **Run anyway**. Then allow the admin prompt ("Publisher: Unknown").
2. Tick the plugins and formats, then **Install**. Rescan plugins in your host.

| | Installed to |
|---|---|
| VST3 | `C:\Program Files\Common Files\VST3` |
| CLAP | `C:\Program Files\Common Files\CLAP` |
| Standalone | `C:\Program Files\Myzel Audio`, with a Start menu entry |

To remove one plugin: Settings → Apps → *Myzel Audio \<plugin>*, or run the installer again and
tick it under *Remove*. *Myzel Audio* in the same list removes everything.

## In development

Not in the installers yet; it builds from source with the rest (see [DEVELOPMENT.md](DEVELOPMENT.md)).
To hear when it lands, click **Watch → Custom → Releases** at the top of this page.

| | | Where it stands |
|---|---|---|
| **[Inkcap Degrader](plugins/inkcap)** | Wrecks a sound in nice ways: skipping and stalling tape, wow and flutter, crunch, lo-fi sampler bits, hiss and small rooms, all on two knobs, Damage and Chaos. The randomness comes from a seed, so the same glitch lands on the same bar every time. | A prototype: all six modules, its interface and its presets exist, but it does not meet my quality standards yet. |

## Building from source

Repository layout, dependencies, building, testing and the installers: [DEVELOPMENT.md](DEVELOPMENT.md).

## Licence

AGPLv3, see [LICENSE](LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option. What
the licence covers, hardware names and how to raise a rights concern: [NOTICE](NOTICE).

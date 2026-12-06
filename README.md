# Myzel Audio

**Free, open-source audio plugins for Linux, Windows and macOS.**
VST3, CLAP and Standalone everywhere, plus LV2 on Linux and AU on macOS. No account, no licence key.

[![Myzel Audio: Cerulean, Umber, Mulberry and Halite](docs/brand/social-preview.png)](#the-plugins)

**[Download for your system](https://github.com/mtunix/myzel-audio/releases/latest)** ·
[Website](https://mtunix.github.io/myzel-audio/) · [How to install](#installing)

> **Beta.** Until a plugin reaches 1.0, its parameters, presets and sound may change from one
> release to the next, and a saved session or its automation may not come back the same. Don't
> rely on them in projects you need to reopen exactly.

## The plugins

- **[Cerulean](plugins/cerulean)**, reverb: ten algorithms, from honest rooms and plates to
  shimmering halos, swells and endless clouds. [Manual](plugins/cerulean/docs/MANUAL.md)
- **[Umber](plugins/umber)**, saturator: five analog circuits (tape, console, class A, valve,
  fuzz), each solved sample by sample. [Manual](plugins/umber/docs/MANUAL.md)
- **[Mulberry](plugins/mulberry)**, echo: seven delay machines modelled from their medium, from
  a bucket-brigade chip and an oil-can drum to a tape loop and a studio deck.
  [Manual](plugins/mulberry/docs/MANUAL.md)
- **[Halite](plugins/halite)**, de-esser: measures each ess against the voice around it, so a
  whisper and a belt get the same treatment, with an optional band for a harsh upper-mid edge.
  [Manual](plugins/halite/docs/MANUAL.md)

Every plugin has factory presets, A/B, undo/redo and a resizable window. Cerulean, Umber and
Mulberry pair a hardware-style panel with a flat studio view showing exact values.

The plugins are free. If they end up in your music and you'd like to give something back, you can
[buy me a coffee on Ko-fi](https://ko-fi.com/mtunix).

**In the works:** Basalt (compressor), Galena (clipper), Viridian (circuit-modelled EQ), Inkcap
(colour and damage) and Agate (sampler); [where each one stands](#in-development). To hear when
they land, click **Watch → Custom → Releases** at the top of this page.

## In development

Not in the installers yet; each one builds from source with the rest (see [Building](#building)).

| | | Where it stands |
|---|---|---|
| **[Inkcap Degrader](plugins/inkcap)** | A colour-and-damage effect: six modules of malfunction, wobble, saturation, digital decay, noise and small spaces behind two controls, Damage and Chaos, every random thing drawn from a seed. | A prototype: all six modules, its interface and its presets exist, but it does not meet my quality standards yet. |
| **[Viridian EQ](plugins/viridian)** | A circuit-modelled analogue EQ: five models, each its real network with its own amplifier stages and transformers. | Early. One of the five models (Console) is built and measured; the other four pass audio through unchanged. Next: two more models. No interface of its own yet: the host shows a plain list of parameters. |
| **[Basalt Compressor](plugins/basalt)** | A compressor: six models (Clean, VCA, FET, Opto, Vari-mu, Upward) and a Character section for analogue colour. | About halfway. All six models work. Next: the Character section and Learn (automatic threshold), then its own interface; until then the host shows a plain list of parameters. |
| **[Agate Sampler](plugins/agate)** | A sampler: drop a folder and it maps the keys, finds each file's pitch, stacks velocity layers and loops what sustains. | Early. The sound engine works, but you cannot build an instrument from your own samples yet. Next: the sample analysis and time-stretching, then import from other sampler formats, then its own interface. |
| **[Galena Clipper](plugins/galena)** | A clipper: pull the Ceiling down and it shaves the peaks off at exactly that level, in one of four modes, with peak-matched Auto Gain and oversampling set separately for playing and for rendering. | Early. The scaffold only: every control exists, but only Output and Bypass act on the audio. Next: the clip and the oversampling, then its own interface; until then the host shows a plain list of parameters. |

## Installing

Download the installer for your system from the
[latest release](https://github.com/mtunix/myzel-audio/releases/latest). It lists every plugin
with what is already installed: tick what to install or update, tick what to remove. Your
presets and settings are never touched. Next to its uninstaller each installer leaves
`LICENSES.txt`: the licence, the notice and the licences of the fonts the plugins embed.

The installers are not signed: I have no paid Apple or Microsoft certificate. Each file comes
with a SHA-256 sum in `SHA256SUMS` and a build attestation, so you can check it was built by this
repository's CI: `gh attestation verify <file> --repo mtunix/myzel-audio`.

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

### Linux

Built on Ubuntu 24.04; it needs glibc 2.39 or newer (Ubuntu 24.04, Debian 13, current Fedora and
Arch). The installer tells you if your system is older.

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

Without a desktop it asks in the terminal. For scripts:

```sh
./MyzelAudio-….run -- --list                                   # what is installed, changes nothing
./MyzelAudio-….run -- --plugins cerulean,umber --formats vst3,clap --yes
./MyzelAudio-….run -- --remove umber                           # add --system for the system-wide copy
~/.local/share/myzel-audio/setup.sh --remove umber              # the same, without the download
```

## Repository layout

```
CMakeLists.txt      builds every plugin; dependencies (CPM) and shared compile settings live here
plugins/<name>/     one directory per plugin: source, tests, tools, docs, presets
common/             code shared by every plugin: UI kit, two-view editor, presets, DSP blocks (see common/DESIGN.md)
installer/          the per-system installers: plan, plugin list, Linux/Windows/macOS sources (see installer/PLAN.md)
tools/              pluginval.sh, package.sh, stage.sh and installer.sh (installers), ui_diff.py (pixel comparison of UI snapshots), site.sh (website), brand.sh (docs/brand images)
site/               the website (GitHub Pages, .github/workflows/pages.yml); preview: tools/site.sh build-site
cmake/              CPM and myzel_add_plugin() (MyzelPlugin.cmake)
```

## Building

Linux packages (Ubuntu/Debian names):

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
    libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev \
    libxinerama-dev libxrandr-dev libxrender-dev
```

JUCE, the CLAP extensions, melatonin_blur, chowdsp_wdf and Catch2 are fetched by CPM:

```sh
export CPM_SOURCE_CACHE=~/.cache/CPM   # optional: share downloads between build dirs
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

| Option | Default | |
|---|---|---|
| `MYZEL_PLUGINS` | all | Plugins to build, e.g. `-DMYZEL_PLUGINS=cerulean` |
| `MYZEL_ENABLE_LTO` | ON | Link-time optimisation; turn off for faster development builds |
| `MYZEL_BUILD_TESTS` | ON | Catch2 test suites |
| `MYZEL_BUILD_TOOLS` | ON | Measurement, calibration and UI snapshot tools |
| `MYZEL_COPY_PLUGINS` | OFF | Install into `~/.vst3`, `~/.lv2` and `~/.clap` after each build |

Plugins land in `build/plugins/<name>/<Name>_artefacts/Release/`.

```sh
xvfb-run -a tools/pluginval.sh cerulean build   # pluginval at strictness 10
tools/package.sh cerulean                       # release tarball in dist/, with install.sh
```

The installers come from `.github/workflows/release.yml` on a `release-<version>` tag. Locally,
on the matching system:

```sh
for p in cerulean mulberry umber; do tools/stage.sh $p build stage; done
tools/installer.sh linux stage                  # dist/MyzelAudio-<version>-linux-x86_64.run
installer/linux/test.sh dist/MyzelAudio-*.run stage
```

Each plugin's README has its own test and tool commands.

## Licence

AGPLv3, see [LICENSE](LICENSE). Built with [JUCE](https://juce.com) under its AGPLv3 option. What
the licence covers, hardware names and how to raise a rights concern: [NOTICE](NOTICE).

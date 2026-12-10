# Developing Myzel Audio

How the repository is laid out, how to build and test the plugins, and how the installers are
made. For what the plugins are and how to install them, see the [README](README.md).

## Repository layout

```
CMakeLists.txt      builds every plugin; dependencies (CPM) and shared compile settings live here
plugins/<name>/     one directory per plugin: source, tests, tools, docs, presets
common/             code shared by every plugin: UI kit, two-view editor, presets, DSP blocks (see common/DESIGN.md)
installer/          the per-system installers: plan, plugin list, Linux/Windows/macOS sources (see installer/PLAN.md)
tools/              pluginval.sh, package.sh, stage.sh and installer.sh (installers), ui_diff.py (pixel comparison of UI snapshots), site.sh (website), brand.sh (docs/brand images), demos/ (the website's audio demos)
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
| `MYZEL_BUILD_DEMOS` | OFF | The website's audio demo renderers ([`tools/demos`](tools/demos/README.md)) |
| `MYZEL_STATIC_RUNTIME` | OFF | Link libstdc++ and libgcc statically, symbols hidden (Linux; the release workflow turns it on) |

Plugins land in `build/plugins/<name>/<Name>_artefacts/Release/`. A folder may build two plugins
(Calcite: `CalciteTap` and `CalciteSwitch`, from one `project()`); `pluginval.sh`, `package.sh` and
`stage.sh` take the folder and handle each plugin it builds. The installers list such a folder as one
entry and install, update and remove its plugins together; it may have one Standalone at most.

```sh
xvfb-run -a tools/pluginval.sh cerulean build   # pluginval at strictness 10
tools/package.sh cerulean                       # release tarball in dist/, with install.sh
```

The installers come from `.github/workflows/release.yml` on a `release-<version>` tag. Locally,
on the matching system:

```sh
for p in cerulean mulberry umber halite calcite; do tools/stage.sh $p build stage; done
tools/installer.sh linux stage                  # dist/MyzelAudio-<version>-linux-x86_64.run
installer/linux/test.sh dist/MyzelAudio-*.run stage
```

Each plugin's README has its own test and tool commands.

## Releases

Releases are beta until a plugin reaches 1.0 (see the [README](README.md)). The installers, their
plan and the release pipeline: [`installer/PLAN.md`](installer/PLAN.md).

A release, step by step:

1. Bump the `project()` version of every plugin that changed (patch for fixes that keep sessions
   sounding the same, minor for new features, major when an older session may not; minor at most
   while `0.x`) and `installer/VERSION` (the largest bump among them).
2. Add the version's section to each changed plugin's `docs/RELEASE_NOTES.md` and to the root
   [`CHANGELOG.md`](CHANGELOG.md), with what an older session will do differently. The release
   draft quotes the `CHANGELOG.md` section; the workflow fails without one.
3. Regenerate each plugin's `docs/screenshots/` (the header shows the version).
4. Merge `dev` into `main` and push; run `release.yml` by hand on `main` as a dry run.
5. Tag `release-<version>` on `main` and push the tag; read the draft release, then publish it.

The brand images (the
README's banner and GitHub's social preview): [`docs/brand/`](docs/brand/README.md).

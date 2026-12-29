# Developing Myzel Audio

How the repository is laid out, how to build and test the plugins, and how the installers are
made. For what the plugins are and how to install them, see the [README](README.md).

## Repository layout

```
CMakeLists.txt      builds every plugin; dependencies (CPM) and shared compile settings live here
plugins/<name>/     one directory per plugin: source, tests, tools, docs, presets
common/             code shared by every plugin: UI kit, two-view editor, presets, DSP blocks (see common/DESIGN.md)
installer/          the per-system installers: plan, plugin list, Linux/Windows/macOS sources (see installer/PLAN.md)
tools/              pluginval.sh, package.sh, stage.sh and installer.sh (installers), ui_diff.py (pixel comparison of UI snapshots), check_test_names.py (ASCII test names, run by ctest), release.py (prepare, check, ship and publish a release; re-render the committed screenshots; release_test.py, run by ctest, tests its manual links, list of changes and watch over the run, changed_plugins.sh and auval.sh), changed_plugins.sh (the plugins a push to dev builds in CI), auval.sh (auval on the built AUs, macOS), backup_local_docs.sh (commits the docs .gitignore keeps local to a separate repository), site.sh (website), brand.sh (docs/brand images), demos/ (the website's audio demos), lv2host/ (the host of the LV2 bypass and lifecycle tests)
site/               the website (GitHub Pages, .github/workflows/pages.yml); preview: tools/site.sh build-site
cmake/              CPM, myzel_add_plugin() (MyzelPlugin.cmake), the tests' and tools' prebuilt JUCE (MyzelJuce.cmake) and patches/ (fixes applied to JUCE)
```

## Building

Linux packages (Ubuntu/Debian names):

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
    libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev \
    libxinerama-dev libxrandr-dev libxrender-dev
```

The UI self-tests also press real keys where `libxtst6` is installed, and skip that check without it.

JUCE, the CLAP extensions, melatonin_blur, chowdsp_wdf and Catch2 are fetched by CPM. JUCE gets the
patches in [`cmake/patches/`](cmake/patches) (each named in the root `CMakeLists.txt` with its reason);
CPM keys the patched copy by the patch's path, so a changed patch takes a new file name. The patches
keep JUCE's CRLF line endings (`.gitattributes`). When the JUCE copy changes (a patch or a version),
an existing build dir needs `rm -rf <build>/_deps/juce-build/tools <build>/vst3_helpers` and a
reconfigure: those sub-builds keep the old source path in their caches.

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
| `MYZEL_CCACHE` | ON | Compile through ccache when it is installed (Ninja and Makefile generators) |
| `MYZEL_COPY_PLUGINS` | OFF | Install into `~/.vst3`, `~/.lv2` and `~/.clap` after each build |
| `MYZEL_BUILD_DEMOS` | OFF | The website's audio demo renderers ([`tools/demos`](tools/demos/README.md)) |
| `MYZEL_STATIC_RUNTIME` | OFF | Link libstdc++ and libgcc statically, symbols hidden (Linux; the release workflow turns it on) |
| `MYZEL_MANUAL_REF` | `dev` | Branch or tag the plugins' manual links open on GitHub; the release workflow sets `release-<suite>` (`common/DESIGN.md`, *Manual*) |
| `MYZEL_LOG_TRACK_INFO` | OFF | Diagnostic build: Cerulean and Mulberry log what a CLAP host reports about the track to `~/myzel-track-info.log` ([Surveying a host](docs/research/return-track-detection.md#surveying-a-host)); never for a release |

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
for p in cerulean mulberry umber halite calcite galena basalt viridian agate spinel; do tools/stage.sh $p build stage; done
tools/installer.sh linux stage                  # dist/MyzelAudio-<version>-linux-x86_64.run
installer/linux/test.sh dist/MyzelAudio-*.run stage
```

Each plugin's README has its own test and tool commands.

## Releases

Releases are beta until a plugin reaches 1.0 (see the [README](README.md)). `tools/release.py`
bumps the versions, adds the notes' and [`CHANGELOG.md`](CHANGELOG.md)'s sections and re-renders the
screenshots (`prepare`), checks that everything agrees (`check`), pushes `dev` to `main`, tags
`release-<version>` and follows the run to its draft (`ship`), and publishes it (`publish`). The
screenshots go through oxipng 10.2.1 (`cargo install oxipng --locked --version 10.2.1`), and each
plugin's `docs/screenshots/` keeps only what the docs and the website show. Every step,
and what a plugin's first release adds (website, README, issue forms, social preview):
[`docs/RELEASING.md`](docs/RELEASING.md).

The brand images (the
README's banner and GitHub's social preview): [`docs/brand/`](docs/brand/README.md).

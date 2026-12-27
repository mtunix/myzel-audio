# Releasing

How a Myzel Audio release is made. One release ships every plugin in `installer/plugins.tsv` in one
installer per OS; its version is `installer/VERSION`, each plugin keeps its own. What the pipeline
builds and checks: `.github/workflows/release.yml`, its comments.

`tools/release.py` does the mechanical part:

```sh
tools/release.py prepare --bump halite=patch   # versions, notes' sections, Status lines, issue forms, screenshots
tools/release.py check                         # everything agrees; release.yml runs it first
tools/release.py ship                          # push dev to main, tag, follow the run, show the draft
tools/release.py publish                       # publish the draft
```

Agents: prepare, write and check on `dev`, then stop and report. `ship` pushes and tags, `publish`
publishes: run them only when the user says so in those words ("push", "release", "publish"), and pass
`--yes` only then. Commit only when asked.

## 1. Prepare

```sh
tools/release.py prepare
```

It lists every plugin with the commits since the last `release-*` tag that touch what it ships: the
plugin minus its docs, tests and tools, but with its `docs/MANUAL.md` and `src/ui/ManualMap.tsv`, which every
build embeds for the help card (`docs/MANUALS.md`), the shared code it links (`common/ui/workbench` for the
workbench plugins, the rest of `common/ui`, `common/dsp`, `common/manual` and `common/plugin` for all, `common/standalone`
for those with one), and for every plugin the shared CMake files (the root `CMakeLists.txt`, `cmake/`,
`common/CMakeLists.txt`): a compiler flag or a JUCE patch changes every binary. Then it stops and asks for a decision on each changed plugin, given as
`--bump <id>=patch|minor|major|none`:

- **patch** for fixes that keep sessions sounding the same (a redrawn icon is a patch), **minor** for
  new features, **major** when an older session may not come back the same; minor at most while `0.x`
  (the tool turns major into minor).
- **none** when the commits change nothing a user hears or sees (a refactor that renders and sounds the
  same, a CMake change that only adds a plugin or touches the tests); the plugin keeps its version and the
  changelog says it is unchanged. The installers call an installed copy of the same version up to date, so a
  fix that must reach users needs a bump.
- A plugin new in `installer/plugins.tsv` ships at the version its folder has (usually 0.1.0).

`installer/VERSION` becomes the largest bump among them, a new plugin counting as minor (`--suite` to
choose another). With the decisions, `prepare` writes:

- each plugin's `project(… VERSION …)`, `installer/VERSION`;
- a `## <version>` section at the top of each changed plugin's `docs/RELEASE_NOTES.md`, and a
  `## <suite>` section in `CHANGELOG.md` (its first line: every plugin with its version; release.yml
  quotes the section in the draft), with the commit subjects under `TODO(release)` markers;
- the intro's release-note link for a new plugin, the plugins' README *Status* version lines, the
  issue forms' placeholders;
- the changed plugins' screenshots, re-rendered (`<Name>UiSnapshot`, `--build build-dev`) and
  recompressed with oxipng, only the files already committed (*The screenshots* below); the social preview when it shows one of them (`tools/brand.sh`, needs
  google-chrome); the website preview in `build-site/`.

Run it again at any time: it adds nothing twice. `--no-render` skips the images; without it, `prepare`
stops before writing anything when oxipng is missing.

### The screenshots

`plugins/<id>/docs/screenshots/` keeps only the screenshots a doc (README, manual, `src/ui/DESIGN.md`),
the website (`tools/site.sh`) or the social preview shows: each one is committed again whenever the UI
changes visibly, so the snapshot tools' full scene sets stay in a scratch folder. `check` fails on a
committed screenshot nothing shows, and on a doc showing one that is not committed.

A fresh render goes through oxipng (`-o 2 --strip safe`) before it is compared with the committed file,
so an unchanged screenshot stays byte for byte the same. The version matters, since another may write
other bytes: `tools/release.py` names it (10.2.1, `cargo install oxipng --locked --version 10.2.1`) and
warns when the installed one differs.

`tools/release.py screenshots <id> …` re-renders a plugin's committed screenshots outside a release
(released or not), as `prepare` does. To show another scene: reference it, copy its render in from a
scratch run, then run `tools/release.py screenshots <id>` so it goes through oxipng too. Never render
straight into `docs/screenshots/`.

## 2. Write

Replace every `TODO(release)` (`check` fails while one is left):

- Each changed plugin's notes: what a user notices, and what an older session or preset will do
  differently (automation lanes, shifted choice values, a changed default); "Presets and sessions load
  as before" when that is true.
- `CHANGELOG.md`: one bullet per plugin, short, then what a session from the last release does
  differently, plugin by plugin, or that it loads as saved.
- Look at the re-rendered screenshots (the header shows the new version) and the social preview.

## 3. A plugin released for the first time

`check` names every list it is missing from; what each place wants:

| Where | What |
|---|---|
| `installer/plugins.tsv` | its line: `id`, name, blurb (the installers and the draft release read it); this makes it released |
| `CHANGELOG.md` | a *new* bullet in the section (`prepare` adds the intro link) |
| `README.md` (root) | *The plugins*: a bullet with its manual; out of *In development*; the banner's alt text; any "every plugin has …" sentence it breaks (Calcite has no presets, no Standalone) |
| `site/index.html` | its lane's roster entry tagged `Available` and linked to `#<id>`; a card in the showcase (screenshot, two sentences, a light/dark switch for workbench plugins, the manual link; `class="small"` on a small window's screenshot); the download fine print if its formats differ |
| `tools/site.sh` | the screenshots the card uses (`plugin shot name`), committed as in *1. Prepare*, *The screenshots*; a 2× render reads best |
| `site/audio/demos.json` | a listening demo, where one makes sense (`tools/demos/README.md`); a utility like Calcite has none |
| `.github/ISSUE_TEMPLATE/bug-report.yml`, `feature-request.yml` | its name in the *Plugin* dropdown |
| `docs/brand/social-preview.html` | its screenshot and its kind in the text, then `tools/brand.sh social-preview` |
| `DEVELOPMENT.md` | the local installer loop (`for p in …; do tools/stage.sh …`) |

`MYZEL_ALL_PLUGINS` (root `CMakeLists.txt`) and the CI matrix (`.github/workflows/ci.yml`) list every
plugin already, released or not.

## 4. Verify

- `tools/release.py check` with no errors (one is a committed screenshot nothing shows; another, a control
  whose manual link in its `src/ui/ManualMap.tsv` names an anchor or a table row its manual lacks:
  [`docs/MANUALS.md`](MANUALS.md), checked for every plugin with a manual, released or not). Its warnings: a plugin changed without a bump, a bumped
  plugin whose screenshots were not re-rendered.
- The full gate (root `CLAUDE.md`, *Verify what you changed*): `cmake --build build-dev` and
  `ctest --test-dir build-dev -j 6`.
- pluginval on each changed plugin, with a scratch `HOME` so installed copies in `~/.lv2` do not shadow
  the build: `HOME=<scratch> xvfb-run -a tools/pluginval.sh <id> build-dev`.
- The website: open `build-site/index.html` at desktop and phone width.
- Optional, on Linux: the local installer and its tests (`DEVELOPMENT.md`, *Building*).

Then commit on `dev`, when asked: `Prepare the <suite> release`, body a label list
(`Versions, CHANGELOG and release notes, screenshots, website`).

## 5. Ship (on the user's word)

```sh
tools/release.py ship
```

On `dev` with every tracked change committed, it runs `check`, fetches, makes sure `main` has nothing
`dev` lacks (else: merge `origin/main` into `dev` first), shows its plan and asks; then it pushes `dev`
and `dev` to `main`, tags `release-<suite>` (annotated, "Myzel Audio <suite>") and pushes the tag. The
tag's run (about 40 minutes) builds, tests and attests the installers and puts them, with
`SHA256SUMS`, in a **draft** release whose text quotes the changelog. `ship` follows it, re-runs jobs
GitHub never gave a runner (macOS capacity: cancelled or failed with no step run, up to three times),
then prints the draft. Pushing `main` also deploys the website (`pages.yml`).

The tag's run builds with `MYZEL_MANUAL_REF=release-<suite>`, so each plugin's *Full manual* link opens
the manual at that tag; every other build links the `dev` branch (`common/DESIGN.md`, *Manual*).

No dry run by default: the tag's run publishes nothing, and a re-run replaces its own draft. When it
fails, fix on `dev`, commit, and `tools/release.py ship --retag` deletes the draft and the tag and tags
again. `--dry-run` runs `release.yml` on `main` without a tag (1 to 2 hours), for when the installers or
the build changed a lot and you want to see them pass first; `ship` says when installer or build files
changed since the last release. `gh workflow run release.yml --ref dev` does the same and leaves `main` alone.

## 6. Publish (on the user's word)

Read the draft `ship` printed: the plugin list with versions, the changelog section, the files.

Agate's factory library is no part of CI. When Agate is new or its library changed, build the pack
(`plugins/agate/tools/content/README.md`) and attach it to the draft, since its notes and manual say it is there; the
draft's `SHA256SUMS` does not cover it. `ship --retag` deletes the draft and the pack with it: attach it again.

```sh
gh release upload release-<version> "<cache>/out/Agate Factory.agatepack"
```

Then

```sh
tools/release.py publish
```

or publish it on GitHub. The website's download line reads the version from the latest release by
itself. A published release is never touched again: another fix is another version.

## Afterwards

- Upload the social preview if it changed (Settings → General → Social preview; GitHub has no API for
  it). `ship` reminds you.
- Each plugin's `PLAN.md` (local) records the release in its status; issues fixed by the release are
  closed with its version.

#!/usr/bin/env python3
"""Myzel Audio releases(docs/RELEASING.md).

  tools/release.py check      versions, notes and every list of released plugins agree; no TODO(release) left
  tools/release.py prepare    bump, add the notes' sections, update the version lines, re-render the screenshots
      [--bump <id>=patch|minor|major|none …] [--suite X.Y.Z] [--build build-dev] [--no-render]
  tools/release.py screenshots <id> …   re-render the plugins' committed screenshots [--build build-dev]
  tools/release.py ship       push dev to main, tag release-<suite>, follow the run, show the draft
      [--dry-run] [--retag] [--yes]
  tools/release.py publish    publish the draft [--yes]

Standard library only; git, gh, cmake, xvfb-run, oxipng and google-chrome where a step needs them.
"""

import argparse
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TODO = "TODO(release)"
VERSION_RE = r"\d+\.\d+\.\d+"
LEVELS = ["patch", "minor", "major"]
# Fresh renders go through oxipng before they are compared with the committed ones; another version may write
# other bytes, which would make every screenshot count as changed.
OXIPNG_VERSION = "10.2.1"
OXIPNG_ARGS = ["-q", "-o", "2", "--strip", "safe"]

# Files whose change can break the installers: worth a dry run before tagging.
INSTALLER_PATHS = ["installer", "tools/stage.sh", "tools/installer.sh", ".github/workflows/release.yml",
                   "cmake", "CMakeLists.txt"]


def run(args, check=True, capture=True, quiet=False):
    if not quiet and not capture:
        print("$ " + " ".join(args), flush=True)
    result = subprocess.run(args, cwd=ROOT, text=True, capture_output=capture)
    if check and result.returncode != 0:
        sys.exit(f"failed: {' '.join(args)}\n{(result.stderr or '').strip()}")
    return (result.stdout or "").strip() if capture else ""


def git(*args, check=True):
    return run(["git", *args], check=check)


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def write(path, text):
    (ROOT / path).write_text(text, encoding="utf-8")


def vtuple(v):
    return tuple(int(x) for x in v.split("."))


def bumped(version, level):
    major, minor, patch = vtuple(version)
    if level == "major" and major == 0:
        level = "minor"   # minor at most while 0.x
    if level == "major":
        return f"{major + 1}.0.0"
    if level == "minor":
        return f"{major}.{minor + 1}.0"
    return f"{major}.{minor}.{patch + 1}"


def level_between(old, new):
    a, b = vtuple(old), vtuple(new)
    return "major" if b[0] != a[0] else "minor" if b[1] != a[1] else "patch" if b != a else None


class Plugin:
    def __init__(self, pid, name, blurb):
        self.id, self.name, self.blurb = pid, name, blurb
        self.cmake = f"plugins/{pid}/CMakeLists.txt"

    def project_line(self, text=None):
        text = read(self.cmake) if text is None else text
        m = re.search(rf"^project\((\w+) VERSION ({VERSION_RE})", text, re.M)
        if m is None:
            sys.exit(f"{self.cmake}: no project(<Name> VERSION X.Y.Z) line")
        return m

    @property
    def version(self):
        return self.project_line().group(2)

    @property
    def project(self):
        return self.project_line().group(1)

    def version_at(self, tag):
        text = show(tag, self.cmake)
        return None if text is None else self.project_line(text).group(2)

    @property
    def workbench(self):
        return "MyzelWorkbench" in read(self.cmake)

    @property
    def standalone(self):
        return "NO_STANDALONE" not in read(self.cmake)

    def source_paths(self):
        """What a user can hear or see: the plugin minus docs, tests and tools, and the shared code it links."""
        paths = [f"plugins/{self.id}", f":(exclude)plugins/{self.id}/docs", f":(exclude)plugins/{self.id}/tests",
                 f":(exclude)plugins/{self.id}/tools", "common/dsp", "common/plugin", "common/ui",
                 ":(exclude,glob)**/*.md"]
        if not self.workbench:
            paths.append(":(exclude)common/ui/workbench")
        if self.standalone:
            paths.append("common/standalone")
        return paths


def parse_plugins(text):
    out = []
    for line in text.splitlines():
        if line.strip() and not line.startswith("#"):
            pid, name, blurb = (line.split("\t") + ["", ""])[:3]
            out.append(Plugin(pid, name, blurb))
    return out


def plugins():
    return parse_plugins(read("installer/plugins.tsv"))


def suite_version():
    return read("installer/VERSION").strip()


def show(tag, path):
    result = subprocess.run(["git", "show", f"{tag}:{path}"], cwd=ROOT, text=True, capture_output=True)
    return result.stdout if result.returncode == 0 else None


def last_tag():
    """The newest release tag in HEAD's history; a tag on HEAD itself is the release being made, not the last."""
    head = git("rev-parse", "HEAD")
    tags = [t for t in git("tag", "--merged", "HEAD", "--list", "release-*").split()
            if git("rev-list", "-n", "1", t) != head]
    tags = [t for t in tags if re.fullmatch(rf"release-{VERSION_RE}", t)]
    return max(tags, key=lambda t: vtuple(t[len("release-"):]), default=None)


def changes(tag, plugin):
    """Commit subjects since the tag that touch what the plugin ships."""
    log = git("log", "--format=%s", f"{tag}..HEAD", "--", *plugin.source_paths())
    return [s for s in log.splitlines() if s]


def section(text, heading):
    """The body under an exact heading line, up to the next heading of the same level."""
    lines = text.splitlines()
    if heading not in lines:
        return None
    level = heading.split(" ")[0] + " "
    body = []
    for line in lines[lines.index(heading) + 1:]:
        if line.startswith(level):
            break
        body.append(line)
    return "\n".join(body)


def first_heading(text, level="## "):
    return next((l for l in text.splitlines() if l.startswith(level)), None)


def names_list(names):
    return names[0] if len(names) == 1 else ", ".join(names[:-1]) + " and " + names[-1]



class Report:
    def __init__(self):
        self.errors, self.warnings = [], []

    def error(self, text):
        self.errors.append(text)

    def warn(self, text):
        self.warnings.append(text)

    def print(self):
        for w in self.warnings:
            print(f"warning: {w}")
        for e in self.errors:
            print(f"error: {e}")
        print(f"{len(self.errors)} errors, {len(self.warnings)} warnings")


def check_versions(r, ps, suite):
    changelog = read("CHANGELOG.md")
    intro = changelog.split("\n## ")[0]
    body = section(changelog, f"## {suite}")
    if body is None:
        r.error(f"CHANGELOG.md has no '## {suite}' section (installer/VERSION); release.yml quotes it")
    else:
        line = next((l for l in body.splitlines() if l.strip()), "")
        for p in ps:
            m = re.search(rf"(?<![\w-]){re.escape(p.name)} ({VERSION_RE})", line)
            if m is None:
                r.error(f"CHANGELOG.md '## {suite}': its first line does not name {p.name} with its version")
            elif m.group(1) != p.version:
                r.error(f"CHANGELOG.md '## {suite}' says {p.name} {m.group(1)}, {p.cmake} says {p.version}")
    for p in ps:
        if f"plugins/{p.id}/docs/RELEASE_NOTES.md" not in intro:
            r.error(f"CHANGELOG.md: the intro does not link {p.name}'s release notes")
        notes = f"plugins/{p.id}/docs/RELEASE_NOTES.md"
        if not (ROOT / notes).exists():
            r.error(f"{notes} is missing")
            continue
        heading = first_heading(read(notes))
        if heading is None or not re.match(rf"## {re.escape(p.version)}(?![\d.])", heading):
            r.error(f"{notes}: the first section is '{heading}', not {p.version} ({p.cmake})")
        readme = f"plugins/{p.id}/README.md"
        m = re.search(rf"^Version ({VERSION_RE})", read(readme), re.M) if (ROOT / readme).exists() else None
        if m and m.group(1) != p.version:
            r.error(f"{readme}: Status says Version {m.group(1)}, {p.cmake} says {p.version}")


def check_todo(r, ps):
    files = ["CHANGELOG.md", "README.md"] + [f"plugins/{p.id}/{f}" for p in ps
                                            for f in ("README.md", "docs/RELEASE_NOTES.md", "docs/MANUAL.md")]
    for f in files:
        if (ROOT / f).exists() and TODO in read(f):
            r.error(f"{f} still has {TODO}: write it")


def check_lists(r, ps):
    released = {p.id for p in ps}
    others = sorted(d.name for d in (ROOT / "plugins").iterdir() if d.is_dir() and d.name not in released)

    readme = read("README.md")
    listed = section(readme, "## The plugins") or ""
    in_dev = section(readme, "## In development") or ""
    for p in ps:
        if f"](plugins/{p.id})" not in listed:
            r.error(f"README.md: '## The plugins' does not list {p.name} (plugins/{p.id})")
        if f"](plugins/{p.id})" in in_dev:
            r.error(f"README.md: {p.name} is still under '## In development'")
    for pid in others:
        if re.search(rf"^- \*\*\[[^]]*\]\(plugins/{pid}\)", listed, re.M):
            r.error(f"README.md: '## The plugins' lists {pid}, which installer/plugins.tsv does not ship")

    site = read("site/index.html")
    available = '<span class="tag on">Available</span>'
    for p in ps:
        if not re.search(rf'<li><a href="#{p.id}">[^\n]*{re.escape(available)}', site):
            r.error(f"site/index.html: no roster entry for {p.name} linked to #{p.id} and tagged Available")
        if f'<article id="{p.id}"' not in site:
            r.error(f"site/index.html: no showcase card <article id=\"{p.id}\">")
    for pid in others:
        if re.search(rf'<li><a href="[^"]*(#|plugins/){pid}"[^\n]*{re.escape(available)}', site):
            r.error(f"site/index.html: {pid} is tagged Available, but installer/plugins.tsv does not ship it")

    shots = {}
    for line in read("tools/site.sh").splitlines():
        parts = line.split()
        if len(parts) == 3 and (ROOT / "plugins" / parts[0]).is_dir():
            shots[parts[2]] = parts[0]
            if not (ROOT / "plugins" / parts[0] / "docs/screenshots" / parts[1]).exists():
                r.error(f"tools/site.sh: plugins/{parts[0]}/docs/screenshots/{parts[1]} does not exist")
    for name in sorted(set(re.findall(r'shots/([\w.@-]+\.png)', site))):
        if name not in shots:
            r.error(f"site/index.html shows shots/{name}, which tools/site.sh does not copy")
    for p in ps:
        if p.id not in shots.values():
            r.error(f"tools/site.sh copies no screenshot of {p.name}")

    for form in ("bug-report", "feature-request"):
        text = read(f".github/ISSUE_TEMPLATE/{form}.yml")
        for p in ps:
            if not re.search(rf"^\s+- {re.escape(p.name)}\b", text, re.M):
                r.error(f".github/ISSUE_TEMPLATE/{form}.yml: {p.name} is not in the Plugin dropdown")


def screenshot_references():
    """The screenshots the docs, the social preview and the website show: repo path -> the first file showing it."""
    refs = {}
    for f in git("ls-files", "*.md", "*.html").splitlines():
        for m in re.finditer(r'\]\(<?([^)\s>]+\.png)>?(?:\s+"[^"]*")?\)|src="([^"]+\.png)"', read(f)):
            target = m.group(1) or m.group(2)
            if "://" in target:
                continue
            path = Path(os.path.normpath(Path(f).parent / target)).as_posix()
            if re.fullmatch(r"plugins/[^/]+/docs/screenshots/[^/]+", path):
                refs.setdefault(path, f)
    for line in read("tools/site.sh").splitlines():
        parts = line.split()
        if len(parts) == 3 and (ROOT / "plugins" / parts[0]).is_dir():
            refs.setdefault(f"plugins/{parts[0]}/docs/screenshots/{parts[1]}", "tools/site.sh")
    return refs


def check_screenshots(r):
    """docs/screenshots keeps only what something shows: every render committed there is committed again on change."""
    committed = set(git("ls-files", "plugins/*/docs/screenshots/*.png").splitlines())
    refs = screenshot_references()
    for path, where in sorted(refs.items()):
        if path not in committed and where != "tools/site.sh":   # check_lists reports site.sh's
            r.error(f"{where} shows {path}, which is not committed")
    for path in sorted(committed - refs.keys()):
        r.error(f"{path}: no doc, website or tool shows it: delete it")


def check_placeholders(r, ps, suite):
    mac = read(".github/ISSUE_TEMPLATE/macos-install-report.yml")
    if f"MyzelAudio-{suite}-macos-universal.pkg" not in mac:
        r.error(f".github/ISSUE_TEMPLATE/macos-install-report.yml: the placeholder is not MyzelAudio-{suite}-macos-universal.pkg")
    m = re.search(r"placeholder: (\S+)", read(".github/ISSUE_TEMPLATE/bug-report.yml").split("id: version")[-1])
    if m and m.group(1) not in {p.version for p in ps} | {suite}:
        r.error(f".github/ISSUE_TEMPLATE/bug-report.yml: the Version placeholder {m.group(1)} is no plugin's version")


def check_installers_name_no_plugin(r, ps):
    """The installers take every plugin from installer/plugins.tsv; a name in their scripts is a bug."""
    files = []
    for path in ("installer", "tools/installer.sh", "tools/stage.sh", ".github/workflows/release.yml"):
        p = ROOT / path
        files += [f for f in (p.rglob("*") if p.is_dir() else [p]) if f.is_file()]
    for f in files:
        rel = f.relative_to(ROOT)
        if f.name in ("plugins.tsv", "PLAN.md"):
            continue
        data = f.read_bytes()
        if b"\0" in data:
            continue
        text = data.decode("utf-8", "replace")
        for p in ps:
            if re.search(rf"(^|[^A-Za-z]){re.escape(p.name)}", text, re.M) or \
               re.search(rf"(^|[^A-Za-z]){re.escape(p.id)}([^A-Za-z]|$)", text, re.M | re.I):
                r.error(f"{rel} names {p.name}: derive it from installer/plugins.tsv instead")
    for f in (ROOT / "installer").rglob("*"):
        for p in ps:
            if p.id in f.name.lower():
                r.error(f"{f.relative_to(ROOT)} is named after {p.name}")


def check_history(r, ps, suite):
    tag = last_tag()
    if tag is None:
        r.warn("no earlier release tag in this history (a shallow checkout?): skipped the checks against it")
        return
    old_suite = (show(tag, "installer/VERSION") or "").strip()
    before = {p.id for p in parse_plugins(show(tag, "installer/plugins.tsv") or "")}
    moved = False
    for p in ps:
        if p.id not in before:
            moved = True
            continue
        old = p.version_at(tag)
        subjects = changes(tag, p)
        if old != p.version:
            moved = True
            if not git("diff", "--name-only", f"{tag}..HEAD", "--", f"plugins/{p.id}/docs/screenshots"):
                r.warn(f"{p.name} is {p.version} now, but its screenshots are as at {tag}: their header shows the version")
        elif subjects:
            r.warn(f"{p.name}: {len(subjects)} commits since {tag} touch what it ships, still {p.version}: bump it,"
                    f" unless they change nothing a user hears or sees ({'; '.join(subjects[:3])}"
                    f"{'; …' if len(subjects) > 3 else ''})")
    if moved and suite == old_suite:
        r.error(f"installer/VERSION is still {suite} ({tag}), but plugins changed version or joined")


def check(args=None, quiet=False):
    r = Report()
    ps, suite = plugins(), suite_version()
    for p in ps:
        if not (ROOT / p.cmake).exists():
            r.error(f"installer/plugins.tsv lists {p.id}, but {p.cmake} does not exist")
            r.print()
            return r
    check_versions(r, ps, suite)
    check_todo(r, ps)
    check_lists(r, ps)
    check_screenshots(r)
    check_placeholders(r, ps, suite)
    check_installers_name_no_plugin(r, ps)
    check_history(r, ps, suite)
    if not quiet:
        r.print()
    return r



def insert_after_title(text, block):
    lines = text.split("\n")
    i = next(i for i, l in enumerate(lines) if l.startswith("# "))
    while i + 1 < len(lines) and lines[i + 1].strip() == "":
        i += 1
    return "\n".join(lines[:i + 1] + block.rstrip("\n").split("\n") + [""] + lines[i + 1:])


def oxipng():
    exe = shutil.which("oxipng")
    if exe is None and (Path.home() / ".cargo/bin/oxipng").exists():
        exe = str(Path.home() / ".cargo/bin/oxipng")
    if exe is None:
        sys.exit(f"no oxipng, which the screenshots go through: cargo install oxipng --locked --version {OXIPNG_VERSION}")
    version = run([exe, "--version"]).split()[-1]
    if version != OXIPNG_VERSION:
        print(f"warning: oxipng {version}, not {OXIPNG_VERSION}: unchanged screenshots may come out as changed")
    return exe


def render(ps, build):
    """Re-renders each plugin's committed screenshots through oxipng and copies the changed ones over; returns them."""
    tools = [p for p in ps if (ROOT / f"plugins/{p.id}/tools/ui_snapshot").is_dir()]
    if not tools:
        return []
    if shutil.which("xvfb-run") is None:
        print("warning: no xvfb-run: screenshots not rendered")
        return []
    exe = oxipng()
    run(["cmake", "--build", build, "-j", "8", "--target", *[f"{p.project}UiSnapshot" for p in tools]],
         capture=False)
    changed = []
    scratch = Path(tempfile.mkdtemp(prefix="myzel-release-"))
    for p in tools:
        out = scratch / p.id
        out.mkdir()
        tool = ROOT / build / f"plugins/{p.id}/tools/{p.project}UiSnapshot_artefacts/Release/{p.project}UiSnapshot"
        print(f"rendering {p.project}'s screenshots", flush=True)
        run(["xvfb-run", "-a", "-s", "-screen 0 3000x2000x24", str(tool), str(out)])
        shots = sorted((ROOT / f"plugins/{p.id}/docs/screenshots").glob("*.png"))
        renders = [str(out / s.name) for s in shots if (out / s.name).exists()]
        if renders:
            run([exe, *OXIPNG_ARGS, *renders])
        for shot in shots:
            fresh = out / shot.name
            if not fresh.exists():
                print(f"warning: {p.project}UiSnapshot rendered no {shot.name}; left as it was")
            elif fresh.read_bytes() != shot.read_bytes():
                shutil.copyfile(fresh, shot)
                changed.append(shot.relative_to(ROOT).as_posix())
    shutil.rmtree(scratch)
    print(f"screenshots re-rendered: {len(changed)} changed")
    return changed


def prepare(args):
    tag = last_tag()
    if tag is None:
        sys.exit("no earlier release tag in this history")
    ps = plugins()
    old_suite = (show(tag, "installer/VERSION") or "").strip()
    before = {p.id for p in parse_plugins(show(tag, "installer/plugins.tsv") or "")}
    bumps = {}
    for b in args.bump:
        pid, _, level = b.partition("=")
        if pid not in {p.id for p in ps} or level not in LEVELS + ["none"]:
            sys.exit(f"--bump {b}: expected <id>=patch|minor|major|none with an id from installer/plugins.tsv")
        bumps[pid] = level
    if not args.no_render:
        oxipng()   # before anything is written

    plan, undecided = [], []
    for p in ps:
        subjects = changes(tag, p)
        old = p.version_at(tag) if p.id in before else None
        if old is None:
            plan.append((p, "new", p.version, subjects))
        elif p.version != old:
            plan.append((p, level_between(old, p.version), p.version, subjects))   # bumped by hand already
        elif bumps.get(p.id) == "none":
            plan.append((p, None, p.version, []))
        elif p.id in bumps:
            plan.append((p, bumps[p.id], bumped(p.version, bumps[p.id]), subjects))
        elif subjects:
            undecided.append((p, subjects))
            plan.append((p, None, p.version, subjects))
        else:
            plan.append((p, None, p.version, []))

    print(f"Since {tag} (Myzel Audio {old_suite}):")
    for p, level, version, subjects in plan:
        waiting = any(p is q for q, _ in undecided)
        what = {"new": f"first release at {version}",
                None: f"changed, still {version}: decide" if waiting else f"unchanged, {version}"}.get(level, f"{level} → {version}")
        print(f"  {p.name}: {what}")
        for s in subjects:
            print(f"      {s}")
    if undecided:
        print("\nDecide each changed plugin's bump (docs/RELEASING.md, 2. Versions): patch for fixes that keep"
               " sessions the same, minor for features, major when an older session may not come back the same.")
        print("  tools/release.py prepare " + " ".join(f"--bump {p.id}=<level>" for p, _ in undecided)
               + "\n  (none: the commits change nothing a user hears or sees; it stays as it is)")
        sys.exit(2)

    levels = ["minor" if level == "new" else level for _, level, _, _ in plan if level]
    if not levels:
        sys.exit("nothing to release: no plugin changed version or joined")
    suite = args.suite or (suite_version() if suite_version() != old_suite
                           else bumped(old_suite, max(levels, key=LEVELS.index)))

    for p, level, version, _ in plan:
        if level and level != "new" and version != p.version:
            m = p.project_line()
            text = read(p.cmake)
            write(p.cmake, text[:m.start(2)] + version + text[m.end(2):])
    write("installer/VERSION", suite + "\n")

    for p, level, version, subjects in plan:
        notes = f"plugins/{p.id}/docs/RELEASE_NOTES.md"
        if level and not re.search(rf"^## {re.escape(version)}(?![\d.])", read(notes), re.M):
            items = "".join(f"- {TODO}: {s}\n" for s in subjects) or f"- {TODO}: what changed\n"
            write(notes, insert_after_title(read(notes), f"## {version}\n\n{items}"))
        readme = f"plugins/{p.id}/README.md"
        if level and (ROOT / readme).exists():
            write(readme, re.sub(rf"^Version {VERSION_RE}", f"Version {version}", read(readme), count=1, flags=re.M))

    changelog = read("CHANGELOG.md")
    intro, sep, rest = changelog.partition("\n## ")
    for p, level, _, _ in plan:
        link = f"plugins/{p.id}/docs/RELEASE_NOTES.md"
        if link not in intro:
            ends = list(re.finditer(r"RELEASE_NOTES\.md\)\.", intro))
            if ends:
                e = ends[-1]
                intro = intro[:e.start()] + f"RELEASE_NOTES.md), [{p.name}]({link})." + intro[e.end():]
            else:
                intro = intro.rstrip("\n") + f" [{p.name}]({link}).\n"
    if f"\n## {suite}\n" not in "\n" + changelog:
        bullets = []
        for p, level, version, subjects in plan:
            if level == "new":
                bullets.append(f"- **{p.name}, new:** {TODO}: what it is, in a sentence or two. "
                                f"[Manual](plugins/{p.id}/docs/MANUAL.md)")
            elif level:
                bullets.append(f"- **{p.name}:** {TODO}: what a user notices, from: {'; '.join(subjects) or 'its notes'}")
        same = [p.name for p, level, _, _ in plan if not level]
        if same:
            bullets.append(f"- {names_list(same)} {'is' if len(same) == 1 else 'are'} unchanged.")
        new_section = (f"## {suite}\n\n" + ", ".join(f"{p.name} {v}" for p, _, v, _ in plan) + ".\n\n"
                       + "\n".join(bullets) + "\n\n"
                       + f"{TODO}: what a {old_suite} session or preset does differently, plugin by plugin, or:\n"
                       + f"Sessions and presets from {old_suite} load as they were saved.\n\n")
        changelog = intro.rstrip("\n") + "\n\n" + new_section + "## " + rest if sep else intro + "\n" + new_section
    else:
        changelog = intro + sep + rest
    write("CHANGELOG.md", changelog)

    mac = ".github/ISSUE_TEMPLATE/macos-install-report.yml"
    write(mac, re.sub(rf"MyzelAudio-{VERSION_RE}-macos-universal\.pkg", f"MyzelAudio-{suite}-macos-universal.pkg", read(mac)))
    moved = [v for _, level, v, _ in plan if level]
    bug = ".github/ISSUE_TEMPLATE/bug-report.yml"
    head, sep2, tail = read(bug).partition("id: version")
    tail = re.sub(r"placeholder: \S+", f"placeholder: {max(moved, key=vtuple)}", tail, count=1)
    write(bug, head + sep2 + tail)

    print(f"\nMyzel Audio {suite}: versions, notes' sections, Status lines and issue forms written.")
    if not args.no_render:
        changed = render([p for p, level, _, _ in plan if level], args.build)
        brand = read("docs/brand/social-preview.html")
        if any(c.split("/")[-1] in brand and c.split("/")[1] in brand for c in changed):
            if shutil.which("google-chrome") or shutil.which("chromium"):
                run(["tools/brand.sh", "social-preview"], capture=False)
                print("Look at docs/brand/social-preview.png; it is uploaded to GitHub by hand.")
            else:
                print("warning: the social preview shows changed screenshots: re-render it(tools/brand.sh)")
        run(["tools/site.sh", "build-site"], capture=False)
        print("Website preview: build-site/index.html")

    print(f"\nLeft to do (docs/RELEASING.md): write every {TODO}, look at the screenshots, and for a new plugin")
    print("the lists below. Then `tools/release.py check` until it has no errors.\n")
    check()



def screenshots(args):
    released = {p.id: p for p in plugins()}
    ps = []
    for pid in args.ids:
        if not (ROOT / f"plugins/{pid}/tools/ui_snapshot").is_dir():
            sys.exit(f"{pid}: no snapshot tool (plugins/{pid}/tools/ui_snapshot)")
        ps.append(released.get(pid) or Plugin(pid, pid, ""))
    for c in render(ps, args.build):
        print(f"  {c}")


def confirm(args, question):
    if args.yes:
        return
    if not sys.stdin.isatty():
        sys.exit("not a terminal: pass --yes once the user has said to go ahead")
    if input(f"{question} [y/N] ").strip().lower() != "y":
        sys.exit("stopped")


def gh_json(*args):
    return json.loads(run(["gh", *args]))


def remote_tag_exists(tag):
    return bool(git("ls-remote", "--tags", "origin", f"refs/tags/{tag}"))


def release_state(tag):
    """'draft', 'published' or None."""
    result = subprocess.run(["gh", "release", "view", tag, "--json", "isDraft"], cwd=ROOT, text=True,
                             capture_output=True)
    if result.returncode != 0:
        return None
    return "draft" if json.loads(result.stdout)["isDraft"] else "published"


def find_run(event, sha, since):
    for _ in range(30):
        runs = gh_json("run", "list", "--workflow", "release.yml", "--event", event, "--limit", "10",
                        "--json", "databaseId,headSha,createdAt,url")
        for r in runs:
            created = datetime.datetime.fromisoformat(r["createdAt"].replace("Z", "+00:00"))
            if r["headSha"] == sha and created >= since:
                print(f"Run: {r['url']}", flush=True)
                return r["databaseId"]
        time.sleep(10)
    sys.exit("the release run did not appear; see gh run list --workflow release.yml")


def unstarted(job):
    """A job GitHub never gave a runner (macOS capacity): failed or cancelled without a step."""
    return job["conclusion"] in ("failure", "cancelled") and not job.get("steps")


def follow(run_id, reruns=3):
    """Waits for the run; re-runs jobs no runner picked up, up to `reruns` times. True when it passed."""
    last = None
    while True:
        time.sleep(60)
        info = gh_json("run", "view", str(run_id), "--json", "status,conclusion,jobs,attempt,url")
        jobs = info["jobs"]
        done = sum(j["status"] == "completed" for j in jobs)
        line = f"attempt {info['attempt']}: {info['status']}, {done}/{len(jobs)} jobs done"
        if line != last:
            print(line, flush=True)
            last = line
        if info["status"] != "completed":
            continue
        if info["conclusion"] == "success":
            return True
        bad = [j for j in jobs if j["conclusion"] in ("failure", "cancelled", "timed_out")]
        for j in bad:
            print(f"  {j['name']}: {j['conclusion']}{', never started' if unstarted(j) else ''}")
        if bad and all(unstarted(j) for j in bad) and reruns > 0:
            print("Every failed job lacked a runner (GitHub's capacity, not the code): re-running them.", flush=True)
            run(["gh", "run", "rerun", str(run_id), "--failed"])
            reruns -= 1
            last = None
            continue
        print(f"Failed. Logs: gh run view {run_id} --log-failed   ({info['url']})")
        return False


def ship(args):
    suite = suite_version()
    tag = f"release-{suite}"
    if git("rev-parse", "--abbrev-ref", "HEAD") != "dev":
        sys.exit("ship runs on dev")
    if git("status", "--porcelain", "--untracked-files=no"):
        sys.exit("tracked files have uncommitted changes: commit them first")
    if check().errors:
        sys.exit("tools/release.py check has errors")
    git("fetch", "origin", "--tags", "--force")
    if subprocess.run(["git", "merge-base", "--is-ancestor", "origin/main", "HEAD"], cwd=ROOT).returncode != 0:
        sys.exit("origin/main has commits dev lacks: merge origin/main into dev, then ship again")
    sha = git("rev-parse", "HEAD")

    exists = remote_tag_exists(tag)
    state = release_state(tag) if exists else None
    if state == "published":
        sys.exit(f"{tag} is published: bump installer/VERSION(tools/release.py prepare) for another release")
    if exists and not args.dry_run and not args.retag:
        sys.exit(f"{tag} exists on origin({state or 'no release'}): --retag moves it here and deletes its draft")

    prev = last_tag()
    risky = prev and git("diff", "--name-only", f"{prev}..HEAD", "--", *INSTALLER_PATHS)
    if risky and not args.dry_run:
        print(f"Installer or build files changed since {prev}: a fault there shows first in the tag's run, which only"
               " makes a draft; fix it and ship --retag. --dry-run checks it before tagging instead.")

    steps = ["git push origin dev dev:main"]
    if args.dry_run:
        steps.append("gh workflow run release.yml --ref main   (builds and checks, publishes nothing)")
    else:
        if exists:
            steps += [f"delete the {tag} draft and tag on origin"]
        steps += [f"git tag -a {tag} -m 'Myzel Audio {suite}' {sha[:9]}", f"git push origin {tag}   (makes the draft)"]
    print("\n".join(["Ship Myzel Audio " + suite + ":"] + [f"  {s}" for s in steps]))
    confirm(args, "Go ahead?")

    run(["git", "push", "origin", "dev", "dev:main"], capture=False)
    since = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(seconds=30)
    if args.dry_run:
        run(["gh", "workflow", "run", "release.yml", "--ref", "main"], capture=False)
        ok = follow(find_run("workflow_dispatch", sha, since))
        print("Dry run passed. Tag with: tools/release.py ship" if ok else "Dry run failed.")
        sys.exit(0 if ok else 1)

    if exists:
        if state == "draft":
            run(["gh", "release", "delete", tag, "--yes"], capture=False)
        run(["git", "push", "origin", f":refs/tags/{tag}"], capture=False)
    git("tag", "-d", tag, check=False)
    run(["git", "tag", "-a", tag, "-m", f"Myzel Audio {suite}", sha], capture=False)
    run(["git", "push", "origin", tag], capture=False)
    if not follow(find_run("push", sha, since)):
        sys.exit(f"Fix it on dev, commit, then: tools/release.py ship --retag")
    print(run(["gh", "release", "view", tag]))
    if prev and git("diff", "--name-only", f"{prev}..HEAD", "--", "docs/brand/social-preview.png"):
        print("\nThe social preview changed: upload docs/brand/social-preview.png (Settings → General → Social preview).")
    print(f"\nRead the draft above. To publish: tools/release.py publish")


def publish(args):
    tag = f"release-{suite_version()}"
    if release_state(tag) != "draft":
        sys.exit(f"{tag} has no draft release to publish")
    print(run(["gh", "release", "view", tag]))
    confirm(args, f"Publish {tag}?")
    run(["gh", "release", "edit", tag, "--draft=false", "--latest"], capture=False)
    print(gh_json("release", "view", tag, "--json", "url")["url"])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("check")
    p = sub.add_parser("prepare")
    p.add_argument("--bump", action="append", default=[], metavar="ID=LEVEL")
    p.add_argument("--suite", metavar="X.Y.Z", help="the download's version, if not the largest bump's")
    p.add_argument("--build", default="build-dev")
    p.add_argument("--no-render", action="store_true")
    r = sub.add_parser("screenshots")
    r.add_argument("ids", nargs="+", metavar="ID")
    r.add_argument("--build", default="build-dev")
    s = sub.add_parser("ship")
    s.add_argument("--dry-run", action="store_true")
    s.add_argument("--retag", action="store_true")
    s.add_argument("--yes", action="store_true")
    u = sub.add_parser("publish")
    u.add_argument("--yes", action="store_true")
    args = parser.parse_args()
    if args.command == "check":
        sys.exit(1 if check().errors else 0)
    {"prepare": prepare, "screenshots": screenshots, "ship": ship, "publish": publish}[args.command] (args)


if __name__ == "__main__":
    main()

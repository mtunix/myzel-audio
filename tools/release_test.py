#!/usr/bin/env python3
"""Tests of tools/release.py (check's manual links, docs/MANUALS.md, what counts as a change a plugin ships, and ship's
watch over the run)
and of two scripts CI runs, tools/changed_plugins.sh and tools/auval.sh. Run by ctest from the root CMakeLists.txt;
by hand: python3 tools/release_test.py."""

import argparse
import contextlib
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import release  # noqa: E402

MANUAL = """# Fixture manual

## Controls

| Control | Range | Default |
|---|---|---|
| **Threshold** (Voice) | -36 dB | -17 dB |
| **Detect Low**, **High** | 1.5 kHz | 4.5 kHz |

### Mouse and keyboard

| Gesture | Does |
|---|---|
| **Drag** | moves it |

## The ⚙ menu

```
## Not a heading
| **Hidden** | x |
|---|---|
```

## Controls
"""


class ManualLinks(unittest.TestCase):
    def test_the_repository_passes(self):
        r = release.Report()
        release.check_manual_links(r)
        self.assertEqual(r.errors, [])

    def test_anchors_match_the_fixed_github_lists(self):
        # The same lists the plugins' ManualTests.cpp check the C++ anchors against; every manual has one.
        manuals = sorted(release.ROOT.glob("plugins/*/docs/MANUAL.md"))
        self.assertTrue(manuals)
        for manual in manuals:
            plugin = manual.parent.parent
            with self.subTest(plugin=plugin.name):
                test = plugin / "tests/ManualTests.cpp"
                self.assertTrue(test.exists(), f"{test} is missing")
                listed = re.search(r"checkManualAnchors \(\{(.*?)\}\);", test.read_text(encoding="utf-8"), re.S)
                self.assertIsNotNone(listed, f"{test} has no checkManualAnchors list")
                self.assertEqual(release.ManualDoc(manual.read_text(encoding="utf-8")).anchors(),
                                 re.findall(r'"([^"]*)"', listed.group(1)))

    def test_slugs_beyond_ascii(self):
        # The cases common/manual's [manualkit] test checks too.
        cases = {"Tone\u2122": "tone", "\u00bfQu\u00e9?": "qu\u00e9", "dB\u00b2 x": "db-x", "\u00bd step": "-step",
                 "\u2460 One": "-one", "\u2126": "\u03c9", "\u1e9e": "\u00df", "\u0130": "i\u0307",
                 "\u039f\u0394\u039f\u03a3": "\u03bf\u03b4\u03bf\u03c2", "\u03a3": "\u03c3",
                 "Ma\u00aa \u00b5s": "ma\u00aa-\u00b5s", "The \u2699 menu": "the--menu"}
        for heading, anchor in cases.items():
            self.assertEqual(release.md_slug(heading), anchor, heading)

    def test_headings_stay_in_the_checked_set(self):
        manual = "# Caf\u00e9 \u2699\n## Tone\u2122\n## A &amp; B\n## Fire :fire:\n## Glitch: fine\n```\n## \u2122\n```\n"
        errors = release.heading_errors(manual)
        self.assertEqual(len(errors), 3, errors)
        self.assertIn("line 2: the heading 'Tone\u2122' holds \u2122", errors[0])
        self.assertIn("line 3: the heading 'A &amp; B' holds an HTML entity", errors[1])
        self.assertIn("line 4: the heading 'Fire :fire:' holds an emoji shortcode", errors[2])

    def test_an_empty_anchor_links_nothing(self):
        errors = release.manual_link_errors("#\n\n## \u2699\n", "x\t-1\n")
        self.assertEqual(errors, [])
        self.assertIsNone(release.ManualDoc("#\n").section_lines(""))

    def test_fixture_anchors(self):
        self.assertEqual(release.ManualDoc(MANUAL).anchors(),
                         ["fixture-manual", "controls", "mouse-and-keyboard", "the--menu", "controls-1"])

    def test_good_entries_pass(self):
        table = ("# Control ID\tanchor\trow\tsee also\n\n"
                 "threshold\tcontrols\tThreshold\tthe--menu controls-1\n"
                 "voice\tcontrols\tThreshold (Voice)\n"
                 "high\tcontrols\tHigh\n"
                 "drag\tcontrols\tDrag\n"
                 "settings\tthe--menu\n")
        self.assertEqual(release.manual_link_errors(MANUAL, table), [])

    def test_bad_entries_fail_by_name(self):
        table = ("ceiling\tcontrolz\n"
                 "range\tcontrols\tRange\n"
                 "hidden\tthe--menu\tHidden\n"
                 "mode\tcontrols\t\tno-such-section\n"
                 "ceiling\tcontrols\n"
                 "broken\n")
        errors = release.manual_link_errors(MANUAL, table)
        self.assertEqual(len(errors), 6, errors)
        self.assertIn("line 1: ceiling links '#controlz'", errors[0])
        self.assertIn("line 2: range links the row 'Range' under '#controls'", errors[1])
        self.assertIn("line 3: hidden links the row 'Hidden'", errors[2])
        self.assertIn("line 4: mode's See also '#no-such-section'", errors[3])
        self.assertIn("line 5: ceiling is listed twice", errors[4])
        self.assertIn("line 6: 'broken'", errors[5])

    def test_check_names_the_plugin(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "plugins/fixture/docs").mkdir(parents=True)
            (root / "plugins/fixture/src/ui").mkdir(parents=True)
            (root / "plugins/fixture/docs/MANUAL.md").write_text(MANUAL, encoding="utf-8")
            (root / "plugins/fixture/src/ui/ManualMap.tsv").write_text("ceiling\tcontrolz\n", encoding="utf-8")
            (root / "plugins/nomap/docs").mkdir(parents=True)
            (root / "plugins/nomap/docs/MANUAL.md").write_text(MANUAL, encoding="utf-8")
            (root / "plugins/nomanual").mkdir()
            (root / "plugins/badheading/docs").mkdir(parents=True)
            (root / "plugins/badheading/src/ui").mkdir(parents=True)
            (root / "plugins/badheading/docs/MANUAL.md").write_text("# Tone\u2122\n", encoding="utf-8")
            (root / "plugins/badheading/src/ui/ManualMap.tsv").write_text("", encoding="utf-8")
            r = release.Report()
            release.check_manual_links(r, root)
        self.assertEqual(len(r.errors), 3, r.errors)
        self.assertTrue(r.errors[0].startswith("plugins/badheading/docs/MANUAL.md (badheading), line 1: the heading"))
        self.assertTrue(r.errors[1].startswith("plugins/fixture/src/ui/ManualMap.tsv (fixture), line 1: ceiling"))
        self.assertTrue(r.errors[2].startswith("plugins/nomap/src/ui/ManualMap.tsv is missing"))


class Repo:
    """A throwaway git repository to commit fixture files into."""

    def __init__(self, tmp):
        self.root = Path(tmp)
        self.git("init", "-q")
        for key, value in (("user.name", "Fixture"), ("user.email", "fixture@example.invalid"),
                           ("commit.gpgsign", "false")):
            self.git("config", key, value)

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.root, check=True, capture_output=True, text=True).stdout.strip()

    def write(self, path, text):
        f = self.root / path
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(text, encoding="utf-8")

    def commit(self, subject, files=()):
        for path in files:
            self.write(path, subject + "\n")
        self.git("add", "-A")
        self.git("commit", "-q", "-m", subject)
        return self.git("rev-parse", "HEAD")


class Changes(unittest.TestCase):
    def test_the_manual_and_its_map_count_other_docs_do_not(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Repo(tmp)
            repo.commit("Start", ["README.md"])
            repo.git("tag", "release-0.0.1")
            repo.commit("Galena: Manual", ["plugins/galena/docs/MANUAL.md"])
            repo.commit("Galena: Map", ["plugins/galena/src/ui/ManualMap.tsv"])
            repo.commit("Galena: Plan", ["plugins/galena/PLAN.md"])
            repo.commit("Galena: Notes", ["plugins/galena/docs/RELEASE_NOTES.md"])
            repo.commit("Halite: Manual", ["plugins/halite/docs/MANUAL.md"])
            repo.commit("Galena: Clip", ["plugins/galena/src/dsp/Clip.cpp"])
            subjects = release.changes("release-0.0.1", release.Plugin("galena", "Galena", ""), repo.root)
        self.assertEqual(subjects, ["Galena: Clip", "Galena: Map", "Galena: Manual"])

    def test_a_shared_cmake_change_asks_about_every_plugin(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Repo(tmp)
            repo.write("installer/VERSION", "0.0.1\n")
            repo.write("installer/plugins.tsv", "one\tOne\tFirst\ntwo\tTwo\tSecond\n")
            for pid, name in (("one", "One"), ("two", "Two")):
                repo.write(f"plugins/{pid}/CMakeLists.txt", f"project({name} VERSION 0.1.0)\n")
            (repo.root / "tools").mkdir()
            shutil.copy(release.__file__, repo.root / "tools/release.py")
            repo.commit("Start", ["CMakeLists.txt", "cmake/patches/fix.patch"])
            repo.git("tag", "release-0.0.1")
            repo.commit("Compiler flags", ["CMakeLists.txt"])
            repo.commit("JUCE patch", ["cmake/patches/fix.patch"])
            repo.commit("Site", ["site/index.html"])

            # The fixture's own copy, whose ROOT is the fixture.
            spec = importlib.util.spec_from_file_location("fixture_release", repo.root / "tools/release.py")
            tool = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(tool)

            def prepare(*bump):
                out = io.StringIO()
                with self.assertRaises(SystemExit) as stop, contextlib.redirect_stdout(out):
                    tool.prepare(argparse.Namespace(bump=list(bump), suite=None, no_render=True, build=""))
                return stop.exception.code, out.getvalue()

            code, text = prepare()
            self.assertEqual(code, 2, text)
            for name in ("One", "Two"):
                self.assertIn(f"  {name}: changed, still 0.1.0: decide\n      JUCE patch\n      Compiler flags\n", text)
            self.assertNotIn("Site", text)

            code, text = prepare("one=none")
            self.assertEqual(code, 2, text)
            self.assertIn("  One: unchanged, 0.1.0\n", text)
            self.assertIn("  Two: changed, still 0.1.0: decide\n", text)
            self.assertIn("nothing to release", prepare("one=none", "two=none")[0])
            self.assertEqual(repo.git("status", "--porcelain", "--untracked-files=no"), "")

            r = tool.Report()
            tool.check_history(r, tool.plugins(), tool.suite_version())
        self.assertEqual(r.errors, [])
        self.assertEqual(len(r.warnings), 2, r.warnings)
        for name, warning in zip(("One", "Two"), r.warnings):
            self.assertTrue(warning.startswith(f"{name}: 2 commits since release-0.0.1"), warning)


# CI picks the plugins on Linux; the script needs bash 4, which macOS does not have.
@unittest.skipUnless(sys.platform == "linux", "tools/changed_plugins.sh runs on Linux only")
class ChangedPlugins(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Repo(tmp.name)
        self.repo.write("CMakeLists.txt", "set(MYZEL_ALL_PLUGINS one two three)\n")
        for path in ("common/dsp/Tube.h", "cmake/Helper.cmake", "plugins/one/src/Shape.h", "plugins/two/src/Two.cpp",
                     "docs/GUIDE.md"):
            self.repo.write(path, "".join(f"{path} {n}\n" for n in range(20)))
        (self.repo.root / "tools").mkdir()
        shutil.copy(release.ROOT / "tools/changed_plugins.sh", self.repo.root / "tools")
        self.base = self.repo.commit("Start")

    def picks(self):
        return subprocess.run(["bash", str(self.repo.root / "tools/changed_plugins.sh"), self.base], check=True,
                              capture_output=True, text=True).stdout.strip()

    def move(self, old, new):
        (self.repo.root / new).parent.mkdir(parents=True, exist_ok=True)
        self.repo.git("mv", old, new)
        self.repo.commit("Move")
        self.assertIn("R100", self.repo.git("diff", "-M", "--name-status", self.base, "HEAD"))

    def test_a_move_out_of_shared_code_picks_every_plugin(self):
        for old in ("common/dsp/Tube.h", "cmake/Helper.cmake"):
            with self.subTest(old=old):
                self.move(old, "docs/" + Path(old).name)
                self.assertEqual(self.picks(), '["one","two","three"]')
                self.repo.git("reset", "-q", "--hard", self.base)

    def test_a_move_between_plugins_picks_both(self):
        self.move("plugins/one/src/Shape.h", "plugins/two/src/Shape.h")
        self.assertEqual(self.picks(), '["one","two"]')

    def test_ordinary_commits(self):
        self.repo.commit("Docs", ["docs/GUIDE.md"])
        self.assertEqual(self.picks(), "[]")
        self.repo.commit("Two", ["plugins/two/src/Two.cpp"])
        self.assertEqual(self.picks(), '["two"]')
        self.repo.commit("Shared", ["common/dsp/Tube.h"])
        self.assertEqual(self.picks(), '["one","two","three"]')


@unittest.skipIf(os.name == "nt", "tools/auval.sh runs on macOS")
class Auval(unittest.TestCase):
    def test_each_plugin_is_validated_by_its_type_and_codes(self):
        # Fakes of the macOS tools in a scratch home: only the script's own choices are checked.
        cases = {"agate": ["aumu Agte"], "umber": ["aufx Umbr"], "calcite": ["aufx ClTp", "aufx ClSw"]}
        for plugin, expected in cases.items():
            with self.subTest(plugin=plugin), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                for tool in ("auval", "killall"):
                    fake = root / "bin" / tool
                    fake.parent.mkdir(exist_ok=True)
                    fake.write_text(f'#!/bin/sh\necho "{tool} $*" >> "$HOME/log"\n', encoding="utf-8")
                    fake.chmod(0o755)
                folders = []
                for code in expected:
                    folders.append(root / "built" / code.split()[1] / "AU")
                    (folders[-1] / f"{code.split()[1]}.component" / "Contents").mkdir(parents=True)
                env = {**os.environ, "HOME": tmp, "PATH": f"{root / 'bin'}{os.pathsep}{os.environ['PATH']}"}
                result = subprocess.run(["bash", str(release.ROOT / "tools/auval.sh"), plugin, *map(str, folders)],
                                        env=env, capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual((root / "log").read_text(encoding="utf-8").splitlines(),
                                 ["killall -9 AudioComponentRegistrar", *[f"auval -v {c} Myzl" for c in expected]])
                installed = sorted(p.name for p in (root / "Library/Audio/Plug-Ins/Components").iterdir())
                self.assertEqual(installed, sorted(f"{c.split()[1]}.component" for c in expected))


class Follow(unittest.TestCase):
    # What gh 2.46 (Ubuntu's) gives for a run; a later gh knows more.
    FIELDS = {"conclusion", "createdAt", "databaseId", "displayTitle", "event", "headBranch", "headSha", "jobs", "name",
              "number", "startedAt", "status", "updatedAt", "url", "workflowDatabaseId", "workflowName"}
    PASSED = {"name": "linux", "status": "completed", "conclusion": "success", "steps": [{}]}
    UNSTARTED = {"name": "macos", "status": "completed", "conclusion": "cancelled", "steps": []}
    BROKEN = {"name": "macos", "status": "completed", "conclusion": "failure", "steps": [{}]}

    def follow(self, *polls):
        """follow() over the run's jobs at each poll: its result, what it printed, how often it re-ran the run."""
        polls, reruns = list(polls), []

        def run(cmd, **_):
            if cmd[:3] == ["gh", "run", "rerun"]:
                reruns.append(cmd)
                return ""
            self.assertEqual(cmd[:3], ["gh", "run", "view"])
            self.assertLessEqual(set(cmd[cmd.index("--json") + 1].split(",")), self.FIELDS)
            jobs = polls.pop(0)
            done = all(j["status"] == "completed" for j in jobs)
            ok = all(j["conclusion"] == "success" for j in jobs)
            return json.dumps({"status": "completed" if done else "in_progress", "jobs": jobs, "url": "url",
                               "conclusion": ("success" if ok else "failure") if done else ""})

        out = io.StringIO()
        with mock.patch.object(release, "run", run), mock.patch.object(release.time, "sleep"), contextlib.redirect_stdout(out):
            result = release.follow(1)
        self.assertEqual(polls, [])
        return result, out.getvalue(), len(reruns)

    def test_a_run_is_watched_to_its_end(self):
        running = {"name": "macos", "status": "in_progress", "conclusion": "", "steps": [{}]}
        result, out, reruns = self.follow([self.PASSED, running], [self.PASSED, self.PASSED])
        self.assertTrue(result)
        self.assertEqual(reruns, 0)
        self.assertIn("attempt 1: in_progress, 1/2 jobs done", out)

    def test_jobs_without_a_runner_are_run_again(self):
        result, out, reruns = self.follow([self.PASSED, self.UNSTARTED], [self.PASSED, self.PASSED])
        self.assertTrue(result)
        self.assertEqual(reruns, 1)
        self.assertIn("attempt 2: completed, 2/2 jobs done", out)

    def test_a_real_failure_ends_it(self):
        result, _, reruns = self.follow([self.UNSTARTED, self.BROKEN])
        self.assertFalse(result)
        self.assertEqual(reruns, 0)


if __name__ == "__main__":
    unittest.main()

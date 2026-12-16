#!/usr/bin/env python3
"""Tests of tools/release.py check's manual links (docs/MANUALS.md), and of what counts as a change a plugin
ships. Run by ctest from the root CMakeLists.txt; by hand: python3 tools/release_test.py."""

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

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


class Changes(unittest.TestCase):
    def test_the_manual_and_its_map_count_other_docs_do_not(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)

            def commit(path, subject):
                f = root / path
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_text(subject + "\n", encoding="utf-8")
                for args in (["add", path], ["commit", "-q", "-m", subject]):
                    subprocess.run(["git", *args], cwd=root, check=True, capture_output=True)

            subprocess.run(["git", "init", "-q"], cwd=root, check=True)
            for key, value in (("user.name", "Fixture"), ("user.email", "fixture@example.invalid"),
                               ("commit.gpgsign", "false")):
                subprocess.run(["git", "config", key, value], cwd=root, check=True)
            commit("README.md", "Start")
            subprocess.run(["git", "tag", "release-0.0.1"], cwd=root, check=True)
            commit("plugins/galena/docs/MANUAL.md", "Galena: Manual")
            commit("plugins/galena/src/ui/ManualMap.tsv", "Galena: Map")
            commit("plugins/galena/PLAN.md", "Galena: Plan")
            commit("plugins/galena/docs/RELEASE_NOTES.md", "Galena: Notes")
            commit("plugins/halite/docs/MANUAL.md", "Halite: Manual")
            commit("plugins/galena/src/dsp/Clip.cpp", "Galena: Clip")
            subjects = release.changes("release-0.0.1", release.Plugin("galena", "Galena", ""), root)
        self.assertEqual(subjects, ["Galena: Clip", "Galena: Map", "Galena: Manual"])


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Fails on a Catch test case or section name that is not ASCII (common/DESIGN.md, Tests and tools): ctest hands
each name to Catch on the command line, Windows re-encodes the rest, and the test then matches nothing.

Usage: tools/check_test_names.py <dir>... (run by ctest from the root CMakeLists.txt, over common and the
plugins in the build)."""

import pathlib
import re
import sys

LITERAL = r'"(?:[^"\\]|\\.)*"'
# The name is every adjacent literal ("a" "b" joins to "ab"); a name built any other way is not checked.
NAMED = re.compile(r'\b(?:(TEST_CASE|TEMPLATE_TEST_CASE|SCENARIO|SECTION|DYNAMIC_SECTION)\s*\('
                   r'|(TEST_CASE_METHOD)\s*\(\s*[\w:<>]+\s*,)'
                   r'\s*((?:' + LITERAL + r'\s*)+)')


def main(dirs):
    sys.stdout.reconfigure(errors="backslashreplace")   # a Windows console may not print the name
    bad = 0
    for root in dirs:
        for path in sorted(pathlib.Path(root).rglob("*")):
            if path.suffix not in (".cpp", ".h", ".hpp") or not path.is_file():
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            for m in NAMED.finditer(text):
                name = "".join(literal[1:-1] for literal in re.findall(LITERAL, m.group(3)))
                if not name.isascii():
                    line = text.count("\n", 0, m.start()) + 1
                    print(f"{path}:{line}: {m.group(1) or m.group(2)} name is not ASCII: \"{name}\"")
                    bad += 1
    if bad:
        print(f"{bad} non-ASCII test name(s); use -, ..., x, inf, sqrt and the like (common/DESIGN.md)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or ["."]))

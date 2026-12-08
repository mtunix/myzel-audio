#!/usr/bin/env bash
# Smoke test for the Linux .run on a distro other than the one it was built on (installer/PLAN.md,
# Install tests in CI): installs every plugin in every format per-user, checks that each installed
# binary finds its libraries and loads, then removes everything. Needs ldd and python3; no display.
# Runs unprivileged in a temp HOME, so the real home is never touched.
# Usage: installer/linux/smoke.sh <run-file>
set -euo pipefail

run_arg="${1:?usage: installer/linux/smoke.sh <run-file>}"
run="$(cd "$(dirname "$run_arg")" && pwd)/$(basename "$run_arg")"

if [ "$(id -u)" = 0 ]; then
    echo "Run the smoke test as a regular user, not root." >&2
    exit 1
fi
command -v python3 > /dev/null 2>&1 || { echo "The smoke test needs python3 (dlopen)." >&2; exit 1; }

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
log="$tmp/log"
export HOME="$tmp/home" MYZEL_UI=text
unset XDG_DATA_HOME XDG_CONFIG_HOME DISPLAY WAYLAND_DISPLAY
mkdir -p "$HOME"
data="$HOME/.local/share/myzel-audio"

fail()
{
    echo "FAIL: $*" >&2
    if [ -s "$log" ]; then
        echo "---- output of the last command ----" >&2
        cat "$log" >&2
    fi
    exit 1
}

pass()
{
    echo "ok    $*"
}

is_elf()
{
    [ "$(head -c 4 "$1" | od -An -c | tr -d ' ')" = '177ELF' ]
}

words_sorted()
{
    tr ',' ' ' | tr -s ' ' '\n' | sed '/^$/d' | sort | tr '\n' ' '
}

"$run" --quiet --noexec --target "$tmp/payload" > "$log" 2>&1 || fail "could not extract $run"
list="$tmp/payload/plugins.list"
[ -s "$list" ] || fail "the .run lists no plugins"
echo "Smoke-testing $(basename "$run") on $(sed -n 's/^PRETTY_NAME=//p' /etc/os-release | tr -d '"'), glibc $(getconf GNU_LIBC_VERSION | awk '{ print $2 }')"

# 1. Everything, per-user, no questions: --yes ticks every plugin that is not installed, in every format.
"$run" --quiet -- --yes > "$log" 2>&1 || fail "installing every plugin failed"
expected=0
while IFS="$(printf '\t')" read -r id _ version formats _; do
    r="$data/installed/$id"
    [ -f "$r" ] || fail "no receipt for $id"
    grep -qx "version=$version" "$r" || fail "receipt $r: expected version=$version"
    [ "$(sed -n 's/^formats=//p' "$r" | words_sorted)" = "$(printf '%s' "$formats" | words_sorted)" ] \
        || fail "receipt $r: expected formats $formats"
    expected=$((expected + $(printf '%s' "$formats" | words_sorted | wc -w)))
done < "$list"
pass "1 install: every plugin in every format, receipts"

# 2. Every binary resolves its libraries and symbol versions. Plugins also load the way a host loads
# them, into a process that already has the system's libstdc++, which the bundled copy must not mind.
# A Standalone is a PIE executable, which dlopen refuses, so it gets the ldd check only.
checked=0
while IFS= read -r f; do
    is_elf "$f" || continue
    ldd -r "$f" > "$log" 2>&1 || fail "ldd failed on $f"
    if grep -qE 'not found|undefined symbol' "$log"; then fail "unresolved libraries or symbols in $f"; fi
    case "$f" in
        "$HOME/.local/bin/"*) ;;
        *)
            python3 - "$f" > "$log" 2>&1 <<'EOF' || fail "dlopen(RTLD_NOW) failed for $f"
import ctypes, os, sys
try:
    ctypes.CDLL("libstdc++.so.6", mode=os.RTLD_NOW | os.RTLD_GLOBAL)
except OSError:
    pass
ctypes.CDLL(sys.argv[1], mode=os.RTLD_NOW)
EOF
            ;;
    esac
    echo "      loads: ${f#"$HOME/"}"
    checked=$((checked + 1))
done < <(sed -n 's/^file=//p' "$data"/installed/* | while IFS= read -r p; do find "$p" -type f; done)
: > "$log"
[ "$checked" -ge "$expected" ] || fail "found $checked binaries for $expected installed formats"
pass "2 load: $checked binaries resolve every library and symbol, plugins dlopen with RTLD_NOW"

# 3. Removal through the kept copy of the installer.
"$data/setup.sh" --remove-all --yes > "$log" 2>&1 || fail "--remove-all failed"
left="$(find "$HOME" \( -type f -o -type l \) ! -path "$HOME/.config/*" | head -n 5)"
[ -z "$left" ] || fail "left behind after --remove-all: $left"
[ ! -e "$data" ] || fail "$data still exists"
pass "3 removal: nothing left"
echo "Linux installer smoke test passed."

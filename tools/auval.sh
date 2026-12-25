#!/usr/bin/env bash
# Validates every AU a plugin folder builds with auval (macOS; ci.yml and release.yml).
# Usage: tools/auval.sh <plugin> <folder of .component bundles>...
set -euo pipefail

plugin="${1:?usage: tools/auval.sh <plugin> <components-dir>...}"
: "${2:?usage: tools/auval.sh <plugin> <components-dir>...}"
shift
root="$(cd "$(dirname "$0")/.." && pwd)"
cmake="$root/plugins/$plugin/CMakeLists.txt"

# A folder with two plugins (Calcite) has a CODE for each.
codes="$(sed -n 's/^[[:space:]]*CODE \([A-Za-z0-9]\{4\}\).*/\1/p' "$cmake")"
manufacturer="$(sed -n 's/^set(MYZEL_MANUFACTURER_CODE \([A-Za-z0-9]\{4\}\)).*/\1/p' "$root/CMakeLists.txt")"
if [ -z "$codes" ] || [ -z "$manufacturer" ]; then
    echo "::error::No four-character CODE in plugins/$plugin/CMakeLists.txt or MYZEL_MANUFACTURER_CODE in CMakeLists.txt"
    exit 1
fi

# An instrument (myzel_add_plugin's INSTRUMENT) registers as aumu, an effect as aufx.
type=aufx
if grep -Eq '^[[:space:]]*INSTRUMENT[[:space:]]*$' "$cmake"; then
    type=aumu
fi

# auval finds components only in a scanned folder; restarting the registrar makes it rescan.
components="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$components"
for dir in "$@"; do
    cp -R "$dir"/*.component "$components/"
done
killall -9 AudioComponentRegistrar || true
for code in $codes; do
    auval -v "$type" "$code" "$manufacturer"
done

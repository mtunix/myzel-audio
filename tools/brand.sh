#!/usr/bin/env bash
# Render the brand images in docs/brand/ from their HTML sources (see docs/brand/README.md).
# Usage: tools/brand.sh [name…]   (all if none named; a name is the file without .html)
#   Re-run after a plugin's screenshots change: the social preview shows them.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$root/docs/brand"
chrome="$(command -v google-chrome || command -v chromium || command -v chromium-browser || true)"
[ -n "$chrome" ] || { echo "Needs google-chrome or chromium." >&2; exit 1; }

# Each source's size must match the width and height its own CSS sets on html, body.
declare -A size=(
    [kofi-cover]=1920,640
    [social-preview]=1280,640
)

names=("$@")
[ ${#names[@]} -gt 0 ] || names=("${!size[@]}")

for name in "${names[@]}"; do
    [ -n "${size[$name]:-}" ] || { echo "Unknown image: $name (known: ${!size[*]})" >&2; exit 1; }
    "$chrome" --headless=new --hide-scrollbars --allow-file-access-from-files \
        --window-size="${size[$name]}" --virtual-time-budget=3000 \
        --screenshot="$dir/$name.png" "file://$dir/$name.html" 2>/dev/null
    echo "docs/brand/$name.png  $(du -k "$dir/$name.png" | cut -f1) KB"
done

#!/usr/bin/env bash
# Assemble the website (site/) with the plugin screenshots into one directory for GitHub Pages.
# Usage: tools/site.sh <out-dir>
#   Preview: tools/site.sh build-site && python3 -m http.server -d build-site
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:?usage: tools/site.sh <out-dir>}"

rm -rf "$out"
mkdir -p "$out/shots"
cp -r "$root/site/." "$out/"

# The screenshots the page shows (source in the plugin's docs/screenshots, name under shots/).
while read -r plugin shot name; do
    cp "$root/plugins/$plugin/docs/screenshots/$shot" "$out/shots/$name"
done <<'SHOTS'
cerulean 01-default.png cerulean.png
mulberry 02-loop-three-heads.png mulberry.png
umber 02-valve-slam-hot.png umber.png
halite 01-default-light.png halite-light.png
halite 01-default-dark.png halite-dark.png
calcite 02-switch-reference-light@2x.png calcite-light.png
calcite 02-switch-reference-dark@2x.png calcite-dark.png
galena 01-default-light@2x.png galena-light.png
galena 01-default-dark@2x.png galena-dark.png
basalt 01-default-light@2x.png basalt-light.png
basalt 01-default-dark@2x.png basalt-dark.png
viridian 02-inductor.png viridian.png
inkcap 01-main-d062.png inkcap.png
spinel 07-double-learned-light.png spinel-light.png
spinel 07-double-learned-dark.png spinel-dark.png
agate map-01-default-light.png agate-light.png
agate map-01-default-dark.png agate-dark.png
SHOTS

touch "$out/.nojekyll"

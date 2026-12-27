#!/usr/bin/env bash
# Copy one plugin folder's built formats into an installer stage directory (layout: installer/PLAN.md, Stage).
# Usage: tools/stage.sh <plugin> <build-dir> <stage-dir>
#   Run on the OS the plugin was built for; takes the Release artefacts of that build dir. Stages every
#   plugin the folder builds (each myzel_add_plugin), with a Standalone where it has no NO_STANDALONE.
set -euo pipefail

. "$(cd "$(dirname "$0")/.." && pwd)/installer/common.sh"

plugin="${1:?usage: tools/stage.sh <plugin> <build-dir> <stage-dir>}"
build_dir="${2:?usage: tools/stage.sh <plugin> <build-dir> <stage-dir>}"
stage_dir="${3:?usage: tools/stage.sh <plugin> <build-dir> <stage-dir>}"

name="$(myzel_plugin_name "$plugin")"
if [ -z "$name" ]; then
    echo "'$plugin' is not in installer/plugins.tsv." >&2
    exit 1
fi

os="$(myzel_host_os)"
out="$stage_dir/$plugin"
case "$os" in
    linux | windows | macos) ;;
    *) echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac

# "<Target> <1 with a Standalone, else 0>" per myzel_add_plugin block, in the order the CMakeLists has them.
targets="$(awk '
    /^myzel_add_plugin\(/ {
        target = $0
        sub(/^myzel_add_plugin\(/, "", target)
        sub(/[^A-Za-z0-9_].*/, "", target)
        block = 1
        standalone = 1
    }
    block && /(^|[[:space:]])NO_STANDALONE([[:space:])]|$)/ { standalone = 0 }
    block && /\)/ { print target, standalone; block = 0 }
' "$MYZEL_ROOT/plugins/$plugin/CMakeLists.txt")"
if [ -z "$targets" ]; then
    echo "No myzel_add_plugin(<Name> in plugins/$plugin/CMakeLists.txt." >&2
    exit 1
fi

rm -rf "$out"
mkdir -p "$out"
while read -r target standalone; do
    artefacts="$build_dir/plugins/$plugin/${target}_artefacts/Release"
    case "$os" in
        linux)   products="VST3/$target.vst3 CLAP/$target.clap LV2/$target.lv2"; app="Standalone/$target" ;;
        windows) products="VST3/$target.vst3 CLAP/$target.clap"; app="Standalone/$target.exe" ;;
        macos)   products="AU/$target.component VST3/$target.vst3 CLAP/$target.clap"; app="Standalone/$target.app" ;;
    esac
    if [ "$standalone" = 1 ]; then products="$products $app"; fi
    for product in $products; do
        if [ ! -e "$artefacts/$product" ]; then
            echo "Missing $artefacts/$product. Build the plugin first." >&2
            exit 1
        fi
        mkdir -p "$out/$(dirname "$product")"
        cp -R "$artefacts/$product" "$out/$product"
    done
done <<TARGETS
$targets
TARGETS

myzel_plugin_source_version "$plugin" > "$out/version"

# The installers show the name hosts show: the module "Name" in the VST3's manifest (JUCE's PLUGIN_NAME,
# from the TYPE in myzel_add_plugin). Its first "Name" line is the module's; the classes' follow. Several
# plugins make "<Name> <TypeA> and <TypeB>".
module_name()
{
    awk -F'"' '$2 == "Name" { print $4; exit }' "$out/VST3/$1.vst3/Contents/Resources/moduleinfo.json"
}
count=0
joined=""
last=""
first=""
while read -r target _; do
    module="$(module_name "$target")"
    count=$((count + 1))
    [ -n "$first" ] || first="$module"
    case "$module" in
        "$name "?*) ;;
        "$name") myzel_plugin_bare_title "$plugin" || { echo "$target.vst3 is named \"$module\" without a type; add TYPE to myzel_add_plugin." >&2; exit 1; } ;;
        *) echo "$target.vst3 is named \"$module\", expected \"$name <Type>\"." >&2; exit 1 ;;
    esac
    if [ -n "$last" ]; then joined="${joined:+$joined, }$last"; fi
    last="${module#"$name "}"
done <<TARGETS
$targets
TARGETS
if [ "$count" = 1 ]; then
    printf '%s\n' "$first" > "$out/title"
else
    printf '%s\n' "$name ${joined:+$joined and }$last" > "$out/title"
fi
title="$(myzel_stage_title "$stage_dir" "$plugin")"

echo "Staged $title $(cat "$out/version") ($os): $(myzel_stage_formats "$stage_dir" "$plugin" | tr '\n' ' ')"

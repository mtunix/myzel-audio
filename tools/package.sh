#!/usr/bin/env bash
# Build a plugin's Linux release tarball: VST3, CLAP, LV2 and Standalone, plus an install script.
# Usage: tools/package.sh <plugin> [build-dir]
#   plugin: cerulean, umber, ... (a directory under plugins/); one tarball holds every plugin the
#   folder builds (Calcite: Tap and Switch, which have no Standalone)
#   With no build dir, configures and builds a fresh LTO release of that plugin in build-release-<plugin>/.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
plugin="${1:?usage: tools/package.sh <plugin> [build-dir]}"
build_dir="${2:-}"
plugin_dir="$root/plugins/$plugin"

if [[ ! -d "$plugin_dir" ]]; then
    echo "Unknown plugin '$plugin' (expected a directory under plugins/)." >&2
    exit 1
fi
project="${plugin^}"
read -ra names <<< "$(sed -n 's/^myzel_add_plugin(\([A-Za-z0-9_]*\).*/\1/p' "$plugin_dir/CMakeLists.txt" | tr '\n' ' ')"
if [[ ${#names[@]} -eq 0 ]]; then
    echo "No myzel_add_plugin(<Name> in plugins/$plugin/CMakeLists.txt." >&2
    exit 1
fi

if [[ -z "$build_dir" ]]; then
    build_dir="$root/build-release-$plugin"
    cmake -S "$root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMYZEL_PLUGINS="$plugin" \
        -DMYZEL_ENABLE_LTO=ON -DMYZEL_BUILD_TESTS=OFF -DMYZEL_BUILD_TOOLS=OFF
    targets=()
    for name in "${names[@]}"; do
        targets+=("${name}_VST3" "${name}_CLAP" "${name}_LV2")
        if cmake --build "$build_dir" --target help | grep -q "^${name}_Standalone:"; then
            targets+=("${name}_Standalone")
        fi
    done
    cmake --build "$build_dir" --target "${targets[@]}"
fi

version="$(sed -n "s/^project($project VERSION \([0-9.]*\).*/\1/p" "$plugin_dir/CMakeLists.txt")"
arch="$(uname -m)"
package="${project}-${version}-linux-${arch}"
stage="$root/dist/$package"

rm -rf "$stage"
mkdir -p "$stage"
installed=()
for name in "${names[@]}"; do
    artefacts="$build_dir/plugins/$plugin/${name}_artefacts/Release"
    cp -r "$artefacts/VST3/$name.vst3" "$stage/"
    cp -r "$artefacts/LV2/$name.lv2" "$stage/"
    cp "$artefacts/CLAP/$name.clap" "$stage/"
    installed+=("vst3:$name.vst3" "lv2:$name.lv2" "clap:$name.clap")
    if [[ -e "$artefacts/Standalone/$name" ]]; then
        cp "$artefacts/Standalone/$name" "$stage/"
        installed+=("bin:$name")
    fi
done
cp "$root/LICENSE" "$root/NOTICE" "$plugin_dir/README.md" "$stage/"
. "$root/installer/common.sh"
myzel_write_licenses "$stage/LICENSES.txt" "$plugin"
mkdir -p "$stage/docs"
cp "$plugin_dir/docs/MANUAL.md" "$stage/docs/" 2>/dev/null || true

# Each entry is <kind>:<file>; the kind names the folder it installs into.
targets=""
for entry in "${installed[@]}"; do
    case "${entry%%:*}" in
        vst3) dir="~/.vst3" ;;
        lv2)  dir="~/.lv2" ;;
        clap) dir="~/.clap" ;;
        bin)  dir="~/.local/bin" ;;
    esac
    targets+="$dir/${entry#*:} "
done
targets="${targets% }"

cat > "$stage/install.sh" <<INSTALL
#!/usr/bin/env bash
# Installs $project by Myzel Audio for the current user (no root needed).
# Usage: ./install.sh            install
#        ./install.sh --remove   uninstall
set -euo pipefail
here="\$(cd "\$(dirname "\$0")" && pwd)"

if [[ "\${1:-}" == "--remove" ]]; then
    rm -rf $targets
    echo "$project removed."
    exit 0
fi

mkdir -p ~/.vst3 ~/.lv2 ~/.clap ~/.local/bin
# Remove first, so a host that has the old binary loaded keeps its copy instead of crashing.
rm -rf $targets
for target in $targets; do
    cp -r "\$here/\$(basename "\$target")" "\$(dirname "\$target")/"
done
echo "Installed: $targets"
echo "Rescan plugins in your host."
INSTALL
chmod +x "$stage/install.sh"

tar -C "$root/dist" -czf "$root/dist/$package.tar.gz" "$package"
echo "dist/$package.tar.gz"

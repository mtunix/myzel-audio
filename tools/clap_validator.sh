#!/usr/bin/env bash
# Validate a built plugin's CLAP with clap-validator (free-audio), every test, each in its own process.
# Usage: tools/clap_validator.sh <plugin> [build-dir]
#   plugin: cerulean, umber, ... (a directory under plugins/); every plugin it builds (Calcite: Tap and Switch)
#   CLAP_VALIDATOR_ARGS: extra arguments for `clap-validator validate` (e.g. "--in-process", "--only-failed").
# The first run builds clap-validator from source with cargo into tools/.bin (about a minute).
# Exits non-zero when a test fails; warnings and skipped tests pass.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
plugin="${1:?usage: tools/clap_validator.sh <plugin> [build-dir]}"
build_dir="${2:-$root/build}"
version="0.4.1"
install_dir="$root/tools/.bin/clap-validator-$version"
validator="$install_dir/bin/clap-validator"

if [[ ! -d "$root/plugins/$plugin" ]]; then
    echo "Unknown plugin '$plugin' (expected a directory under plugins/)." >&2
    exit 1
fi
read -ra names <<< "$(sed -n 's/^myzel_add_plugin(\([A-Za-z0-9_]*\).*/\1/p' "$root/plugins/$plugin/CMakeLists.txt" | tr '\n' ' ')"
if [[ ${#names[@]} -eq 0 ]]; then
    echo "No myzel_add_plugin(<Name> in plugins/$plugin/CMakeLists.txt." >&2
    exit 1
fi

if [[ ! -x "$validator" ]]; then
    if ! command -v cargo > /dev/null; then
        echo "clap-validator $version is built with cargo (Rust), which is not installed." >&2
        exit 1
    fi
    echo "Building clap-validator $version..."
    cargo install --git https://github.com/free-audio/clap-validator --tag "$version" --locked \
        --root "$install_dir" clap-validator
fi

for name in "${names[@]}"; do
    # A file on Linux and Windows, a bundle on macOS.
    clap="$(find "$build_dir" -name "$name.clap" -path '*CLAP*' -prune | head -n 1)"
    if [[ -z "$clap" ]]; then
        echo "$name.clap not found under $build_dir. Build first." >&2
        exit 1
    fi
    clap="$(realpath "$clap")"
    echo "Validating $clap with clap-validator $version"
    "$validator" validate ${CLAP_VALIDATOR_ARGS:-} "$clap"
done

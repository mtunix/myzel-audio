#!/usr/bin/env bash
# Prints, as a JSON array, the plugins a change from <base> to <head> (default HEAD) can affect.
# A change outside plugins/ that is not docs, site or packaging affects every plugin; so does an
# empty or unreachable base (a first push, a force push).
#
#   tools/changed_plugins.sh <base> [<head>]
set -euo pipefail

base="${1:-}"
head="${2:-HEAD}"
root="$(cd "$(dirname "$0")/.." && pwd)"

read -ra all <<< "$(sed -n 's/^set(MYZEL_ALL_PLUGINS \(.*\))$/\1/p' "$root/CMakeLists.txt")"
if [ "${#all[@]}" -eq 0 ]; then
    echo "No MYZEL_ALL_PLUGINS in CMakeLists.txt" >&2
    exit 1
fi

json() {
    local out="" p
    for p in "$@"; do out+="${out:+,}\"$p\""; done
    echo "[$out]"
}

if [ -z "$base" ] || ! git -C "$root" merge-base --is-ancestor "$base" "$head" 2> /dev/null; then
    json "${all[@]}"
    exit 0
fi

# --no-renames lists a moved file under its old path too: the plugins that used it there change as well.
declare -A hit=()
while IFS= read -r file; do
    case "$file" in
        plugins/*/*)
            hit["$(cut -d/ -f2 <<< "$file")"]=1 ;;
        .github/workflows/ci.yml)
            json "${all[@]}"; exit 0 ;;
        *.md | docs/* | site/* | tools/site.sh | installer/* | .github/* | LICENSE | NOTICE | .gitignore)
            ;;
        *)
            json "${all[@]}"; exit 0 ;;
    esac
done < <(git -C "$root" diff --no-renames --name-only "$base" "$head")

picked=()
for p in "${all[@]}"; do
    if [ -n "${hit[$p]:-}" ]; then picked+=("$p"); fi
done
json "${picked[@]}"

# Helpers shared by the installer build scripts (installer/<os>/build.sh) and tools/stage.sh.
# Sourced, never run. Bash 3.2 compatible: macOS runs its build with /bin/bash.

MYZEL_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MYZEL_PLUGINS_TSV="$MYZEL_ROOT/installer/plugins.tsv"

myzel_suite_version()
{
    tr -d '[:space:]' < "$MYZEL_ROOT/installer/VERSION"
}

# Prints "id<TAB>name<TAB>blurb" per shipped plugin.
myzel_plugins()
{
    grep -v '^#' "$MYZEL_PLUGINS_TSV" | grep -v '^[[:space:]]*$'
}

myzel_plugin_ids()
{
    myzel_plugins | cut -f1
}

myzel_plugin_name()
{
    myzel_plugins | awk -F'\t' -v id="$1" '$1 == id { print $2 }'
}

myzel_plugin_blurb()
{
    myzel_plugins | awk -F'\t' -v id="$1" '$1 == id { print $3 }'
}

# Whether the plugin shows its bare name in hosts on purpose: PLUGIN_NAME "<Name>" in its CMakeLists.
myzel_plugin_bare_title()
{
    grep -qE "^[[:space:]]*PLUGIN_NAME[[:space:]]+\"$(myzel_plugin_name "$1")\"" "$MYZEL_ROOT/plugins/$1/CMakeLists.txt"
}

# The name hosts show, "<Name> <Type>", as tools/stage.sh recorded it from the built VST3 ("<Name> <TypeA>
# and <TypeB>" for a folder that builds several plugins). Fails, with a message, unless it is the name, a
# space and the type, or the bare name where the plugin asks for it: no quotes, backslashes or control characters. The name alone names receipts; the
# staged bundles (myzel_stage_bundles) name the installed files.
myzel_stage_title()
{
    local name title=""
    name="$(myzel_plugin_name "$2")"
    if [ -f "$1/$2/title" ]; then title="$(cat "$1/$2/title")"; fi
    case "$title" in
        *[\"\\]* | *[[:cntrl:]]*) ;;
        "$name "[![:space:]]*)
            echo "$title"
            return 0
            ;;
        "$name")
            if myzel_plugin_bare_title "$2"; then echo "$title"; return 0; fi
            ;;
    esac
    echo "$1/$2/title: expected \"$name <Type>\", got \"$title\". Stage the plugin again (tools/stage.sh)." >&2
    return 1
}

# The version in the plugin's project() line, e.g. 0.1.0.
myzel_plugin_source_version()
{
    local name
    name="$(myzel_plugin_name "$1")"
    sed -n "s/^project($name VERSION \([0-9.]*\).*/\1/p" "$MYZEL_ROOT/plugins/$1/CMakeLists.txt"
}

# The version recorded in a stage directory (tools/stage.sh writes it).
myzel_stage_version()
{
    tr -d '[:space:]' < "$1/$2/version"
}

# Formats present in a plugin's stage, one per line (AU, CLAP, LV2, Standalone, VST3).
myzel_stage_formats()
{
    local dir
    for dir in "$1/$2"/*/; do
        [ -d "$dir" ] && basename "$dir"
    done
    # An unmatched glob leaves the last test false; callers assign this under set -e.
    return 0
}

# Bundle names in a plugin's stage, one per line: every format's entries without their extension.
# One for most plugins; a folder that builds several plugins stages a bundle for each.
myzel_stage_bundles()
{
    local entry base seen=" "
    for entry in "$1/$2"/*/*; do
        [ -e "$entry" ] || continue
        base="$(basename "$entry")"
        case "$base" in
            *.vst3 | *.clap | *.lv2 | *.component | *.app | *.exe) base="${base%.*}" ;;
        esac
        case "$seen" in
            *" $base "*) continue ;;
        esac
        seen="$seen$base "
        echo "$base"
    done
    return 0
}

# One font licence into LICENSES.txt, unless the same text is already there (`seen`, myzel_write_licenses).
_myzel_write_ofl()
{
    local ofl="$1" sum
    [ -f "$ofl" ] || return 0
    sum="$(cksum < "$ofl" | cut -d' ' -f1)"
    case " $seen " in *" $sum "*) return 0 ;; esac
    seen="$seen $sum"
    printf '\n\nFonts embedded in the plugins (%s)\n\n' "${ofl#"$MYZEL_ROOT"/}"
    cat "$ofl"
}

# Writes LICENSES.txt: LICENSE, NOTICE, the OFL of every font the given plugins embed (each copy once)
# and the licences of the third-party code a plugin contains (plugins/<id>/licenses/*.txt).
myzel_write_licenses()
{
    local out="$1" id seen="" text
    shift
    {
        cat "$MYZEL_ROOT/LICENSE"
        printf '\n\n'
        cat "$MYZEL_ROOT/NOTICE"
        # The empty id stands for common/, whose fonts every plugin embeds; a plugin that links the
        # workbench kit (common/ui/workbench), in any of its CMake files, embeds the kit's fonts too.
        for id in "" "$@"; do
            if [ -z "$id" ]; then
                _myzel_write_ofl "$MYZEL_ROOT/common/ui/assets/fonts/OFL.txt"
                continue
            fi
            if grep -rEqs --include=CMakeLists.txt '^[^#]*MyzelWorkbench' "$MYZEL_ROOT/plugins/$id"; then
                _myzel_write_ofl "$MYZEL_ROOT/common/ui/workbench/assets/fonts/OFL.txt"
            fi
            _myzel_write_ofl "$MYZEL_ROOT/plugins/$id/src/ui/assets/fonts/OFL.txt"
        done
        for id in "$@"; do
            for text in "$MYZEL_ROOT/plugins/$id/licenses/"*.txt; do
                [ -f "$text" ] || continue
                printf '\n\nThird-party code in the plugins (%s)\n\n' "${text#"$MYZEL_ROOT"/}"
                cat "$text"
            done
        done
    } > "$out"
}

myzel_host_os()
{
    case "$(uname -s)" in
        Linux) echo linux ;;
        Darwin) echo macos ;;
        MINGW* | MSYS* | CYGWIN*) echo windows ;;
        *) echo unknown ;;
    esac
}

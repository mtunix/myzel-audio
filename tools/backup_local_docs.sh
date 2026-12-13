#!/usr/bin/env bash
# Copies the local docs (CLAUDE.md, LEGAL.md, every PLAN.md, HISTORY.md, DECISIONS.md and
# REFERENCES.md, docs/agents/) into a
# separate git repository and commits them there when they changed. Runs from the main checkout only:
# a worktree's copies may be stale. A post-commit hook can call it with --quiet; a backup repository
# with a remote is pushed after each commit.
#
#   tools/backup_local_docs.sh [--quiet] [<backup repo>]   (default: $MYZEL_LOCAL_DOCS, else ../myzel-audio-local)
set -euo pipefail

quiet=0
if [ "${1:-}" = --quiet ]; then
    quiet=1
    shift
fi

root="$(cd "$(dirname "$0")/.." && pwd)"
dest="${1:-${MYZEL_LOCAL_DOCS:-$(dirname "$root")/myzel-audio-local}}"

if [ "$(git -C "$root" rev-parse --git-dir)" != "$(git -C "$root" rev-parse --git-common-dir)" ]; then
    [ "$quiet" = 1 ] || echo "Not the main checkout: no backup" >&2
    exit 0
fi

mkdir -p "$dest"
if [ ! -d "$dest/.git" ]; then
    git -C "$dest" init -q
fi

cd "$root"
mapfile -t files < <(
    { [ -f CLAUDE.md ] && echo CLAUDE.md
      [ -f LEGAL.md ] && echo LEGAL.md
      [ -d docs/agents ] && find docs/agents -type f
      find . \( -path './build*' -o -path './.cache' -o -path './.git' \) -prune -o \
             -type f \( -name PLAN.md -o -name HISTORY.md -o -name DECISIONS.md -o -name REFERENCES.md \) -print | sed 's|^\./||'
    } | sort)

# Mirror: a doc deleted here leaves the backup's tree, and stays in its history.
find "$dest" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
for f in "${files[@]}"; do
    mkdir -p "$dest/$(dirname "$f")"
    cp -p "$f" "$dest/$f"
done

git -C "$dest" add -A
if git -C "$dest" diff --cached --quiet; then
    [ "$quiet" = 1 ] || echo "Backup in $dest is up to date (${#files[@]} files)"
    exit 0
fi
git -C "$dest" -c user.name="$(git config user.name)" -c user.email="$(git config user.email)" \
    commit -q -m "Back up local docs at $(git rev-parse --short HEAD)"
[ "$quiet" = 1 ] || echo "Backed up ${#files[@]} files to $dest"
if git -C "$dest" remote | grep -q .; then
    git -C "$dest" push -q 2> /dev/null || echo "Backup committed, push to its remote failed" >&2
fi

#!/usr/bin/env bash
# Assembles ExplorerEx-Setup.exe on this computer with your Windows 98 files
# inside it. GitHub compiles the programs; the 98 files are never uploaded.
#
#   tools/make-installer.sh <Win98Res folder> [output folder]
#
# Needs: gh (signed in), and makensis (or set MAKENSIS and NSISDIR). The commit
# checked out here must already have a successful MSBuildDLL run.
set -euo pipefail

die() { echo "make-installer: $*" >&2; exit 1; }

[ $# -ge 1 ] || die "usage: make-installer.sh <Win98Res folder> [output folder]"
res=$(realpath -e -- "$1") || die "no such folder: $1"
for f in BROWSEUI.DLL BROWSELC.DLL SHELL32.DLL Web; do
    [ -e "$res/$f" ] || die "$res has no $f"
done

repo=$(cd "$(dirname "$0")/.." && pwd)
sha=$(git -C "$repo" rev-parse HEAD)
makensis=${MAKENSIS:-makensis}
command -v "$makensis" >/dev/null || die "makensis not found"

cd "$repo"
# gh would otherwise prefer a fork's "upstream" remote; use the one we push to.
GH_REPO=${GH_REPO:-$(git remote get-url origin)}
export GH_REPO
run=$(gh run list --commit "$sha" --workflow build-dll.yml --status success \
        --json databaseId -q '.[0].databaseId')
[ -n "$run" ] || die "no successful MSBuildDLL run for $sha"
payload=$(gh api "repos/{owner}/{repo}/actions/runs/$run/artifacts?per_page=100" \
        -q '.artifacts[].name' | grep -E '^ExplorerEx-[0-9a-f]+$') \
    || die "run $run has no ExplorerEx build"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
gh run download "$run" -n "$payload" -D "$work/payload"
gh run download "$run" -n ros-folder-window -D "$work/folders"

out=$(realpath -m -- "${2:-$HOME/Downloads/ExplorerEx-Setup-${payload#ExplorerEx-}-with98}")
mkdir -p "$out"
"$makensis" -V2 \
    "-DBUILDDIR=$work/payload" \
    "-DFOLDERDIR=$work/folders" \
    "-DSRCDIR=$repo/src/Shell/Loader" \
    "-DWIN98RES=$res" \
    "-DOUTDIR=$out" \
    "$repo/src/Shell/Loader/ExplorerEx-Setup.nsi"
echo "$out/ExplorerEx-Setup.exe"

#!/usr/bin/env bash
# Pack the game binary and the UI font into dist/.
# Usage: scripts/package-release.sh linux|windows
set -euo pipefail

os=${1:?usage: package-release.sh linux|windows}
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

version=$(tr -d '[:space:]' < VERSION)
name="parrot-solitaire-${version}-${os}-x86_64"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/$name" dist

case "$os" in
    linux)
        cp build/parrot-solitaire "$stage/$name/parrot-solitaire"
        archive="dist/${name}.tar.gz"
        ;;
    windows)
        cp build/parrot-solitaire.exe "$stage/$name/parrot-solitaire.exe"
        archive="dist/${name}.zip"
        ;;
    *)
        echo "unknown os: $os" >&2
        exit 2
        ;;
esac

cp resources/LiberationSans-Bold.ttf "$stage/$name/LiberationSans-Bold.ttf"
cp resources/LICENSE.liberation "$stage/$name/LICENSE.liberation"

rm -f "$archive"
if [[ "$os" == windows ]]; then
    (cd "$stage" && cmake -E tar cf "$root/$archive" --format=zip "$name")
else
    tar -C "$stage" -czf "$archive" "$name"
fi
echo "packed $archive"

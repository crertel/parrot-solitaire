#!/usr/bin/env bash
# Install raylib 6.2 as a static library into ./.raylib.
set -euo pipefail

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
prefix="$root/.raylib"
version=6.2

if [[ -f "$prefix/lib/pkgconfig/raylib.pc" || -f "$prefix/lib64/pkgconfig/raylib.pc" ]]; then
    exit 0
fi

tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT
curl -fsSL -o "$tmpdir/raylib.tar.gz" "https://github.com/raysan5/raylib/archive/refs/tags/${version}.tar.gz"
tar -xzf "$tmpdir/raylib.tar.gz" -C "$tmpdir"
src=$(echo "$tmpdir"/raylib-*)

# JPEG is off in raylib 6.2 unless the build is customized. Without it,
# LoadImage reads the card-back files and then reports the format unsupported.
cmake_args=(
    -S "$src"
    -B "$src/build"
    -G Ninja
    -DCMAKE_BUILD_TYPE=Release
    -DBUILD_SHARED_LIBS=OFF
    -DBUILD_EXAMPLES=OFF
    -DCMAKE_INSTALL_PREFIX="$prefix"
    -DCUSTOMIZE_BUILD=ON
    -DSUPPORT_FILEFORMAT_JPG=ON
    # Keep EndDrawing on the normal swap-and-poll path.
    -DSUPPORT_CUSTOM_FRAME_CONTROL=OFF
)
case "$(uname -s)" in
    Linux)
        cmake_args+=(-DGLFW_BUILD_X11=ON -DGLFW_BUILD_WAYLAND=OFF)
        ;;
esac

cmake "${cmake_args[@]}"
cmake --build "$src/build"
cmake --install "$src/build"

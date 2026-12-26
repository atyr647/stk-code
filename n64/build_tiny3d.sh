#!/bin/bash
# Build Tiny3D (MIT) for the N64 client and install it beside the other
# dependencies. Configure the game with -DSTK_N64_TINY3D=ON to use it.
#   n64/build_tiny3d.sh [PREFIX] [SRCDIR]       N64_INST must be set
set -eu
PREFIX="${1:-/opt/n64deps}"; SRC="${2:-/opt/n64src/tiny3d}"
REV=f81bd5b04628331bd80ac9dbdca089c9e0055149
[ -d "$SRC/.git" ] || git clone https://github.com/HailToDodongo/tiny3d "$SRC"
git -C "$SRC" checkout -q "$REV"
make -C "$SRC" -j4
mkdir -p "$PREFIX/include/t3d" "$PREFIX/lib"
cp "$SRC"/src/t3d/*.h "$PREFIX/include/t3d/"
cp "$SRC"/build/libt3d.a "$PREFIX/lib/"

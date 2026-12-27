#!/bin/sh
set -eu

cd "$(dirname "$0")/.."
build=${1:-build-release}
version=$(sed -n "s/^project(.* version: '\([^']*\)'.*/\1/p" meson.build)
archive=boardmarked-$version-x86_64-linux.tar.gz
time=$(git log -1 --format=%ct)

[ -d "$build" ] || meson setup "$build" --prefix=/boardmarked --buildtype=release
meson compile -C "$build"
rm -rf "${build:?}/root" "${build:?}/dist"
mkdir "$build/dist"
meson install -C "$build" --no-rebuild --strip --quiet --destdir "$(realpath "$build")/root"
tar -C "$build/root" --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$time" -cf - boardmarked | gzip -9n > "$build/dist/$archive"
sed "s/@version@/$version/; s/@sha256@/$(sha256sum "$build/dist/$archive" | cut -d' ' -f1)/" packaging/install.sh > "$build/dist/install.sh"
ls -l "$build/dist"

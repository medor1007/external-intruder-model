#!/bin/sh
# Ubuntu 24.04, amd64. Заголовки Qt распаковываются только в папку проекта.
set -eu
cd "$(dirname "$0")/.."
base="$PWD/.deps"
mkdir -p "$base/debs"
cd "$base/debs"
apt-get download qmake6 qt6-base-dev qt6-base-dev-tools libqt6test6t64 libgl-dev libglx-dev libopengl-dev libglvnd-dev libegl-dev libvulkan-dev
for package in ./*.deb; do dpkg-deb -x "$package" "$base"; done
lib=lib/x86_64-linux-gnu
for component in Core Gui Widgets; do
    file="libQt6$component.so.6"
    test -f "/usr/$lib/$file" || { echo "Не найден $file в системе"; exit 1; }
    ln -sfn "/usr/$lib/$file" "$base/usr/$lib/$file"
done

#!/bin/sh
# Контейнер без сети. Содержимое домашнего каталога в него не передаётся.
set -eu
cd "$(dirname "$0")/.."
mode=${1:-run}
case "$mode" in
    run|test|smoke) ;;
    *) echo "Используйте run, test или smoke" >&2; exit 2 ;;
esac
build="$PWD/build"
test -x "$build/mvn" || { echo "Сначала соберите проект в build."; exit 1; }
umask 077
set -- bwrap --die-with-parent --unshare-all --new-session --clearenv \
    --ro-bind /usr /usr --symlink usr/lib /lib --symlink usr/lib64 /lib64 \
    --symlink usr/bin /bin --ro-bind /etc/fonts /etc/fonts \
    --ro-bind /etc/ld.so.cache /etc/ld.so.cache --proc /proc --dev /dev \
    --tmpfs /tmp --dir /home/mvn --perms 0700 --dir /run/mvn --setenv XDG_RUNTIME_DIR /run/mvn \
    --setenv LANG C.UTF-8 --setenv HOME /home/mvn --setenv PATH /usr/bin:/bin \
    --setenv XDG_DATA_HOME /data --ro-bind "$build/mvn" /app/mvn --chdir /app
if [ "$mode" = test ]; then
    scratch=$(mktemp -d)
    trap 'rm -rf -- "$scratch"' EXIT
    set -- "$@" --bind "$scratch" /work --setenv TMPDIR /work
    "$@" --setenv QT_QPA_PLATFORM offscreen \
        --ro-bind "$build/core_test" /app/core_test --ro-bind "$build/ui_test" /app/ui_test \
        -- /bin/sh -ec './core_test && ./ui_test'
    exit 0
fi
data="${MVN_CONTAINER_DIR:-$PWD/data}"
test ! -L "$data" || { echo "Ссылка вместо каталога данных."; exit 1; }
mkdir -p "$data"
set -- "$@" --bind "$data" /data
if [ "$mode" = smoke ]; then
    exec "$@" --setenv QT_QPA_PLATFORM offscreen -- /app/mvn
fi
socket="${XDG_RUNTIME_DIR:?}/${WAYLAND_DISPLAY:-wayland-0}"
test -S "$socket" || { echo "Для окна контейнера требуется сеанс Wayland."; exit 1; }
exec "$@" --ro-bind "$socket" /run/mvn/wayland-0 --setenv WAYLAND_DISPLAY wayland-0 \
    --setenv QT_QPA_PLATFORM wayland --setenv QT_WAYLAND_CLIENT_BUFFER_INTEGRATION shm --setenv QT_QUICK_BACKEND software --setenv LIBGL_ALWAYS_SOFTWARE 1 -- /app/mvn

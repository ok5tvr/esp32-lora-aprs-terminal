#!/usr/bin/env bash
# Run after PlatformIO has installed the Waveshare release dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
lvgl=$root/.pio/libdeps/waveshare-esp32-release/lvgl
test -f "$lvgl/lvgl.h" || { echo "Install waveshare-esp32-release dependencies first" >&2; exit 1; }
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT
cd "$build"
find "$lvgl/src" -name '*.c' -print0 | xargs -0 -P2 -n10 gcc -DLV_CONF_INCLUDE_SIMPLE -I"$root/include" -I"$lvgl" -c
g++ -std=c++17 -DLV_CONF_INCLUDE_SIMPLE -I"$root/include" -I"$root/src" -I"$lvgl" \
    "$root/tools/test_sstv_editor.cpp" "$root/src/ui/screens/sstv_editor.cpp" \
    "$root/src/app/localization.cpp" ./*.o -o test-editor
./test-editor

#!/bin/bash
# Builds the T-Boot bootloader with ESP-IDF v4.4.7 and copies it to
# bootloader/prebuilt/tboot_bootloader.bin (used by scripts/tboot_flash.py).
#
#   IDF_PATH=~/esp/esp-idf-v4.4.7 ./build.sh
#
# Uses the xtensa-esp32s3 toolchain installed by PlatformIO (same version
# esp-2021r2-patch5 that IDF 4.4 expects) unless one is already on PATH.
set -euo pipefail
cd "$(dirname "$0")"
: "${IDF_PATH:?set IDF_PATH to an ESP-IDF v4.4.7 checkout}"
export IDF_PATH
export IDF_SKIP_CHECK_SUBMODULES=1   # bootloader needs no submodule (wifi libs etc.)
export IDF_COMPONENT_MANAGER=0     # no managed components
if ! command -v xtensa-esp32s3-elf-gcc >/dev/null; then
    export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp32s3/bin:$PATH"
fi
PY="${TBOOT_PYTHON:-python3}"
cmake -S . -B build -G Ninja -DPYTHON="$PY" -DPYTHON_DEPS_CHECKED=1 -DIDF_TARGET=esp32s3
ninja -C build bootloader
mkdir -p prebuilt
cp build/bootloader/bootloader.bin prebuilt/tboot_bootloader.bin
echo "-> $(pwd)/prebuilt/tboot_bootloader.bin"

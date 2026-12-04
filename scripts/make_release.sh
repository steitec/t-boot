#!/bin/bash
# Builds the release images of a tag in a temporary worktree:
#   t-boot-<tag>-full.bin    bootloader + partition table + blank otadata + T-Boot, flash to 0x0
#   t-boot-<tag>-update.bin  T-Boot only, flash to 0x20000
#   SHA256SUMS
# Usage: scripts/make_release.sh v0.2.0 [outdir]   (then: gh release create v0.2.0 <outdir>/* ...)
set -euo pipefail
TAG=${1:?tag, e.g. v0.2.0}
OUT=$(realpath -m "${2:-release-$TAG}")
PIO=${PIO:-$HOME/.platformio/penv/bin/pio}
PY=${PY:-$HOME/.platformio/penv/bin/python}
ESPTOOL=$(ls "$HOME"/.platformio/packages/tool-esptoolpy/esptool.py)

WT=$(mktemp -d)
trap 'git worktree remove --force "$WT"' EXIT
git worktree add -q --detach "$WT" "$TAG"
[ "$(git -C "$WT" describe --tags --dirty)" = "$TAG" ] || { echo "$TAG is not an exact tag"; exit 1; }
(cd "$WT" && "$PIO" run)

B=$WT/.pio/build/t-deck
mkdir -p "$OUT"
"$PY" "$ESPTOOL" --chip esp32s3 merge_bin -o "$OUT/t-boot-$TAG-full.bin" \
    --flash_mode keep --flash_freq keep --flash_size 16MB \
    0x0 "$WT/bootloader/prebuilt/tboot_bootloader.bin" 0x8000 "$B/partitions.bin" \
    0xf000 "$B/otadata_blank.bin" 0x20000 "$B/firmware.bin"
cp "$B/firmware.bin" "$OUT/t-boot-$TAG-update.bin"
(cd "$OUT" && sha256sum t-boot-"$TAG"-*.bin > SHA256SUMS && cat SHA256SUMS)
echo "release files in $OUT"

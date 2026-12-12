#!/bin/bash
# Builds the release images of a tag in a temporary worktree:
#   t-boot-<tag>-full.bin        everything in one image for a first install, flash to 0x0
#   t-boot-<tag>-update.bin      T-Boot only, 0x20000; also the image for updates over WiFi
#   t-boot-<tag>-bootloader.bin  0x0      \
#   t-boot-<tag>-partitions.bin  0x8000    > with update.bin: update over USB that keeps everything
#   t-boot-<tag>-bootstate.bin   0x12000  /  (blank sector, makes the bootloader start the new T-Boot)
#   SHA256SUMS
# Usage: scripts/make_release.sh v0.3.0 [outdir]   (then: gh release create v0.3.0 <outdir>/* ...)
set -euo pipefail
TAG=${1:?tag, e.g. v0.3.0}
OUT=$(realpath -m "${2:-release-$TAG}")
PIO=${PIO:-$HOME/.platformio/penv/bin/pio}
PY=${PY:-$HOME/.platformio/penv/bin/python}
ESPTOOL=$(ls "$HOME"/.platformio/packages/tool-esptoolpy/esptool.py)

WT=$(mktemp -d)
trap 'git worktree remove --force "$WT"' EXIT
git worktree add -q --detach "$WT" "$TAG"
[ "$(git -C "$WT" describe --tags --dirty)" = "$TAG" ] || { echo "$TAG is not an exact tag"; exit 1; }
if grep -q '#define TBOOT_UPDATE_KEY ""' "$WT/include/update_key.h"; then
    echo "$TAG has no update key, its T-Boot could never update itself: run scripts/sign_update.py new-key, commit, tag again"
    exit 1
fi
(cd "$WT" && "$PIO" run)

B=$WT/.pio/build/t-deck
P=$OUT/t-boot-$TAG
mkdir -p "$OUT"
"$PY" "$ESPTOOL" --chip esp32s3 merge_bin -o "$P-full.bin" \
    --flash_mode keep --flash_freq keep --flash_size 16MB \
    0x0 "$WT/bootloader/prebuilt/tboot_bootloader.bin" 0x8000 "$B/partitions.bin" \
    0xf000 "$B/otadata_blank.bin" 0x12000 "$B/bootstate_blank.bin" 0x20000 "$B/firmware.bin"
cp "$B/firmware.bin" "$P-update.bin"
cp "$WT/bootloader/prebuilt/tboot_bootloader.bin" "$P-bootloader.bin"
cp "$B/partitions.bin" "$P-partitions.bin"
cp "$B/bootstate_blank.bin" "$P-bootstate.bin"
(cd "$OUT" && sha256sum t-boot-"$TAG"-*.bin > SHA256SUMS && cat SHA256SUMS)
echo "release files in $OUT"

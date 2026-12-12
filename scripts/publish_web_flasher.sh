#!/bin/bash
# Publishes a release to the gh-pages branch, served at https://steitec.github.io/t-boot/:
#   web flasher (web/index.html + ESP Web Tools manifests)
#   update.json, signed: from then on T-Boot >= 0.3.0 offers this version as an update over WiFi
# The images come from the GitHub release of the tag. Asks for the passphrase of the signing key.
# NOTES is what T-Boot shows before updating: plain ASCII, about 4 short lines.
# Usage: scripts/publish_web_flasher.sh v0.3.0 NOTES
# Trial without publishing: RELEASE_DIR=release-v0.3.0 SITE_DIR=/tmp/site scripts/publish_web_flasher.sh v0.3.0 NOTES
set -euo pipefail
TAG=${1:?tag, e.g. v0.3.0}
NOTES=$(realpath "${2:?file with the notes shown by T-Boot}")
VER=${TAG#v}
REPO=steitec/t-boot
BASE_URL=${BASE_URL:-https://steitec.github.io/t-boot}
KEY=${KEY:-$HOME/.config/t-boot/update-key.pem}
ROOT=$(git rev-parse --show-toplevel)
TMP=$(mktemp -d)
WT=
cleanup() {
    rm -rf "$TMP"
    if [ -n "$WT" ]; then git -C "$ROOT" worktree remove --force "$WT"; fi
}
trap cleanup EXIT

# Build the whole site first; nothing is touched if a step fails.
SITE=$TMP/site
mkdir "$SITE"
if [ -n "${RELEASE_DIR:-}" ]; then
    cp "$RELEASE_DIR"/t-boot-"$TAG"-*.bin "$RELEASE_DIR/SHA256SUMS" "$SITE"
else
    gh release download "$TAG" -R "$REPO" -D "$SITE" -p "t-boot-$TAG-*.bin" -p SHA256SUMS
fi
(cd "$SITE" && sha256sum -c SHA256SUMS)
sed "s/__VERSION__/$VER/" "$ROOT/web/index.html" > "$SITE/index.html"
curl -sSfL -o "$SITE/dashboard.png" https://raw.githubusercontent.com/wiki/steitec/t-boot/images/dashboard.png
touch "$SITE/.nojekyll"

# new_install_prompt_erase must be true: with false, ESP Web Tools erases the whole flash without asking.
manifest() {  # name, then pairs of file suffix and offset
    local name=$1 parts=""
    shift
    while [ $# -gt 0 ]; do
        [ -f "$SITE/t-boot-$TAG-$1.bin" ] || { echo "the release has no t-boot-$TAG-$1.bin"; exit 1; }
        parts+="${parts:+, }{ \"path\": \"t-boot-$TAG-$1.bin\", \"offset\": $(($2)) }"
        shift 2
    done
    cat > "$SITE/$name" <<JSON
{
  "name": "T-Boot",
  "version": "$VER",
  "new_install_prompt_erase": true,
  "new_install_improv_wait_time": 0,
  "builds": [
    { "chipFamily": "ESP32-S3", "parts": [ $parts ] }
  ]
}
JSON
}
manifest manifest-install.json full 0x0
manifest manifest-update.json bootloader 0x0 partitions 0x8000 bootstate 0x12000 update 0x20000

# Signed with the key that the T-Boot of this tag (and, unless it was changed, every older one) knows.
git -C "$ROOT" show "$TAG:include/update_key.h" > "$TMP/update_key.h"
"$ROOT/scripts/sign_update.py" --key "$KEY" --header "$TMP/update_key.h" sign "$SITE/t-boot-$TAG-update.bin" "$VER" \
    "$BASE_URL/t-boot-$TAG-update.bin" --notes-file "$NOTES" --out "$SITE/update.json"

if [ -n "${SITE_DIR:-}" ]; then
    mkdir -p "$SITE_DIR"
    cp -a "$SITE/." "$SITE_DIR"
    echo "trial: site in $SITE_DIR, nothing published"
    exit 0
fi

WT=$(mktemp -d)
git -C "$ROOT" fetch -q origin gh-pages
git -C "$ROOT" worktree add -q -B gh-pages "$WT" origin/gh-pages
git -C "$WT" rm -rqf --ignore-unmatch .
cp -a "$SITE/." "$WT"
git -C "$WT" add -A
git -C "$WT" commit -qm "Web flasher and update for T-Boot $VER"
git -C "$WT" push -q origin gh-pages
echo "published $TAG to gh-pages"

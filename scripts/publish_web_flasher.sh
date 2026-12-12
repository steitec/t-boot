#!/bin/bash
# Publishes the web flasher (web/index.html + ESP Web Tools manifests) for a release to the gh-pages branch,
# served at https://steitec.github.io/t-boot/. The images come from the GitHub release of the tag.
# Usage: scripts/publish_web_flasher.sh v0.1.0
set -euo pipefail
TAG=${1:?tag, e.g. v0.1.0}
VER=${TAG#v}
REPO=steitec/t-boot
ROOT=$(git rev-parse --show-toplevel)

WT=$(mktemp -d)
trap 'git -C "$ROOT" worktree remove --force "$WT"' EXIT
git -C "$ROOT" fetch -q origin gh-pages 2>/dev/null || true
if git -C "$ROOT" rev-parse -q --verify origin/gh-pages >/dev/null; then
    git -C "$ROOT" worktree add -q -B gh-pages "$WT" origin/gh-pages
else
    git -C "$ROOT" worktree add -q --detach "$WT"
    git -C "$WT" checkout -q --orphan gh-pages
fi
git -C "$WT" rm -rqf --ignore-unmatch .

gh release download "$TAG" -R "$REPO" -D "$WT" -p "t-boot-$TAG-*.bin" -p SHA256SUMS
(cd "$WT" && sha256sum -c SHA256SUMS)
sed "s/__VERSION__/$VER/" "$ROOT/web/index.html" > "$WT/index.html"
curl -sSfL -o "$WT/dashboard.png" https://raw.githubusercontent.com/wiki/steitec/t-boot/images/dashboard.png
touch "$WT/.nojekyll"

# new_install_prompt_erase must be true: with false, ESP Web Tools erases the whole flash without asking.
manifest() {  # name file offset
    cat > "$WT/$1" <<JSON
{
  "name": "T-Boot",
  "version": "$VER",
  "new_install_prompt_erase": true,
  "new_install_improv_wait_time": 0,
  "builds": [
    { "chipFamily": "ESP32-S3", "parts": [ { "path": "$2", "offset": $3 } ] }
  ]
}
JSON
}
manifest manifest-install.json "t-boot-$TAG-full.bin" 0
manifest manifest-update.json "t-boot-$TAG-update.bin" 131072

git -C "$WT" add -A
git -C "$WT" commit -qm "Web flasher for T-Boot $VER"
git -C "$WT" push -q origin gh-pages
echo "published $TAG to gh-pages"

#!/usr/bin/env python3
"""Add or update a firmware in the T-Boot catalog (github.com/steitec/t-boot-catalog).

Uploads the image as a release asset of the catalog repo (or, with --url, links an image
that is already hosted elsewhere), writes the entry with size and sha256 into
catalog.json, commits and pushes. An entry with the same id is replaced.

Example:
  scripts/catalog_add.py ~/meshtastic-2.8.3/firmware-t-deck-tft-2.8.3.65961e2.bin \\
      --id meshtastic-mui --name "Meshtastic (MUI)" --category Meshtastic \\
      --version 2.8.3 --description "LoRa mesh messenger with touch UI." \\
      --license GPL-3.0 --source https://github.com/meshtastic/firmware/tree/v2.8.3.65961e2

Needs git and the GitHub CLI (gh), logged in with push access to the catalog repo.
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys

REPO = "steitec/t-boot-catalog"


def run(*cmd, cwd=None):
    print("+", " ".join(cmd))
    subprocess.run(cmd, cwd=cwd, check=True)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image", help="firmware .bin (app image or merged image)")
    p.add_argument("--catalog-dir", default=os.path.expanduser("~/t-boot-catalog"),
                   help="local clone of the catalog repo (default: ~/t-boot-catalog)")
    p.add_argument("--id", required=True, help="stable id, e.g. meshtastic-mui")
    p.add_argument("--name", required=True)
    p.add_argument("--category", default="Other")
    p.add_argument("--version", required=True)
    p.add_argument("--description", default="")
    p.add_argument("--changelog", default="")
    p.add_argument("--license", default="", help="license of the firmware, for the release notes")
    p.add_argument("--source", default="", help="URL of the source code of this version")
    p.add_argument("--url", help="image is already hosted here: link it instead of uploading")
    p.add_argument("--no-push", action="store_true", help="write and commit catalog.json, do not push")
    a = p.parse_args()

    data = open(a.image, "rb").read()
    if not data or data[0] != 0xE9:
        sys.exit(f"{a.image}: not an ESP32 image (first byte is not 0xE9)")
    sha = hashlib.sha256(data).hexdigest()
    print(f"{a.image}: {len(data)} bytes, sha256 {sha}")

    catalog_path = os.path.join(a.catalog_dir, "catalog.json")
    run("git", "pull", "--ff-only", cwd=a.catalog_dir)

    url = a.url
    if not url:
        tag = f"{a.id}-{a.version}"
        asset = os.path.basename(a.image)
        notes = f"{a.name} {a.version} for the LilyGO T-Deck, unmodified build.\n"
        if a.license:
            notes += f"\nLicense: {a.license}"
        if a.source:
            notes += f"\nSource code: {a.source}"
        exists = subprocess.run(["gh", "release", "view", tag, "--repo", REPO],
                                capture_output=True).returncode == 0
        if exists:
            run("gh", "release", "upload", tag, a.image, "--clobber", "--repo", REPO)
        else:
            run("gh", "release", "create", tag, a.image, "--repo", REPO,
                "--title", f"{a.name} {a.version}", "--notes", notes)
        url = f"https://github.com/{REPO}/releases/download/{tag}/{asset}"

    with open(catalog_path) as f:
        catalog = json.load(f)
    entry = {
        "id": a.id,
        "name": a.name,
        "category": a.category,
        "description": a.description,
        "version": a.version,
        "size": len(data),
        "url": url,
        "sha256": sha,
        "changelog": a.changelog,
    }
    fw = [e for e in catalog.get("firmwares", []) if e.get("id") != a.id]
    fw.append(entry)
    fw.sort(key=lambda e: (e.get("category", ""), e.get("name", "")))
    catalog["firmwares"] = fw
    with open(catalog_path, "w") as f:
        json.dump(catalog, f, indent=2, ensure_ascii=False)
        f.write("\n")

    run("git", "add", "catalog.json", cwd=a.catalog_dir)
    run("git", "commit", "-m", f"{a.name} {a.version}", cwd=a.catalog_dir)
    if not a.no_push:
        run("git", "push", "origin", "main", cwd=a.catalog_dir)
        remotes = subprocess.run(["git", "remote"], cwd=a.catalog_dir, capture_output=True,
                                 text=True).stdout.split()
        if "nas" in remotes:
            run("git", "push", "nas", "main", cwd=a.catalog_dir)
        # Update the firmware list in the README and on the wiki page Online-Catalog (best effort).
        subprocess.run(["gh", "workflow", "run", "wiki-catalog.yml", "--repo", "steitec/t-boot"])
    print(f"done: {url}")


if __name__ == "__main__":
    main()

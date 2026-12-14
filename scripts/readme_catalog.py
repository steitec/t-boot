#!/usr/bin/env python3
"""Writes the catalog list into Markdown files, between the CATALOG markers.

Reads catalog.json from the local clone of steitec/t-boot-catalog (default ~/t-boot-catalog)
or, with --url, from the web. Updates README.md unless files are given; the workflow
.github/workflows/wiki-catalog.yml uses it to update the wiki page Online-Catalog.md.
Run it after scripts/catalog_add.py and commit README.md.

  scripts/readme_catalog.py [--catalog ~/t-boot-catalog/catalog.json | --url URL] [FILE ...]
"""
import argparse
import json
import os
import re
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BEGIN, END = "<!-- CATALOG:BEGIN -->", "<!-- CATALOG:END -->"
# Project links for entries whose image is hosted in the catalog repository itself.
LINKS = {
    "meshtastic-mui": "https://github.com/meshtastic/firmware",
    "meshtastic-text": "https://github.com/meshtastic/firmware",
    "rnode": "https://github.com/markqvist/RNode_Firmware",
    "bruce": "https://github.com/BruceDevices/firmware",
    "ghostesp": "https://github.com/GhostESP-Revival/GhostESP",
    "tactility": "https://github.com/TactilityProject/Tactility",
}
GITHUB_RELEASE = re.compile(r"^(https://github\.com/[^/]+/[^/]+)/releases/")


def project_link(f):
    """source field, else the GitHub project of the release the image comes from, else LINKS."""
    if f.get("source"):
        return f["source"]
    m = GITHUB_RELEASE.match(f.get("url", ""))
    if m and not m.group(1).endswith("/t-boot-catalog"):
        return m.group(1)
    return LINKS.get(f["id"])


def size(n):
    return f"{n / 1048576:.1f} MB" if n >= 1048576 else f"{round(n / 1024)} KB"


def table(firmwares):
    rows = ["| Firmware | Version | Size | Category | Description |", "|---|---|---|---|---|"]
    for f in firmwares:
        name = f["name"]
        link = project_link(f)
        if link:
            name = f"[{name}]({link})"
        desc = f.get("description", "").replace("|", "\\|")
        rows.append(f"| {name} | {f['version']} | {size(f['size'])} | {f.get('category', '')} | {desc} |")
    return "\n".join(rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--catalog", default=os.path.expanduser("~/t-boot-catalog/catalog.json"))
    ap.add_argument("--url")
    ap.add_argument("files", nargs="*", help="Markdown files to update (default: README.md)")
    a = ap.parse_args()
    if a.url:
        with urllib.request.urlopen(a.url) as r:
            cat = json.load(r)
    else:
        with open(a.catalog) as fh:
            cat = json.load(fh)
    for path in a.files or [os.path.join(ROOT, "README.md")]:
        with open(path) as fh:
            text = fh.read()
        if BEGIN not in text or END not in text:
            raise SystemExit(f"{path} has no {BEGIN} ... {END} markers")
        new = re.sub(re.escape(BEGIN) + ".*?" + re.escape(END),
                     lambda m: f"{BEGIN}\n{table(cat['firmwares'])}\n{END}", text, flags=re.S)
        with open(path, "w") as fh:
            fh.write(new)
        print(f"{os.path.basename(path)}: {len(cat['firmwares'])} firmwares")


if __name__ == "__main__":
    main()

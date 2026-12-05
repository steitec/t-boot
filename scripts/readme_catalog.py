#!/usr/bin/env python3
"""Writes the catalog list into README.md, between the CATALOG markers.

Reads catalog.json from the local clone of steitec/t-boot-catalog (default ~/t-boot-catalog)
or, with --url, from the web. Run it after scripts/catalog_add.py and commit README.md.

  scripts/readme_catalog.py [--catalog ~/t-boot-catalog/catalog.json | --url URL]
"""
import argparse
import json
import os
import re
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BEGIN, END = "<!-- CATALOG:BEGIN -->", "<!-- CATALOG:END -->"
LINKS = {"t-64": "https://github.com/steitec/t-64"}  # project links for entries without "source"


def size(n):
    return f"{n / 1048576:.1f} MB" if n >= 1048576 else f"{round(n / 1024)} KB"


def table(firmwares):
    rows = ["| Firmware | Version | Size | Category | Description |", "|---|---|---|---|---|"]
    for f in firmwares:
        name = f["name"]
        link = f.get("source") or LINKS.get(f["id"])
        if link:
            name = f"[{name}]({link})"
        desc = f.get("description", "").replace("|", "\\|")
        rows.append(f"| {name} | {f['version']} | {size(f['size'])} | {f.get('category', '')} | {desc} |")
    return "\n".join(rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--catalog", default=os.path.expanduser("~/t-boot-catalog/catalog.json"))
    ap.add_argument("--url")
    a = ap.parse_args()
    if a.url:
        with urllib.request.urlopen(a.url) as r:
            cat = json.load(r)
    else:
        with open(a.catalog) as fh:
            cat = json.load(fh)
    path = os.path.join(ROOT, "README.md")
    with open(path) as fh:
        readme = fh.read()
    if BEGIN not in readme or END not in readme:
        raise SystemExit(f"README.md has no {BEGIN} ... {END} markers")
    new = re.sub(re.escape(BEGIN) + ".*?" + re.escape(END),
                 lambda m: f"{BEGIN}\n{table(cat['firmwares'])}\n{END}", readme, flags=re.S)
    with open(path, "w") as fh:
        fh.write(new)
    print(f"README.md: {len(cat['firmwares'])} firmwares")


if __name__ == "__main__":
    main()

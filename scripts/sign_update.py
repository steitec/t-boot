#!/usr/bin/env python3
"""Key and signature for T-Boot updates (needs the openssl command).

  scripts/sign_update.py new-key                 once: creates the private key, asks for a passphrase
  scripts/sign_update.py sign IMAGE VERSION URL --notes-file NOTES --out update.json

The private key (default ~/.config/t-boot/update-key.pem) never belongs into the repository, a GitHub
secret or a log. Keep a copy in a password manager: without it, devices need one update over USB.
The public key goes into include/update_key.h; "sign" refuses a key that does not match it.
"""
import argparse
import base64
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "include", "update_key.h")
LAYOUT = 2           # updateinfo::kLayout
MAX_SIZE = 0x180000  # updateinfo::kMaxSize


def openssl(*args, data=None):
    r = subprocess.run(["openssl", *args], input=data, stdout=subprocess.PIPE)
    if r.returncode:
        sys.exit("openssl failed")
    return r.stdout


def signed_text(layout, version, size, sha256):
    """Must match updateinfo::signedText()."""
    return f"t-boot-update\n{layout}\n{version}\n{size}\n{sha256}\n".encode()


def header_key(path):
    m = re.search(r'#define TBOOT_UPDATE_KEY "([^"]*)"', open(path).read())
    return m.group(1) if m else ""


def new_key(a):
    if os.path.exists(a.key):
        sys.exit(f"{a.key} exists, not overwritten")
    os.makedirs(os.path.dirname(a.key), mode=0o700, exist_ok=True)
    os.umask(0o077)
    openssl("genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256", "-aes-256-cbc", "-out", a.key)
    print("Enter the passphrase once more to write the public key:", file=sys.stderr)
    pub = base64.b64encode(openssl("pkey", "-in", a.key, "-pubout", "-outform", "DER")).decode()
    text = open(a.header).read()
    text, n = re.subn(r'(#define TBOOT_UPDATE_KEY )"[^"]*"', lambda m: f'{m.group(1)}"{pub}"', text)
    if n != 1:
        sys.exit(f"{a.header}: no TBOOT_UPDATE_KEY")
    with open(a.header, "w") as f:
        f.write(text)
    print(f"private key: {a.key}\npublic key:  {a.header}")


def sign(a):
    image = open(a.image, "rb").read()
    if not re.fullmatch(r"\d+\.\d+\.\d+", a.version):
        sys.exit("VERSION must be like 0.3.1")
    if not a.url.startswith("https://"):
        sys.exit("URL must start with https://")
    if image[:1] != b"\xe9" or len(image) > MAX_SIZE:
        sys.exit("not a T-Boot image, or too large")
    if a.version.encode() not in image:
        sys.exit(f"the image does not contain version {a.version}")
    notes = open(a.notes_file, encoding="utf-8").read().strip() if a.notes_file else ""
    if not notes.isascii():
        sys.exit("the notes must be plain ASCII, the display font has nothing else")
    sha = hashlib.sha256(image).hexdigest()
    text = signed_text(LAYOUT, a.version, len(image), sha)
    with tempfile.TemporaryDirectory() as d:
        paths = {n: os.path.join(d, n) for n in ("text", "sig", "pub")}
        open(paths["text"], "wb").write(text)
        open(paths["pub"], "wb").write(base64.b64decode(header_key(a.header)))
        signature = openssl("dgst", "-sha256", "-sign", a.key, paths["text"])
        open(paths["sig"], "wb").write(signature)
        ok = subprocess.run(["openssl", "dgst", "-sha256", "-verify", paths["pub"], "-keyform", "DER",
                             "-signature", paths["sig"], paths["text"]], capture_output=True).returncode == 0
    if not ok:
        sys.exit(f"the key does not match {a.header}")
    info = {"layout": LAYOUT, "version": a.version, "size": len(image), "sha256": sha, "url": a.url,
            "notes": notes,
            "signature": base64.b64encode(signature).decode()}
    with open(a.out, "w") as f:
        json.dump(info, f, indent=2)
        f.write("\n")
    print(a.out)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--key", default=os.path.expanduser("~/.config/t-boot/update-key.pem"))
    p.add_argument("--header", default=HEADER)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("new-key").set_defaults(run=new_key)
    s = sub.add_parser("sign")
    s.add_argument("image")
    s.add_argument("version")
    s.add_argument("url")
    s.add_argument("--notes-file")
    s.add_argument("--out", default="update.json")
    s.set_defaults(run=sign)
    a = p.parse_args()
    a.run(a)


if __name__ == "__main__":
    main()

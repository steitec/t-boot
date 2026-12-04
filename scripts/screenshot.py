#!/usr/bin/env python3
"""Screenshot of the T-Boot UI over USB serial (needs pyserial, e.g. the PlatformIO Python).

  ~/.platformio/penv/bin/python scripts/screenshot.py out.png [--show N] [--cmd CMD ...] [--port /dev/ttyACM0]

--show N opens screen N first (0 Dashboard, 1 Catalog, 3 Slots, 4 Settings, 5 SD card; see ScreenId).
--cmd sends another console command first (e.g. dialog, theme; see src/ui/DebugConsole.h).
--wait S waits S seconds after the commands (slow screens, e.g. SD card); --scale N enlarges the PNG.
T-Boot sends the active screen (RGB565) and the top layer with status bar and dialogs (ARGB8888);
both are combined into one PNG.
"""
import argparse
import glob
import struct
import sys
import time
import zlib

import serial


def png(path, w, h, rgb):
    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def read_layers(s, timeout=15):
    layers, buf, end = {}, b"", time.time() + timeout
    while time.time() < end:
        buf += s.read(s.in_waiting or 1)
        while True:
            i = buf.find(b"\nSNAP")
            if i < 0:
                buf = buf[-16:]
                break
            j = buf.find(b"\n", i + 1)
            if j < 0:
                break
            head = buf[i + 1:j].decode(errors="replace").split()
            if head[0] == "SNAPEND":
                return layers
            if len(head) < 6:
                sys.exit("T-Boot: " + " ".join(head))
            name, w, h, stride, n = head[1], *map(int, head[2:])
            data = buf[j + 1:]
            while len(data) < n:
                data += s.read(n - len(data))
            layers[name] = (w, h, stride, data[:n])
            buf = data[n:]
    sys.exit("timeout")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("out")
    p.add_argument("--show", type=int)
    p.add_argument("--cmd", action="append", default=[])
    p.add_argument("--port")
    p.add_argument("--wait", type=float, default=0)
    p.add_argument("--scale", type=int, default=1)
    a = p.parse_args()
    port = a.port or sorted(glob.glob("/dev/ttyACM*"))[0]
    with serial.Serial(port, 115200, timeout=0.2) as s:
        cmds = ([f"show {a.show}"] if a.show is not None else []) + a.cmd
        for c in cmds:
            s.write(f"{c}\n".encode())
            time.sleep(1.2)
        time.sleep(a.wait)
        s.reset_input_buffer()
        s.write(b"shot\n")
        layers = read_layers(s)
    w, h, stride, scr = layers["screen"]
    tw, th, tstride, top = layers["top"]
    rgb = bytearray(w * h * 3)
    for y in range(h):
        for x in range(w):
            v = scr[y * stride + x * 2] | scr[y * stride + x * 2 + 1] << 8
            r, g, b = (v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3
            if y < th and x < tw:
                o = y * tstride + x * 4
                tb, tg, tr, ta = top[o:o + 4]
                r = (tr * ta + r * (255 - ta)) // 255
                g = (tg * ta + g * (255 - ta)) // 255
                b = (tb * ta + b * (255 - ta)) // 255
            k = (y * w + x) * 3
            rgb[k:k + 3] = bytes((r, g, b))
    k = a.scale
    if k > 1:
        rows = []
        for y in range(h):
            row = b"".join(bytes(rgb[(y * w + x) * 3:(y * w + x) * 3 + 3]) * k for x in range(w))
            rows.extend([row] * k)
        rgb, w, h = b"".join(rows), w * k, h * k
    png(a.out, w, h, bytes(rgb))
    print(a.out)


if __name__ == "__main__":
    main()

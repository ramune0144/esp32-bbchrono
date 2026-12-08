"""Generate the PWA icons (PNG) with no external library - PNG written through zlib.

run:  python tools/dev/make_icons.py
out:  web/icons/icon-192.png, web/icons/icon-512.png
art:  dark field + two light gates + a BB crossing them (20% margin so it is maskable)
"""
import os
import sys
import struct
import zlib

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

BG = (13, 17, 23)
GATE = (52, 211, 153)
BALL = (230, 237, 243)
TRAIL = (96, 165, 250)

def png(path, size, pixels):
    raw = bytearray()
    for y in range(size):
        raw.append(0)
        for x in range(size):
            raw += bytes(pixels[y][x])
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))
    ihdr = struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)
    out = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
           chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(out)

def render(size):
    s = size
    px = [[BG for _ in range(s)] for _ in range(s)]
    m = s * 0.2
    inner = s - 2 * m
    def put(x, y, col):
        xi, yi = int(x), int(y)
        if 0 <= xi < s and 0 <= yi < s:
            px[yi][xi] = col
    for gi, fx in ((0, 0.30), (1, 0.70)):
        x0 = m + inner * fx
        w = max(1.0, s * 0.035)
        for y in range(int(m + inner * 0.12), int(m + inner * 0.88)):
            for x in range(int(x0 - w / 2), int(x0 + w / 2) + 1):
                put(x, y, GATE)
    cy = m + inner * 0.5
    for x in range(int(m + inner * 0.04), int(m + inner * 0.46)):
        t = (x - (m + inner * 0.04)) / (inner * 0.42)
        th = max(1.0, s * 0.012 * (0.4 + t))
        for y in range(int(cy - th), int(cy + th) + 1):
            put(x, y, TRAIL)
    r = inner * 0.115
    bx = m + inner * 0.52
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(bx - r) - 1, int(bx + r) + 2):
            if (x - bx) ** 2 + (y - cy) ** 2 <= r * r:
                put(x, y, BALL)
    return px

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.normpath(os.path.join(here, "..", "..", "web", "icons"))
    if not os.path.isdir(out):
        os.makedirs(out)
    for size in (192, 512):
        png(os.path.join(out, "icon-%d.png" % size), size, render(size))
        print("wrote icon-%d.png" % size)

if __name__ == "__main__":
    main()

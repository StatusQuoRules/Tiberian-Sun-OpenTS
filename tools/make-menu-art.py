#!/usr/bin/env python3
"""V32: draws the main menu overlay textures in code (no game or EA art).
Writes ui/menu-scanlines.png, ui/menu-vignette.png, ui/menu-tibglow.png, ui/menu-steel.png."""
import math, os, struct, zlib, random

def png(path, w, h, pixel):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(bytes(max(0, min(255, int(c))) for c in pixel(x, y)))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(data)

out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ui")

# CRT-style scanlines: one dark line every 3 pixels.
png(os.path.join(out, "menu-scanlines.png"), 4, 3, lambda x, y: (0, 0, 0, 70 if y == 2 else 0))

# Dark vignette towards the edges.
def vignette(x, y, n=256):
    dx, dy = (x + .5) / n * 2 - 1, (y + .5) / n * 2 - 1
    d = min(1.0, math.hypot(dx * .9, dy))
    return (0, 0, 0, 235 * max(0.0, d - 0.35) / 0.65)
png(os.path.join(out, "menu-vignette.png"), 256, 256, vignette)

# Soft Tiberium-green glow blob.
def glow(x, y, n=256):
    dx, dy = (x + .5) / n * 2 - 1, (y + .5) / n * 2 - 1
    d = math.hypot(dx, dy)
    a = max(0.0, 1 - d) ** 2.2
    return (60, 255, 110, 150 * a)
png(os.path.join(out, "menu-tibglow.png"), 256, 256, glow)

# Brushed gunmetal tile for the frame.
random.seed(32)
rows = [random.uniform(-9, 9) for _ in range(64)]
def steel(x, y):
    v = 46 + rows[y] + random.uniform(-4, 4) + 6 * math.sin(x / 9.0)
    return (v, v + 3, v + 8, 255)
png(os.path.join(out, "menu-steel.png"), 128, 64, steel)
print("menu art written")

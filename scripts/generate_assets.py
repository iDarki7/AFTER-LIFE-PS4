#!/usr/bin/env python3
"""Generate original, seamless 256px material textures for the first city-district slice."""
import math
import os
import random
import struct

SIZE = 256
ROOT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "textures")


def noise(x, y, seed=0):
    # Periodic, repeatable fine grain; no external imaging packages are required.
    return (math.sin((x + seed * 13) * 12.9898 + (y + seed * 7) * 78.233) * 43758.5453) % 1.0


def material(name, color_fn):
    os.makedirs(ROOT, exist_ok=True)
    path = os.path.join(ROOT, name + ".bmp")
    row_stride = (SIZE * 3 + 3) & ~3
    pixels = bytearray()
    for y in range(SIZE):
        row = bytearray()
        for x in range(SIZE):
            rgb = color_fn(x, y)
            row.extend((max(0, min(255, int(rgb[2]))),
                        max(0, min(255, int(rgb[1]))),
                        max(0, min(255, int(rgb[0])))))
        row.extend(b"\0" * (row_stride - SIZE * 3))
        pixels.extend(row)
    file_size = 54 + len(pixels)
    with open(path, "wb") as out:
        out.write(b"BM")
        out.write(struct.pack("<IHHI", file_size, 0, 0, 54))
        out.write(struct.pack("<IiiHHIIiiII", 40, SIZE, SIZE, 1, 24, 0,
                              len(pixels), 2835, 2835, 0, 0))
        out.write(pixels)


def grain(x, y, strength=8, seed=0):
    return (noise(x, y, seed) - 0.5) * strength + math.sin(x * 0.27 + y * 0.11) * strength * 0.12


def asphalt(x, y):
    n = grain(x, y, 18, 2) + grain(x // 3, y // 3, 8, 4)
    speck = 13 if noise(x // 2, y // 2, 7) > 0.992 else 0
    return (49 + n + speck, 53 + n + speck, 56 + n + speck)


def paving(x, y):
    # Large stone slabs, slight seams, worn aggregate and edge variation.
    gx, gy = x % 64, y % 64
    seam = gx < 3 or gy < 3
    n = grain(x, y, 11, 5)
    if seam:
        return (77 + n * 0.35, 82 + n * 0.35, 84 + n * 0.35)
    edge = min(gx, gy, 63 - gx, 63 - gy)
    shade = -max(0, 7 - edge) * 0.6
    return (139 + n + shade, 137 + n + shade, 129 + n + shade)


def brick(x, y):
    row = y // 32
    shift = 32 if row & 1 else 0
    bx = (x + shift) % 64
    mortar = (bx < 3 or y % 32 < 3)
    if mortar:
        n = grain(x, y, 8, 9)
        return (105 + n, 102 + n, 94 + n)
    n = grain(x, y, 14, 10)
    weather = math.sin(x * 0.045) * 2 + math.sin(y * 0.08) * 2
    return (145 + n + weather, 82 + n * 0.72 + weather, 59 + n * 0.60 + weather)


def limestone(x, y):
    n = grain(x, y, 9, 13)
    seam = y % 64 < 2 or x % 96 < 1
    if seam:
        return (119 + n, 121 + n, 120 + n)
    stain = math.sin(x * 0.027 + y * 0.013) * 3 + math.cos(y * 0.05) * 2
    return (184 + n + stain, 179 + n + stain, 165 + n + stain)


def glass(x, y):
    n = grain(x, y, 7, 15)
    reflection = 16 * (0.5 + 0.5 * math.sin((x + y * 0.42) * 0.027))
    return (43 + n + reflection, 77 + n + reflection, 94 + n + reflection)


def metal(x, y):
    n = grain(x, y, 12, 19)
    scratches = 10 if (x + int(noise(y, 1, 2) * 4)) % 53 == 0 else 0
    return (70 + n + scratches, 77 + n + scratches, 80 + n + scratches)


def wood(x, y):
    wave = math.sin(y * 0.21 + math.sin(x * 0.05) * 2) * 8
    n = grain(x, y, 7, 23)
    return (125 + wave + n, 79 + wave * 0.72 + n, 48 + wave * 0.45 + n)


def shirt(x, y):
    n = grain(x, y, 5, 29)
    weave = 3 if (x + y) % 4 == 0 else 0
    return (48 + n + weave, 65 + n + weave, 81 + n + weave)


def trousers(x, y):
    n = grain(x, y, 7, 31)
    seam = 13 if x % 80 < 2 else 0
    return (64 + n + seam, 73 + n + seam, 82 + n + seam)


def shoes(x, y):
    n = grain(x, y, 7, 33)
    return (43 + n, 42 + n, 39 + n)


def skin(x, y):
    n = grain(x, y, 5, 35)
    blush = math.sin(y * 0.04) * 2
    return (184 + n + blush, 127 + n + blush, 91 + n + blush)


def foliage(x, y):
    wave = math.sin(x * 0.08) * 4 + math.cos(y * 0.07) * 4
    n = grain(x, y, 18, 37)
    fleck = 16 if noise(x // 3, y // 3, 1) > 0.80 else 0
    return (46 + wave + n + fleck, 88 + wave * 1.2 + n + fleck,
            51 + wave * 0.5 + n + fleck * 0.6)


def roadpaint(x, y):
    n = grain(x, y, 10, 39)
    edge = min(x % 32, y % 32)
    worn = -10 if edge < 2 else 0
    return (219 + n + worn, 211 + n + worn, 180 + n + worn)


def sign(x, y):
    n = grain(x, y, 7, 41)
    stripe = math.sin(y * 0.035) > 0.96
    if stripe:
        return (196 + n, 155 + n, 76 + n)
    return (38 + n, 79 + n, 103 + n)


for name, fn in [
    ("asphalt", asphalt), ("paving", paving), ("brick", brick),
    ("limestone", limestone), ("glass", glass), ("metal", metal),
    ("wood", wood), ("shirt", shirt), ("trousers", trousers),
    ("shoes", shoes), ("skin", skin), ("foliage", foliage),
    ("roadpaint", roadpaint), ("sign", sign),
]:
    material(name, fn)

print("Generated 14 original 256x256 city material textures in", ROOT)

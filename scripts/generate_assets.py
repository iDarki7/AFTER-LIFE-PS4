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


def tile_noise(x, y, cell, seed):
    """Smooth, deterministic value noise that wraps exactly at the 256px tile edge."""
    cells = SIZE // cell
    fx, fy = x / cell, y / cell
    ix, iy = math.floor(fx), math.floor(fy)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)

    def value(px, py):
        # Integer hash with an explicit periodic lattice; all scales divide SIZE.
        n = ((px % cells) * 0x45d9f3b) ^ ((py % cells) * 0x119de1f3) ^ (seed * 0x3449)
        n = (n ^ (n >> 16)) * 0x45d9f3b
        n = (n ^ (n >> 16)) & 0xffffffff
        return (n / 0xffffffff) * 2.0 - 1.0

    a = value(ix, iy) * (1 - tx) + value(ix + 1, iy) * tx
    b = value(ix, iy + 1) * (1 - tx) + value(ix + 1, iy + 1) * tx
    return a * (1 - ty) + b * ty


def asphalt(x, y):
    # Fine aggregate over broad, subtle wear and a few darker repair patches.
    broad = tile_noise(x, y, 64, 2) * 5 + tile_noise(x, y, 32, 11) * 2.6
    aggregate = tile_noise(x, y, 4, 7) * 4.0 + tile_noise(x, y, 2, 19) * 2.0
    patch = -5.0 if tile_noise(x, y, 32, 23) < -0.58 else 0.0
    n = broad + aggregate + grain(x, y, 4, 2) + patch
    speck = 10 if tile_noise(x, y, 2, 31) > 0.965 else 0
    return (48 + n + speck, 51 + n + speck, 53 + n + speck)


def paving(x, y):
    # Large cut-stone slabs with a recessed joint, bevel, and per-slab mineral variation.
    gx, gy = x % 64, y % 64
    tile_x, tile_y = x // 64, y // 64
    seam = gx < 3 or gy < 3
    edge = min(gx, gy, 63 - gx, 63 - gy)
    slab_tone = tile_noise(tile_x * 64 + 21, tile_y * 64 + 37, 64, 5) * 5
    stone = tile_noise(x, y, 16, 13) * 3 + tile_noise(x, y, 8, 17) * 1.6
    grain_detail = tile_noise(x, y, 2, 29) * 2 + grain(x, y, 5, 5)
    if seam:
        mortar = grain_detail * 0.25
        return (76 + mortar, 79 + mortar, 80 + mortar)
    bevel = -max(0, 7 - edge) * 0.72
    n = slab_tone + stone + grain_detail + bevel
    return (139 + n, 137 + n, 130 + n)


def brick(x, y):
    row = y // 32
    shift = 32 if row & 1 else 0
    bx = (x + shift) % 64
    local_y = y % 32
    mortar = bx < 3 or local_y < 3
    if mortar:
        n = tile_noise(x, y, 8, 9) * 2 + grain(x, y, 4, 9)
        return (103 + n, 100 + n, 93 + n)
    brick_index = (x + shift) // 64
    brick_tone = tile_noise(brick_index * 64 + 29, row * 32 + 11, 64, 33) * 8
    edge = min(bx, 63 - bx, local_y, 31 - local_y)
    bevel = -max(0, 5 - edge) * 0.72
    pores = tile_noise(x, y, 4, 10) * 5 + tile_noise(x, y, 16, 21) * 3
    n = brick_tone + bevel + pores + grain(x, y, 5, 10)
    return (145 + n, 82 + n * 0.72, 59 + n * 0.60)


def limestone(x, y):
    # Running-bond ashlar courses, gentle mineral mottling and downward weathering.
    row = y // 64
    shift = 32 if row & 1 else 0
    bx = (x + shift) % 64
    by = y % 64
    seam = by < 2 or bx < 2
    n = tile_noise(x, y, 32, 13) * 3.8 + tile_noise(x, y, 8, 27) * 1.4
    streak = (0.5 + 0.5 * math.sin((x + 9 * math.sin(y * math.pi / 128)) * math.pi / 32))
    weather = -3.2 * streak * (0.5 + 0.5 * math.sin(y * math.pi / 64))
    if seam:
        return (119 + n * 0.35, 121 + n * 0.35, 119 + n * 0.35)
    edge = min(bx, 63 - bx, by, 63 - by)
    bevel = -max(0, 4 - edge) * 0.55
    value = n + weather + bevel + grain(x, y, 4, 13)
    return (184 + value, 179 + value, 165 + value)


def glass(x, y):
    n = tile_noise(x, y, 16, 15) * 2.2 + grain(x, y, 3, 15)
    # Broad, soft sky reflections and narrow vertical glints suggest real glazing.
    band = 0.5 + 0.5 * math.sin(2 * math.pi * (x + 13 * math.sin(y * math.pi / 128)) / SIZE)
    vertical_glint = max(0.0, 1.0 - abs((x % 96) - 19) / 8.0)
    reflection = 7.0 + band * 13.0 + vertical_glint * 9.0
    return (39 + n + reflection * 0.48, 71 + n + reflection * 0.78,
            87 + n + reflection)


def metal(x, y):
    n = grain(x, y, 12, 19)
    scratches = 10 if (x + int(noise(y, 1, 2) * 4)) % 53 == 0 else 0
    return (70 + n + scratches, 77 + n + scratches, 80 + n + scratches)


def wood(x, y):
    wave = math.sin(y * 0.21 + math.sin(x * 0.05) * 2) * 8
    n = grain(x, y, 7, 23)
    return (125 + wave + n, 79 + wave * 0.72 + n, 48 + wave * 0.45 + n)


def shirt(x, y):
    # Deep navy woven jacket cloth with subtle grain and stitched panel seams.
    n = tile_noise(x, y, 16, 29) * 3.5 + tile_noise(x, y, 4, 37) * 1.8 + grain(x, y, 3, 29)
    weave = 2.0 if (x + y) % 4 == 0 else -0.5
    seam = -4.0 if x % 128 < 2 else 0.0
    return (43 + n + weave + seam, 58 + n + weave + seam,
            75 + n + weave + seam)


def trousers(x, y):
    # Charcoal denim-like weave with a restrained double-stitch line.
    n = tile_noise(x, y, 16, 31) * 3.8 + tile_noise(x, y, 4, 41) * 2 + grain(x, y, 4, 31)
    weave = 1.6 if (x - y) % 5 == 0 else 0.0
    seam = 9 if x % 96 in (0, 1, 94, 95) else 0
    return (59 + n + weave + seam, 66 + n + weave + seam,
            74 + n + weave + seam)


def shoes(x, y):
    n = tile_noise(x, y, 16, 33) * 3 + tile_noise(x, y, 4, 43) * 1.5 + grain(x, y, 3, 33)
    welt = 5 if y % 64 < 3 else 0
    return (39 + n + welt, 38 + n + welt, 36 + n + welt)


def skin(x, y):
    n = tile_noise(x, y, 16, 35) * 1.8 + tile_noise(x, y, 4, 45) * 1.1 + grain(x, y, 2, 35)
    blush = math.sin(2 * math.pi * y / SIZE) * 1.5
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

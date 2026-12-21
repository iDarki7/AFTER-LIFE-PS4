#!/usr/bin/env python3
"""Generate the small, deterministic 512x512 Phase 01 package icon."""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path

SIZE = 512


def rect(pixels: bytearray, x: int, y: int, width: int, height: int, color: tuple[int, int, int]) -> None:
    left = max(0, x)
    top = max(0, y)
    right = min(SIZE, x + width)
    bottom = min(SIZE, y + height)
    if left >= right or top >= bottom:
        return
    row = bytes(color) * (right - left)
    for row_y in range(top, bottom):
        start = (row_y * SIZE + left) * 3
        pixels[start : start + len(row)] = row


def line(pixels: bytearray, x0: int, y0: int, x1: int, y1: int, color: tuple[int, int, int], thickness: int) -> None:
    dx = abs(x1 - x0)
    sx = 1 if x0 < x1 else -1
    dy = -abs(y1 - y0)
    sy = 1 if y0 < y1 else -1
    error = dx + dy
    while True:
        rect(pixels, x0 - thickness // 2, y0 - thickness // 2, thickness, thickness, color)
        if x0 == x1 and y0 == y1:
            break
        doubled = 2 * error
        if doubled >= dy:
            error += dy
            x0 += sx
        if doubled <= dx:
            error += dx
            y0 += sy


def chunk(kind: bytes, data: bytes) -> bytes:
    payload = kind + data
    return struct.pack(">I", len(data)) + payload + struct.pack(">I", zlib.crc32(payload) & 0xFFFFFFFF)


def make_png() -> bytes:
    pixels = bytearray(SIZE * SIZE * 3)
    for y in range(SIZE):
        amount = y / (SIZE - 1)
        color = (int(10 + amount * 9), int(14 + amount * 10), int(25 + amount * 13))
        rect(pixels, 0, y, SIZE, 1, color)

    # A low, angular skyline frames the title mark.
    buildings = [
        (0, 342, 78, 170), (66, 286, 70, 226), (128, 322, 74, 190),
        (194, 258, 92, 254), (278, 309, 70, 203), (340, 276, 83, 236),
        (414, 326, 98, 186),
    ]
    for index, (x, y, width, height) in enumerate(buildings):
        rect(pixels, x, y, width, height, (21 + index * 2, 27 + index, 43 + index * 2))
        for window_y in range(y + 18, SIZE - 24, 28):
            for window_x in range(x + 12, min(x + width - 8, SIZE), 22):
                rect(pixels, window_x, window_y, 5, 9, (50, 68, 91))
    rect(pixels, 0, 496, SIZE, 16, (12, 16, 27))

    # Neon A / afterlife mark.
    rose = (238, 79, 121)
    amber = (255, 177, 126)
    line(pixels, 166, 282, 253, 103, rose, 23)
    line(pixels, 253, 103, 345, 282, amber, 23)
    line(pixels, 204, 216, 306, 216, (234, 124, 143), 19)
    rect(pixels, 242, 286, 22, 24, amber)
    return pixels


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    pixels = make_png()
    raw = b"".join(b"\x00" + pixels[row * SIZE * 3 : (row + 1) * SIZE * 3] for row in range(SIZE))
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, level=9))
        + chunk(b"IEND", b"")
    )
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(png)


if __name__ == "__main__":
    main()

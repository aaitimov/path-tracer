#!/usr/bin/env python3
"""Generates scenes/wood.png: the grain of a wooden desk top, for scenes/sunlit-room.gltf.

Usage: scripts/make_wood_texture.py scenes/wood.png

The image is 512 x 256 texels, for a desk top twice as wide as it is deep: the grain runs along its
width (u), as on a plank. The rings of a log cut lengthwise show as stripes of light early wood and
darker late wood; smooth noise bends them and fine streaks run along them. Plain Python, no packages:
the noise is value noise on a grid, and the PNG is written with zlib.
"""

import math
import struct
import sys
import zlib

WIDTH, HEIGHT = 512, 256
LIGHT = (0.80, 0.60, 0.40)  # early wood, sRGB in [0, 1]
DARK = (0.52, 0.33, 0.18)  # late wood


def lattice(ix, iy, seed):
    """A pseudo-random value in [0, 1) for a grid point (an integer hash)."""
    h = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFFFF) / float(1 << 24)


def noise(x, y, seed):
    """Smooth value noise: the grid's values, blended with a smoothstep."""
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    sx, sy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    top = lattice(ix, iy, seed) * (1 - sx) + lattice(ix + 1, iy, seed) * sx
    bottom = lattice(ix, iy + 1, seed) * (1 - sx) + lattice(ix + 1, iy + 1, seed) * sx
    return top * (1 - sy) + bottom * sy


def wood(u, v):
    """The colour at (u, v) in [0, 1]^2, as sRGB in [0, 1]."""
    # Distance across the rings: mostly v, bent by large, slow noise along the plank and by finer
    # wobbles, so the rings are uneven.
    across = v * 10.0 + 2.2 * noise(u * 1.6, v * 2.0, 1) + 0.35 * noise(u * 7.0, v * 5.0, 2)
    ring = math.floor(across)
    rings = across - ring
    # Late wood: a band at the end of each ring that darkens slowly and ends sharply, darker in some
    # rings than others.
    late = max(0.0, (rings - 0.55) / 0.45) ** 3 * (0.55 + 0.45 * lattice(ring, 0, 4))
    # Fine streaks: noise stretched along the grain.
    streak = noise(u * 5.0, v * 220.0, 3) - 0.5
    shade = 1.0 + 0.14 * streak + 0.06 * (noise(u * 2.0, v * 2.0, 5) - 0.5)
    return tuple(min(1.0, (l * (1 - late) + d * late) * shade) for l, d in zip(LIGHT, DARK))


def png(width, height, rows):
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    raw = b"".join(b"\0" + bytes(row) for row in rows)
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)  # 8-bit RGB
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    rows = []
    for y in range(HEIGHT):
        v = 1.0 - (y + 0.5) / HEIGHT  # row 0 is the top of the image, at v = 1
        row = []
        for x in range(WIDTH):
            row.extend(round(255 * c) for c in wood((x + 0.5) / WIDTH, v))
        rows.append(row)
    with open(sys.argv[1], "wb") as out:
        out.write(png(WIDTH, HEIGHT, rows))


if __name__ == "__main__":
    main()

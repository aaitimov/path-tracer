#!/usr/bin/env python3
"""Generates scenes/grass.png: a lawn seen from a few metres up, for the grass outside the sunlit room.

Usage: scripts/make_grass_texture.py scenes/grass.png

The image is 512 x 512 texels and tiles: the grass repeats it every 8 m in both directions
(scripts/make_sunlit_room.py), so every noise below is periodic over the image. From the room the
blades are far smaller than a pixel, so what shows is how the colour varies: clumps a few tens of
centimetres across, lighter and darker, some patches drier and more yellow, and fine speckle from
the blades and the shadows between them. Plain Python, no packages: periodic value noise, and the
PNG is written with zlib.
"""

import math
import struct
import sys
import zlib

SIZE = 512
GREEN = (0.34, 0.45, 0.22)  # healthy grass, sRGB in [0, 1]; a lawn reflects about 10-20%
DRY = (0.50, 0.49, 0.31)  # drier, yellower grass
SHADOW = (0.17, 0.24, 0.11)  # the shade between blades


def lattice(ix, iy, period, seed):
    """A pseudo-random value in [0, 1) for a grid point, repeating every `period` points."""
    ix, iy = ix % period, iy % period
    h = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFFFF) / float(1 << 24)


def noise(u, v, period, seed):
    """Smooth value noise over [0, 1)^2 with `period` cells across, so it tiles."""
    x, y = u * period, v * period
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    sx, sy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    top = lattice(ix, iy, period, seed) * (1 - sx) + lattice(ix + 1, iy, period, seed) * sx
    bottom = lattice(ix, iy + 1, period, seed) * (1 - sx) + lattice(ix + 1, iy + 1, period, seed) * sx
    return top * (1 - sy) + bottom * sy


def mix(a, b, t):
    return tuple(x * (1 - t) + y * t for x, y in zip(a, b))


def grass(u, v, x, y):
    """The colour of texel (x, y), at (u, v) in [0, 1)^2, as sRGB in [0, 1]."""
    # Dry patches: large, soft areas (the tile is 8 m: 3 cells are about 2.7 m).
    dry = max(0.0, noise(u, v, 3, 1) * 0.7 + noise(u, v, 7, 2) * 0.3 - 0.45) / 0.55
    colour = mix(GREEN, DRY, 0.7 * dry * dry)
    # Clumps: lighter and darker areas of a few tens of centimetres. Gentle, since a strong pattern
    # makes the repeats show far away.
    clump = noise(u, v, 23, 3) * 0.5 + noise(u, v, 53, 4) * 0.5
    # Blades and the gaps between them: a value per texel (about 16 mm), slightly smoothed.
    blade = lattice(x, y, SIZE, 5) * 0.6 + noise(u, v, 256, 6) * 0.4
    shade = 0.88 + 0.24 * clump
    colour = mix(SHADOW, colour, min(1.0, 0.35 + 0.8 * blade))
    return tuple(min(1.0, c * shade) for c in colour)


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
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            row.extend(round(255 * c) for c in grass((x + 0.5) / SIZE, (y + 0.5) / SIZE, x, y))
        rows.append(row)
    with open(sys.argv[1], "wb") as out:
        out.write(png(SIZE, SIZE, rows))


if __name__ == "__main__":
    main()

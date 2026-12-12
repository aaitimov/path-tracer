#!/usr/bin/env python3
"""Generates the sunlit room: scenes/sunlit-room.gltf, -morning.gltf, -sunset.gltf and -night.gltf
(one room at four times of day) and the geometry they share, scenes/sunlit-room.bin.

Usage: scripts/make_sunlit_room.py

Units are metres, y is up (docs/conventions.md). The room spans x -2..2, y 0..2.7, z 0..4 inside;
the walls and the ceiling are WALL thick, outside that (whole boxes: the faces where boxes meet, or
lie on the floor or under the ceiling, are inside the walls, where no ray reaches them). The floor
is a single quad, reaching under the walls. The window is an opening through the back
wall (z = 4), x -0.8..0.8, y 1..2.2, double glazed: two panes (quads of a thin-glass material) GAP
apart in the middle of the opening. The desk stands in front of it. Outside, the ground is a large
quad of grass 1 cm below the floor. The walls end at y = 0, so the floor is what closes the gap
between the walls and the ground: keep it covering the whole room, or light gets in under them.

The desk top has texture coordinates for its wood (scenes/wood.png, from scripts/make_wood_texture.py):
the top spans the whole image, u along its width and v along its depth, and the edges take a strip
of it at the same scale. The grass has a lawn texture (scenes/grass.png, from
scripts/make_grass_texture.py) that repeats every GRASS_TILE metres.

A desk lamp stands on the desk: a round base, a stem, and a shade open at the top and the bottom
around a bulb. The shade is a single surface of translucent fabric: it lets half the light that is
not reflected by its surface through, diffusely (KHR_materials_diffuse_transmission), so it glows
and lights the room softly, as a real lampshade does. The bulb glows only at night.

The times of day differ only in the sun (the moon at night), the sky and whether the lamp is on
(TIMES); tests/scenes_test.cpp checks that the four files stay the same room.
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gltf_writer  # noqa: E402

ROOM = (-2.0, 2.0, 0.0, 2.7, 0.0, 4.0)  # x0, x1, y0, y1, z0, z1
WINDOW = (-0.8, 0.8, 1.0, 2.2)  # x0, x1, y0, y1, in the back wall
DESK_TOP = (-0.7, 0.7, 0.72, 0.76, 3.1, 3.8)  # a box: x0, x1, y0, y1, z0, z1
LEG = 0.05  # legs are LEG x LEG, under the corners of the top
WALL = 0.15  # thickness of the walls and the ceiling
GAP = 0.02  # between the two panes of the window
LAMP = (0.42, 3.55)  # x, z of the lamp's stem on the desk
BULB = 0.03  # the bulb's radius
SIDES = 48  # around the lamp's round parts

vertices = []
uvs = []  # one per vertex: (u, v), or None for a vertex without texture coordinates
groups = {}


def quad(group, a, b, c, d, uv=None):
    """A flat quad from four corners in order around it (as two triangles). `uv`, if given, maps a
    corner to its texture coordinates."""
    base = len(vertices) + 1
    corners = [a, b, c, d]
    vertices.extend(corners)
    uvs.extend(uv(p) if uv else None for p in corners)
    groups.setdefault(group, []).append((base, base + 1, base + 2, base + 3))


def box(group, x0, x1, y0, y1, z0, z1, textured=False):
    """The six faces of an axis-aligned box. If `textured`, the top and bottom span the whole
    texture (u along x, v along z) and the sides take strips of it at the same scale."""
    w, d = x1 - x0, z1 - z0

    def planar(i, j):  # u from coordinate i, v from coordinate j (0 x, 1 y, 2 z)
        starts, sizes = (x0, y0, z0), (w, d, d)
        if not textured:
            return None
        return lambda p: ((p[i] - starts[i]) / (w if i != 1 else d), (p[j] - starts[j]) / sizes[j])

    quad(group, (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), planar(0, 1))  # front
    quad(group, (x0, y0, z1), (x0, y1, z1), (x1, y1, z1), (x1, y0, z1), planar(0, 1))  # back
    quad(group, (x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1), planar(2, 1))  # left
    quad(group, (x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0), planar(2, 1))  # right
    quad(group, (x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1), planar(0, 2))  # top
    quad(group, (x0, y0, z0), (x0, y0, z1), (x1, y0, z1), (x1, y0, z0), planar(0, 2))  # bottom


x0, x1, y0, y1, z0, z1 = ROOM
wx0, wx1, wy0, wy1 = WINDOW
t = WALL
# The floor reaches under the walls, so no light gets in below them.
quad("floor", (x0 - t, y0, z0 - t), (x1 + t, y0, z0 - t), (x1 + t, y0, z1 + t), (x0 - t, y0, z1 + t))
box("ceiling", x0 - t, x1 + t, y1, y1 + t, z0 - t, z1 + t)
box("walls", x0 - t, x1 + t, y0, y1, z0 - t, z0)  # front, behind the camera
box("walls", x0 - t, x0, y0, y1, z0, z1)  # left
box("walls", x1, x1 + t, y0, y1, z0, z1)  # right
# The back wall, around the window: left and right of it full height, below and above it between.
# The sides of these boxes that face the opening are its reveals.
box("walls", x0 - t, wx0, y0, y1, z1, z1 + t)
box("walls", wx1, x1 + t, y0, y1, z1, z1 + t)
box("walls", wx0, wx1, y0, wy0, z1, z1 + t)
box("walls", wx0, wx1, wy1, y1, z1, z1 + t)
for z in (z1 + t / 2 - GAP / 2, z1 + t / 2 + GAP / 2):
    quad("window", (wx0, wy0, z), (wx1, wy0, z), (wx1, wy1, z), (wx0, wy1, z))

dx0, dx1, dy0, dy1, dz0, dz1 = DESK_TOP
box("desk", dx0, dx1, dy0, dy1, dz0, dz1, textured=True)
for lx in (dx0, dx1 - LEG):
    for lz in (dz0, dz1 - LEG):
        box("legs", lx, lx + LEG, 0.0, dy0, lz, lz + LEG)

# The lamp, with normals (round parts are smooth): group -> (positions, normals, indices).
lamp = {}


def add(group, positions, normals, indices):
    p, n, i = lamp.setdefault(group, ([], [], []))
    base = len(p)
    p.extend(positions)
    n.extend(normals)
    i.extend(base + k for k in indices)


def ring(radius, y, slope=0.0):
    """Points around the lamp's axis at height y, and their normals (tilted up by `slope`)."""
    lx, lz = LAMP
    points, normals = [], []
    for k in range(SIDES + 1):  # the last repeats the first
        a = 2 * math.pi * k / SIDES
        c, s = math.cos(a), math.sin(a)
        points.append((lx + radius * c, y, lz + radius * s))
        normals.append(gltf_writer.normalize((c, slope, s)))
    return points, normals


def band(group, r0, y0, r1, y1):
    """The side of a cone from radius r0 at y0 to r1 at y1, facing out."""
    slope = (r0 - r1) / (y1 - y0)
    bottom, normals = ring(r0, y0, slope)
    top, _ = ring(r1, y1, slope)
    indices = []
    for k in range(SIDES):
        a, b, c, d = k, k + 1, SIDES + 1 + k + 1, SIDES + 1 + k  # bottom, bottom, top, top
        indices += [a, d, c, a, c, b]
    add(group, bottom + top, normals + normals, indices)


def disc(group, radius, y):
    """A flat disc facing up."""
    points, _ = ring(radius, y)
    lx, lz = LAMP
    centre = len(points)
    indices = []
    for k in range(SIDES):
        indices += [centre, k + 1, k]
    add(group, points + [(lx, y, lz)], [(0.0, 1.0, 0.0)] * (len(points) + 1), indices)


desk_top = DESK_TOP[3]
band("lamp", 0.07, desk_top, 0.07, desk_top + 0.02)  # the base
disc("lamp", 0.07, desk_top + 0.02)
band("lamp", 0.008, desk_top + 0.02, 0.008, desk_top + 0.3)  # the stem, up to the bulb
bulb_y = desk_top + 0.3 + BULB
points, faces = gltf_writer.icosphere(3)
add("bulb", [(LAMP[0] + BULB * x, bulb_y + BULB * y, LAMP[1] + BULB * z) for x, y, z in points],
    points, [i for face in faces for i in face])
band("shade", 0.13, desk_top + 0.24, 0.06, desk_top + 0.44)

GRASS_TILE = 8.0  # metres of lawn per repeat of scenes/grass.png
quad("grass", (-500.0, -0.01, -500.0), (-500.0, -0.01, 500.0), (500.0, -0.01, 500.0),
     (500.0, -0.01, -500.0), uv=lambda p: (p[0] / GRASS_TILE, p[2] / GRASS_TILE))

MATERIALS = {
    "walls": {"color": [0.8, 0.78, 0.74]},
    "floor": {"color": [0.45, 0.42, 0.4]},
    "ceiling": {"color": [0.85, 0.85, 0.85]},
    "desk": {"texture": "wood.png"},
    "legs": {"color": [0.4, 0.26, 0.15]},
    "window": {"color": [0.95, 0.98, 0.96], "thin-glass": 1.5},
    "grass": {"texture": "grass.png"},
    "lamp": {"color": [0.05, 0.05, 0.05], "metallic": 1, "roughness": 0.3},
    "shade": {"color": [0.85, 0.8, 0.7], "transmission": 0.5, "transmission-color": [1.0, 0.9, 0.75]},
    "bulb": {"color": [0.9, 0.9, 0.9]},
}
BULB_GLOW = [150.0, 105.0, 55.0]  # the bulb's emission when the lamp is on: a warm white

# name: the sun (where it is, its irradiance and colour), the sky (horizon, zenith), and whether
# the lamp is on.
TIMES = {
    "sunlit-room": ([-0.25, 1.2, 1.0], 8, [1.0, 0.96, 0.9], [0.5, 0.65, 0.9], [0.12, 0.25, 0.7],
                    False),
    "sunlit-room-morning": ([-0.45, 0.42, 1.0], 6, [1.0, 0.85, 0.65], [0.62, 0.68, 0.82],
                            [0.15, 0.27, 0.65], False),
    "sunlit-room-sunset": ([0.45, 0.38, 1.0], 5, [1.0, 0.5, 0.22], [0.8, 0.45, 0.25],
                           [0.08, 0.12, 0.3], False),
    # The moon: a few hundred thousand times dimmer than the sun in reality, much less here so that
    # its light still shows next to the lamp.
    "sunlit-room-night": ([0.3, 0.9, 1.0], 0.15, [0.65, 0.75, 1.0], [0.012, 0.016, 0.03],
                          [0.002, 0.003, 0.009], True),
}


def material(gltf, name, textures, lamp_on=False):
    spec = MATERIALS[name]
    m = {"name": name,
         "pbrMetallicRoughness": {"baseColorFactor": spec.get("color", [1, 1, 1]) + [1],
                                  "metallicFactor": spec.get("metallic", 0),
                                  "roughnessFactor": spec.get("roughness", 1)}}
    if name == "bulb" and lamp_on:
        glow = gltf_writer.emission(BULB_GLOW)
        m["emissiveFactor"] = glow["emissiveFactor"]
        m.update({"extensions": glow["extensions"]} if "extensions" in glow else {})
    if "thin-glass" in spec:
        m["pbrMetallicRoughness"]["roughnessFactor"] = 0
        m["extensions"] = {"KHR_materials_transmission": {"transmissionFactor": 1},
                           "KHR_materials_ior": {"ior": spec["thin-glass"]}}
    elif "metallic" not in spec:
        m.setdefault("extensions", {})["KHR_materials_specular"] = {"specularFactor": 0}  # diffuse
    if "transmission" in spec:
        m["extensions"]["KHR_materials_diffuse_transmission"] = {
            "diffuseTransmissionFactor": spec["transmission"],
            "diffuseTransmissionColorFactor": spec["transmission-color"]}
    if "texture" in spec:
        if spec["texture"] not in textures:
            textures[spec["texture"]] = gltf.image(spec["texture"])
        m["pbrMetallicRoughness"]["baseColorTexture"] = {"index": textures[spec["texture"]]}
    return gltf.material(m)


def write(directory):
    for name, (towards, irradiance, color, horizon, zenith, lamp_on) in TIMES.items():
        gltf = gltf_writer.Gltf()
        room = gltf.buffer("sunlit-room.bin")
        textures = {}
        primitives = []
        for group, faces in groups.items():
            textured = any(uvs[i - 1] is not None for face in faces for i in face)
            positions, coordinates, indices = [], [], []
            for face in faces:
                base = len(positions)
                for i in face:
                    positions.append(vertices[i - 1])
                    if textured:
                        u, v = uvs[i - 1]
                        coordinates.append((u, 1.0 - v))  # glTF's v runs down the image
                indices += [base, base + 1, base + 2, base, base + 2, base + 3]
            primitives.append(gltf.primitive(room, material(gltf, group, textures), positions,
                                             indices, uvs=coordinates if textured else None))
        for group, (positions, normals, indices) in lamp.items():
            primitives.append(gltf.primitive(room, material(gltf, group, textures, lamp_on),
                                             positions, indices, normals=normals))
        gltf.node({"mesh": gltf.mesh(primitives, "sunlit-room")})
        gltf.camera([0.9, 1.5, 0.4], [-0.1, 1.0, 4.0], [0, 1, 0], 60)
        gltf.sun(towards, irradiance, color)
        gltf.sky(horizon, zenith)
        files = gltf.write(os.path.join(directory, name + ".gltf"))
        for uri, data in files.items():
            with open(os.path.join(directory, uri), "wb") as f:
                f.write(data)


write(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes"))

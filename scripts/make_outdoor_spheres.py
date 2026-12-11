#!/usr/bin/env python3
"""Generates scenes/outdoor-spheres.gltf: three spheres on a grey ground, lit only by an environment
map, scenes/sky.hdr (Poly Haven's "Kloofendal 48d Partly Cloudy (Pure Sky)", by Greg Zaal and
Jarod Guest, CC0, shrunk to 512 x 256 from the 1k file by averaging 2 x 2 texels). The map has the
sun in it, so this is the scene where sampling the environment map matters most.

Usage: scripts/make_outdoor_spheres.py

Units are metres, y is up. The spheres, 1 m across, stand on the ground (y = 0) in a row along x:
matt blue paint, rough gold, and glass. The ground is a 200 m square of matt grey.
"""

import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gltf_writer  # noqa: E402

SUBDIVISIONS = 4  # 20 * 4^4 = 5120 triangles per sphere
RADIUS = 0.5
ROTATION = 200.0  # degrees: puts the sun to the left of the camera, behind the spheres


def icosphere(subdivisions):
    """Unit-sphere positions and triangles (counter-clockwise from outside)."""
    t = (1.0 + math.sqrt(5.0)) / 2.0
    points = [gltf_writer.normalize(p) for p in
              [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t),
               (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4),
             (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8),
             (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(subdivisions):
        middles = {}

        def middle(a, b):
            key = (min(a, b), max(a, b))
            if key not in middles:
                points.append(gltf_writer.normalize(
                    [(p + q) / 2 for p, q in zip(points[a], points[b])]))
                middles[key] = len(points) - 1
            return middles[key]

        new_faces = []
        for a, b, c in faces:
            ab, bc, ca = middle(a, b), middle(b, c), middle(c, a)
            new_faces += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = new_faces
    return points, faces


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    gltf = gltf_writer.Gltf()
    buffer = gltf.buffer("outdoor-spheres.bin")

    size = 100.0
    ground = gltf.material({"name": "ground", "pbrMetallicRoughness": {
        "baseColorFactor": [0.4, 0.4, 0.4, 1], "metallicFactor": 0, "roughnessFactor": 1},
        "extensions": {"KHR_materials_specular": {"specularFactor": 0}}})
    gltf.node({"mesh": gltf.mesh([gltf.primitive(
        buffer, ground, [(-size, 0, -size), (-size, 0, size), (size, 0, size), (size, 0, -size)],
        [0, 1, 2, 0, 2, 3], normals=[(0, 1, 0)] * 4)], "ground")})

    points, faces = icosphere(SUBDIVISIONS)
    sphere = gltf.geometry(buffer, [[c * RADIUS for c in p] for p in points],
                           [i for f in faces for i in f], normals=points)
    materials = [
        {"name": "blue paint", "pbrMetallicRoughness": {
            "baseColorFactor": [0.1, 0.25, 0.7, 1], "metallicFactor": 0, "roughnessFactor": 0.5}},
        {"name": "gold", "pbrMetallicRoughness": {
            "baseColorFactor": [1.0, 0.78, 0.34, 1], "metallicFactor": 1, "roughnessFactor": 0.25}},
        {"name": "glass", "pbrMetallicRoughness": {
            "baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0, "roughnessFactor": 0},
         "extensions": {"KHR_materials_transmission": {"transmissionFactor": 1},
                        "KHR_materials_volume": {"thicknessFactor": 1},
                        "KHR_materials_ior": {"ior": 1.5}}},
    ]
    for i, material in enumerate(materials):
        gltf.node({"mesh": gltf.mesh([gltf.with_material(sphere, gltf.material(material))],
                                     material["name"]),
                   "translation": [(i - 1) * 1.25, RADIUS, 0]})

    gltf.camera((0.6, 1.0, 4.2), (0, 0.45, 0), (0, 1, 0), 32)
    gltf.environment("sky.hdr", 1.0, ROTATION)
    for uri, data in gltf.write(os.path.join(root, "outdoor-spheres.gltf")).items():
        with open(os.path.join(root, uri), "wb") as out:
            out.write(data)


main()

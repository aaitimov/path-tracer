#!/usr/bin/env python3
"""Converts the Cornell box scenes from this renderer's old JSON format to glTF, once (#117).

Usage: scripts/convert_json_scenes.py scenes/cornell*.json

Each scenes/NAME.json becomes scenes/NAME.gltf. Inline triangles are embedded in the .gltf; the
teapot (from teapot.obj, with the scene's scale and offset applied and smooth normals worked out
as the old loader did) goes into scenes/teapot.bin and spheres become a unit sphere from
scenes/sphere.bin placed by their nodes, so that scenes share them. Materials map onto glTF's as
the glTF loader reads them back (docs/scene-format.md, "glTF files").
"""

import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gltf_writer  # noqa: E402

SPHERE_LEVELS = 5  # subdivisions of an icosahedron: 20480 triangles, edges under 1/20 of the radius


def f32(x):
    """x rounded to a 32-bit float, as the renderer stores it."""
    return struct.unpack("<f", struct.pack("<f", x))[0]


def material(gltf, spec, textures):
    kind = spec["type"]
    color = list(spec.get("color", [1, 1, 1]))
    m = {"pbrMetallicRoughness": {"baseColorFactor": color + [1]}, "extensions": {}}
    pbr = m["pbrMetallicRoughness"]
    if kind == "diffuse":
        pbr.update(metallicFactor=0, roughnessFactor=1)
        m["extensions"]["KHR_materials_specular"] = {"specularFactor": 0}
    elif kind == "mirror":
        pbr.update(metallicFactor=1, roughnessFactor=0)
    elif kind == "glossy":
        pbr.update(metallicFactor=1, roughnessFactor=spec["roughness"])
    elif kind == "plastic":
        pbr.update(metallicFactor=0, roughnessFactor=spec["roughness"])
    elif kind in ("glass", "thin-glass"):
        pbr.update(metallicFactor=0, roughnessFactor=0)
        m["extensions"]["KHR_materials_transmission"] = {"transmissionFactor": 1}
        m["extensions"]["KHR_materials_ior"] = {"ior": spec.get("ior", 1.5)}
        if kind == "glass":
            m["extensions"]["KHR_materials_volume"] = {"thicknessFactor": 1}
    else:
        raise ValueError("unknown material type " + kind)
    if "texture" in spec:
        name = spec["texture"]
        if name not in textures:
            textures[name] = gltf.image(name)
        pbr["baseColorTexture"] = {"index": textures[name]}
    if "emission" in spec and max(spec["emission"]) > 0:
        glow = gltf_writer.emission(spec["emission"])
        m["emissiveFactor"] = glow["emissiveFactor"]
        m["extensions"].update(glow.get("extensions", {}))
    if not m["extensions"]:
        del m["extensions"]
    return gltf.material(m)


def read_obj(path):
    """Positions and triangles (fans of faces) of an OBJ without normals or texture coordinates."""
    positions, triangles = [], []
    with open(path) as f:
        for line in f:
            parts = line.split()
            if not parts:
                continue
            if parts[0] == "v":
                positions.append(tuple(float(c) for c in parts[1:4]))
            elif parts[0] == "f":
                corners = [int(p.split("/")[0]) - 1 for p in parts[1:]]
                for i in range(1, len(corners) - 1):
                    triangles.append((corners[0], corners[i], corners[i + 1]))
    return positions, triangles


def sub(a, b):
    return [x - y for x, y in zip(a, b)]


def smooth_normals(positions, triangles):
    """The old loader's normals: at each position, the face normals of the triangles that share
    it, each weighted by its angle there."""
    sums = [[0.0, 0.0, 0.0] for _ in positions]
    for tri in triangles:
        p = [positions[i] for i in tri]
        n = gltf_writer.cross(sub(p[1], p[0]), sub(p[2], p[0]))
        length = math.sqrt(sum(c * c for c in n))
        if length == 0:
            continue
        n = [c / length for c in n]
        for v in range(3):
            a = gltf_writer.normalize(sub(p[(v + 1) % 3], p[v]))
            b = gltf_writer.normalize(sub(p[(v + 2) % 3], p[v]))
            angle = math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)))))
            for k in range(3):
                sums[tri[v]][k] += n[k] * angle
    return [gltf_writer.normalize(s) if any(s) else [0.0, 1.0, 0.0] for s in sums]


def icosphere(levels):
    t = (1 + math.sqrt(5)) / 2
    positions = [gltf_writer.normalize(p) for p in [
        (-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t),
        (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4),
             (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8),
             (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(levels):
        middle = {}

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in middle:
                positions.append(gltf_writer.normalize(
                    [(x + y) / 2 for x, y in zip(positions[a], positions[b])]))
                middle[key] = len(positions) - 1
            return middle[key]

        finer = []
        for a, b, c in faces:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            finer += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = finer
    return positions, faces


def convert(path):
    with open(path) as f:
        scene = json.load(f)
    directory = os.path.dirname(path)
    gltf = gltf_writer.Gltf()
    embedded = gltf.buffer()
    files = {}
    textures = {}
    materials = {name: material(gltf, spec, textures)
                 for name, spec in scene["materials"].items()}
    c = scene["camera"]
    gltf.camera(c["position"], c["target"], c.get("up", [0, 1, 0]), c.get("fov", 40))
    for mesh in scene.get("meshes", []):
        if "triangles" in mesh:
            positions = [tuple(p) for tri in mesh["triangles"] for p in tri]
            primitive = gltf.primitive(embedded, materials[mesh["material"]], positions,
                                       list(range(len(positions))))
            gltf.node({"mesh": gltf.mesh([primitive])})
        else:
            assert mesh["obj"] == "teapot.obj" and mesh.get("smooth"), mesh
            positions, triangles = read_obj(os.path.join(directory, mesh["obj"]))
            scale, offset = mesh["scale"], mesh["translate"]
            # As the old loader did it: in 32-bit floats, scaled, then offset.
            positions = [tuple(f32(f32(f32(p[k]) * f32(scale)) + f32(offset[k])) for k in range(3))
                         for p in positions]
            normals = smooth_normals(positions, triangles)
            teapot = gltf.buffer("teapot.bin")
            primitive = gltf.primitive(teapot, materials[mesh["material"]], positions,
                                       [i for tri in triangles for i in tri], normals=normals)
            gltf.node({"mesh": gltf.mesh([primitive], "teapot")})
    if scene.get("spheres"):
        positions, faces = icosphere(SPHERE_LEVELS)
        geometry = gltf.geometry(gltf.buffer("sphere.bin"), positions,
                                 [i for face in faces for i in face], normals=positions)
        by_material = {}
        for s in scene["spheres"]:
            name = s["material"]
            if name not in by_material:
                by_material[name] = gltf.mesh([gltf.with_material(geometry, materials[name])],
                                              "sphere")
            gltf.node({"mesh": by_material[name], "translation": list(s["center"]),
                       "scale": [s["radius"]] * 3})
    for light in scene.get("lights", []):
        raise ValueError("lights: not in the Cornell scenes")
    if "sky" in scene:
        gltf.sky(scene["sky"]["horizon"], scene["sky"]["zenith"])
    out = os.path.splitext(path)[0] + ".gltf"
    files.update(gltf.write(out))
    for uri, data in files.items():
        with open(os.path.join(directory, uri), "wb") as f:
            f.write(data)
    print(out, ", ".join(sorted(files)))


if __name__ == "__main__":
    for p in sys.argv[1:]:
        convert(p)

"""A small glTF 2.0 writer for this repository's scenes (scripts/make_sunlit_room.py and friends).

It builds the JSON of a .gltf file and its binary data: meshes from positions, optional normals and
texture coordinates and triangle indices; materials as glTF dictionaries; nodes with cameras and
lights (KHR_lights_punctual); and the scene's extras, where this renderer reads its sky or
environment map (docs/scene-format.md, "glTF files"). Binary data goes into a .bin file next to the .gltf, or, for a
small file, into the .gltf itself as base64.
"""

import base64
import json
import math
import struct

FLOAT = 5126
UNSIGNED_SHORT = 5123
UNSIGNED_INT = 5125
ARRAY_BUFFER = 34962
ELEMENT_ARRAY_BUFFER = 34963


def normalize(v):
    n = math.sqrt(sum(c * c for c in v))
    return [c / n for c in v]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def look_rotation(forward, up):
    """The rotation (a quaternion x, y, z, w) that turns a glTF camera or light, which looks down
    its -z axis with +y up, to look along `forward` with `up` as near its +y as possible."""
    z = normalize([-c for c in forward])  # the node's +z points backwards
    x = normalize(cross(up, z))
    y = cross(z, x)
    # Columns x, y, z of the rotation matrix, to a quaternion (Shepperd's method).
    m = [[x[0], y[0], z[0]], [x[1], y[1], z[1]], [x[2], y[2], z[2]]]
    trace = m[0][0] + m[1][1] + m[2][2]
    if trace > 0:
        s = math.sqrt(trace + 1.0) * 2
        q = [(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, 0.25 * s]
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = math.sqrt(1.0 + m[0][0] - m[1][1] - m[2][2]) * 2
        q = [0.25 * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s]
    elif m[1][1] > m[2][2]:
        s = math.sqrt(1.0 + m[1][1] - m[0][0] - m[2][2]) * 2
        q = [(m[0][1] + m[1][0]) / s, 0.25 * s, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s]
    else:
        s = math.sqrt(1.0 + m[2][2] - m[0][0] - m[1][1]) * 2
        q = [(m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, 0.25 * s, (m[1][0] - m[0][1]) / s]
    return normalize(q)


class Buffer:
    """Binary data for one glTF buffer, stored in `uri` (a .bin file, relative to the .gltf), or
    embedded as base64 if `uri` is None."""

    def __init__(self, uri=None):
        self.uri = uri
        self.data = bytearray()

    def append(self, data):
        while len(self.data) % 4:
            self.data.append(0)
        offset = len(self.data)
        self.data += data
        return offset


class Gltf:
    def __init__(self):
        self.json = {"asset": {"version": "2.0", "generator": "path-tracer scripts/gltf_writer.py"},
                     "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [],
                     "materials": [], "accessors": [], "bufferViews": [], "buffers": []}
        self._buffers = []
        self._extensions = set()

    def buffer(self, uri=None):
        buffer = Buffer(uri)
        self._buffers.append(buffer)
        return buffer

    def _accessor(self, buffer, data, component, count, kind, target, minmax=None):
        view = {"buffer": self._buffers.index(buffer), "byteOffset": buffer.append(data),
                "byteLength": len(data), "target": target}
        self.json["bufferViews"].append(view)
        accessor = {"bufferView": len(self.json["bufferViews"]) - 1, "componentType": component,
                    "count": count, "type": kind}
        if minmax:
            accessor["min"], accessor["max"] = minmax
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def primitive(self, buffer, material, positions, indices, normals=None, uvs=None):
        """A triangle primitive: lists of (x, y, z) positions and normals, (u, v) texture
        coordinates in glTF's convention (v down the image), and indices, three per triangle."""
        return self.with_material(self.geometry(buffer, positions, indices, normals, uvs),
                                  material)

    @staticmethod
    def with_material(geometry, material):
        """A primitive of `geometry` (from geometry()) in `material`: several can share it."""
        return dict(geometry, material=material)

    def geometry(self, buffer, positions, indices, normals=None, uvs=None):
        """The data of a triangle primitive, without its material, stored once in `buffer`."""
        attributes = {"POSITION": self._accessor(
            buffer, b"".join(struct.pack("<3f", *p) for p in positions), FLOAT, len(positions),
            "VEC3", ARRAY_BUFFER,
            ([min(p[i] for p in positions) for i in range(3)],
             [max(p[i] for p in positions) for i in range(3)]))}
        if normals is not None:
            attributes["NORMAL"] = self._accessor(
                buffer, b"".join(struct.pack("<3f", *n) for n in normals), FLOAT, len(normals),
                "VEC3", ARRAY_BUFFER)
        if uvs is not None:
            attributes["TEXCOORD_0"] = self._accessor(
                buffer, b"".join(struct.pack("<2f", *t) for t in uvs), FLOAT, len(uvs), "VEC2",
                ARRAY_BUFFER)
        wide = len(positions) > 65535
        index_data = b"".join(struct.pack("<I" if wide else "<H", i) for i in indices)
        primitive = {"attributes": attributes,
                     "indices": self._accessor(buffer, index_data,
                                               UNSIGNED_INT if wide else UNSIGNED_SHORT,
                                               len(indices), "SCALAR", ELEMENT_ARRAY_BUFFER)}
        return primitive

    def mesh(self, primitives, name=None):
        mesh = {"primitives": primitives}
        if name:
            mesh["name"] = name
        self.json["meshes"].append(mesh)
        return len(self.json["meshes"]) - 1

    def material(self, material):
        for extension in material.get("extensions", {}):
            self._extensions.add(extension)
        self.json["materials"].append(material)
        return len(self.json["materials"]) - 1

    def node(self, node):
        self.json["nodes"].append(node)
        index = len(self.json["nodes"]) - 1
        self.json["scenes"][0]["nodes"].append(index)
        return index

    def camera(self, position, target, up, fov_degrees):
        """A perspective camera at `position` looking at `target`, which it keeps in its node's
        extras as the point the viewer orbits around."""
        self.json.setdefault("cameras", []).append(
            {"type": "perspective",
             "perspective": {"yfov": math.radians(fov_degrees), "znear": 0.01}})
        forward = [t - p for t, p in zip(target, position)]
        if math.sqrt(sum(c * c for c in cross(up, forward))) < 1e-6 * math.sqrt(
                sum(c * c for c in forward)):
            raise ValueError("camera: the view direction is parallel to up; give another up")
        return self.node({"camera": len(self.json["cameras"]) - 1, "translation": list(position),
                          "rotation": look_rotation(forward, up),
                          "extras": {"target": list(target)}})

    def _light(self, light, node):
        self._extensions.add("KHR_lights_punctual")
        lights = self.json.setdefault("extensions", {}).setdefault(
            "KHR_lights_punctual", {"lights": []})["lights"]
        lights.append(light)
        node["extensions"] = {"KHR_lights_punctual": {"light": len(lights) - 1}}
        return self.node(node)

    def point_light(self, position, intensity, color):
        return self._light({"type": "point", "intensity": intensity, "color": list(color)},
                           {"translation": list(position)})

    def sun(self, towards, irradiance, color):
        """A directional light coming from the direction `towards` (it shines the other way)."""
        down = [-c for c in towards]
        up = [0.0, 1.0, 0.0] if abs(normalize(down)[1]) < 0.99 else [0.0, 0.0, 1.0]
        return self._light({"type": "directional", "intensity": irradiance, "color": list(color)},
                           {"rotation": look_rotation(down, up)})

    def sky(self, horizon, zenith):
        self.json["scenes"][0]["extras"] = {"sky": {"horizon": list(horizon),
                                                    "zenith": list(zenith)}}

    def environment(self, image, intensity=1.0, rotation=0.0):
        """An environment map (a Radiance .hdr file, `image` relative to the .gltf) that lights the
        scene in place of the sky; rotation in degrees, to the left."""
        self.json["scenes"][0]["extras"] = {"environment": {
            "image": image, "intensity": intensity, "rotation": rotation}}

    def image(self, uri):
        self.json.setdefault("images", []).append({"uri": uri})
        self.json.setdefault("textures", []).append({"source": len(self.json["images"]) - 1})
        return len(self.json["textures"]) - 1

    def write(self, path):
        """Writes the .gltf to `path`, and returns {uri: bytes} for the .bin files it refers to
        (the caller writes those, next to it)."""
        files = {}
        self.json["buffers"] = []
        for buffer in self._buffers:
            if buffer.uri is None:
                uri = "data:application/octet-stream;base64," + base64.b64encode(
                    bytes(buffer.data)).decode()
            else:
                uri = buffer.uri
                files[uri] = bytes(buffer.data)
            self.json["buffers"].append({"byteLength": len(buffer.data), "uri": uri})
        if self._extensions:
            self.json["extensionsUsed"] = sorted(self._extensions)
        # glTF allows no empty top-level arrays.
        for key in [k for k, v in self.json.items() if isinstance(v, list) and not v]:
            del self.json[key]
        with open(path, "w") as out:
            json.dump(self.json, out, indent=1)
            out.write("\n")
        return files


def icosphere(subdivisions):
    """Unit-sphere positions and triangles (counter-clockwise from outside)."""
    t = (1.0 + math.sqrt(5.0)) / 2.0
    points = [normalize(p) for p in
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
                points.append(normalize(
                    [(p + q) / 2 for p, q in zip(points[a], points[b])]))
                middles[key] = len(points) - 1
            return middles[key]

        new_faces = []
        for a, b, c in faces:
            ab, bc, ca = middle(a, b), middle(b, c), middle(c, a)
            new_faces += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = new_faces
    return points, faces


def emission(rgb):
    """glTF's emissiveFactor is at most 1: a brighter emission as a factor and a strength
    (KHR_materials_emissive_strength)."""
    strength = max(rgb)
    if strength <= 1.0:
        return {"emissiveFactor": list(rgb)}
    return {"emissiveFactor": [c / strength for c in rgb],
            "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": strength}}}

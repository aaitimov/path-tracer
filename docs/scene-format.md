# Scene file format

A scene is one JSON object. Render it with `path-tracer --scene path/to/scene.json`. Examples are in `scenes/`. The image size, sample
count and seed come from the command line, not from the file. Unknown keys are errors, so a typo is caught
instead of ignored. Every error names the file and the place in it (for example `room.json: spheres[1].material`).

Vectors and colours are arrays of 3 numbers. Colour components must not be negative.

```json
{
  "camera": {"position": [278, 273, -800], "target": [278, 273, 0], "up": [0, 1, 0], "fov": 39.5},
  "materials": {
    "white":  {"type": "diffuse", "color": [1, 1, 1]},
    "mirror": {"type": "mirror", "color": [0.95, 0.95, 0.95]}
  },
  "spheres": [{"center": [135, 55, 115], "radius": 55, "material": "mirror"}],
  "meshes": [
    {"obj": "box.obj", "material": "white", "scale": 100, "translate": [0, 0, 200]},
    {"triangles": [[[0, 0, 0], [556, 0, 0], [556, 0, 559]]], "material": "white"}
  ],
  "lights": [
    {"type": "area", "emission": [10, 10, 10], "triangles": [[[343, 548.8, 332], [213, 548.8, 332], [213, 548.8, 227]]]},
    {"type": "point", "position": [278, 500, 279], "color": [1, 1, 1], "intensity": 90000}
  ]
}
```

## Keys

- `camera` (required): `position`, `target`, `up` (default `[0, 1, 0]`), `fov` (vertical, degrees, in (0, 180), default 40).
- `materials`: name to `{type, color}`. `type` is required: `diffuse` (matt, scatters light equally in all directions), `mirror`
  (a perfect mirror), `glossy` (a rough metal: a blurred reflection) or `plastic` (a diffuse base under a glossy coat). `glossy`
  and `plastic` also need `roughness` in (0, 1]: small is a sharp reflection and 1 is very blurred (for `plastic` it is the
  roughness of the coat). `color` is the share of the light the surface reflects, per channel (a mirror with `[1, 1, 1]` loses
  none; for `glossy` it is the reflectance when looking straight at the surface, and it rises towards 1 at grazing angles; for
  `plastic` it is the colour of the base, and the coat's highlight is white). Examples:
  `{"type": "glossy", "color": [0.9, 0.7, 0.3], "roughness": 0.2}`, `{"type": "plastic", "color": [0.8, 0.1, 0.1], "roughness": 0.15}`.
- `spheres`: `center`, `radius` (> 0), `material` (a name from `materials`).
- `meshes`: either `obj` (a path, relative to the scene file) or `triangles` (a list of `[a, b, c]` vertex triples), plus `material`.
  An `obj` mesh may also have `materials`, a map from the material names the OBJ file gives with `usemtl` to scene material names
  (`"materials": {"wall": "white", "door": "wood"}`). Faces whose name is not in the map, and faces before any `usemtl`, use `material`,
  which is then optional: it is an error if such faces exist and there is no default. A name in the map that the OBJ does not use is an
  error that lists the names it does use. The `.mtl` file named by `mtllib` is never read.
  Optional `scale` (a number, or `[x, y, z]`) and `translate` are applied in that order. Winding does not matter; surfaces are two-sided.
- `lights` (at least one is required), each with a `type`:
  - `area`: a mesh (`obj` or `triangles`, with `scale` and `translate`) that emits `emission` on the side its normal faces.
    The light emits toward the side from which its vertices appear counter-clockwise, so wind a ceiling light to face down; a light wound the wrong way leaves the scene dark.
  - `point`: `position`, `intensity` (> 0), `color` (default white).

OBJ files: `v` and `f` statements only (see `src/obj.h`); polygons are fan-triangulated.

# Scene file format

A scene is either one of this renderer's JSON files, described here, or a glTF 2.0 file (`.gltf` or `.glb`, see
[glTF files](#gltf-files) at the end), which most 3D tools export.

A JSON scene is one JSON object. Render it with `path-tracer --scene path/to/scene.json`. Examples are in `scenes/`. The image size, sample
count and seed come from the command line, not from the file. Unknown keys are errors, so a typo is caught
instead of ignored. Every error names the file and the place in it (for example `room.json: spheres[1].material`).

Vectors and colours are arrays of 3 numbers. Colour components must not be negative.

```json
{
  "camera": {"position": [278, 273, -800], "target": [278, 273, 0], "up": [0, 1, 0], "fov": 39.5},
  "materials": {
    "white":  {"type": "diffuse", "color": [1, 1, 1]},
    "mirror": {"type": "mirror", "color": [0.95, 0.95, 0.95]},
    "lamp":   {"type": "diffuse", "color": [1, 1, 1], "emission": [10, 10, 10]}
  },
  "spheres": [{"center": [135, 55, 115], "radius": 55, "material": "mirror"}],
  "meshes": [
    {"triangles": [[[343, 548.7, 332], [213, 548.7, 332], [213, 548.7, 227]]], "material": "lamp"},
    {"obj": "box.obj", "material": "white", "scale": 100, "translate": [0, 0, 200]},
    {"triangles": [[[0, 0, 0], [556, 0, 0], [556, 0, 559]]], "material": "white"}
  ],
  "lights": [
    {"type": "point", "position": [278, 500, 279], "color": [1, 1, 1], "intensity": 90000}
  ]
}
```

## Keys

- `camera` (required): `position`, `target`, `up` (default `[0, 1, 0]`), `fov` (vertical, degrees, in (0, 180), default 40).
- `materials`: name to `{type, color}`, plus the optional `emission` described under *Lights*. `type` is required: `diffuse` (matt, scatters light equally in all directions), `mirror`
  (a perfect mirror), `glossy` (a rough metal: a blurred reflection) or `plastic` (a diffuse base under a glossy coat). `glossy`
  and `plastic` also need `roughness` in (0, 1]: small is a sharp reflection and 1 is very blurred (for `plastic` it is the
  roughness of the coat). `color` is the share of the light the surface reflects, per channel (a mirror with `[1, 1, 1]` loses
  none; for `glossy` it is the reflectance when looking straight at the surface, and it rises towards 1 at grazing angles; for
  `plastic` it is the colour of the base, and the coat's highlight is white). Examples:
  `{"type": "glossy", "color": [0.9, 0.7, 0.3], "roughness": 0.2}`, `{"type": "plastic", "color": [0.8, 0.1, 0.1], "roughness": 0.15}`.
  Two more types are clear, like glass, and take an optional `ior` (index of refraction, in [1, 4], default 1.5; 1.33 is water):
  - `glass`: a solid of glass (or water, or diamond at 2.42). At each surface the light reflects or bends into or out of it, as
    the Fresnel equations say; spheres and closed meshes work, as the inside and outside must be clear. `color` multiplies the
    light at every surface it crosses, so `[1, 1, 1]` is clear. Light sampling cannot see through it: lights reach the inside of
    a glass object, and what is behind it, only through bounces, so its shadow is noisier than other shadows.
  - `thin-glass`: a pane, such as a window, as one surface: light passes straight through it (the two sides cancel the
    bending) or reflects off it. Shadow rays pass through it, dimmed by its colour and by the light it reflects, so the sun lights a
    room through its window.
  Example: `{"type": "glass", "color": [1, 1, 1], "ior": 1.5}`. `ior` is an error on the other types, and `roughness` on glass.
  `texture` (optional, not on glass or thin glass): an 8-bit image file, relative to the scene file (PNG, JPEG, BMP, TGA, GIF,
  PSD or PNM, read with [stb_image](https://github.com/nothings/stb); not `.hdr`), whose colour multiplies `color` at each point;
  with a texture, `color` defaults to `[1, 1, 1]`. The image is read as sRGB, the way image files store colour; its alpha
  channel is ignored, so a transparent area shows whatever colour it stores. It is placed by the mesh's texture coordinates (`vt`
  in an OBJ file): u runs left to right across the image and v bottom to top, and the image repeats outside [0, 1]. Without
  texture coordinates a triangle shows the image's corner at its first vertex, which is rarely what you want. A sphere wraps the
  image around itself like a map of the Earth: v from its bottom (-y) to its top (+y), and u once around it, from -x through -z
  (u = 0.25) and +x (0.5) to +z (0.75), with the image's left and right edges meeting at -x.
  Example: `{"type": "diffuse", "texture": "wood.png"}` (as the desk in `scenes/sunlit-room.gltf` is).
- `spheres`: `center`, `radius` (> 0), `material` (a name from `materials`).
- `meshes`: either `obj` (a path, relative to the scene file) or `triangles` (a list of `[a, b, c]` vertex triples), plus `material`.
  An `obj` mesh may also have `materials`, a map from the material names the OBJ file gives with `usemtl` to scene material names
  (`"materials": {"wall": "white", "door": "wood"}`). Faces whose name is not in the map, and faces before any `usemtl`, use `material`,
  which is then optional: it is an error if such faces exist and there is no default. A name in the map that the OBJ does not use is an
  error that lists the names it does use. The `.mtl` file named by `mtllib` is never read.
  Optional `scale` (a number, or `[x, y, z]`) and `translate` are applied in that order. Winding does not matter for how a surface reflects (surfaces are two-sided); it does for one that emits.
  Shading: an OBJ face that gives vertex normals (`vn`) at all three corners of a triangle is shaded smoothly with them, and texture
  coordinates (`vt`) are kept the same way. `"smooth": true` computes vertex normals where the file gives none: at each vertex, the
  average of the normals of the faces that share it (weighted by their angles there), so a curved surface made of flat triangles looks
  curved. Vertices are shared if their positions are exactly equal; every edge is smoothed, so a sharp edge (a box's) should be in a
  separate mesh. `smooth` needs the faces wound consistently (all counter-clockwise seen from the same side): a face wound the other
  way partly cancels its neighbours' normals. Example: `{"obj": "teapot.obj", "smooth": true, "material": "porcelain"}`.
- `lights`: point lights, `{"type": "point", "position": [...], "intensity": ..., "color": [...]}` (`intensity` > 0,
  `color` defaults to white), and suns, `{"type": "sun", "direction": [...], "irradiance": ..., "color": [...]}`: light from
  infinitely far away, arriving from one direction everywhere, with hard shadows. `direction` points towards the sun (from the
  scene; any length but zero), `irradiance` (> 0) is the power per unit area it gives a surface facing it, and `color` defaults to
  white. Example: `{"type": "sun", "direction": [-0.25, 1.2, 1], "irradiance": 8, "color": [1, 0.96, 0.9]}`.
- `sky`: the light arriving along rays that hit nothing, `{"horizon": [...], "zenith": [...]}`, both colours required: `horizon`
  looking level (and below the horizon), blending linearly with the height of the direction into `zenith` straight up. Give
  both the same colour for a uniform sky. Without a `sky`, rays that hit nothing see black. The sky lights the scene, but it does
  not count as one of the lights a scene needs, and only rays that happen to leave the scene find it, so a sky seen through a
  small opening is noisy. Example: `"sky": {"horizon": [0.5, 0.65, 0.9], "zenith": [0.12, 0.25, 0.7]}`.

## Lights

A scene needs at least one: a point light, a sun, or an emitting mesh.

An **area light** is a mesh whose material has an `emission`, a colour with its strength (for example `[10, 10, 10]`). It is
otherwise an ordinary surface: it reflects according to `type` and `color`, and it blocks light from other sources. It emits
only on the side from which its vertices appear counter-clockwise, so wind a ceiling light to face down; a light wound the
wrong way leaves the scene dark. With `obj` meshes, any material mapped through `materials` may emit. Spheres cannot emit yet.

Keep a light a little away from other surfaces, not in their plane: a panel lying exactly in the ceiling fights with it, and
rounding decides which of the two a ray hits. The Cornell scenes put the panel 0.1 below the ceiling.

OBJ files: `v`, `vn`, `vt`, `f` and `usemtl` statements (see `src/obj.h`); polygons are fan-triangulated.

## glTF files

`--scene model.glb` (or `.gltf`) renders a glTF 2.0 file, read with [cgltf](https://github.com/jkuhlmann/cgltf). It is the standard
format for exchanging 3D scenes: Blender and most other tools export it, and sites such as Sketchfab, Poly Haven and Khronos's
[glTF sample assets](https://github.com/KhronosGroup/glTF-Sample-Assets) offer models in it. What is read:

- **Meshes** of the default scene (or the first), placed by their nodes' transforms, with vertex normals and texture coordinates
  (one set per triangle: the one the base colour texture names, else the metallic-roughness, normal or emissive texture's,
  `TEXCOORD_0` by default; a material whose textures name different sets reads them all with that one). A primitive without texture
  coordinates samples its textures at made-up ones (each triangle's corners at (0, 0), (1, 0) and (0, 1)); glTF requires them
  when a material has textures. Triangles, triangle strips and fans; points and lines are
  skipped. Sparse accessors and quantized data (`KHR_mesh_quantization`) are read. A file that requires an extension this
  reader lacks, such as Draco or meshopt mesh compression or WebP and KTX2 images, is an error that names it. Skins, morph
  targets and animations are ignored (a skinned model renders in its bind pose).
- **Materials**: glTF's metallic-roughness material is a material type of its own here, `standard` (it has no name in
  JSON scenes): a blend, by `metallic`, of `glossy` (a metal tinted by the base colour) and `plastic` (a diffuse base under a
  4% coat), both of the material's roughness. A metallic-roughness texture varies both across the surface, point by point
  (blue is metalness, green roughness, multiplied by the factors). Some glTF materials map onto other types:

  | glTF | Here |
  |---|---|
  | transmission (`KHR_materials_transmission`) with a volume (`KHR_materials_volume`, thickness > 0) | `glass`, with `KHR_materials_ior` (default 1.5) |
  | transmission without a volume (glTF's thin-walled case) | `thin-glass` |
  | metallic 1 and roughness 0, without a metallic-roughness texture | `mirror` (exact, rather than a very narrow lobe) |
  | metallic 0 with `KHR_materials_specular` factor 0, and no metallic-roughness texture | `diffuse` (otherwise the extension is ignored: the dielectric part keeps its 4% coat) |
  | older `KHR_materials_pbrSpecularGlossiness` | `standard` with metallic 0, the diffuse colour (and texture) and a roughness of 1 - glossiness |
  | no material | glTF's default: `standard`, white, metallic 1, roughness 1 |

  The base colour factor is `color`, and the base colour texture multiplies it (not on glass). A normal texture tilts the
  shading normal, with its `scale`; the tangent frame is each triangle's own, from its texture coordinates (a file's
  `TANGENT` data is not read, so tilts can show a slight crease along triangle edges where the file's tangents would have
  been smooth). Emission is the emissive factor times `KHR_materials_emissive_strength`, times the emissive texture at each point if
  there is one (a display, a lit visor). Light sampling picks glowing triangles by area, not by how bright their texture is,
  so a mostly dark emissive texture lights the scene correctly but with more noise. Not read yet: occlusion textures, texture transforms, samplers (textures always repeat), alpha (cut-outs render solid), and
  the other material extensions (clearcoat, sheen and so on).
- **Camera**: the first perspective camera in the scene. The point the viewer orbits around can be given in the camera
  node's `extras` as `{"target": [x, y, z]}` (in world space, ahead of the camera); without it, it is one unit ahead.
  Without a camera, the camera looks at the middle of the scene from the front (+z) and a little above, far enough back
  to see all of it in a square or wider image (a taller one crops the sides).
- **Lights** (`KHR_lights_punctual`): a point light is a `point` light, and a spot light too (its cone is ignored); a
  directional light is a `sun`. The intensity is used as it is (glTF's are photometric, candela and lux; this renderer has no
  units), so a model's lights may need a different brightness. Without any light, neither a light nor a material that glows
  all over, the sky is a uniform white of 1, like a photo studio's, so that a model on its own is lit. A material with an
  emissive texture counts as glowing details (a display, a visor), not as a lamp, however bright its texture: a scene lit
  only by such materials gets the studio sky too.
- **Sky**: glTF has no sky, so this renderer reads one from the scene's `extras`:
  `{"sky": {"horizon": [r, g, b], "zenith": [r, g, b]}}`, the same gradient as a JSON scene's `sky` (each colour three
  numbers in [0, 1e6]). A file that gives a sky gets that one and never the studio sky; a black one is no sky. Other
  renderers ignore it.

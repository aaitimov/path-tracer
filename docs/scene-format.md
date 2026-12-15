# Scene files

A scene is a glTF 2.0 file, `.gltf` (JSON, with its binary data and images in files next to it, or embedded) or `.glb` (one
binary file), read with [cgltf](https://github.com/jkuhlmann/cgltf). glTF is the standard format for exchanging 3D scenes:
Blender and most other tools export it, and sites such as Sketchfab, Poly Haven and Khronos's
[glTF sample assets](https://github.com/KhronosGroup/glTF-Sample-Assets) offer models in it. Render one with
`path-tracer --scene model.glb`. The image size, sample count and seed come from the command line, not from the file. Every
error names the file.

The scenes in `scenes/` are glTF files too, written by scripts rather than by hand: the sunlit room by
`scripts/make_sunlit_room.py`, with `scripts/gltf_writer.py`. The Cornell scenes were converted once from this renderer's old
JSON format (#131); the teapot in `scenes/teapot.bin` was tessellated from Newell's patches by a script that is in the git history (tag
`v3.0.0`, `scripts/make_teapot.py`), and the spheres in `scenes/sphere.bin`
are a unit icosphere placed by their nodes.

## Material types

What a glTF material becomes (the table under *Materials* below):

- `standard`: glTF's metallic-roughness material, for every opaque surface. A blend, by `metallic` in [0, 1], of
  - a metal: a reflection tinted by the base colour (the reflectance looking straight at it, rising towards 1 at grazing
    angles), blurred by the roughness;
  - a dielectric: a diffuse base of the base colour under a clear coat (4% reflection head-on, more at grazing angles), the
    coat blurred by the same roughness. `KHR_materials_specular`'s factor scales the coat: at 0 there is none, and the
    surface is matt, scattering light equally in all directions (Lambertian), as the Cornell walls are.
    `KHR_materials_diffuse_transmission` lets a share of the dielectric's diffuse light through to the other side
    instead of reflecting it, scattered equally in all directions there, in its own colour: a thin translucent surface such
    as a lampshade, paper or a leaf, which glows on the side away from a light (its textures are not read).

  Roughness is in [0, 1], glTF's own scale: small is sharp, 1 very blurred. There are no perfect mirrors: at roughness 0
  the reflection is as sharp as the model allows (a microfacet width of 0.001), within about a hundredth of a radian of the
  mirror direction. The path tracer does not sample lights at such a mirror-smooth metal, only bounces off it.
- `glass`: a solid of glass (or water, or diamond), with an index of refraction (1.5; 1.33 is water). At each surface the light
  reflects or bends into or out of it, as the Fresnel equations say; the inside and outside must be clear, so a glass object
  should be a closed mesh. Its colour multiplies the light at every surface it crosses. Light sampling cannot see through it:
  lights reach the inside of a glass object, and what is behind it, only through bounces, so its shadow is noisier than others.
  The roughness (glTF's `roughnessFactor`, default 1 as for every glTF material) frosts it: 0 is smooth glass, and above
  about 0.03 the reflection and the refraction are blurred by a microfacet surface, as for a rough metal.
- `thin-glass`: a pane, such as a window, as one surface: light passes straight through it (the two sides cancel the bending)
  or reflects off it. It is always smooth: its roughness is ignored. Shadow rays pass through it, dimmed by its colour and by the light it reflects, so the sun lights a room
  through its window.

Surfaces are two-sided for how they reflect. A surface that emits light does so only on its front, the side from which its
vertices appear counter-clockwise, so wind a ceiling light to face down: one wound the wrong way leaves the scene dark. Keep a
light a little away from other surfaces, not in their plane: a panel lying exactly in the ceiling fights with it, and rounding
decides which of the two a ray hits. The Cornell scenes put the panel 0.1 below the ceiling.

Textures are 8-bit images (PNG, JPEG, BMP, TGA, GIF, PSD or PNM, read with [stb_image](https://github.com/nothings/stb); not
`.hdr`), relative to the scene file or embedded in it. Colour textures are read as sRGB; alpha is ignored, so a transparent
area shows whatever colour it stores. They repeat outside [0, 1].


## What is read

- **Meshes** of the default scene (or the first), placed by their nodes' transforms, with vertex normals and texture coordinates
  (one set per triangle: the one the base colour texture names, else the metallic-roughness, normal or emissive texture's,
  `TEXCOORD_0` by default; a material whose textures name different sets reads them all with that one). A primitive without texture
  coordinates samples its textures at made-up ones (each triangle's corners at (0, 0), (1, 0) and (0, 1)); glTF requires them
  when a material has textures. Triangles, triangle strips and fans; points and lines are
  skipped. Sparse accessors and quantized data (`KHR_mesh_quantization`) are read. A file that requires an extension this
  reader lacks, such as Draco or meshopt mesh compression or WebP and KTX2 images, is an error that names it. Skins, morph
  targets and animations are ignored (a skinned model renders in its bind pose).
- **Materials**: glTF's metallic-roughness material is `standard` (above). A metallic-roughness texture varies metalness and
  roughness across the surface, point by point (blue is metalness, green roughness, multiplied by the factors).
  `KHR_materials_specular`'s factor is the coat's weight; its colour and textures are not read. Some glTF materials map
  onto the other types:

  | glTF | Here |
  |---|---|
  | transmission (`KHR_materials_transmission`) with a volume (`KHR_materials_volume`, thickness > 0) | `glass`, with `KHR_materials_ior` (default 1.5) |
  | transmission without a volume (glTF's thin-walled case) | `thin-glass` |
  | older `KHR_materials_pbrSpecularGlossiness` | `standard` with metallic 0, the diffuse colour (and texture) and a roughness of 1 - glossiness |
  | no material | glTF's default: `standard`, white, metallic 1, roughness 1 |

  The base colour factor is `color`, and the base colour texture multiplies it (not on glass). A normal texture tilts the
  shading normal, with its `scale`; the tangent frame is each triangle's own, from its texture coordinates (a file's
  `TANGENT` data is not read, so tilts can show a slight crease along triangle edges where the file's tangents would have
  been smooth). Emission is the emissive factor times `KHR_materials_emissive_strength`, times the emissive texture at each point if
  there is one (a display, a lit visor). Light sampling picks glowing triangles by area, not by how bright their texture is,
  so a mostly dark emissive texture lights the scene correctly but with more noise. Not read yet: occlusion textures, texture transforms, samplers (textures always repeat, and are always filtered with mipmaps), alpha (cut-outs render solid), and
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
  `{"sky": {"horizon": [r, g, b], "zenith": [r, g, b]}}`: looking level (and below the horizon) the `horizon` colour, blending
  linearly with the height of the direction into `zenith` straight up (each colour three numbers in [0, 1e6]). A file that gives a sky gets that one and never the studio sky; a black one is no sky. Other
  renderers ignore it.
- **Environment map**: also in the scene's `extras`, an image of the surroundings that lights the scene and replaces the sky:
  `{"environment": {"image": "sky.hdr", "intensity": 1, "rotation": 0}}`. The image is a Radiance HDR (`.hdr`) file, the
  format HDRI sites such as [Poly Haven](https://polyhaven.com/hdris) offer, with its path relative to the glTF file. It is
  equirectangular (latitude-longitude): the top row is straight up, the bottom straight down, the middle column in the
  direction -z (ahead of a camera that has not been turned), and the columns to its right turn to the right. `intensity`
  (default 1, in [0, 1e6]) scales it, and `rotation` (degrees, default 0, in [-1e6, 1e6]) turns it to the left about the vertical
  axis. A file with an environment map never gets the studio sky. The map is a light: light sampling
  aims at its bright parts (an all-black one is not a light). The command line's `--environment`,
  `--environment-intensity` and `--environment-rotation` replace these; with `--environment`, the file's own image is not
  read (it may be missing), but its intensity and rotation still apply unless the command line gives others.

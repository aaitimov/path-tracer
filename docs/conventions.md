# Conventions

What the numbers and directions in the code and in scene files mean. Everything here can be checked
in the code; where a statement is about another system and was not tested, it says so.

## Coordinate system: right-handed, y up

- **Right-handed**, like OpenGL: with x to the right and y up, +z points towards the viewer. The
  camera looks down its own -z. `cross(x, y) = z`.
- **Units** are arbitrary. The Cornell box scenes use the numbers of the original box description
  (about 550 per side, millimetres in the original); nothing in the renderer depends on the unit:
  the offsets that keep a ray off the surface it leaves grow with the coordinates
  (`offsetFrom` in `shaders/scene.slang`).
- **Colours** are linear RGB floats. Emission is not limited to 1. The output PNG is gamma
  encoded (2.2), see `src/image.cpp`.

## Camera

`Camera(position, target, up, fov, width, height)` in `src/camera.cpp`:

- `back = normalize(position - target)`: it points *away* from where the camera looks.
- `right = normalize(cross(up, back))`, and the camera's own up is `cross(back, right)`.
  (`right`, `up`, `back` is a right-handed frame: x, y, z.)
- `fov` is the **vertical** field of view in degrees; the horizontal one follows from the aspect
  ratio.
- Pixel (0, 0) is the **top left** of the image, x grows to the right and y **down**.
  `generateRay(x, y)` takes pixel coordinates in which whole numbers are pixel *centres* (pixel
  (3, 5) is hit by `generateRay(3, 5)`).

The Cornell scenes put the camera at z = -800 and look towards +z, so the camera's right is
**-x**: the red wall (at x of about 550) is on the *left* of the image, and the green one (at x = 0)
on the right. If a scene comes out mirrored, this is the first thing to check. A scene written for a
left-handed system (Direct3D uses one; PBRT's book says it does too, which I have not tested
here) comes out mirrored unless one axis is negated.

## Surfaces

- A triangle `(a, b, c)` has the normal `normalize(cross(b - a, c - a))`: counter-clockwise when
  seen from the tip of the normal (right-handed).
- Surfaces are **two-sided**: a ray hits a triangle from either side, and the normal in the hit
  (`Intersection::normal`) is flipped to face the ray. `Intersection::frontFace` tells which side
  it was (true: the side the winding normal faces).
- **Area lights emit only on the front side**, the one the winding normal faces, so a light on a
  ceiling is wound counter-clockwise seen from below. A light wound the other way is dark.

## Directions in the BSDF code

(`src/bsdf.h`, implemented in `shaders/bsdf.slang`) All directions are unit vectors **pointing away from the surface**:

- `wo` is the direction towards where the ray came from (minus the ray direction), `wi` the
  direction towards where the light comes from.
- `normal` is on the side the ray arrived from, so `dot(wo, normal) > 0`.
- A BSDF value is per unit solid angle; the pdfs are per unit solid angle too. The weight a path
  tracer needs is `f * |cos| / pdf`, with `cos` the angle between `wi` and the normal.

## Compared with other systems

- **OpenGL**: right-handed world and view space, the camera looks down -z. Same as here.
- **Direct3D**: left-handed, the camera looks down +z.
- **glm** (the maths library used here) does not decide the handedness. Its vector functions
  (`dot`, `cross`, `normalize`, `reflect`) are the same in both. Only matrix helpers such as
  `lookAt` and `perspective` are handed: right-handed by default, left-handed with
  `GLM_FORCE_LEFT_HANDED`. This project uses none of those; `Camera` does its own work.

# path-tracer

A small C++17 Monte Carlo path tracer. It renders glTF 2.0 scenes (Cornell box scenes and a sunlit room are included, and models from Blender, Sketchfab and the like load too) to a PNG image. The project started as a Metropolis Light Transport demo and has since become a unidirectional path tracer with next-event estimation and Russian roulette.

## Background

This began as my final-year university project in 2016, a Metropolis Light Transport demo, and building it taught me a lot about global illumination and physically based rendering. A couple of years after graduating I picked it up again for fun and started changing the code, then put it down again because of time and the complexity of the project. AI assistance made it possible to pick it up once more: since December 2026 it has been reworked with [Claude Code](https://claude.com/claude-code) into the path tracer described above, in small pull requests that are reviewed before they are merged. The original MLT renderer was hosted on Bitbucket, which appears to have been deleted; the history in this repository starts in November 2018.

## Build

Requires CMake 3.24+ and a C++17 compiler.

```sh
cmake -B build
cmake --build build
```

`cmake -B build -DCMAKE_BUILD_TYPE=Debug` gives a debug build; the default is Release.

This also builds the realtime viewer, `path-tracer-viewer`, which needs [SDL3](https://libsdl.org) (downloaded and built for you, which adds the download and about half a minute) and, on Linux, the X11 or Wayland development packages (see [docs/viewer.md](docs/viewer.md)). If you only want the command-line renderer, skip all of that:

```sh
cmake -B build -DPT_BUILD_VIEWER=OFF
cmake --build build
```

Dependencies ([glm](https://github.com/g-truc/glm), [CLI11](https://github.com/CLIUtils/CLI11), [stb_image](https://github.com/nothings/stb), [cgltf](https://github.com/jkuhlmann/cgltf), [doctest](https://github.com/doctest/doctest)) and the [Slang](https://shader-slang.org) compiler are fetched automatically with CMake's FetchContent (glm and CLI11 are taken from a system install instead if `find_package` finds one). Pass `-DPT_BUILD_TESTS=OFF` to skip the tests (and doctest).

The renderer is written in the Slang shading language (`shaders/`), so that the CPU and GPU share it; the build turns it into C++ for the CPU and, on macOS, into Metal source for the GPU, which the program compiles when it starts (both programs render on the GPU where they can; no Metal compiler is needed to build). The compiler is a pinned release download (about 60 MB on an Apple Silicon Mac). To use one you already have, pass `-DSLANG_DIR=/path/to/slang`.

Denoising (`--denoise`) uses [Intel Open Image Denoise](https://www.openimagedenoise.org), also a pinned release download (about 50 MB; it runs on the GPU through Metal on Apple Silicon, and on the CPU elsewhere). To use one you already have, pass `-DOIDN_DIR=/path/to/oidn`; `-DPT_DENOISE=OFF` leaves denoising out.

## Test

```sh
ctest --test-dir build --output-on-failure
```

## Lint and format

```sh
cmake -B build -DPT_CLANG_TIDY=ON   # runs clang-tidy during the build
clang-format -i src/*.cpp src/*.h tests/*.cpp
```

Optionally install the git hooks (a pinned clang-format on staged C++ files plus basic hygiene checks; pre-commit downloads clang-format itself, nothing else to install):

```sh
pip install pre-commit   # or: brew install pre-commit
pre-commit install
```

## Run

```sh
./build/path-tracer --scene scenes/cornell.gltf --samples 64
./build/path-tracer --scene scenes/cornell.gltf -s 1000 --width 800 --height 800 --seed 42 -o render.png
./build/path-tracer --help
```

(With multi-config generators such as Xcode or Visual Studio the binary is under `build/<Config>/`.)

There is also an optional realtime viewer, `path-tracer-viewer`, that opens a window, lets you orbit, pan and zoom with the mouse, and refines the image as you look (macOS, Linux and Windows, through SDL3). It is built by default; see [docs/viewer.md](docs/viewer.md).

| Option | Default | Meaning |
| --- | --- | --- |
| `-s, --samples N` | 64 | Samples per pixel, 1 to 1000000 (more means less noise and a longer render) |
| `--width N`, `--height N` | 512 | Image size in pixels, 1 to 16384 |
| `-o, --output PATH` | `image DD-MM-YYYY HH-MM.png` | Output PNG (the name must end in `.png`; checked before rendering) |
| `--scene PATH` | required | glTF 2.0 file (`.gltf`, `.glb`; [what is read](docs/scene-format.md)); `scenes/` has a Cornell box, a version with two mirror spheres in place of the short box, one with a glass sphere, one with the Utah teapot, a glossy one, a plastic one, a room with a desk lit by the sun through a window (`sunlit-room.gltf`, with `-morning`, `-sunset` and `-night` versions), and four spheres outdoors under a photographed sky (`outdoor-spheres.gltf`) |
| `--seed N` | random | Same seed and options give a bit-identical image on the same device (the GPU's agrees with the CPU's up to float rounding) |
| `--cpu` | off | Render on the CPU even if there is a GPU. Without it the GPU renders where the build has one (Metal on macOS; on an M1, the teapot scene at 512 x 512 and 1000 samples per pixel took 28.5 s on the GPU and 64 s on all CPU cores), falling back to the CPU, saying why, if it cannot |
| `--denoise` | off | Remove the remaining noise before saving, with Intel Open Image Denoise (a neural network); a few samples per pixel then give a clean image |
| `--environment PATH` | the scene's | Light the scene with an environment map, an equirectangular Radiance HDR (`.hdr`) image of the surroundings such as [Poly Haven](https://polyhaven.com/hdris)'s; it replaces the scene's sky ([details](docs/scene-format.md)) |
| `--environment-intensity X`, `--environment-rotation DEG` | the scene's, or 1 and 0 | Scale the environment map's light; turn it to the left about the vertical axis |
| `--exposure EV` | 0 | Brighten (positive) or darken (negative) the saved image by this many stops, -20 to 20: +1 doubles the light |
| `--tone-map clip\|filmic` | `clip` | How light brighter than the display's white is drawn: `clip` cuts it off at white (the image is exact below it); `filmic` rolls it off smoothly, like film, keeping detail in bright areas ([details](docs/techniques.md#other)) |

## Example renders

512x512 at 10 and 1000 samples per pixel on an Apple M1: 10 spp takes about 1 second, 1000 spp about 1.5 to 2 minutes.

A Cornell box (`--scene scenes/cornell.gltf`):

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box, 10 samples per pixel](docs/images/cornell-10spp.png) | ![Cornell box, 1000 samples per pixel](docs/images/cornell-1000spp.png) |

The same room with the short box replaced by two mirror-smooth metal spheres (roughness 0) (`--scene scenes/cornell-mirror-spheres.gltf`). The spheres reflect the walls, the ceiling light and the open side of the box (the black patches):

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box with two mirror spheres, 10 samples per pixel](docs/images/cornell-mirror-spheres-10spp.png) | ![Cornell box with two mirror spheres, 1000 samples per pixel](docs/images/cornell-mirror-spheres-1000spp.png) |

The same with the front sphere made of glass (`--scene scenes/cornell-glass.gltf`, index of refraction 1.5). It shows the room upside down and mirrored, and focuses the ceiling light into a bright spot on the floor inside its shadow (a caustic). Light sampling cannot see through glass, so the caustic is found only by bounces that happen to hit the light through the sphere: it is still grainy at 1000 spp, which took 24 seconds at 512x512 on an M1. With `--denoise`, 128 spp look clean.

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box with a glass sphere, 10 samples per pixel](docs/images/cornell-glass-10spp.png) | ![Cornell box with a glass sphere, 1000 samples per pixel](docs/images/cornell-glass-1000spp.png) |

A glossy Cornell box (`--scene scenes/cornell-glossy.gltf`): a gold teapot (roughness 0.2) and two silver spheres, a sharp one (roughness 0.08, right) and a blurred one (roughness 0.4, left). The reflections are of the walls, the light and the other objects. 1000 spp at 512x512 took 1 minute 20 seconds on an M1.

| 10 spp | 1000 spp |
| --- | --- |
| ![Glossy Cornell box, 10 samples per pixel](docs/images/cornell-glossy-10spp.png) | ![Glossy Cornell box, 1000 samples per pixel](docs/images/cornell-glossy-1000spp.png) |

A plastic Cornell box (`--scene scenes/cornell-plastic.gltf`): a yellow plastic teapot, a blue sphere with a sharp coat (roughness 0.08, right) and a white sphere with a broad one (roughness 0.4, left). The base carries the colour and the highlights are white, which is what separates plastic from the coloured highlights of the metals above.

| 10 spp | 1000 spp |
| --- | --- |
| ![Plastic Cornell box, 10 samples per pixel](docs/images/cornell-plastic-10spp.png) | ![Plastic Cornell box, 1000 samples per pixel](docs/images/cornell-plastic-1000spp.png) |

The teapot scene (`scenes/cornell-teapot.gltf`, 6320 triangles in `scenes/teapot.bin`, shaded smoothly with vertex normals) is the many-triangle test case: 400x400 at 64 samples per pixel takes about 3 seconds on an M1. Before the BVH (testing every ray against every triangle) the same image took 6 minutes 11 seconds, and the two images are byte-identical. The mesh was tessellated from the Newell patch data by `scripts/make_teapot.py`, which is in the git history (tag `v3.0.0`).

A room lit by the sun through a double-glazed window in 15 cm thick walls (`--scene scenes/sunlit-room.gltf -s 256 --denoise`): a wooden desk (an image texture, `scenes/wood.png` from `scripts/make_wood_texture.py`) with a desk lamp on it in front of the window, a patch of sunlight on the floor with the desk's shadow cut out of it, and the rest of the room lit by the sky through the window and by light bouncing off those patches. Outside is a lawn (a plane with a texture that repeats every 8 m, `scenes/grass.png` from `scripts/make_grass_texture.py`), which sends a little green light in. `scripts/make_sunlit_room.py` generates the room.

![Sunlit room, 256 samples per pixel, denoised](docs/images/sunlit-room.png)

The same room at four times of day: noon (`sunlit-room.gltf`), morning (`sunlit-room-morning.gltf`, a low sun from the side), sunset (`sunlit-room-sunset.gltf`, an orange sun as low as the morning one but from the other side, lighting only a strip of the desk) and night (`sunlit-room-night.gltf`, rendered with `--tone-map filmic`). At night the lamp is on, its bulb an emitting mesh inside a translucent fabric shade that glows and sends light down onto the desk and up onto the ceiling, and a dim, bluish moon throws the window onto the floor. The window turns into a dark mirror: the lamp shows in the glass. Only the sun (or moon), the sky and the lamp differ.

![The sunlit room at noon, in the morning, at sunset and at night, 256 samples per pixel, denoised](docs/images/sunlit-room-times.png)

Four spheres outdoors (`--scene scenes/outdoor-spheres.gltf --tone-map filmic --exposure -1`), lit only by an environment map, a photographed sky with the sun in it (`scenes/sky.hdr`: Poly Haven's [Kloofendal 48d Partly Cloudy (Pure Sky)](https://polyhaven.com/a/kloofendal_48d_partly_cloudy_puresky) by Greg Zaal and Jarod Guest, CC0, shrunk to 512 x 256): matt blue paint, rough gold, clear glass and frosted glass (rough glass: a microfacet surface that blurs both the reflection and the refraction). Light sampling aims at the map's bright parts, so the sun is found at once; the specks left are caustics, sunlight that reaches a surface off the gold or through the glass, which no light sampling can aim at. 640x400 at 1024 samples per pixel took 20 seconds. Sunlight is far brighter than the display's white, so the image is darkened by a stop and tone mapped with the filmic curve, which keeps the sunlit ground and the gold's highlight from washing out to white.

![Four spheres outdoors under a photographed sky, 1024 samples per pixel](docs/images/outdoor-spheres-1024spp.png)

## Current state

- Triangle meshes, in one bounding volume hierarchy over the whole scene (built with the surface area heuristic)
- Three materials. Opaque surfaces are all glTF's metallic-roughness material: a blend, by metalness, of a metal (a GGX microfacet reflection tinted by the base colour, with the light that bounces between microfacets given back, so a rough metal is not too dark) and a dielectric (a diffuse base under a clear coat, which gets all the light the coat does not reflect), with a roughness, all three of which a texture can vary across the surface, and glTF's specular weight, which at 0 removes the coat and leaves a matt (Lambertian) surface; glTF's diffuse transmission makes it a thin translucent sheet that lets part of its diffuse light through (the lampshade in the night room). There are no perfect mirrors: roughness 0 is a very sharp reflection (`scenes/cornell-mirror-spheres.gltf`). Clear ones are glass (refraction with exact Fresnel, smooth or frosted by a roughness, which also keeps the light that bounces between microfacets; `scenes/cornell-glass.gltf`, and the frosted sphere in `scenes/outdoor-spheres.gltf`) and thin glass (a window pane that shadow rays pass through)
- Next-event estimation combined with BSDF sampling by multiple importance sampling (power heuristic), also aimed at a lampshade with a light inside: a point on the shade is sampled like a light, for the light it lets through
- A gradient sky, or an environment map (an HDRI, from a Radiance `.hdr` file) that lights the scene, importance-sampled by its brightness
- Exposure and tone mapping (clip or a filmic curve) for the saved and shown image
- Image textures for a material's colour, its metalness and roughness, its emission, and normal maps (PNG, JPEG and others), placed by the mesh's texture coordinates, and averaged over what a pixel covers (mipmaps, with ray cones), so a distant texture does not shimmer; smooth shading with vertex normals
- glTF 2.0 import (`.gltf`, `.glb`): meshes, materials (glTF's metallic-roughness with `KHR_materials_specular`'s factor, and transmission as glass), base colour, metallic-roughness, normal and emissive textures, cameras and lights
- Scenes are glTF 2.0 files ([what is read](docs/scene-format.md)); the Cornell box scenes and the sunlit room (at four times of day) in `scenes/` are written by scripts (image size is a command-line option)
- Quasi-Monte Carlo sampling: each pixel's samples come from an Owen-scrambled Sobol sequence, so they spread evenly instead of clumping
- One renderer for CPU and GPU, written in Slang: both programs render on the GPU with Metal on macOS (`--cpu` opts out), on the CPU elsewhere
- Optional denoising with Intel Open Image Denoise (`--denoise`), where the build includes it (see [Build](#build))
- A realtime viewer that refines the image as you orbit, pan and zoom ([docs/viewer.md](docs/viewer.md))
- Unit tests plus a statistical render regression test, and tests that compare the GPU's images with the CPU's; renders with the same seed are reproducible

What is left is in the GitHub issues: the rest of glTF's texture features (#117), subsurface scattering (#135), known correctness leftovers (#50), an include lint (#48), and ideas that are not planned (#110: a GPU backend for Linux and Windows, wavefront path tracing, more viewer features).

## Conventions

[docs/conventions.md](docs/conventions.md) says which way the axes point (right-handed, y up, like OpenGL), how the camera and pixels are laid out, and which side of a triangle is its front.

## How it works, and what to read

[docs/how-it-works.md](docs/how-it-works.md) walks through what happens to one pixel, and how the renderer was reshaped to run the same code on the CPU and the GPU. [docs/techniques.md](docs/techniques.md) lists the techniques used (path tracing, next-event estimation, multiple importance sampling, Russian roulette, GGX microfacets, BVH with the surface area heuristic, quasi-Monte Carlo sampling, denoising, glass, ...) and the planned ones (smooth normals and other materials), with where each is in the code and the papers and book chapters to read.

## Contributing

Short-lived branches prefixed `feat/`, `bug/`, `test/` or `chore/`, off `main`. Open a PR; `main` only accepts squash merges.

## License

BSD 2-Clause, see [LICENSE](LICENSE). In short: you may use, modify and redistribute this code, but you must keep the copyright notice (Copyright (c) 2016-2026 Anuar Aitimov) in the source and in the documentation that comes with a binary.

## Third-party notices

The libraries are downloaded by CMake when you build; none of their code is stored in this repository. Their licences: [glm](https://github.com/g-truc/glm) (The Happy Bunny License or MIT), [CLI11](https://github.com/CLIUtils/CLI11) (BSD 3-Clause), [stb_image](https://github.com/nothings/stb) (public domain, or MIT), [cgltf](https://github.com/jkuhlmann/cgltf) (MIT), [Slang](https://github.com/shader-slang/slang) (Apache 2.0 with the LLVM exception; its compiler runs at build time and headers of its C++ runtime are compiled into the program) and, for the tests only, [doctest](https://github.com/doctest/doctest) (MIT). If you distribute a binary built from this code, include their notices.

- **Utah teapot.** The patch data is Martin Newell's (1975). The numbers in the script that tessellated `scenes/teapot.bin` (`scripts/make_teapot.py`, at tag `v3.0.0`) were taken from three.js's `TeapotGeometry.js` (MIT, Copyright 2010-2026 three.js authors); the tessellation code is this project's own.
- **Cornell box.** The scenes are hand-made reconstructions of the box introduced by Goral, Torrance, Greenberg and Battaile in "Modeling the Interaction of Light Between Diffuse Surfaces" (SIGGRAPH 1984), not the exact original data.
- **PBRT.** Many techniques follow *Physically Based Rendering* (Pharr, Jakob, Humphreys). To the author's knowledge no code or text is taken from it; [docs/techniques.md](docs/techniques.md) lists what each technique is based on.

# path-tracing

A small C++17 Monte Carlo path tracer. It renders scenes described in JSON files (four Cornell box scenes are included) to a BMP image. The project started as a Metropolis Light Transport demo and has since become a unidirectional path tracer with next-event estimation and Russian roulette.

## Build

Requires CMake 3.24+ and a C++17 compiler.

```sh
cmake -B build
cmake --build build
```

`cmake -B build -DCMAKE_BUILD_TYPE=Debug` gives a debug build; the default is Release.

Dependencies ([glm](https://github.com/g-truc/glm), [CLI11](https://github.com/CLIUtils/CLI11), [nlohmann/json](https://github.com/nlohmann/json), [doctest](https://github.com/doctest/doctest)) are fetched automatically with CMake's FetchContent (glm, CLI11 and nlohmann/json are taken from a system install instead if `find_package` finds one). Pass `-DPT_BUILD_TESTS=OFF` to skip the tests (and doctest).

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
./build/path-tracer --scene scenes/cornell.json --samples 64
./build/path-tracer --scene scenes/cornell.json -s 1000 --width 800 --height 800 --seed 42 -o render.bmp
./build/path-tracer --help
```

(With multi-config generators such as Xcode or Visual Studio the binary is under `build/<Config>/`.)

| Option | Default | Meaning |
| --- | --- | --- |
| `-s, --samples N` | 64 | Samples per pixel, 1 to 1000000 (more means less noise and a longer render) |
| `--width N`, `--height N` | 512 | Image size in pixels, 1 to 16384 |
| `-o, --output PATH` | `image DD-MM-YYYY HH-MM.bmp` | Output BMP file |
| `--scene PATH` | required | JSON scene file ([format](docs/scene-format.md)); `scenes/` has a Cornell box, a version with two mirror spheres in place of the short box, one with the Utah teapot, and a glossy one |
| `--seed N` | random | Same seed and options give a bit-identical image |

## Example renders

512x512 at 10 and 1000 samples per pixel on an Apple M1: 10 spp takes about 1 second, 1000 spp about 1.5 to 2 minutes.

A Cornell box (`--scene scenes/cornell.json`):

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box, 10 samples per pixel](docs/images/cornell-10spp.png) | ![Cornell box, 1000 samples per pixel](docs/images/cornell-1000spp.png) |

The same room with the short box replaced by two perfect mirror spheres (`--scene scenes/cornell-mirror-spheres.json`). The spheres reflect the walls, the ceiling light and the open side of the box (the black patches):

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box with two mirror spheres, 10 samples per pixel](docs/images/cornell-mirror-spheres-10spp.png) | ![Cornell box with two mirror spheres, 1000 samples per pixel](docs/images/cornell-mirror-spheres-1000spp.png) |

A glossy Cornell box (`--scene scenes/cornell-glossy.json`): a gold teapot (roughness 0.2) and two silver spheres, a sharp one (roughness 0.08, right) and a blurred one (roughness 0.4, left). The reflections are of the walls, the light and the other objects. 1000 spp at 512x512 took 1 minute 20 seconds on an M1.

| 10 spp | 1000 spp |
| --- | --- |
| ![Glossy Cornell box, 10 samples per pixel](docs/images/cornell-glossy-10spp.png) | ![Glossy Cornell box, 1000 samples per pixel](docs/images/cornell-glossy-1000spp.png) |

The teapot scene (`scenes/cornell-teapot.json`, 6320 triangles from `scenes/teapot.obj`) is the many-triangle test case: 400x400 at 64 samples per pixel takes about 3 seconds on an M1. Before the BVH (testing every ray against every triangle) the same image took 6 minutes 11 seconds, and the two images are byte-identical. `scripts/make_teapot.py` regenerates the mesh from the Newell patch data.

## Current state

- Triangle meshes (each with a bounding volume hierarchy, built with the surface area heuristic) and analytic spheres
- Diffuse, perfect-mirror and glossy (GGX microfacet metal with a roughness) materials (`scenes/cornell-mirror-spheres.json` uses the mirror)
- Next-event estimation combined with BRDF sampling by multiple importance sampling (power heuristic)
- Scenes are JSON files ([format](docs/scene-format.md)) with OBJ mesh import; the Cornell box scenes and the teapot are files in `scenes/` (image size is a command-line option)
- Unit tests plus a statistical render regression test; renders with the same seed are reproducible

Planned work (an acceleration structure, more materials and light transport, a GPU backend, a realtime UI, code cleanup) is tracked in GitHub issues.

## Conventions

[docs/conventions.md](docs/conventions.md) says which way the axes point (right-handed, y up, like OpenGL), how the camera and pixels are laid out, and which side of a triangle is its front.

## How it works, and what to read

[docs/techniques.md](docs/techniques.md) lists the techniques used (path tracing, next-event estimation, Russian roulette, BVH with the surface area heuristic, ...) and the planned ones (multiple importance sampling, GGX microfacets), with where each is in the code and the papers and book chapters to read.

## Contributing

Short-lived branches prefixed `feat/`, `bug/`, `test/` or `chore/`, off `main`. Open a PR; `main` only accepts squash merges.

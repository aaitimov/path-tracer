# path-tracing

A small C++17 Monte Carlo path tracer. It renders a Cornell box (hard-coded in `src/main.cpp`) to a BMP image. The project started as a Metropolis Light Transport demo and has since become a unidirectional path tracer with next-event estimation and Russian roulette.

## Build

Requires CMake 3.24+ and a C++17 compiler.

```sh
cmake -B build
cmake --build build
```

`cmake -B build -DCMAKE_BUILD_TYPE=Debug` gives a debug build; the default is Release.

Dependencies ([glm](https://github.com/g-truc/glm), [doctest](https://github.com/doctest/doctest)) are fetched automatically with CMake's FetchContent (glm is taken from a system install instead if `find_package` finds one). Pass `-DPT_BUILD_TESTS=OFF` to skip the tests (and doctest).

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
./build/path-tracer
```

(With multi-config generators such as Xcode or Visual Studio the binary is under `build/<Config>/`.)

The program asks for the number of samples per pixel on stdin (e.g. `64`; more samples means less noise and a longer render). It writes a timestamped 512x512 `image DD-MM-YYYY HH-MM.bmp` to the current directory.

## Example renders

The built-in Cornell box at 512x512, 10 samples per pixel (left, about 2 seconds) and 1000 samples per pixel (right, about 3 minutes) on an Apple M1:

| 10 spp | 1000 spp |
| --- | --- |
| ![Cornell box, 10 samples per pixel](docs/images/cornell-10spp.png) | ![Cornell box, 1000 samples per pixel](docs/images/cornell-1000spp.png) |

## Current state

- Triangle meshes only, brute-force intersection (no BVH yet)
- Diffuse materials only in practice: a perfect-mirror code path exists and is unit tested, but the scene does not use it
- No multiple importance sampling (next-event estimation only)
- Scene, camera and resolution are hard-coded
- Unit tests plus a statistical render regression test; renders with the same seed are reproducible

Planned work (build tooling, tests, glm, scene files, acceleration structures, more materials, GPU) is tracked in GitHub issues.

## Contributing

Short-lived branches prefixed `feat/`, `bug/`, `test/` or `chore/`, off `main`. Open a PR; `main` only accepts squash merges.

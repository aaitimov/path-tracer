# AGENTS.md

Guidance for AI coding agents (and humans) working in this repository.

## What this is

A small C++17 Monte Carlo path tracer. It renders glTF 2.0 scenes (see `scenes/`) to a PNG (stb_image_write). Triangle meshes (one BVH over the whole scene, `src/bvh.h`), three materials: glTF's metallic-roughness (`standard`, for every opaque surface: metal and coated dielectric blended by metalness, optionally translucent (diffuse transmission), with a specular weight that at 0 leaves a matt surface; no perfect mirrors), glass (smooth, or frosted by a roughness) and thin glass (window pane), with image textures for their colour, metalness and roughness, emission, and normal maps (`src/texture.h`, read with stb_image). See `README.md` and the GitHub issues: the phase trackers #3 to #8 are done; #117 (textures and glTF import), #135 (subsurface scattering), #50 (correctness leftovers) and #48 (include lint) are open, and #110 collects ideas that are not planned. The renderer is written in Slang (`shaders/`) so that the CPU and the GPU run the same code; the last plain C++ version is the tag `v1.0.0`. It renders on the GPU by default where there is a backend (Metal, macOS only; the CPU elsewhere), and can denoise with Intel Open Image Denoise.

## Commands

```sh
cmake -B build                          # configure (fetches glm, CLI11, stb_image, cgltf, doctest, SDL3, the Slang compiler and Open Image Denoise; -DPT_BUILD_VIEWER=OFF skips SDL3, -DPT_DENOISE=OFF OIDN)
cmake --build build                     # build
ctest --test-dir build --output-on-failure   # run tests
./build/path-tracer --scene scenes/cornell.gltf -s 16 -o /tmp/out.png   # render; see --help for all options (--seed gives reproducible output)

cmake -B build -DPT_CLANG_TIDY=ON -DCLANG_TIDY_EXE=clang-tidy-18   # clang-tidy build (warnings are errors); CI uses v18
pre-commit run --all-files              # same lint job CI runs (pinned clang-format)
```

Useful options: `-DPT_BUILD_TESTS=OFF`, `-DCMAKE_BUILD_TYPE=Debug`. Rendered PNGs (and BMPs from older versions) at the top of the repo are gitignored; write them outside the repo or under `build/`.

## Layout

- `src/`: the library. `pathtracer_core` is a static library with all the logic; `cli.cpp` parses options (CLI11); `gltf.cpp` loads glTF scenes (cgltf; what is read is in `docs/scene-format.md`), and `scene_file.cpp` has `loadSceneFile`, which checks the extension and calls it. Everything with logic in it (`OrbitCamera`, `ViewController`, `Renderer`) is tested without a window. `--scene PATH` loads a glTF scene (required; the shipped ones are in `scenes/`, written by scripts there; `tests/test_scenes.h` loads the Cornell scenes for the tests).
- `apps/`: one folder per program, each with a `main.cpp` that holds only the program flow: `apps/path-tracer/` (the command-line renderer) and `apps/path-tracer-viewer/` (the SDL3 window, plus `export_menu.mm`, its macOS File menu, as SDL has no menus; built by default, `-DPT_BUILD_VIEWER=OFF` leaves it out, docs in `docs/viewer.md`).
- `shaders/`: code shared by CPU and GPU, in Slang (all of the rendering: camera rays, the path tracing loop, light sampling, the materials (BSDFs), the ray queries and the random numbers; `Renderer::render` only calls `renderPixel` for every pixel). C++ types the shaders read in place (`Triangle`, `TriangleShading`, `Material`, `TextureData`, `Bvh::Node`, `PointLight`, `Camera`) have the shader structs' layouts, checked in `src/shaders.cpp`; change both together. C++ entry points go in `shaders/cpu.slang`, never in a module (a Metal kernel importing such a module crashes the Slang compiler). The build generates one C++ file from `shaders/cpu.slang` and the modules it imports, into `<build>/generated/`; `src/shaders.cpp` only wraps it. Change that code here, never in the generated file. `shaders/ggx_albedo.slang` is generated too, but checked in: tables of how much light the GGX lobes reflect, for the energy compensation of metals, the coat and rough glass, from `scripts/make_ggx_albedo.py` (rerun it if the GGX formulas change).
- GPU: `src/gpu.h` is the interface (`Renderer::useGpu`), `src/metal_gpu.mm` the Metal backend (Objective-C++, macOS only; `src/gpu_none.cpp` elsewhere). Its kernels are in `shaders/gpu.slang` (`renderPass`, and `renderPassTranslucent` for a scene with a lampshade that light sampling aims at, which needs more registers), which the build turns into Metal source and embeds as a string (`cmake/embed_text.cmake`); Metal compiles it when the program starts; each GPU thread renders several pixels, one path step at a time (`stepPath`), so `shaders/path.slang` keeps the path's state in `PathState`. It binds the scene arrays as structured buffers, in declaration order, and the per-pass data as `GpuPass` (`src/shaders.h`): keep those in step. `tests/gpu_test.cpp` compares GPU and CPU images, and skips where there is no GPU.
- Denoising: `src/denoiser.h` wraps Intel Open Image Denoise (`src/denoiser.cpp`; `src/denoiser_none.cpp` with `-DPT_DENOISE=OFF`), a prebuilt shared library fetched by CMake. The albedo and normal images it needs come from `pixelFeatures` in `shaders/path.slang` (`Renderer::albedo`, `normal`). On Windows its DLLs are copied next to each program (`pt_copy_oidn_dlls`; new executables need it too).
- `tests/`: doctest unit tests, linked against `pathtracer_core`.
- `.github/workflows/ci.yml`: lint, build + test (Ubuntu, macOS), clang-tidy, and an informational Windows build + test (not required). Push once per change where you can, after running the tests, clang-tidy and pre-commit locally.

## Code style

- Formatting is enforced by clang-format (`.clang-format`: Allman braces, tabs, right-aligned pointers, 100-column limit). Run `pre-commit install` once to format on commit.
- clang-tidy config is in `.clang-tidy` (bugprone, analyzer, performance, a few modernize rules). Different clang-tidy versions disagree; CI pins `clang-tidy-18`. Use `// NOLINT(check): reason` only with a reason.
- To hide the reformat commit from `git blame`: `git config blame.ignoreRevsFile .git-blame-ignore-revs`.

## Workflow (GitHub Flow)

- Never push to `main`. It is protected: PR required, linear history, squash-merge only, and the four CI checks must pass (also for admins). Approvals required: 0.
- One short-lived branch per change, prefixed `feat/`, `bug/`, `test/` or `chore/`. Small, granular commits. Reference the issue the change belongs to in the PR (e.g. #117 for glTF and textures, #50 for a correctness leftover).
- Bug fixes: add a failing test first, then the fix.
- Commits are GPG-signed. If signing times out, ask the user to unlock their key (`! echo test | gpg --clearsign`); do not bypass signing.
- AI agents end commit messages and PR descriptions with the attribution lines their harness specifies (e.g. a `Co-Authored-By` trailer).

## Code review on PRs

Every PR gets a review by a sub-agent (the code review skill; in Claude Code, `/review <PR#>`) before it is merged. Publish the result on the PR, in this order:

1. A comment containing only the findings, starting with `**Code reviewer agent (<model name>)**`, where `<model name>` is the model that ran the review sub-agent.
2. Fix valid findings in a follow-up commit on the same branch.
3. A separate comment with the author's reply (what was fixed, what was not and why), starting with `**<model name>**`, where `<model name>` is the model that wrote the fixes and the reply.
4. Squash-merge once CI is green.

Take `<model name>` from your own system context (the model line your harness gives you), properly capitalised as a product name. Never copy a model name from an earlier comment, a previous session or this file, because it changes when the model does.

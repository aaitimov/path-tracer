# How the renderer works, and how it got onto the GPU

A walkthrough of the core of the path tracer: what happens to one pixel, and what changed between
the last plain C++ version (the tag `v1.0.0`) and now, where the same code runs on the CPU and on
the GPU. For the techniques themselves and what to read about them, see
[techniques.md](techniques.md).

## 1. One pixel, start to finish

The image is the average of many random samples per pixel. One sample is one *path*: a ray from the
camera that bounces around the scene until it ends, gathering light on the way. All of this is in
`shaders/path.slang`.

1. **A camera ray** (`startCameraPath`): two random numbers pick a point inside the pixel (the
   "jitter", which antialiases edges), and `cameraRayDirection` (`shaders/camera.slang`) turns it
   into a direction from the camera.
2. **One bounce** (`stepPath`), repeated until the path ends:
   - **Find the nearest surface** the ray hits (`intersectScene`, `shaders/scene.slang`). Nothing
     hit: the path ends.
   - **Light seen directly.** If that surface emits (a light), its light counts, either in full
     (seen from the camera, through glass or in a mirror-smooth metal) or weighted by *multiple importance sampling* (MIS),
     because light sampling at the previous bounce (below) could have found the same light too,
     and it must not count twice.
   - **Light sampling** ("next-event estimation"): pick a random point on a light
     (`sampleLight`, `shaders/lights.slang`), shoot a *shadow ray* towards it
     (`shadowTransmittance`: blocked by any surface except a window pane, which lets it through
     dimmed by the pane's colour and reflection), and add the light that arrives, weighted by the
     material (`evalBsdf`, `shaders/bsdf.slang`) and by MIS. This is what makes the image converge quickly: most light
     comes from here, not from bounces that happen to hit a light.
   - **Pick the next direction** from the material (`sampleBsdf`): random for a diffuse wall,
     around the reflection for a metal, tighter the smoother it is; for glass, reflected or
     refracted.
   - **Throughput** is what the light found further along this path will be multiplied by: the
     product of the materials' colours so far (divided by the sampling probabilities). Bounces off
     ordinary materials make it smaller; Russian roulette (next) scales the surviving paths back up.
   - **Russian roulette** (after 4 bounces): end the path at random, with a probability that grows
     as the throughput shrinks, and divide the survivors' throughput by their survival chance. This
     ends paths that carry little light without making the image darker on average.
3. **The running mean** (`addSample`): the pixel's value becomes the mean of all its samples so far.
   The viewer adds one sample per pixel per pass, so the picture gets less noisy pass by pass.
4. **Denoising**, optional (`--denoise`, the `D` key in the viewer; since #107): a neural network,
   Intel Open Image Denoise, removes the noise that is left. Besides the image it gets the albedo
   and normal of the surface each pixel sees (`pixelFeatures`), which tell it where the real edges
   are. It is not part of the Slang code; `src/denoiser.cpp` calls the library.

That algorithm has not changed since `v1.0.0`. The renders agree with that version's on average,
though not pixel for pixel: the random numbers are drawn differently now (#98), and two bug fixes
changed the scenes with a light panel or spheres slightly (#96, #102). What changed is where the code
lives, how the data is laid out, and how the work is scheduled.

## 2. What changed, and why

A GPU runs thousands of threads at once, in groups of 32 that execute the same instruction at the
same time (on Apple GPUs a *SIMD group*; NVIDIA calls it a warp). That shapes everything below: no
pointers between objects, no virtual functions, no hidden state, and code that keeps the threads of
a group doing the same thing.

### 2.1 The scene as flat arrays (#92 to #94)

In `v1.0.0` a scene was a list of objects: `TriangleMesh`es, each with its own BVH, spheres, and
`Light` objects with virtual functions (`AreaLight`, `PointLight`), each knowing its own shape. A
GPU cannot follow C++ pointers or call virtual functions.

Now the scene is a handful of arrays (`SceneArrays`, `src/shaders.h`). (Analytic spheres were an array
of their own until #133; since scenes became glTF, which has only meshes, spheres are meshes too.)

| Array | Holds |
|---|---|
| `triangles` | every triangle of every mesh, 64 bytes each: a corner, two edges, the normal and a material index |
| `materials` | type (standard, glass, thin glass), colour, roughness, metalness, specular weight, IOR, emission, textures |
| `bvh.nodes()` | one BVH over all the triangles, which are stored in its leaf order (a leaf's are at its `offset`) |
| `areaLights` | indices of the emitting triangles and their running total of area, to pick one by area |
| `pointLights` | position, intensity, colour |

A light is now just a triangle whose material emits; there are no light objects. Everything refers
to everything else by index, which means the same on the CPU and the GPU.

The C++ types (`Triangle`, `Material`, `Bvh::Node`, ...) have exactly the layout of the matching
Slang structs (`TriangleData`, ...): the same fields at the same byte offsets, sizes padded to
multiples of 16. So the shader code reads the C++ arrays *in place*, with no conversion, both when
the CPU runs it and when the arrays are copied to the GPU. `struct ShaderLayout` in `src/shaders.cpp`
checks every offset at compile time.

### 2.2 Random numbers without hidden state (#98, #106)

`v1.0.0` had a random number generator per CPU thread, reseeded for each pixel. A GPU has no
per-thread objects that live on between calls, and thousands of threads.

Now each sample of each pixel has a stream of its own, a key (`Rng` in `shaders/random.slang`): the
pixel (hashed with the seed), the sample's number in the pixel, and which number of the sample this
is (the *dimension*). The key is the whole state. Any thread, on any device, computing sample n of
pixel (x, y) gets the same numbers. This is why the GPU's image can be compared with the CPU's pixel
by pixel, which is how the sphere bug in #102 was found.

Since #106 the numbers are also *evenly spread* rather than independent ("quasi-Monte Carlo").
Independent random points clump and leave gaps; with 16 samples in a pixel, one quarter of it may
get 7 and another 1. Here sample n takes point n of a *Sobol sequence*, whose first 16 points put one in
each square of a 4 x 4 grid, its first 64 one in each of an 8 x 8 one, and so on. Each kind of draw
always takes the same dimension (the point in the pixel 0 and 1, then 8 per bounce: choosing a
light, the point on it, the BSDF direction, Russian roulette; `bounceDimension` in
`shaders/path.slang`), so that every one of them is evenly spread over a pixel's samples. To keep
the result unbiased and pixels independent, the points are *Owen-scrambled*, shuffled at random in a
way that keeps the even spread, with seeds from the pixel. The scrambling and the Sobol points cost a
few bit operations per number (there are no tables). On the Cornell scenes the error at 64 samples
per pixel drops by 6 to 26%.

### 2.3 One source in Slang (#91, #98 to #101)

All the code that renders (camera rays, intersection, BVH traversal, light sampling, materials, the
path loop) is written once, in [Slang](https://shader-slang.org), a shading language close to HLSL.
The build turns it into:

- **C++** for the CPU: `shaders/cpu.slang` lists the functions C++ may call (`export __extern_cpp`),
  the build generates one C++ file from it, and `src/shaders.cpp` wraps that for the rest of the
  program. `Renderer::render` now only runs `renderPixel` for every pixel on all cores.
- **Metal** source for the GPU: from `shaders/gpu.slang`, the kernel (below).

So there is one renderer, not a CPU one and a GPU one that could drift apart. The rule that keeps
this working: shader modules (`bsdf`, `scene`, `lights`, `path`, ...) contain only shader code, and
every C++ entry point lives in `shaders/cpu.slang` (the Slang compiler crashes if a Metal kernel
imports a module with C++ entry points).

### 2.4 Running it on the GPU (#103)

`src/metal_gpu.mm` is the Metal backend, in Objective-C++ (C++ plus Apple's `[object method:arg]`
syntax). What it does:

1. Once, when the viewer starts: find the GPU, compile the kernel's Metal source (embedded in the
   program by the build), and copy the scene's arrays into GPU buffers. On Apple silicon CPU and GPU
   share memory, so a buffer is ordinary memory both can see.
2. Every pass: copy the image in, start the kernel as a series of jobs (below), wait for all of
   them, copy the image back.

A pass is split into several GPU *jobs* (command buffers) of about 2^18 samples each, a few tens of
milliseconds: macOS stops a GPU job that runs for seconds, and the window would freeze meanwhile.
A job covers a band of rows and, when a pass has many samples per pixel, a chunk of them. A sample's
random numbers depend only on its pixel and number, so a chunk needs nothing from the one before but
the image.

If anything fails, the renderer goes on with the CPU (`Renderer::useGpu`, `gpuFailure`).

### 2.5 Making the GPU fast (#104)

The first GPU version was barely faster than the 8 CPU cores. Apple's GPU profiler (Instruments,
"Metal System Trace", or `xctrace` from the command line) showed why. Two ideas explain it:

- **Registers and occupancy.** Each GPU core has a fixed pool of registers, shared by the threads
  running on it. A thread that needs many registers leaves room for fewer threads at once
  ("occupancy"). Few threads means little to switch to while one waits for memory. If a thread
  needs more than it may have, the compiler *spills* values to memory, which is slow.
- **Divergence.** The 32 threads of a SIMD group move in lockstep. If some take a branch and
  others don't, the group runs both, masking off the threads each branch does not apply to. If one
  thread's loop runs 20 times and the others' 5, the group runs 20 times.

Two changes addressed the two big costs:

**A BVH walk without a stack** (`traverse`, `shaders/scene.slang`). Walking a tree normally keeps a
stack of nodes still to visit: go into one child, remember the other for later. On the GPU that
stack (64 entries) did not fit in registers and was spilled: 816 bytes per thread. Now the nodes
are stored in depth-first order (a node, then its whole left subtree, then its whole right
subtree), and each inner node records the index just past its subtree. Then:

- if the ray enters a node's box, or the node is a leaf, the next node to look at is simply the next
  one in the array;
- if it misses an inner node's box, jump to the index past its subtree, skipping all of it.

Nothing needs remembering. The price is a fixed order (first child first, rather than the child
nearer the ray first), which visits a few more boxes. On the GPU it is a third faster; on the CPU
the same speed.

**Path regeneration** (`PathState`, `stepPath`, and the kernel in `shaders/gpu.slang`). With one
thread per pixel, a SIMD group took as long as the longest of its 32 paths. Paths average a few
bounces, but the longest of 32 is often 15 to 20. Now the path loop is split into single bounces:
the path's state lives in a `PathState` (ray, colour gathered, throughput, bounce count, ...), and
`stepPath` advances it by one bounce. A job starts up to 32768 threads, n say; each takes every
n-th pixel of the job's band of rows, and in one loop it steps its path, and whenever the path
ends, it adds the sample to the pixel and starts the next path (the next sample, or the next pixel)
right away. The threads of a
group stay busy instead of waiting. The CPU calls the same `stepPath` in a plain loop
(`tracePath`), so both still compute exactly the same thing.

Tried and dropped: a cheaper hash for the random numbers, smaller stacks, other thread group sizes.
None made a difference.

Result on an M1, per 512x512 pass at one sample per pixel: the Cornell box in 22 ms on the GPU
against 48 ms on all CPU cores (the first GPU version: 40 ms).

### 2.6 What is still left on the table

- **Occupancy** is still low (about 17% of the GPU's thread slots): the kernel is one big function
  (a *megakernel*) and needs many registers.
- **Divergence inside a bounce**: a group whose threads hit different materials runs every
  material's code.
- The usual next step is **wavefront path tracing** (Laine, Karras and Aila, 2013): split the
  bounce into stages (find hits, shade each material, shadow rays), each its own small kernel, with
  the paths sorted between stages so that threads in a group do the same thing. Much more code; not
  planned yet.

## 3. Where to look

| To understand | Read |
|---|---|
| The path loop | `stepPath`, `renderPixel` in `shaders/path.slang` |
| Hitting things | `intersectTriangle`, `traverse` in `shaders/scene.slang` |
| Lights | `sampleLight`, `lightPdfSolidAngle` in `shaders/lights.slang` |
| Materials | `evalBsdf`, `pdfBsdf`, `sampleBsdf` in `shaders/bsdf.slang` |
| Random numbers | `shaders/random.slang` |
| Building the tree | `src/bvh.cpp` |
| The CPU side | `Renderer::render` in `src/renderer.cpp`, the wrappers in `src/shaders.cpp` |
| The GPU side | the kernels `renderPass` and `renderPassTranslucent` (for scenes with a lampshade to aim at) in `shaders/gpu.slang`, the host code in `src/metal_gpu.mm` |
| That they agree | `tests/gpu_test.cpp` |

To compare with the plain C++ version: `git show v1.0.0:src/renderer.cpp` (the old `tracePath`).

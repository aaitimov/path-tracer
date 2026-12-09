# The realtime viewer

`path-tracer-viewer` opens a window and shows a scene being refined pass by pass: it starts noisy and
gets cleaner every moment. Drag the mouse to look around; the picture follows at once, in a coarse
version, and refines again when you stop.

It works on macOS, Linux and Windows through [SDL3](https://libsdl.org). It is built by default;
`-DPT_BUILD_VIEWER=OFF` leaves it out, along with the SDL3 download and the need for a windowing library.

## Build

```sh
cmake -B build
cmake --build build --target path-tracer-viewer
```

CMake uses an SDL3 it finds on the system, and otherwise downloads and builds release 3.4.22 itself
(static, about half a minute). On Linux the build needs the windowing development packages first;
on Ubuntu or Debian:

```sh
sudo apt-get install build-essential cmake pkg-config libx11-dev libxext-dev libxrandr-dev \
  libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libdrm-dev \
  libgbm-dev libgl1-mesa-dev libegl1-mesa-dev libwayland-dev libdecor-0-dev libdbus-1-dev libudev-dev
```

(SDL's own list is in its `docs/README-linux.md`; other distributions are covered there.) macOS and
Windows need nothing extra.

## Run

```sh
./build/path-tracer-viewer --scene scenes/cornell-glossy.json
```

| Input | Does |
| --- | --- |
| Left drag | Orbit around the target. The scene follows the mouse like a turntable. |
| Shift + left drag, or middle or right drag | Slide the view sideways and up or down |
| Mouse wheel | Zoom |
| `R` | Back to the scene's own camera |
| `S` | Save the current image as `viewer YYYY-MM-DD HH-MM-SS.bmp` |
| `Esc` | Quit |

The window title shows the samples per pixel so far, the time of the last pass and the render size.
The window can be resized; the image is rendered at the window's size.

| Option | Default | Meaning |
| --- | --- | --- |
| `--scene PATH` | required | JSON scene file ([format](scene-format.md)) |
| `--width N`, `--height N` | 512 | Starting window size, 16 to 8192 |
| `--max-samples N` | 1024 | Stop refining at this many samples per pixel; the processor then idles |
| `--seed N` | random | Same seed and same inputs give the same image |
| `--gpu` | off | Render on the GPU (Metal, macOS only so far); falls back to the CPU, saying why, if there is none or it fails later |
| `--frames N`, `--screenshot PATH` | off | Run N passes, write the image to a BMP and exit (for tests; see below) |

## How it works

- The picture is rendered one sample per pixel at a time, and each pass is folded into a running
  average (`Renderer::render`, [techniques](techniques.md)). When nothing changes it just gets cleaner.
- Any input restarts the average. While you are moving, and for 150 ms after, it is rendered at a
  quarter of the size in each direction so it keeps up with the mouse; then it renders at full size.
  That logic is `ViewController` and the camera maths `OrbitCamera`, both in the core library with
  their own tests, so the window is only a thin shell around them.
- The speed is the renderer's: on an M1, a 512x512 pass of the Cornell box takes about 70 ms, so it
  refines at about 14 passes a second, and the coarse preview is much faster. Heavy scenes are slower.
- Once `--max-samples` is reached it waits for input without using the processor.
- With `--gpu`, each pass runs on the GPU instead: the same Slang code (`renderPixel` in
  `shaders/path.slang`) with the same random numbers, so the image agrees with the CPU's up to float
  rounding. The window title then shows the GPU's name. On an M1 it is not yet much faster than
  the CPU (about 40 ms against 49 ms per 512x512 pass of the Cornell box, and slower on the glossy
  scene), which is why it is not the default; see issue #7.

## Running without a window

`--frames` and `--screenshot` let it run in a test or a script. With SDL's dummy video driver it needs
no display at all:

```sh
SDL_VIDEODRIVER=dummy ./build/path-tracer-viewer --scene scenes/cornell.json --frames 30 \
  --screenshot out.bmp --seed 1
```

## Not yet

Reloading a scene while it runs, controls for materials or lights, saving at a higher quality than
what is on screen, and a first-person (fly) camera.

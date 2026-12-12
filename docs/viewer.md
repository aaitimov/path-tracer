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
./build/path-tracer-viewer --scene scenes/cornell-glossy.gltf
```

| Input | Does |
| --- | --- |
| Left drag | Orbit around the target. The scene follows the mouse like a turntable. |
| Shift + left drag, or middle or right drag | Slide the view sideways and up or down |
| Mouse wheel | Zoom |
| `R` | Back to the scene's own camera |
| `D` | Denoising on or off (Intel Open Image Denoise; the title says "denoised"). While the image refines it uses OIDN's fast setting (about 20 ms per 512 x 512 image on an M1), and when refining stops, its best (sharper, about 70 ms) once more. With denoising on, refining stops at 128 samples per pixel |
| `+`, `-`, `0` | Exposure half a stop brighter, half a stop darker, back to 0 (the title shows it); the image is not rendered again |
| `T` | Tone mapping: clip or filmic (the title says "filmic"); see `--tone-map` |
| `Cmd+S` (File > Export Image… on macOS) or `Ctrl+S` | Save the image shown (denoised if denoising is on, with the exposure and tone mapping shown): a save dialog opens, suggesting `viewer YYYY-MM-DD HH-MM-SS.png` in the current folder. PNG, or BMP for a name ending in `.bmp` (or with the BMP filter chosen); a name with neither gets the filter's extension. The image keeps refining while the dialog is open, and the image at the moment you confirm is saved. Where there is no save dialog (Linux without xdg-desktop-portal or zenity), it is saved under the suggested name straight away |
| `Esc` | Quit |

The window title shows the samples per pixel so far, the time of the last pass and the render size.
The window can be resized; the image is rendered at the window's size.

| Option | Default | Meaning |
| --- | --- | --- |
| `--scene PATH` | required | glTF 2.0 scene file ([what is read](scene-format.md)) |
| `--width N`, `--height N` | 512 | Starting window size, 16 to 8192 |
| `--max-samples N` | 1024, 128 when denoising | Stop refining at this many samples per pixel; the processor then idles. A denoised image hardly changes after about a hundred |
| `--seed N` | random | Same seed and same inputs give the same image on the same device (the GPU's agrees with the CPU's only up to float rounding; `--cpu` for the CPU's) |
| `--denoise` | off | Start with denoising on (the `D` key toggles it) |
| `--environment PATH`, `--environment-intensity X`, `--environment-rotation DEG` | the scene's | Light the scene with an environment map (a Radiance `.hdr` image), as in the command-line renderer ([README](../README.md#run)) |
| `--exposure EV`, `--tone-map clip\|filmic` | 0, `clip` | The starting exposure and tone mapping, as in the command-line renderer (the keys change them) |
| `--cpu` | off | Render on the CPU even if there is a GPU. Without it the GPU renders where this build has one (Metal, macOS only so far), and the viewer falls back to the CPU, saying why, if there is none or it fails later |
| `--frames N`, `--screenshot PATH` | off | Run N passes, write the image (PNG or BMP, by the extension) and exit (for tests; see below) |

## How it works

- The picture is rendered one sample per pixel at a time, and each pass is folded into a running
  average (`Renderer::render`, [techniques](techniques.md)). When nothing changes it just gets cleaner.
- Any input restarts the average. While you are moving, and for 150 ms after, it is rendered at a
  quarter of the size in each direction so it keeps up with the mouse; then it renders at full size.
  That logic is `ViewController` and the camera maths `OrbitCamera`, both in the core library with
  their own tests, so the window is only a thin shell around them.
- The speed is the renderer's (below for numbers): the Cornell box at 512x512 refines at about 40
  passes a second on an M1's GPU, and the coarse preview is much faster. Heavy scenes are slower.
- Once `--max-samples` is reached it waits for input without using the processor.
- Where there is a GPU, the passes run on it: the same Slang code as on the CPU (`stepPath` in
  `shaders/path.slang`) with the same random numbers, so the image agrees with the CPU's up to float
  rounding. The window title shows the device. On an M1 a 512x512 pass of the Cornell box takes
  about 22 ms on the GPU against 48 ms on all 8 CPU cores; the glossy scene, whose paths are much
  longer, about 52 ms against 62.

## Running without a window

`--frames` and `--screenshot` let it run in a test or a script. With SDL's dummy video driver it needs
no display at all:

```sh
SDL_VIDEODRIVER=dummy ./build/path-tracer-viewer --scene scenes/cornell.gltf --frames 30 \
  --screenshot out.png --seed 1
```

## Not yet

Reloading a scene while it runs, controls for materials or lights, saving at a higher quality than
what is on screen, and a first-person (fly) camera.

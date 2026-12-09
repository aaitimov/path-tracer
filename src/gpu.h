#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "camera.h"
#include "image.h"
#include "shaders.h"

/* Renders on a GPU, with the kernel in shaders/gpu.slang: every pixel runs the same renderPixel as
 * on the CPU (Renderer::render), with the same random numbers. Metal on macOS; other systems have
 * no GPU backend yet (makeGpu says so). */
class Gpu
{
public:
	virtual ~Gpu() = default;

	/* Adds `samples` samples to every pixel of `image`, whose mean over `before` samples it holds,
	 * in pass `pass` of a render with `seed`. The image must have the camera's size. Blocks until
	 * the GPU is done. A pass should stay short (well under a second): macOS may stop a GPU job
	 * that runs for several seconds, and the window would not be redrawn in the meantime. */
	virtual void render(const Camera &camera, std::uint64_t seed, unsigned pass, unsigned before,
						unsigned samples, Image &image) = 0;

	/* The GPU's name, e.g. "Apple M1". */
	virtual std::string name() const = 0;
};

/* A GPU with the scene's arrays copied to it (they are not used afterwards), or nullptr if this
 * build or machine has none, with the reason in `reason`. */
std::unique_ptr<Gpu> makeGpu(const SceneArrays &scene, std::string &reason);

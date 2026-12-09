#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "camera.h"
#include "image.h"
#include "shaders.h"

/* Renders on a GPU, with the kernel in shaders/gpu.slang: every pixel gets the same path steps
 * (stepPath in shaders/path.slang) as with renderPixel on the CPU (Renderer::render), with the same
 * random numbers. Metal on macOS; other systems have
 * no GPU backend yet (makeGpu says so). */
class Gpu
{
public:
	virtual ~Gpu() = default;

	/* Adds `samples` samples to every pixel of `image`, whose mean over `before` samples it holds,
	 * in pass `pass` of a render with `seed`. The image must have the camera's size. Blocks until
	 * the GPU is done. A big pass is split into several GPU jobs (macOS stops one that runs for
	 * seconds). Throws std::runtime_error if the GPU fails, and then leaves `image` as it was. */
	virtual void render(const Camera &camera, std::uint64_t seed, unsigned pass, unsigned before,
						unsigned samples, Image &image) = 0;

	/* The GPU's name, e.g. "Apple M1". */
	virtual std::string name() const = 0;
};

/* A GPU with the scene's arrays copied to it (they are not used afterwards), or nullptr if this
 * build or machine has none or it cannot be set up, with the reason in `reason`. Does not throw. */
std::unique_ptr<Gpu> makeGpu(const SceneArrays &scene, std::string &reason);

/* Whether this build has a GPU backend and the machine a GPU for it. If so, makeGpu failing is an
 * error rather than an absent GPU (the tests rely on this). */
bool hasGpuDevice();

#pragma once
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include "camera.h"
#include "scene.h"
#include "image.h"
#include "random.h"

class Gpu;

class Renderer
{
private:
	Camera m_camera;
	std::unique_ptr<Scene> m_scene;
	std::unique_ptr<Image> m_image;
	unsigned m_samples = 0;		// samples per pixel in the image so far
	std::uint64_t m_seed;		// of the random numbers; a random one unless setSeed is called
	std::unique_ptr<Gpu> m_gpu; // renders instead of the CPU when set (useGpu)
	std::string m_gpuFailure;	// why the GPU was given up during a render, if it was
	// For a denoiser: the albedo and normal images, made when asked for (computeFeatures), and from
	// how many samples' points.
	std::unique_ptr<Image> m_albedo;
	std::unique_ptr<Image> m_normal;
	unsigned m_featureSamples = 0;

	void computeFeatures();

public:
	Renderer(const Camera &camera, std::unique_ptr<Scene> scene);
	~Renderer();
	Renderer(Renderer &&) noexcept;
	Renderer &operator=(Renderer &&) noexcept;

	/* Renders on the GPU from now on, if this build and machine have one (src/gpu.h), and returns
	 * true. Otherwise returns false, keeps rendering on the CPU, and puts the reason in `reason`.
	 * The GPU runs the same code with the same random numbers, so the images agree with the
	 * CPU's up to float rounding (which can send a path a different way). If the GPU fails during
	 * a render, that pass and all later ones render on the CPU instead (gpuFailure says why). */
	bool useGpu(std::string &reason);

	/* Renders on this GPU from now on (for tests; useGpu above picks the machine's). */
	void useGpu(std::unique_ptr<Gpu> gpu);

	/* The name of the GPU rendering, or empty when the CPU renders. */
	std::string gpuName() const;

	/* Why the GPU was given up during a render, or empty if it was not. */
	const std::string &gpuFailure() const;

	/* Adds `samples` more samples to every pixel; the image is the mean of all samples so far.
	 * Every call draws new random numbers, so calling it again refines the image (an interactive
	 * viewer does that pass after pass). For a given seed (setSeed), the same number of samples
	 * gives a bit-identical image on the CPU, however it is split into calls, and on a given GPU;
	 * the CPU and a GPU agree up to float rounding (useGpu).
	 *
	 * Not thread-safe: call it from one thread at a time (on the CPU it uses all cores itself). The
	 * image is a float running mean, which stops improving at about 16 million samples per pixel
	 * (2^24, a few weeks of one sample per pass in a viewer); the sample counter wraps at 4
	 * billion. */
	void render(unsigned samples);

	/* Sets the seed of the random numbers and starts again (as reset() does). Renders with the
	 * same seed, scene, camera and sequence of render() calls are bit-identical. */
	void setSeed(std::uint64_t seed);

	/* Throws the image away and starts again from no samples, and from the first random stream:
	 * the first render() after it gives what a new Renderer's would. */
	void reset();

	/* Replaces the camera (the image is reallocated if its size changes) and starts again. */
	void setCamera(const Camera &camera);

	/* Samples per pixel in the image. */
	unsigned samples() const;

	/* The light arriving along a camera ray, estimated with one random path whose numbers come from
	 * `rng`. One Rng is one path: the dimensions of each bounce are fixed (shaders/path.slang), so
	 * tracing again with the same Rng gives the same path. Use Rng(seed, x, y, n) with a new n (or
	 * pixel) for every path. */
	Color tracePath(const Ray &ray, Rng &rng) const;

	const Image &image() const;

	/* What a denoiser (src/denoiser.h) needs besides image(): the albedo of the surface each pixel
	 * sees, and its normal (-1 to 1 per channel), free of noise. Computed on the CPU through the
	 * points of the pixel the image's first samples went through, so that edges match: as many as
	 * the image has, rounded down to a power of two (so they are recomputed only at 1, 2, 4, ...
	 * samples) and at most kMaxFeatureSamples, beyond which edges hardly change. Kept until the
	 * camera or the seed changes, or the image's samples reach the next power of two. */
	const Image &albedo();
	const Image &normal();
	static constexpr unsigned kMaxFeatureSamples = 16;
};

/* Renders on the GPU from now on if this build and machine have one (Renderer::useGpu), and
 * returns its name; otherwise returns "CPU". Says why in `warnings` if there is a GPU it cannot
 * use; builds without a GPU backend (Linux, Windows) render on the CPU without comment. */
std::string useGpuIfAvailable(Renderer &renderer, std::ostream &warnings);

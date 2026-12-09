#pragma once
#include <cstdint>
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
	unsigned m_passes = 0;		// how many times render() added samples since the last reset
	std::uint64_t m_seed;		// of the random numbers; a random one unless setSeed is called
	std::unique_ptr<Gpu> m_gpu; // renders instead of the CPU when set (useGpu)

public:
	Renderer(const Camera &camera, std::unique_ptr<Scene> scene);
	~Renderer();
	Renderer(Renderer &&) noexcept;
	Renderer &operator=(Renderer &&) noexcept;

	/* Renders on the GPU from now on, if this build and machine have one (src/gpu.h), and returns
	 * true. Otherwise returns false, keeps rendering on the CPU, and puts the reason in `reason`.
	 * The GPU runs the same code with the same random numbers, so the images agree with the
	 * CPU's up to float rounding (which can send a path a different way). Each render() call is
	 * one GPU job, which should stay well under a second: render a few samples per call. */
	bool useGpu(std::string &reason);

	/* The name of the GPU rendering, or empty when the CPU renders. */
	std::string gpuName() const;

	/* Adds `samples` more samples to every pixel; the image is the mean of all samples so far.
	 * Every call draws new random numbers, so calling it again refines the image (an interactive
	 * viewer does that pass after pass). For a given seed (setSeed), the same sequence of calls
	 * gives a bit-identical image.
	 *
	 * Not thread-safe: call it from one thread at a time (it uses all cores itself). The image is a
	 * float running mean, which stops improving at about 16 million samples per pixel (2^24, a
	 * few weeks of one sample per pass in a viewer); the sample counter wraps at 4 billion. */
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

	/* The light arriving along a camera ray, estimated with random numbers from `rng`. */
	Color tracePath(const Ray &ray, Rng &rng) const;

	/* The random numbers of pixel (x, y) in pass `pass` (0 for the first since the last reset). */
	Rng pixelRng(unsigned x, unsigned y, unsigned pass) const;

	const Image &image() const;
};

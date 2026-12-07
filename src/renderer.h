#pragma once
#include <memory>
#include "camera.h"
#include "scene.h"
#include "image.h"

class Renderer
{
private:
	Camera m_camera;
	std::unique_ptr<Scene> m_scene;
	std::unique_ptr<Image> m_image;
	unsigned m_samples = 0; // samples per pixel in the image so far
	unsigned m_passes = 0;	// how many times render() added samples since the last reset

public:
	Renderer(const Camera &camera, std::unique_ptr<Scene> scene);

	/* Adds `samples` more samples to every pixel; the image is the mean of all samples so far.
	 * Every call draws new random numbers, so calling it again refines the image (an interactive
	 * viewer does that pass after pass). For a given seed, the same sequence of calls gives a
	 * bit-identical image.
	 *
	 * Not thread-safe: call it from one thread at a time (it uses all cores itself). The image is a
	 * float running mean, which stops improving at about 16 million samples per pixel (2^24, a
	 * few weeks of one sample per pass in a viewer); the sample counter wraps at 4 billion. */
	void render(unsigned samples);

	/* Throws the image away and starts again from no samples, and from the first random stream:
	 * the first render() after it gives what a new Renderer's would. */
	void reset();

	/* Replaces the camera (the image is reallocated if its size changes) and starts again. */
	void setCamera(const Camera &camera);

	/* Samples per pixel in the image. */
	unsigned samples() const;

	Color tracePath(const Ray &ray) const;

	const Image &image() const;
};

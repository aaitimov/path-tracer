#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <string>

#include "renderer.h"
#include "test_scenes.h"

/* The GPU renderer (src/gpu.h) runs the same Slang code as the CPU, with the same random numbers. A
 * path takes the same turns on both until float rounding, which differs (the GPU compiler may fuse
 * and reorder operations), sends it another way; so the images agree closely, but not bit for bit.
 * Where this build or machine has no GPU (other systems than macOS, or a CI machine without one),
 * the tests check that and stop. */

namespace
{
Renderer renderer(const std::string &scene, unsigned size, std::uint64_t seed)
{
	LoadedScene loaded = loadSceneByName(scene);
	Renderer result(loaded.camera.makeCamera(size, size), std::move(loaded.scene));
	result.setSeed(seed);
	return result;
}

double sum(const Image &image)
{
	double total = 0.0;
	for (unsigned y = 0; y < image.height(); ++y)
	{
		for (unsigned x = 0; x < image.width(); ++x)
		{
			const Color &c = image.at(x, y);
			total += c.r + c.g + c.b;
		}
	}
	return total;
}

// The share of pixels whose channels agree to within 1e-4, relative to the value (or absolute,
// below 1).
double agreeing(const Image &a, const Image &b)
{
	unsigned count = 0;
	for (unsigned y = 0; y < a.height(); ++y)
	{
		for (unsigned x = 0; x < a.width(); ++x)
		{
			const Color &p = a.at(x, y);
			const Color &q = b.at(x, y);
			bool close = true;
			for (const auto &[u, v] : {std::pair{p.r, q.r}, {p.g, q.g}, {p.b, q.b}})
			{
				close = close && std::fabs(u - v) <= 1e-4f * std::fmax(1.f, std::fabs(u));
			}
			count += close ? 1 : 0;
		}
	}
	return static_cast<double>(count) / (a.width() * a.height());
}

// Whether this build and machine render on a GPU; says why not otherwise.
bool haveGpu(Renderer &r)
{
	std::string reason;
	if (r.useGpu(reason))
	{
		return true;
	}
	MESSAGE("no GPU, so nothing to compare: " << reason);
	CHECK_FALSE(reason.empty());
	CHECK(r.gpuName().empty());
	return false;
}
} // namespace

TEST_CASE("gpu: every scene renders as on the CPU, up to float rounding")
{
	for (const std::string scene : {"cornell", "cornell-mirror-spheres", "cornell-glossy",
									"cornell-plastic", "cornell-teapot"})
	{
		CAPTURE(scene);
		Renderer cpu = renderer(scene, 64, 7);
		Renderer gpu = renderer(scene, 64, 7);
		if (!haveGpu(gpu))
		{
			return;
		}
		CHECK_FALSE(gpu.gpuName().empty());
		// Several passes of a few samples, as the viewer renders.
		for (unsigned samples : {1u, 3u, 4u})
		{
			cpu.render(samples);
			gpu.render(samples);
		}
		CHECK(gpu.samples() == 8);
		// Most pixels agree to float rounding; the rest took a different turn somewhere and are
		// another estimate of the same pixel.
		CHECK(agreeing(cpu.image(), gpu.image()) > 0.85);
		CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
	}
}

TEST_CASE("gpu: reset and a new camera size start again, as on the CPU")
{
	Renderer cpu = renderer("cornell", 32, 3);
	Renderer gpu = renderer("cornell", 32, 3);
	if (!haveGpu(gpu))
	{
		return;
	}
	gpu.render(2);
	gpu.reset();
	gpu.render(1);
	cpu.render(1);
	CHECK(agreeing(cpu.image(), gpu.image()) > 0.85);

	// A bigger image needs a bigger buffer on the GPU, and a non-square one tests the row length.
	const Camera wide = loadSceneByName("cornell").camera.makeCamera(48, 20);
	cpu.setCamera(wide);
	gpu.setCamera(wide);
	cpu.render(2);
	gpu.render(2);
	CHECK(gpu.image().width() == 48);
	CHECK(gpu.image().height() == 20);
	CHECK(agreeing(cpu.image(), gpu.image()) > 0.85);
}

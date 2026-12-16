#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "test_scenes.h"
#include "random.h"
#include "light.h"
#include "renderer.h"
#include "texture.h"

namespace
{
struct RegionMedian
{
	double r = 0, g = 0, b = 0;
	double luminance() const
	{
		return 0.2126 * r + 0.7152 * g + 0.0722 * b;
	}
};

double median(std::vector<double> values)
{
	std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
	return values[values.size() / 2];
}

// Per-channel median over a region. Medians rather than means: with correct direct lighting a few
// firefly pixels at low sample counts would dominate a mean.
RegionMedian regionMedian(const Image &image, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
	std::vector<double> r, g, b;
	for (unsigned y = y0; y < y1; y++)
	{
		for (unsigned x = x0; x < x1; x++)
		{
			const Color &c = image.at(x, y);
			r.push_back(c.r);
			g.push_back(c.g);
			b.push_back(c.b);
		}
	}
	RegionMedian m;
	m.r = median(r);
	m.g = median(g);
	m.b = median(b);
	return m;
}

const unsigned size = 32;
const unsigned samples = 64;

// Renders once and shares the result: doctest re-runs a test body for every subcase.
const Image &smallCornellBoxRender()
{
	static std::unique_ptr<Renderer> renderer = [] {
		auto scene = cornellBoxScene();
		auto r = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
		r->setSeed(1234);
		r->render(samples);
		return r;
	}();
	return renderer->image();
}
} // namespace

// Statistical regression test: renders a small Cornell box and checks region averages against
// bounds that are about 2x wider than the observed values. Medians are used because direct lighting
// at 16 spp produces bright firefly pixels that would dominate a mean. The renderer is
// multithreaded with a shared generator, so exact pixel values are not reproducible; once the RNG
// race is fixed (bug/threaded-rng-race) this can become an exact golden-image comparison.
TEST_CASE("Cornell box render has the expected overall appearance")
{
	const Image &img = smallCornellBoxRender();

	SUBCASE("overall brightness")
	{
		RegionMedian all = regionMedian(img, 0, 0, size, size);
		CHECK(all.luminance() > 0.035);
		CHECK(all.luminance() < 0.09);
	}

	SUBCASE("left wall is red")
	{
		RegionMedian left = regionMedian(img, 1, 8, 5, 24);
		CHECK(left.r > 0.07);
		CHECK(left.r < 0.2);
		CHECK(left.r > 10 * left.g);
		CHECK(left.r > 10 * left.b);
	}

	SUBCASE("right wall is green")
	{
		RegionMedian right = regionMedian(img, size - 5, 8, size - 1, 24);
		CHECK(right.g > 0.02);
		CHECK(right.g < 0.065);
		CHECK(right.g > 5 * right.r);
		CHECK(right.g > 5 * right.b);
	}

	SUBCASE("ceiling light is much brighter than the rest of the scene")
	{
		RegionMedian light = regionMedian(img, 13, 3, 19, 5);
		CHECK(light.luminance() > 2.5);
		CHECK(light.luminance() < 10.0);
	}

	SUBCASE("floor is lit and tinted a little by the walls")
	{
		RegionMedian floor = regionMedian(img, 8, size - 6, 24, size - 1);
		CHECK(floor.luminance() > 0.02);
		CHECK(floor.luminance() < 0.09);
		CHECK(floor.r < 2.5 * floor.g);
		CHECK(floor.g < 2.5 * floor.r);
	}

	// Regression for normals not facing the ray (faces were lit from the wrong side) and for
	// one-sided lighting (a light behind a surface must not light it). The ceiling light is behind
	// the front block's camera-facing face, so that face receives only bounced light and is dark,
	// while the top face sees the light directly.
	SUBCASE("block faces are lit according to where the light is")
	{
		RegionMedian frontFace = regionMedian(img, 16, 22, 23, 28);
		RegionMedian topFace = regionMedian(img, 16, 20, 23, 21);
		RegionMedian tallBlock = regionMedian(img, 9, 15, 15, 25);
		CHECK(frontFace.luminance() > 0.004);
		CHECK(frontFace.luminance() < 0.03);
		CHECK(topFace.luminance() > 0.12);
		CHECK(topFace.luminance() < 0.5);
		CHECK(topFace.luminance() > 5 * frontFace.luminance());
		CHECK(tallBlock.luminance() > 0.035);
		CHECK(tallBlock.luminance() < 0.15);
	}
}

namespace
{
std::unique_ptr<Renderer> renderCornellBox(unsigned seed, unsigned size, unsigned spp)
{
	auto scene = cornellBoxScene();
	auto renderer = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
	renderer->setSeed(seed);
	renderer->render(spp);
	return renderer;
}

bool identical(const Image &a, const Image &b)
{
	for (unsigned y = 0; y < a.height(); y++)
	{
		for (unsigned x = 0; x < a.width(); x++)
		{
			const Color &p = a.at(x, y), &q = b.at(x, y);
			if (p.r != q.r || p.g != q.g || p.b != q.b)
			{
				return false;
			}
		}
	}
	return true;
}
} // namespace

TEST_CASE("rendering with the same seed is reproducible, despite multithreading")
{
	auto first = renderCornellBox(99, 40, 8);
	auto second = renderCornellBox(99, 40, 8);
	CHECK(identical(first->image(), second->image()));
}

TEST_CASE("rendering with different seeds gives different images")
{
	auto first = renderCornellBox(1, 40, 8);
	auto second = renderCornellBox(2, 40, 8);
	CHECK_FALSE(identical(first->image(), second->image()));
}

TEST_CASE("a pixel of a threaded render equals the same pixel computed alone on this thread")
{
	// Proves a pixel's value depends only on (seed, x, y), not on which worker thread ran it or
	// when.
	const unsigned size = 40, spp = 8;
	auto rendered = renderCornellBox(7, size, spp);

	auto scene = cornellBoxScene();
	Renderer reference(cornellBoxCamera(size, size), std::move(scene));
	reference.setSeed(7);
	Camera camera = cornellBoxCamera(size, size);

	const unsigned pixels[][2] = {{0, 0}, {3, 5}, {20, 11}, {39, 39}, {17, 30}};
	for (const auto &p : pixels)
	{
		Color average;
		for (unsigned i = 1; i <= spp; i++)
		{
			Rng rng(7, p[0], p[1], i - 1); // sample i - 1 of the pixel
			float jitterX = rng.nextFloat();
			float jitterY = rng.nextFloat();
			Color c = reference.tracePath(
				camera.generateRay(p[0] + jitterX - 0.5f, p[1] + jitterY - 0.5f), rng);
			average = (average * static_cast<float>(i - 1) + c) / static_cast<float>(i);
		}
		const Color &expected = rendered->image().at(p[0], p[1]);
		CAPTURE(p[0]);
		CAPTURE(p[1]);
		CHECK(average.r == expected.r);
		CHECK(average.g == expected.g);
		CHECK(average.b == expected.b);
	}
}

TEST_CASE("a path trapped in a closed white box still terminates")
{
	// A closed diffuse box with albedo 1 and no light: the path throughput stays 1, so Russian
	// roulette never ends the path. Only a cap on the number of bounces does.
	auto scene = std::make_unique<Scene>();
	const MaterialId white = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	std::vector<Triangle> box;
	auto quad = [&](Vec3f a, Vec3f b, Vec3f c, Vec3f d) {
		box.emplace_back(a, b, c, white);
		box.emplace_back(c, d, a, white);
	};
	const float s = 100.f;
	quad(Vec3f(-s, -s, -s), Vec3f(s, -s, -s), Vec3f(s, s, -s), Vec3f(-s, s, -s));
	quad(Vec3f(-s, -s, s), Vec3f(-s, s, s), Vec3f(s, s, s), Vec3f(s, -s, s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, s, -s), Vec3f(-s, s, s), Vec3f(-s, -s, s));
	quad(Vec3f(s, -s, -s), Vec3f(s, -s, s), Vec3f(s, s, s), Vec3f(s, s, -s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, -s, s), Vec3f(s, -s, s), Vec3f(s, -s, -s));
	quad(Vec3f(-s, s, -s), Vec3f(s, s, -s), Vec3f(s, s, s), Vec3f(-s, s, s));

	scene->addMesh(box);
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 1.f, 0.f), 60.0, 8, 8),
		std::move(scene));

	Rng rng(3, 0, 0, 0);
	Color c = renderer.tracePath(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.3f, 0.2f, 1.f)), rng);
	CHECK(std::isfinite(c.r + c.g + c.b));
}

TEST_CASE("a pixel is lit exactly when the pixel is covered, not shifted by half a pixel")
{
	// A 1x1 light quad facing the camera, which looks at it from distance 1 with a 90 degree
	// vertical field of view: the image plane at the quad spans -1..1, so each of the 8 pixels is
	// 0.25 wide and the quad covers exactly the middle 4x4 pixels (columns and rows 2 to 5). Every
	// sample inside a pixel hits the light or none does, so those pixels are fully lit and the
	// others black. A half-pixel shift of the samples lights columns 1 and 5 by half.
	auto scene = std::make_unique<Scene>();
	const MaterialId lamp =
		scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)).emitting(Color(1.f, 1.f, 1.f)));
	std::vector<Triangle> quad;
	quad.emplace_back(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f),
					  lamp);
	quad.emplace_back(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f), Vec3f(-0.5f, 0.5f, 0.f),
					  lamp);
	scene->addMesh(quad);
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 90.f, 8, 8),
		std::move(scene));
	renderer.setSeed(5);
	renderer.render(64);

	for (unsigned y = 0; y < 8; ++y)
	{
		for (unsigned x = 0; x < 8; ++x)
		{
			const bool covered = x >= 2 && x <= 5 && y >= 2 && y <= 5;
			CAPTURE(x);
			CAPTURE(y);
			// Not exact: the triangle test accepts a hit a hair outside an edge (kEdgeEpsilon), so
			// now and then a sample at the very rim of a pixel next to the light counts as a hit.
			// A half-pixel shift is off by about 0.5, far above this tolerance.
			CHECK(std::abs(renderer.image().at(x, y).r - (covered ? 1.f : 0.f)) < 0.05f);
		}
	}
}

namespace
{
bool sameImage(const Image &a, const Image &b)
{
	if (a.width() != b.width() || a.height() != b.height())
	{
		return false;
	}
	for (unsigned y = 0; y < a.height(); ++y)
	{
		for (unsigned x = 0; x < a.width(); ++x)
		{
			const Color &p = a.at(x, y);
			const Color &q = b.at(x, y);
			if (p.r != q.r || p.g != q.g || p.b != q.b)
			{
				return false;
			}
		}
	}
	return true;
}

Image copyOf(const Image &image)
{
	return image;
}

Renderer cornellRenderer(unsigned size)
{
	return Renderer(cornellBoxCamera(size, size), cornellBoxScene());
}
} // namespace

TEST_CASE("progressive: render adds samples, and samples() counts them per pixel")
{
	Renderer renderer = cornellRenderer(12);
	CHECK(renderer.samples() == 0);
	renderer.setSeed(21);
	renderer.render(3);
	CHECK(renderer.samples() == 3);
	renderer.render(5);
	CHECK(renderer.samples() == 8);
	renderer.render(0); // nothing to do
	CHECK(renderer.samples() == 8);
}

TEST_CASE("progressive: a second pass uses new random numbers, not a replay of the first")
{
	Renderer renderer = cornellRenderer(12);
	renderer.setSeed(21);
	renderer.render(4);
	const Image afterFirst = copyOf(renderer.image());
	renderer.render(4);
	// A replayed stream would leave the mean unchanged up to float rounding (about 1e-7); new
	// samples change a noisy 4-sample image by a lot more.
	float largest = 0.f;
	for (unsigned y = 0; y < 12; ++y)
	{
		for (unsigned x = 0; x < 12; ++x)
		{
			const Color &a = afterFirst.at(x, y);
			const Color &b = renderer.image().at(x, y);
			largest = std::max(largest, std::max(std::abs(a.r - b.r), std::abs(a.g - b.g)));
		}
	}
	CHECK(largest > 1e-3f);
}

TEST_CASE("progressive: the same seed and passes give a bit-identical image")
{
	Renderer a = cornellRenderer(12);
	Renderer b = cornellRenderer(12);
	a.setSeed(33);
	a.render(3);
	a.render(2);
	b.setSeed(33);
	b.render(3);
	b.render(2);
	CHECK(sameImage(a.image(), b.image()));
}

TEST_CASE("progressive: reset starts over, and the first pass after it is the same as a fresh one")
{
	Renderer used = cornellRenderer(12);
	used.setSeed(8);
	used.render(4);
	used.render(4);
	used.reset();
	CHECK(used.samples() == 0);
	for (unsigned y = 0; y < 12; ++y)
	{
		for (unsigned x = 0; x < 12; ++x)
		{
			CHECK(used.image().at(x, y).isBlack());
		}
	}
	used.render(4);

	Renderer fresh = cornellRenderer(12);
	fresh.setSeed(8);
	fresh.render(4);
	CHECK(sameImage(used.image(), fresh.image()));
}

TEST_CASE("progressive: setSeed starts again, and the same seed gives the same image")
{
	Renderer renderer = cornellRenderer(12);
	renderer.setSeed(4);
	renderer.render(3);
	const Image first = copyOf(renderer.image());
	renderer.render(3);
	renderer.setSeed(4);
	CHECK(renderer.samples() == 0);
	renderer.render(3);
	CHECK(sameImage(renderer.image(), first));
}

TEST_CASE("progressive: setCamera restarts and resizes the image")
{
	Renderer renderer = cornellRenderer(12);
	renderer.setSeed(2);
	renderer.render(2);
	renderer.setCamera(cornellBoxCamera(6, 4));
	CHECK(renderer.samples() == 0);
	CHECK(renderer.image().width() == 6);
	CHECK(renderer.image().height() == 4);
	renderer.render(2);
	CHECK(renderer.samples() == 2);
	CHECK_FALSE(renderer.image().at(3, 2).isBlack());
}

TEST_CASE("random: a stream depends on the seed, the pixel and the sample, and on nothing else")
{
	const auto first = [](std::uint64_t seed, unsigned x, unsigned y, unsigned sample) {
		return Rng(seed, x, y, sample).nextFloat();
	};
	CHECK(first(5, 3, 4, 0) == first(5, 3, 4, 0));
	CHECK(first(5, 3, 4, 0) != first(5, 3, 4, 1));
	CHECK(first(5, 3, 4, 0) != first(5, 4, 3, 0));
	CHECK(first(5, 3, 4, 0) != first(6, 3, 4, 0));
	CHECK(first(5, 3, 4, 0) != first(5 + (1ull << 32), 3, 4, 0)); // the high half counts too
	Rng rng(5, 3, 4, 0);
	const float a = rng.nextFloat();
	CHECK(rng.nextFloat() != a); // and each draw is new
}

TEST_CASE("random: floats stay below 1, and indices below count and equally likely")
{
	// Russian roulette (u > p with p = 1) and sampling on a triangle rely on 1 never coming out.
	CHECK(Rng::unitFloat(0u) == 0.f);
	CHECK(Rng::unitFloat(0xFFFFFFFFu) < 1.f);
	CHECK(Rng::unitFloat(0xFFFFFFFFu) > 0.9999f);
	Rng rng(2, 0, 0, 0);
	unsigned counts[3] = {0, 0, 0};
	for (int i = 0; i < 300000; ++i)
	{
		const unsigned index = rng.nextIndex(3);
		REQUIRE(index < 3u);
		++counts[index];
	}
	for (unsigned count : counts)
	{
		CHECK(count / 300000.0 == doctest::Approx(1.0 / 3.0).epsilon(0.01));
	}
	CHECK(rng.nextIndex(1) == 0u);
}

TEST_CASE("random: draws are uniform, and neighbouring pixels and pairs of dimensions are "
		  "uncorrelated")
{
	// Mean 1/2 and variance 1/12 for uniform [0, 1); for independent streams the correlation of
	// pixel (x, y) with (x + 1, y), and of a dimension with one of another pair, is about 0 (its
	// standard error at n = 65536 is 0.004).
	const unsigned side = 256;
	double sum = 0.0, sumSquares = 0.0, sumNextPixel = 0.0, sumNextPass = 0.0;
	unsigned below = 0;
	for (unsigned y = 0; y < side; ++y)
	{
		for (unsigned x = 0; x < side; ++x)
		{
			Rng rng(9, x, y, 0);
			const double u = rng.nextFloat() - 0.5;
			const double next = Rng(9, x + 1, y, 0).nextFloat() - 0.5;
			Rng otherGroup(9, x, y, 0);
			otherGroup.nextFloat();
			otherGroup.nextFloat();
			const double nextPass = otherGroup.nextFloat() - 0.5; // dimension 2
			sum += u;
			sumSquares += u * u;
			sumNextPixel += u * next;
			sumNextPass += u * nextPass;
			below += rng.nextIndex(4) == 0; // later draws of a stream too
		}
	}
	const double n = static_cast<double>(side) * side;
	CHECK(std::abs(sum / n) < 0.005);
	CHECK(sumSquares / n == doctest::Approx(1.0 / 12.0).epsilon(0.02));
	CHECK(std::abs(sumNextPixel / n * 12.0) < 0.02);
	CHECK(std::abs(sumNextPass / n * 12.0) < 0.02);
	CHECK(below / n == doctest::Approx(0.25).epsilon(0.03));
}

TEST_CASE("random: a pixel's samples are spread evenly in every dimension, and in pairs")
{
	// Owen-scrambled Sobol points (shaders/random.slang): the first 2^k samples of a pixel put
	// exactly one value in each of 2^k equal intervals, in every dimension; and every pair of
	// dimensions (2n, 2n + 1) one in each of 2^k equal boxes of the square: for 16 samples the
	// 4 x 4 grid, for 64 the 8 x 8 one.
	for (unsigned pixel = 0; pixel < 20; ++pixel)
	{
		constexpr unsigned kSamples = 64, kDimensions = 12;
		float u[kSamples][kDimensions];
		for (unsigned i = 0; i < kSamples; ++i)
		{
			Rng rng(3, pixel, 7, i);
			for (unsigned d = 0; d < kDimensions; ++d)
			{
				u[i][d] = rng.nextFloat();
			}
		}
		for (unsigned d = 0; d < kDimensions; ++d)
		{
			for (unsigned count = 2; count <= kSamples; count *= 2)
			{
				std::vector<int> cells(count, 0);
				for (unsigned i = 0; i < count; ++i)
				{
					++cells[static_cast<unsigned>(u[i][d] * count)];
				}
				CAPTURE(d);
				CAPTURE(count);
				CHECK(std::count(cells.begin(), cells.end(), 1) == static_cast<long>(count));
			}
		}
		for (unsigned first = 0; first < kDimensions; first += 2)
		{
			for (unsigned side : {4u, 8u})
			{
				std::vector<int> boxes(side * side, 0);
				for (unsigned i = 0; i < side * side; ++i)
				{
					++boxes[static_cast<unsigned>(u[i][first] * side) * side +
							static_cast<unsigned>(u[i][first + 1] * side)];
				}
				CAPTURE(first);
				CAPTURE(side);
				CHECK(std::count(boxes.begin(), boxes.end(), 1) == static_cast<long>(side * side));
			}
		}
	}
}

TEST_CASE("random: no two pixels draw the same numbers")
{
	// A pixel's numbers must not come from a hash of the pixel narrower than the pixel itself: with
	// 32 bits, about n^2 / 2^33 pairs of a million pixels (128) would share all their numbers.
	std::set<std::array<float, 4>> seen;
	for (unsigned y = 0; y < 1024; ++y)
	{
		for (unsigned x = 0; x < 1024; ++x)
		{
			Rng rng(1, x, y, 0);
			std::array<float, 4> first{};
			for (float &value : first)
			{
				value = rng.nextFloat();
			}
			seen.insert(first);
		}
	}
	CHECK(seen.size() == 1024u * 1024u);
}

TEST_CASE("random: different pairs of dimensions of a pixel's samples are independent")
{
	// Each pair has its own order of the samples (shaders/random.slang). Without it, two pairs
	// would be the same Sobol points scrambled two ways, and strongly correlated: the 8 samples in
	// an eighth of one dimension would all be in one eighth of the other, filling 8 boxes of the 8
	// x 8 grid. Independent points fill about 64 (1 - 1/e) = 40 of them.
	for (unsigned pixel = 0; pixel < 20; ++pixel)
	{
		for (unsigned d : {0u, 1u})
		{
			std::vector<int> boxes(64, 0);
			for (unsigned i = 0; i < 64; ++i)
			{
				Rng rng(3, pixel, 7, i);
				float u[4];
				for (float &value : u)
				{
					value = rng.nextFloat();
				}
				++boxes[static_cast<unsigned>(u[d] * 8) * 8 + static_cast<unsigned>(u[d + 2] * 8)];
			}
			CAPTURE(pixel);
			CAPTURE(d);
			CHECK(64 - std::count(boxes.begin(), boxes.end(), 0) > 28);
		}
	}
}

TEST_CASE("a render does not depend on how its samples are split into calls")
{
	// A sample's random numbers depend only on the pixel and the sample's number.
	auto once = renderCornellBox(5, 16, 4);
	auto scene = cornellBoxScene();
	Renderer twice(cornellBoxCamera(16, 16), std::move(scene));
	twice.setSeed(5);
	twice.render(1);
	twice.render(3);
	for (unsigned y = 0; y < 16; ++y)
	{
		for (unsigned x = 0; x < 16; ++x)
		{
			CHECK(once->image().at(x, y).r == twice.image().at(x, y).r);
			CHECK(once->image().at(x, y).g == twice.image().at(x, y).g);
			CHECK(once->image().at(x, y).b == twice.image().at(x, y).b);
		}
	}
}

TEST_CASE("progressive: passes add up to the same mean as the lit quad shows in one go")
{
	// A scene where every sample of a pixel has the same value (the coverage scene), so any split
	// into passes must give that value, whatever the weights of the running mean.
	auto scene = std::make_unique<Scene>();
	const MaterialId lamp =
		scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)).emitting(Color(1.f, 1.f, 1.f)));
	std::vector<Triangle> quad;
	quad.emplace_back(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f),
					  lamp);
	quad.emplace_back(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f), Vec3f(-0.5f, 0.5f, 0.f),
					  lamp);
	scene->addMesh(quad);
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 90.f, 8, 8),
		std::move(scene));
	renderer.setSeed(5);
	renderer.render(7);
	renderer.render(1);
	renderer.render(20);
	// Pixel (3, 3) is well inside the quad: every sample of it is exactly 1.
	CHECK(renderer.image().at(3, 3).r == doctest::Approx(1.f).epsilon(1e-5));
	CHECK(renderer.samples() == 28);
}

namespace
{
// A renderer for tracing single paths through `scene` (its camera is not used).
Renderer pathTracer(std::unique_ptr<Scene> scene)
{
	return Renderer(
		Camera(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 1.f, 0.f), 60.0, 8, 8),
		std::move(scene));
}

// A large triangle in the plane y = 0 facing +y; the line x = z is one of its edges, and the
// points with x < z (and |x|, |z| < 10) are inside it.
Triangle floorTriangle(MaterialId material)
{
	return Triangle(Point3f(-10.f, 0.f, -10.f), Point3f(-10.f, 0.f, 10.f), Point3f(10.f, 0.f, 10.f),
					material);
}
} // namespace

TEST_CASE("path: a light seen through glass counts in full, not weighted against light sampling")
{
	// The camera ray goes through a window pane (thin glass, a delta lobe) to a small black light
	// behind it. Light sampling is not done at a delta lobe, so the light seen through it must
	// count fully: 2, or 0 when the pane reflects the path back to nothing instead. (A small light
	// makes the light sampling pdf large, so a MIS weight would be close to 0.) The light is black,
	// so the path ends there.
	auto scene = std::make_unique<Scene>();
	const MaterialId pane = scene->addMaterial(Material::thinGlass(Color(1.f, 1.f, 1.f), 1.5f));
	const MaterialId lamp =
		scene->addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f)).emitting(Color(2.f, 2.f, 2.f)));
	scene->addMesh({Triangle(Point3f(-10.f, -10.f, 5.f), Point3f(0.f, 10.f, 5.f),
							 Point3f(10.f, -10.f, 5.f), pane)});
	scene->addMesh({Triangle(Point3f(-1.f, -1.f, 10.f), Point3f(0.f, 1.f, 10.f),
							 Point3f(1.f, -1.f, 10.f), lamp)}); // faces -z, towards the pane
	const Renderer renderer = pathTracer(std::move(scene));

	int through = 0;
	for (unsigned i = 0; i < 64; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c = renderer.tracePath(Ray(Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)), rng);
		CHECK((c.r == doctest::Approx(2.f).epsilon(1e-5) || c.r == 0.f));
		through += c.r > 1.f;
	}
	CHECK(through > 48); // the pane reflects about 8% head on
}

TEST_CASE("path: a light seen in a mirror-smooth metal counts in full")
{
	// The camera ray hits a metal of roughness 0 (reflectance 0.5) head on and comes back to a
	// small black light behind the camera. Light sampling is not done at such a metal for area
	// lights, so the light seen in it counts in full: the metal's weight, its Fresnel reflectance
	// times the masking term, both 0.5 and 1 here to within a thousandth, times the light's 2.
	auto scene = std::make_unique<Scene>();
	const MaterialId metal =
		scene->addMaterial(Material::standard(Color(0.5f, 0.5f, 0.5f), 1.f, 0.f));
	const MaterialId lamp =
		scene->addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f)).emitting(Color(2.f, 2.f, 2.f)));
	scene->addMesh({Triangle(Point3f(-10.f, -10.f, 5.f), Point3f(0.f, 10.f, 5.f),
							 Point3f(10.f, -10.f, 5.f), metal)});
	scene->addMesh({Triangle(Point3f(-1.f, -1.f, -5.f), Point3f(1.f, -1.f, -5.f),
							 Point3f(0.f, 1.f, -5.f), lamp)}); // faces +z, towards the metal
	const Renderer renderer = pathTracer(std::move(scene));

	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c = renderer.tracePath(Ray(Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)), rng);
		CHECK(c.r == doctest::Approx(1.f).epsilon(2e-3));
	}
}

TEST_CASE("path: a mirror-smooth metal reflects a point light, which only light sampling finds")
{
	// A metal floor of roughness 0 and a point light where the camera ray's reflection goes: its
	// glint is bright. A bounce can never hit a point light, so without light sampling at such a
	// metal (as for glass) it would be black. A light off the reflection gives nearly nothing.
	for (const float offset : {0.f, 1.f})
	{
		CAPTURE(offset);
		auto scene = std::make_unique<Scene>();
		const MaterialId metal =
			scene->addMaterial(Material::standard(Color(0.9f, 0.9f, 0.9f), 1.f, 0.f));
		scene->addMesh({floorTriangle(metal)});
		// The camera at (-4, 4, 4) looks at (-2, 0, 2); the reflection goes on to (0, 4, 0).
		scene->addPointLight({Point3f(offset, 4.f, 0.f), 100.f, Color(1.f, 1.f, 1.f)});
		const Renderer renderer = pathTracer(std::move(scene));
		Rng rng(7, 0, 0, 0);
		const Color c = renderer.tracePath(
			Ray(Point3f(-4.f, 4.f, 4.f), normalize(Vec3f(2.f, -4.f, -2.f))), rng);
		CHECK(std::isfinite(c.r));
		if (offset == 0.f)
		{
			CHECK(c.r > 100.f);
		}
		else
		{
			CHECK(c.r < 1e-3f);
		}
	}
}

TEST_CASE("path: a point light gives exactly the direct light, without a MIS weight")
{
	// A diffuse triangle (albedo 0.5) lit by a point light 4 above the hit point; bounces leave the
	// scene. A point light cannot be hit by a bounce, so light sampling is its only strategy and
	// its contribution must not be weighted. Expected: the light's I / (4 pi r^2) (as in
	// lights.slang) times the BRDF 0.5 / pi, at normal incidence.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({floorTriangle(grey)});
	const float intensity = 100.f;
	scene->addPointLight({Point3f(-2.f, 4.f, 2.f), intensity, Color(1.f, 1.f, 1.f)});
	const Renderer renderer = pathTracer(std::move(scene));

	const double pi = 3.14159265358979323846;
	const double expected = intensity / pi / (4.0 * 16.0) * (0.5 / pi);
	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(Point3f(-2.f, 5.f, 2.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(c.r == doctest::Approx(expected).epsilon(1e-3));
	}
}

TEST_CASE("path: a sun lights a surface by its irradiance times the cosine, and casts shadows")
{
	// A diffuse floor (albedo 0.5) under a sun 60 degrees from straight up, irradiance 4; bounces
	// leave the scene. The light reflected straight up is the BRDF 0.5 / pi times the irradiance
	// on the floor, 4 cos 60 = 2: 1 / pi. A small square above one point of the floor, in the sun's
	// direction, shades it completely, however high it is.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({floorTriangle(grey)});
	const Vec3f towardsSun = glm::normalize(Vec3f(std::sqrt(3.f), 1.f, 0.f)); // 60 degrees from up
	scene->addPointLight(
		{towardsSun * 3.f, 4.f, Color(1.f, 1.f, 1.f), 1}); // normalised by the scene
	// The blocker: a square 100 units from the floor point (-2, 0, 2) along the sun's direction.
	const Point3f shaded(-2.f, 0.f, 2.f);
	const Point3f centre = shaded + towardsSun * 100.f;
	const Vec3f u(0.f, 0.f, 1.f);
	const Vec3f v = glm::cross(towardsSun, u);
	scene->addMesh({Triangle(centre - u - v, centre + u - v, centre + u + v, grey),
					Triangle(centre - u - v, centre + u + v, centre - u + v, grey)});
	const Renderer renderer = pathTracer(std::move(scene));

	const double expected = 1.0 / 3.14159265358979323846;
	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color lit =
			renderer.tracePath(Ray(Point3f(-6.f, 5.f, 5.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(lit.r == doctest::Approx(expected).epsilon(1e-3));
		Rng rng2(7, i, 1, 0);
		const Color dark =
			renderer.tracePath(Ray(shaded + Vec3f(0.f, 1.f, 0.f), Vec3f(0.f, -1.f, 0.f)), rng2);
		CHECK(dark.r == 0.f);
	}
}

TEST_CASE("path: a ray that hits nothing sees the sky, blending from the horizon to the zenith")
{
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({floorTriangle(grey)});
	scene->addPointLight({Point3f(0.f, 4.f, 0.f), 1.f, Color(1.f, 1.f, 1.f)});
	scene->setSky({Color(1.f, 0.8f, 0.6f), Color(0.2f, 0.4f, 0.f)});
	const Renderer renderer = pathTracer(std::move(scene));

	const auto sky = [&](const Vec3f &direction) {
		Rng rng(7, 0, 0, 0);
		return renderer.tracePath(Ray(Point3f(0.f, 1.f, 50.f), direction), rng); // past the floor
	};
	const Color up = sky(Vec3f(0.f, 1.f, 0.f));
	CHECK(up.r == doctest::Approx(0.2f));
	CHECK(up.g == doctest::Approx(0.4f));
	CHECK(up.b == doctest::Approx(0.f));
	const Color level = sky(Vec3f(1.f, 0.f, 0.f));
	CHECK(level.r == doctest::Approx(1.f));
	CHECK(level.g == doctest::Approx(0.8f));
	CHECK(level.b == doctest::Approx(0.6f));
	const Color halfway = sky(Vec3f(std::sqrt(3.f), 1.f, 0.f)); // 30 degrees up: y = 0.5
	CHECK(halfway.r == doctest::Approx(0.6f));
	CHECK(halfway.g == doctest::Approx(0.6f));
	CHECK(halfway.b == doctest::Approx(0.3f));
	const Color down = sky(Vec3f(0.f, -1.f, 0.f)); // below the horizon: the horizon's colour
	CHECK(down.r == doctest::Approx(1.f));
}

TEST_CASE("path: a floor under a uniform sky reflects its albedo times the sky")
{
	// Every bounce off the floor leaves the scene and sees the sky, and cosine-weighted sampling of
	// a diffuse surface gives each such path exactly the albedo: 0.5 times the sky's 2. The only
	// light is under the floor, so light sampling adds nothing.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({floorTriangle(grey)});
	scene->addPointLight({Point3f(-2.f, -4.f, 2.f), 100.f, Color(1.f, 1.f, 1.f)});
	scene->setSky({Color(2.f, 2.f, 2.f), Color(2.f, 2.f, 2.f)});
	const Renderer renderer = pathTracer(std::move(scene));

	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(Point3f(-6.f, 5.f, 5.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(c.r == doctest::Approx(1.f).epsilon(1e-4));
	}
}

TEST_CASE("path: a textured floor reflects its colour times the texture's at each point")
{
	// As above, with a texture of a red and a blue texel across the floor (u = (x + 10) / 20), and
	// a colour of 0.5 that multiplies it: under a sky of 2, the left half reflects (1, 0, 0) and
	// the right half (0, 0, 1).
	auto scene = std::make_unique<Scene>();
	const TextureId texture = scene->addTexture(
		Texture(2, 1, {0xff0000ffu, 0xffff0000u})); // red, blue: r | g << 8 | b << 16 | a << 24
	const MaterialId floor =
		scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)).textured(texture));
	const Normal3f up(0.f, 1.f, 0.f);
	scene->addMesh({floorTriangle(floor)},
				   {TriangleShading({up, up, up},
									{TexCoord(0.f, 0.f), TexCoord(0.f, 1.f), TexCoord(1.f, 1.f)})});
	scene->addPointLight({Point3f(-2.f, -4.f, 2.f), 100.f, Color(1.f, 1.f, 1.f)});
	scene->setSky({Color(2.f, 2.f, 2.f), Color(2.f, 2.f, 2.f)});
	const Renderer renderer = pathTracer(std::move(scene));

	for (unsigned i = 0; i < 8; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color left =
			renderer.tracePath(Ray(Point3f(-5.f, 5.f, 5.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(left.r == doctest::Approx(1.f).epsilon(1e-4));
		CHECK(left.b == doctest::Approx(0.f));
		const Color right =
			renderer.tracePath(Ray(Point3f(5.f, 5.f, 8.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(right.r == doctest::Approx(0.f));
		CHECK(right.b == doctest::Approx(1.f).epsilon(1e-4));
	}
}

TEST_CASE("path: the sun shines through a window pane, dimmed by its colour and reflection")
{
	// As in the sun test above, with a pane of thin glass between the floor and the sun instead of
	// the blocker, facing the sun: shadow rays pass through it, so the floor gets 1 / pi times what
	// the pane lets through: its colour, times the 1 - 2r / (1 + r) it does not reflect head on,
	// with r = 0.04 for an IOR of 1.5. (The pane is far away, so that no bounce off the floor comes
	// back to it by reflecting off the pane.)
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	const MaterialId pane = scene->addMaterial(Material::thinGlass(Color(0.5f, 1.f, 1.f), 1.5f));
	scene->addMesh({floorTriangle(grey)});
	const Vec3f towardsSun = glm::normalize(Vec3f(std::sqrt(3.f), 1.f, 0.f));
	scene->addPointLight({towardsSun, 4.f, Color(1.f, 1.f, 1.f), 1});
	const Point3f lit(-6.f, 0.f, 5.f);
	const Vec3f u(0.f, 0.f, 1.f);
	const Vec3f v = glm::cross(towardsSun, u);
	// The pane's centre a little to the side of where the ray crosses it: right on the diagonal
	// between its two triangles, the shadow ray would cross both (neighbours overlap by
	// kEdgeEpsilon), and the pane would dim the light twice.
	const Point3f centre = lit + towardsSun * 100.f + 0.3f * u;
	scene->addMesh({Triangle(centre - u - v, centre + u - v, centre + u + v, pane),
					Triangle(centre - u - v, centre + u + v, centre - u + v, pane)});
	const Renderer renderer = pathTracer(std::move(scene));
	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(lit + Vec3f(0.f, 1.f, 0.f), Vec3f(0.f, -1.f, 0.f)), rng);
		const double through = 1.0 - 2.0 * 0.04 / 1.04;
		CHECK(c.r == doctest::Approx(0.5 * through / 3.14159265358979323846).epsilon(1e-3));
		CHECK(c.g == doctest::Approx(through / 3.14159265358979323846).epsilon(1e-3));
	}
}

TEST_CASE("path: a pane that reflects nothing changes nothing, also for lights behind it")
{
	// A floor lit by a ceiling panel, with and without a pane of thin glass with an IOR of 1 (which
	// reflects nothing) between them. Light sampling sees through the pane and bounces pass it, so
	// the two strategies must still be weighted against each other as if it were not there: the
	// mean must not change (counting the light twice would make it much brighter).
	const auto meanWith = [](bool withPane, const Color &paneColor = Color(1.f, 1.f, 1.f)) {
		auto scene = std::make_unique<Scene>();
		const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
		const MaterialId lamp = scene->addMaterial(
			Material::diffuse(Color(0.f, 0.f, 0.f)).emitting(Color(4.f, 4.f, 4.f)));
		const MaterialId pane = scene->addMaterial(Material::thinGlass(paneColor, 1.f));
		scene->addMesh({floorTriangle(grey)});
		// The panel at y = 3, facing down (counter-clockwise seen from below).
		scene->addMesh({Triangle(Point3f(-3.f, 3.f, 1.f), Point3f(-1.f, 3.f, 1.f),
								 Point3f(-1.f, 3.f, 3.f), lamp),
						Triangle(Point3f(-3.f, 3.f, 1.f), Point3f(-1.f, 3.f, 3.f),
								 Point3f(-3.f, 3.f, 3.f), lamp)});
		if (withPane)
		{
			// Close to the panel, so that measuring the light's distance from the pane instead of
			// from the floor would change the weights a lot.
			scene->addMesh({Triangle(Point3f(-10.f, 2.7f, -10.f), Point3f(-10.f, 2.7f, 10.f),
									 Point3f(10.f, 2.7f, 10.f), pane)});
		}
		const Renderer renderer = pathTracer(std::move(scene));
		double sum = 0.0;
		const unsigned n = 20000;
		for (unsigned i = 0; i < n; ++i)
		{
			Rng rng(11, i, 0, 0);
			sum += renderer.tracePath(Ray(Point3f(-4.f, 1.f, 5.f), Vec3f(0.f, -1.f, 0.f)), rng).r;
		}
		return sum / n;
	};
	const double without = meanWith(false);
	REQUIRE(without > 0.01);
	CHECK(meanWith(true) == doctest::Approx(without).epsilon(0.03));
	// All the light reaching the floor crosses the pane once, by either strategy: a pane of
	// colour 0.5 halves it. (Light sampling that ignored the colour would not.)
	CHECK(meanWith(true, Color(0.5f, 0.5f, 0.5f)) == doctest::Approx(0.5 * without).epsilon(0.03));
}

TEST_CASE("path: a ray through a pane at a grazing angle still hits a wall just behind it")
{
	// A pane that reflects nothing (IOR 1) in the plane y = 0, crossed at cos 0.002, and a black
	// wall across the ray 0.2 past the crossing: the path must stop at the wall (0), not miss it
	// and see the sky (2) behind it.
	auto scene = std::make_unique<Scene>();
	const MaterialId pane = scene->addMaterial(Material::thinGlass(Color(1.f, 1.f, 1.f), 1.f));
	const MaterialId black = scene->addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f)));
	scene->addMesh({Triangle(Point3f(-10.f, 0.f, -10.f), Point3f(-10.f, 0.f, 10.f),
							 Point3f(10.f, 0.f, 10.f), pane),
					Triangle(Point3f(-10.f, 0.f, -10.f), Point3f(10.f, 0.f, 10.f),
							 Point3f(10.f, 0.f, -10.f), pane)});
	scene->addMesh({Triangle(Point3f(-1.f, -1.f, 0.2f), Point3f(1.f, -1.f, 0.2f),
							 Point3f(0.f, 1.f, 0.2f), black)});
	scene->setSky({Color(2.f, 2.f, 2.f), Color(2.f, 2.f, 2.f)});
	const Renderer renderer = pathTracer(std::move(scene));
	const Vec3f direction = glm::normalize(Vec3f(0.f, -0.002f, 1.f));
	for (unsigned i = 0; i < 8; ++i)
	{
		Rng rng(5, i, 0, 0);
		const Color c = renderer.tracePath(Ray(Point3f(0.f, 0.01f, -5.f), direction), rng);
		CHECK(c.r == 0.f);
	}
}

TEST_CASE("path: a scene ten thousand times smaller, or far from the origin, is lit the same")
{
	// A grey floor at y = 0, a black square 5 above it around x = z = 0, and a point light 10
	// above the origin; no sky. Seen straight down, the point under the square is in its shadow
	// (0), and the point at x = 8 gets the light's direct light alone (a bounce finds the black
	// square or nothing). The same scene scaled down by 1e4 (the light 1e8 times dimmer, so that
	// the light at the floor stays the same) or moved 1e5 away from the origin must agree: the
	// offsets that keep a ray off the surface it leaves cannot be a fixed distance, which is larger
	// than the small scene's square's height (#50).
	const auto shade = [](float scale, const Vec3f &shift, float x, float height = 15.f) {
		const auto at = [&](float px, float py, float pz) {
			return Point3f(px * scale, py * scale, pz * scale) + shift;
		};
		auto scene = std::make_unique<Scene>();
		const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
		const MaterialId black = scene->addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f)));
		scene->addMesh(
			{Triangle(at(-20.f, 0.f, -20.f), at(-20.f, 0.f, 20.f), at(20.f, 0.f, 20.f), grey),
			 Triangle(at(-20.f, 0.f, -20.f), at(20.f, 0.f, 20.f), at(20.f, 0.f, -20.f), grey)});
		scene->addMesh(
			{Triangle(at(-1.f, 5.f, -1.f), at(-1.f, 5.f, 1.f), at(1.f, 5.f, 1.f), black),
			 Triangle(at(-1.f, 5.f, -1.f), at(1.f, 5.f, 1.f), at(1.f, 5.f, -1.f), black)});
		scene->addPointLight({at(0.f, 10.f, 0.f), 100.f * scale * scale, Color(1.f, 1.f, 1.f)});
		const Renderer renderer = pathTracer(std::move(scene));
		double sum = 0.0;
		const unsigned n = 64;
		for (unsigned i = 0; i < n; ++i)
		{
			Rng rng(3, i, 0, 0);
			sum += renderer.tracePath(Ray(at(x, height, 0.3f), Vec3f(0.f, -1.f, 0.f)), rng).r;
		}
		return sum / n;
	};
	// Direct light at (8, 0, 0.3): 0.5 / pi times the light's 100 / (4 pi) per steradian, times
	// cos / d^2, with d^2 = 164.09 and cos = 10 / d.
	const double lit = shade(1.f, Vec3f(0.f), 8.f);
	// (Approx's scale 0 makes the tolerances relative: the values are far below 1.)
	CHECK(lit == doctest::Approx(0.5 / 3.14159265 * 100.0 / (4.0 * 3.14159265) * 10.0 /
								 std::pow(164.09, 1.5))
					 .epsilon(1e-3)
					 .scale(0.0));
	CHECK(shade(1.f, Vec3f(0.f), 0.f) == 0.0);
	CHECK(shade(1e-4f, Vec3f(0.f), 8.f) == doctest::Approx(lit).epsilon(0.01).scale(0.0));
	CHECK(shade(1e-4f, Vec3f(0.f), 0.f) == 0.0);
	// Seen from far away (a telephoto camera): the offset does not grow with the ray's length.
	CHECK(shade(1e-4f, Vec3f(0.f), 8.f, 1e8f) == doctest::Approx(lit).epsilon(0.01).scale(0.0));
	// Far away, a float's spacing is about 1/128, more than the fixed offset was. The offset there
	// is 0.25, which brings the point light sampling starts from that much nearer the light (2%).
	const Vec3f far(123456.7f, 98765.43f, 87654.32f);
	CHECK(shade(1.f, far, 8.f) == doctest::Approx(lit).epsilon(0.05).scale(0.0));
	CHECK(shade(1.f, far, 0.f) == 0.0);
}

TEST_CASE("path: aiming light sampling at a translucent surface changes the image only in noise")
{
	// A grey floor and a lampshade over a point light: a translucent box, open at the bottom, from
	// 1.5 to 3.5 above the floor. The floor at x = 2.5 sees the light only through the shade's
	// side. Light sampling aimed at the shade must give the same mean as bounces finding it alone,
	// with less noise. Also with a mirror for a floor, which reflects the ray up into the shade: no
	// light sampling at the mirror, so the light sampled at the shade then counts in full. A shade
	// with no light inside (the light above it) is not aimed at: the same image, sample for sample.
	const auto shade = [](bool aimed, double &spread, const Material &floor, const Ray &ray,
						  float lightHeight) {
		auto scene = std::make_unique<Scene>();
		const MaterialId grey = scene->addMaterial(floor);
		const MaterialId paper =
			scene->addMaterial(Material::diffuse(Color(0.9f, 0.9f, 0.9f))
								   .withDiffuseTransmission(0.8f, Color(1.f, 0.8f, 0.6f)));
		scene->addMesh({Triangle(Point3f(-20.f, 0.f, -20.f), Point3f(-20.f, 0.f, 20.f),
								 Point3f(20.f, 0.f, 20.f), grey),
						Triangle(Point3f(-20.f, 0.f, -20.f), Point3f(20.f, 0.f, 20.f),
								 Point3f(20.f, 0.f, -20.f), grey)});
		std::vector<Triangle> box;
		const auto quad = [&](const Point3f &a, const Point3f &b, const Point3f &c,
							  const Point3f &d) {
			box.emplace_back(a, b, c, paper);
			box.emplace_back(a, c, d, paper);
		};
		quad(Point3f(-1.f, 3.5f, -1.f), Point3f(-1.f, 3.5f, 1.f), Point3f(1.f, 3.5f, 1.f),
			 Point3f(1.f, 3.5f, -1.f));
		for (const float x : {-1.f, 1.f})
		{
			quad(Point3f(x, 1.5f, -1.f), Point3f(x, 3.5f, -1.f), Point3f(x, 3.5f, 1.f),
				 Point3f(x, 1.5f, 1.f));
		}
		for (const float z : {-1.f, 1.f})
		{
			quad(Point3f(-1.f, 1.5f, z), Point3f(-1.f, 3.5f, z), Point3f(1.f, 3.5f, z),
				 Point3f(1.f, 1.5f, z));
		}
		scene->addMesh(box);
		scene->addPointLight({Point3f(0.f, lightHeight, 0.f), 100.f, Color(1.f, 1.f, 1.f)});
		scene->setTranslucentSampling(aimed);
		const Renderer renderer = pathTracer(std::move(scene));
		double sum = 0.0;
		double squares = 0.0;
		const unsigned n = 40000;
		for (unsigned i = 0; i < n; ++i)
		{
			Rng rng(9, i, 0, 0);
			const Color c = renderer.tracePath(ray, rng);
			const double v = c.r + c.g + c.b;
			sum += v;
			squares += v * v;
		}
		const double mean = sum / n;
		spread = std::sqrt((squares / n - mean * mean) / n); // the standard error of the mean
		return mean;
	};
	const Material grey = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const Ray down(Point3f(2.5f, 1.f, 0.f), Vec3f(0.f, -1.f, 0.f));
	double aimedError = 0.0;
	double bouncesError = 0.0;
	const double aimed = shade(true, aimedError, grey, down, 2.5f);
	const double bounces = shade(false, bouncesError, grey, down, 2.5f);
	CAPTURE(aimed);
	CAPTURE(bounces);
	CAPTURE(aimedError);
	CAPTURE(bouncesError);
	CHECK(aimed > 0.0);
	CHECK(std::abs(aimed - bounces) <
		  4.0 * std::sqrt(aimedError * aimedError + bouncesError * bouncesError));
	CHECK(aimedError < 0.7 * bouncesError);

	const Material mirror = Material::standard(Color(0.9f, 0.9f, 0.9f), 1.f, 0.f);
	// Down to the mirror at x = 2.5, up into the shade's side at a height of 3.
	const Ray viaMirror(Point3f(3.f, 1.f, 0.f), glm::normalize(Vec3f(-0.5f, -1.f, 0.f)));
	const double aimedMirror = shade(true, aimedError, mirror, viaMirror, 2.5f);
	const double bouncesMirror = shade(false, bouncesError, mirror, viaMirror, 2.5f);
	CAPTURE(aimedMirror);
	CAPTURE(bouncesMirror);
	CHECK(aimedMirror > 0.0);
	CHECK(std::abs(aimedMirror - bouncesMirror) <
		  4.0 * std::sqrt(aimedError * aimedError + bouncesError * bouncesError));

	CHECK(shade(true, aimedError, grey, down, 5.f) == shade(false, bouncesError, grey, down, 5.f));
}

TEST_CASE("path: a light behind the surface does not light it, even when nothing is in between")
{
	// The point light is a hair below the triangle's plane and beyond its edge, so the shadow ray
	// leaves the triangle before it crosses the plane: nothing blocks it, but the light is behind
	// the side that was hit. It must add nothing (not a negative amount).
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({floorTriangle(grey)});
	const Point3f light(20.f, -0.02f, -20.f);
	scene->addPointLight({light, 1e6f, Color(1.f, 1.f, 1.f)});
	const Point3f hit(-0.5f, 0.f, 0.5f);
	// Check the setup: the light is visible from the hit point.
	REQUIRE(scene->isPointVisible(hit + Vec3f(0.f, 1e-3f, 0.f), light));
	const Renderer renderer = pathTracer(std::move(scene));

	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(hit + Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(c.r == 0.f);
	}
}

namespace
{
// floorTriangle with the same vertex normal `normal` at all three corners: it shades as a plane
// facing `normal`, while its geometry faces +y.
void addTiltedFloor(Scene &scene, MaterialId material, const Normal3f &normal)
{
	scene.addMesh({floorTriangle(material)},
				  {TriangleShading({normal, normal, normal}, std::array<TexCoord, 3>{})});
}
} // namespace

TEST_CASE("path: a smooth normal shades a point light by its own cosine")
{
	// As "a point light gives exactly the direct light", but the vertex normals lean 30 degrees
	// from the light straight above: the light arrives at cos 30 to the shading normal.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	addTiltedFloor(*scene, grey, Normal3f(0.5f, std::sqrt(3.f) / 2.f, 0.f));
	const float intensity = 100.f;
	scene->addPointLight({Point3f(-2.f, 4.f, 2.f), intensity, Color(1.f, 1.f, 1.f)});
	const Renderer renderer = pathTracer(std::move(scene));

	const double pi = 3.14159265358979323846;
	const double expected = intensity / pi / (4.0 * 16.0) * (0.5 / pi) * std::sqrt(3.0) / 2.0;
	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(Point3f(-2.f, 5.f, 2.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(c.r == doctest::Approx(expected).epsilon(1e-3));
	}
}

TEST_CASE("path: a light behind the surface does not light it, even if the smooth normal faces it")
{
	// As "a light behind the surface does not light it", with vertex normals leaning towards the
	// light: in front of the shading normal, but behind the surface itself.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	addTiltedFloor(*scene, grey, glm::normalize(Vec3f(1.f, 0.3f, -1.f)));
	const Point3f light(20.f, -0.02f, -20.f);
	scene->addPointLight({light, 1e6f, Color(1.f, 1.f, 1.f)});
	const Point3f hit(-0.5f, 0.f, 0.5f);
	REQUIRE(scene->isPointVisible(hit + Vec3f(0.f, 1e-3f, 0.f), light));
	const Renderer renderer = pathTracer(std::move(scene));

	for (unsigned i = 0; i < 16; ++i)
	{
		Rng rng(7, i, 0, 0);
		const Color c =
			renderer.tracePath(Ray(hit + Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)), rng);
		CHECK(c.r == 0.f);
	}
}

TEST_CASE("path: light under a floor does not leak through it along a smooth normal")
{
	// A floor whose vertex normals lean far over, and a lamp under it shining up at its underside.
	// Bounces around the shading normal often point into the floor; they must end there, not go
	// on from its far side, so the top of the floor gets no light at all.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.8f, 0.8f, 0.8f)));
	const MaterialId lamp = scene->addMaterial(
		Material::diffuse(Color(0.f, 0.f, 0.f)).emitting(Color(10.f, 10.f, 10.f)));
	addTiltedFloor(*scene, grey, glm::normalize(Vec3f(1.f, 0.2f, 0.f)));
	// Facing up (counter-clockwise from +y), under the floor's inside (x < z).
	scene->addMesh({Triangle(Point3f(-5.f, -1.f, -5.f), Point3f(-5.f, -1.f, 5.f),
							 Point3f(5.f, -1.f, 5.f), lamp)});
	const Renderer renderer = pathTracer(std::move(scene));

	double sum = 0.0;
	for (unsigned i = 0; i < 256; ++i)
	{
		Rng rng(7, i, 0, 0);
		sum += renderer.tracePath(Ray(Point3f(-2.f, 5.f, 2.f), Vec3f(0.f, -1.f, 0.f)), rng).r;
	}
	CHECK(sum == 0.0);
}

TEST_CASE("path: a floor with leaning normals under a uniform sky loses a known share of light")
{
	// A white floor under a sky of 1 reflects exactly 1 (as in "a floor under a uniform sky").
	// With leaning vertex normals, the bounces sampled around the shading normal that point into
	// the floor end there (no leaking), so some light is lost: a known bias, which grows with the
	// lean (docs/techniques.md). Pinned here so a change to it is noticed.
	const std::array<std::pair<float, double>, 4> expected{
		{{0.f, 1.0}, {15.f, 0.982}, {30.f, 0.932}, {60.f, 0.749}}};
	for (const auto &entry : expected)
	{
		// Not a structured binding: CAPTURE's lambda capturing one needs C++20.
		const float degrees = entry.first;
		const double value = entry.second;
		CAPTURE(degrees);
		auto scene = std::make_unique<Scene>();
		const MaterialId white = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
		const float a = degrees * 3.14159265f / 180.f;
		addTiltedFloor(*scene, white, Normal3f(std::sin(a), std::cos(a), 0.f));
		// Under the floor, so light sampling adds nothing.
		scene->addPointLight({Point3f(-2.f, -40.f, 2.f), 1.f, Color(1.f, 1.f, 1.f)});
		scene->setSky({Color(1.f, 1.f, 1.f), Color(1.f, 1.f, 1.f)});
		const Renderer renderer = pathTracer(std::move(scene));
		double sum = 0.0;
		const unsigned n = 4096;
		for (unsigned i = 0; i < n; ++i)
		{
			Rng rng(7, i, 0, 0);
			sum += renderer.tracePath(Ray(Point3f(-2.f, 5.f, 2.f), Vec3f(0.f, -1.f, 0.f)), rng).r;
		}
		CHECK(sum / n == doctest::Approx(value).epsilon(0.01));
	}
}

TEST_CASE("path: inside a closed box whose walls all emit, the radiance is emission / (1 - albedo)")
{
	// The "furnace test": every wall emits E and reflects a share a of the light arriving, so the
	// radiance everywhere is E + a E + a^2 E + ... = E / (1 - a) = 5 for a = 0.8. Long paths carry
	// a third of it, so Russian roulette, MIS between hitting and sampling the walls, and the
	// bounce weights all have to be right.
	auto scene = std::make_unique<Scene>();
	const MaterialId wall = scene->addMaterial(
		Material::diffuse(Color(0.8f, 0.8f, 0.8f)).emitting(Color(1.f, 1.f, 1.f)));
	std::vector<Triangle> box;
	// Two triangles per face of the cube [-1, 1]^3, wound so that the normals face inwards.
	auto inwards = [&](Vec3f a, Vec3f b, Vec3f c) {
		const Triangle t(a, b, c, wall);
		box.push_back(dot(t.normal(), -(a + b + c)) > 0.f ? t : Triangle(a, c, b, wall));
	};
	auto quad = [&](Vec3f a, Vec3f b, Vec3f c, Vec3f d) {
		inwards(a, b, c);
		inwards(c, d, a);
	};
	const float s = 1.f;
	quad(Vec3f(-s, -s, -s), Vec3f(s, -s, -s), Vec3f(s, s, -s), Vec3f(-s, s, -s));
	quad(Vec3f(-s, -s, s), Vec3f(-s, s, s), Vec3f(s, s, s), Vec3f(s, -s, s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, s, -s), Vec3f(-s, s, s), Vec3f(-s, -s, s));
	quad(Vec3f(s, -s, -s), Vec3f(s, -s, s), Vec3f(s, s, s), Vec3f(s, s, -s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, -s, s), Vec3f(s, -s, s), Vec3f(s, -s, -s));
	quad(Vec3f(-s, s, -s), Vec3f(s, s, -s), Vec3f(s, s, s), Vec3f(-s, s, s));
	scene->addMesh(box);
	const Renderer renderer = pathTracer(std::move(scene));

	const unsigned paths = 20000;
	double sum = 0.0;
	for (unsigned i = 0; i < paths; ++i)
	{
		Rng rng(11, i, 0, 0);
		sum += renderer.tracePath(Ray(Point3f(0.2f, 0.1f, -0.3f), Vec3f(0.3f, -0.5f, 0.8f)), rng).g;
	}
	CHECK(sum / paths == doctest::Approx(5.0).epsilon(0.02));
}

namespace
{
// A square lamp 3 above the floor (|x|, |z| < 1), facing down, as two triangles: `first` and
// `second` with all their corners at texture coordinates `uvFirst` and `uvSecond`.
void addLamp(Scene &scene, MaterialId first, MaterialId second, TexCoord uvFirst, TexCoord uvSecond)
{
	const Normal3f down(0.f, -1.f, 0.f);
	const auto shading = [&down](TexCoord uv) {
		return TriangleShading(std::array<Normal3f, 3>{down, down, down},
							   std::array<TexCoord, 3>{uv, uv, uv});
	};
	scene.addMesh(
		{Triangle(Point3f(-1.f, 3.f, -1.f), Point3f(1.f, 3.f, -1.f), Point3f(1.f, 3.f, 1.f), first),
		 Triangle(Point3f(-1.f, 3.f, -1.f), Point3f(1.f, 3.f, 1.f), Point3f(-1.f, 3.f, 1.f),
				  second)},
		{shading(uvFirst), shading(uvSecond)});
}

// The mean light reflected straight up from the floor under the lamp, over `n` paths.
double meanUnderLamp(const Renderer &renderer, unsigned n)
{
	double sum = 0.0;
	for (unsigned i = 0; i < n; ++i)
	{
		Rng rng(3, i, 0, 0);
		sum += renderer.tracePath(Ray(Point3f(-0.5f, 1.f, 0.5f), Vec3f(0.f, -1.f, 0.f)), rng).r;
	}
	return sum / n;
}
} // namespace

TEST_CASE("path: an emissive texture scales a light where it is seen and where it is sampled")
{
	// A grey texel (sRGB 128, 0.2158 linear) on a lamp of emission 2 lights the floor exactly as
	// an untextured lamp of emission 2 * 0.2158, path by path: as seen by bounces and as picked by
	// light sampling.
	const float grey = srgbToLinearTable()[128];
	const auto make = [grey](bool textured) {
		auto scene = std::make_unique<Scene>();
		const MaterialId floor = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
		scene->addMesh({floorTriangle(floor)});
		const TextureId texel = scene->addTexture(Texture(1, 1, {0x00808080u}));
		const Material black = Material::diffuse(Color(0.f, 0.f, 0.f));
		const MaterialId lamp = scene->addMaterial(
			textured ? black.emitting(Color(2.f, 2.f, 2.f)).withEmissiveMap(texel)
					 : black.emitting(Color(2.f * grey, 2.f * grey, 2.f * grey)));
		addLamp(*scene, lamp, lamp, TexCoord(0.5f, 0.5f), TexCoord(0.5f, 0.5f));
		return pathTracer(std::move(scene));
	};
	const Renderer textured = make(true);
	const Renderer plain = make(false);
	for (unsigned i = 0; i < 64; ++i)
	{
		Rng a(7, i, 0, 0);
		Rng b(7, i, 0, 0);
		const Ray up(Point3f(-0.5f, 1.f, 0.5f), Vec3f(0.f, -1.f, 0.f));
		CHECK(textured.tracePath(up, a).r ==
			  doctest::Approx(plain.tracePath(up, b).r).epsilon(1e-4));
	}
	// Seen directly: the emission times the texture.
	Rng rng(7, 0, 0, 0);
	CHECK(textured.tracePath(Ray(Point3f(0.2f, 1.f, -0.5f), Vec3f(0.f, 1.f, 0.f)), rng).r ==
		  doctest::Approx(2.f * grey).epsilon(1e-4));
}

TEST_CASE("path: light sampling reads an emissive texture at the sampled point's coordinates")
{
	// The lamp's texture is white on its left half and black on its right. One triangle's
	// coordinates are all on the white half, the other's on the black: on average the floor gets
	// the light of the first triangle alone, as from a lamp made of it.
	const auto make = [](bool textured) {
		auto scene = std::make_unique<Scene>();
		const MaterialId floor = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
		scene->addMesh({floorTriangle(floor)});
		const TextureId halves = scene->addTexture(Texture(2, 1, {0x00ffffffu, 0x00000000u}));
		const Material black = Material::diffuse(Color(0.f, 0.f, 0.f));
		const MaterialId lamp =
			scene->addMaterial(black.emitting(Color(2.f, 2.f, 2.f)).withEmissiveMap(halves));
		const MaterialId lit = scene->addMaterial(black.emitting(Color(2.f, 2.f, 2.f)));
		const MaterialId dark = scene->addMaterial(black);
		if (textured)
		{
			// Texel centres: u = 0.25 is all white, 0.75 all black.
			addLamp(*scene, lamp, lamp, TexCoord(0.25f, 0.5f), TexCoord(0.75f, 0.5f));
		}
		else
		{
			addLamp(*scene, lit, dark, TexCoord(0.25f, 0.5f), TexCoord(0.75f, 0.5f));
		}
		return pathTracer(std::move(scene));
	};
	const double textured = meanUnderLamp(make(true), 20000);
	const double plain = meanUnderLamp(make(false), 20000);
	CHECK(textured == doctest::Approx(plain).epsilon(0.03));
}

TEST_CASE("light sampling: an emissive texture is read at the sampled point's coordinates")
{
	// One lamp triangle, 3 up, facing down, with corners a, b = a + (2, 0, 0) and
	// c = a + (2, 0, 2). Its texture is white then black, so between the texel centres u = 0.25
	// and 0.75 it fades linearly; u runs from 0.25 at a and c to 0.75 at b, so at a point with
	// weight wb of b the lamp emits 2 * (1 - wb).
	Scene scene;
	const TextureId fade = scene.addTexture(Texture(2, 1, {0x00ffffffu, 0x00000000u}));
	const MaterialId lamp = scene.addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f))
												  .emitting(Color(2.f, 2.f, 2.f))
												  .withEmissiveMap(fade));
	const Normal3f down(0.f, -1.f, 0.f);
	scene.addMesh(
		{Triangle(Point3f(-1.f, 3.f, -1.f), Point3f(1.f, 3.f, -1.f), Point3f(1.f, 3.f, 1.f), lamp)},
		{TriangleShading(std::array<Normal3f, 3>{down, down, down},
						 std::array<TexCoord, 3>{TexCoord(0.25f, 0.5f), TexCoord(0.75f, 0.5f),
												 TexCoord(0.25f, 0.5f)})});
	const Point3f from(0.2f, 0.f, -0.3f);
	int checked = 0;
	for (unsigned i = 0; i < 64; ++i)
	{
		Rng rng(11, i, 0, 0);
		const LightSample sample = scene.sampleLight(from, rng);
		if (!(sample.pdf > 0.f))
		{
			continue;
		}
		const Vec3f d = sample.ray.direction;
		const Point3f p = from + d * ((3.f - from.y) / d.y);
		const float wc = (p.z + 1.f) / 2.f;
		const float wb = (p.x + 1.f) / 2.f - wc;
		CAPTURE(wb);
		CHECK(sample.emission.r == doctest::Approx(2.f * (1.f - wb)).epsilon(1e-3));
		++checked;
	}
	CHECK(checked > 50);
}

TEST_CASE("path: a translucent sheet is lit from both sides, by its reflection and transmission")
{
	// A matt sheet that lets 60% of its diffuse light through (KHR_materials_diffuse_transmission),
	// lit by a point light 4 away, seen from above at normal incidence; bounces leave the scene. A
	// light above it gives the reflected share, (1 - 0.6) * colour / pi; a light below it, seen
	// through the sheet by a shadow ray from the far side, the transmitted share,
	// 0.6 * transmission colour / pi; times the light's I / (4 pi r^2) either way.
	const double pi = 3.14159265358979323846;
	const float intensity = 100.f;
	const double irradiance = intensity / pi / (4.0 * 16.0);
	for (const float lightY : {4.f, -4.f})
	{
		auto scene = std::make_unique<Scene>();
		const MaterialId sheet =
			scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f))
								   .withDiffuseTransmission(0.6f, Color(0.25f, 0.5f, 1.f)));
		scene->addMesh({floorTriangle(sheet)});
		scene->addPointLight({Point3f(-2.f, lightY, 2.f), intensity, Color(1.f, 1.f, 1.f)});
		const Renderer renderer = pathTracer(std::move(scene));

		const Color expected = lightY > 0.f ? Color(0.2f, 0.2f, 0.2f) : Color(0.15f, 0.3f, 0.6f);
		for (unsigned i = 0; i < 16; ++i)
		{
			Rng rng(7, i, 0, 0);
			const Color c =
				renderer.tracePath(Ray(Point3f(-2.f, 5.f, 2.f), Vec3f(0.f, -1.f, 0.f)), rng);
			CAPTURE(lightY);
			CHECK(c.r == doctest::Approx(irradiance * expected.r / pi).epsilon(1e-3));
			CHECK(c.g == doctest::Approx(irradiance * expected.g / pi).epsilon(1e-3));
			CHECK(c.b == doctest::Approx(irradiance * expected.b / pi).epsilon(1e-3));
		}
	}
}

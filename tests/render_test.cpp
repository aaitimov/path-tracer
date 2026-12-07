#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "test_scenes.h"
#include "random.h"
#include "light.h"
#include "renderer.h"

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
		rng::seed(1234);
		auto scene = cornellBoxScene();
		auto r = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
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
	rng::seed(seed);
	auto scene = cornellBoxScene();
	auto renderer = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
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

	rng::seed(7);
	auto scene = cornellBoxScene();
	Renderer reference(cornellBoxCamera(size, size), std::move(scene));
	Camera camera = cornellBoxCamera(size, size);

	const unsigned pixels[][2] = {{0, 0}, {3, 5}, {20, 11}, {39, 39}, {17, 30}};
	for (const auto &p : pixels)
	{
		rng::seedForPixel(p[0], p[1]);
		Color average;
		for (unsigned i = 1; i <= spp; i++)
		{
			float jitterX = rng::nextFloat();
			float jitterY = rng::nextFloat();
			Color c = reference.tracePath(
				camera.generateRay(p[0] + jitterX - 0.5f, p[1] + jitterY - 0.5f));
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
	TriangleMesh::Builder box;
	auto quad = [&](Vec3f a, Vec3f b, Vec3f c, Vec3f d) {
		box.addTriangle(a, b, c, white).addTriangle(c, d, a, white);
	};
	const float s = 100.f;
	quad(Vec3f(-s, -s, -s), Vec3f(s, -s, -s), Vec3f(s, s, -s), Vec3f(-s, s, -s));
	quad(Vec3f(-s, -s, s), Vec3f(-s, s, s), Vec3f(s, s, s), Vec3f(s, -s, s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, s, -s), Vec3f(-s, s, s), Vec3f(-s, -s, s));
	quad(Vec3f(s, -s, -s), Vec3f(s, -s, s), Vec3f(s, s, s), Vec3f(s, s, -s));
	quad(Vec3f(-s, -s, -s), Vec3f(-s, -s, s), Vec3f(s, -s, s), Vec3f(s, -s, -s));
	quad(Vec3f(-s, s, -s), Vec3f(s, s, -s), Vec3f(s, s, s), Vec3f(-s, s, s));

	scene->addObject(box.build());
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 1.f, 0.f), 60.0, 8, 8),
		std::move(scene));

	rng::seed(3);
	Color c = renderer.tracePath(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.3f, 0.2f, 1.f)));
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
	const MaterialId white = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	TriangleMesh::Builder quad;
	quad.addTriangle(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f),
					 white);
	quad.addTriangle(Vec3f(-0.5f, -0.5f, 0.f), Vec3f(0.5f, 0.5f, 0.f), Vec3f(-0.5f, 0.5f, 0.f),
					 white);
	scene->addLightSource(std::make_unique<AreaLight>(quad.build(), Color(1.f, 1.f, 1.f)));
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 90.f, 8, 8),
		std::move(scene));
	rng::seed(5);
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

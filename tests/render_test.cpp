#include <doctest/doctest.h>

#include <memory>

#include "cornell_box.h"
#include "random.h"
#include "renderer.h"

namespace
{
struct RegionMean
{
	double r = 0, g = 0, b = 0;
	double luminance() const
	{
		return 0.2126 * r + 0.7152 * g + 0.0722 * b;
	}
};

RegionMean regionMean(const Image &image, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
	RegionMean m;
	unsigned n = 0;
	for (unsigned y = y0; y < y1; y++)
	{
		for (unsigned x = x0; x < x1; x++)
		{
			const Color &c = image.at(x, y);
			m.r += c.r;
			m.g += c.g;
			m.b += c.b;
			n++;
		}
	}
	m.r /= n;
	m.g /= n;
	m.b /= n;
	return m;
}

const unsigned size = 32;
const unsigned samples = 16;

// Renders once and shares the result: doctest re-runs a test body for every subcase.
const Image &smallCornellBoxRender()
{
	static std::unique_ptr<Renderer> renderer = [] {
		Random::seed(1234);
		auto scene = std::make_unique<Scene>();
		buildCornellBox(*scene);
		auto r = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
		r->render(samples);
		return r;
	}();
	return renderer->getImage();
}
} // namespace

// Statistical regression test: renders a small Cornell box and checks region averages against
// bounds that are about 2x wider than the observed values. The renderer is multithreaded with a
// shared generator, so exact pixel values are not reproducible; once the RNG race is fixed
// (bug/threaded-rng-race) this can become an exact golden-image comparison.
TEST_CASE("Cornell box render has the expected overall appearance")
{
	const Image &img = smallCornellBoxRender();

	SUBCASE("overall brightness")
	{
		RegionMean all = regionMean(img, 0, 0, size, size);
		CHECK(all.luminance() > 0.07);
		CHECK(all.luminance() < 0.15);
	}

	SUBCASE("left wall is red")
	{
		RegionMean left = regionMean(img, 1, 8, 5, 24);
		CHECK(left.r > 0.03);
		CHECK(left.r < 0.12);
		CHECK(left.r > 10 * left.g);
		CHECK(left.r > 10 * left.b);
	}

	SUBCASE("right wall is green")
	{
		RegionMean right = regionMean(img, size - 5, 8, size - 1, 24);
		CHECK(right.g > 0.007);
		CHECK(right.g < 0.03);
		CHECK(right.g > 5 * right.r);
		CHECK(right.g > 5 * right.b);
	}

	SUBCASE("ceiling light is much brighter than the rest of the scene")
	{
		RegionMean light = regionMean(img, 13, 3, 19, 5);
		CHECK(light.luminance() > 1.5);
		CHECK(light.luminance() < 8.0);
	}

	SUBCASE("floor is dim and neutral")
	{
		RegionMean floor = regionMean(img, 10, size - 5, 22, size - 1);
		CHECK(floor.luminance() > 0.02);
		CHECK(floor.luminance() < 0.10);
		CHECK(floor.r == doctest::Approx(floor.g).epsilon(0.3));
	}
}

#include <doctest/doctest.h>

#include <cmath>

#include "geometry.h"
#include "random.h"
#include "sample.h"

namespace
{
float length(const Vec3f &v)
{
	return std::sqrt(dot(v, v));
}
} // namespace

TEST_CASE("cosine weighted samples are unit vectors in the upper hemisphere")
{
	Random rng;
	rng.seed(7);
	for (int i = 0; i < 1000; i++)
	{
		Vec3f s = cosineWeightedHemisphereSample(rng.nextFloat(), rng.nextFloat());
		CHECK(length(s) == doctest::Approx(1.f).epsilon(1e-4));
		CHECK(s.y >= 0.f);
	}
}

TEST_CASE("cosine weighted samples have E[cos theta] = 2/3")
{
	Random rng;
	rng.seed(11);
	const int n = 200000;
	double sum = 0;
	for (int i = 0; i < n; i++)
	{
		sum += cosineWeightedHemisphereSample(rng.nextFloat(), rng.nextFloat()).y;
	}
	CHECK(sum / n == doctest::Approx(2.0 / 3.0).epsilon(0.01));
}

TEST_CASE("uniform hemisphere samples have E[cos theta] = 1/2")
{
	Random rng;
	rng.seed(13);
	const int n = 200000;
	double sum = 0;
	for (int i = 0; i < n; i++)
	{
		sum += uniformHemisphereSample(rng.nextFloat(), rng.nextFloat()).y;
	}
	CHECK(sum / n == doctest::Approx(0.5).epsilon(0.01));
}

TEST_CASE("sampleToWorldCoordinates maps the local up axis onto the normal")
{
	const Vec3f normals[] = {
		normalize(Vec3f(0.f, 1.f, 0.f)), normalize(Vec3f(1.f, 0.f, 0.f)), normalize(Vec3f(0.f, 0.f, -1.f)),
		normalize(Vec3f(1.f, 2.f, 3.f)), normalize(Vec3f(-3.f, 0.5f, 0.2f)), normalize(Vec3f(0.f, -1.f, 0.f))};
	for (const Vec3f &n : normals)
	{
		Vec3f up = sampleToWorldCoordinates(Vec3f(0.f, 1.f, 0.f), n);
		CHECK(dot(up, n) == doctest::Approx(1.f).epsilon(1e-4));
	}
}

TEST_CASE("sampleToWorldCoordinates preserves length and the angle to the normal")
{
	Random rng;
	rng.seed(17);
	const Vec3f n = normalize(Vec3f(1.f, 2.f, 3.f));
	for (int i = 0; i < 500; i++)
	{
		Vec3f local = cosineWeightedHemisphereSample(rng.nextFloat(), rng.nextFloat());
		Vec3f world = sampleToWorldCoordinates(local, n);
		CHECK(length(world) == doctest::Approx(1.f).epsilon(1e-4));
		CHECK(dot(world, n) == doctest::Approx(local.y).epsilon(1e-3));
	}
}

TEST_CASE("cosine weighted samples stay strictly above the horizon for u1 up to 1")
{
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float u1 : {1.f, belowOne, 0.9999999f})
	{
		Vec3f s = cosineWeightedHemisphereSample(u1, 0.3f);
		CAPTURE(u1);
		CHECK(s.y > 0.f);
		CHECK(length(s) == doctest::Approx(1.f).epsilon(1e-4));
	}
}

#include <doctest/doctest.h>

#include <cmath>
#include <random>

#include "brdf.h"
#include "geometry.h"
#include "material.h"

namespace
{
// Mirror reflection of an incoming direction about a unit normal.
Vec3f mirror(const Vec3f &d, const Vec3f &n)
{
	return d - n * (2.f * dot(d, n));
}

// The sample for a ray that arrives travelling along `d` at a surface with the given normal.
BrdfSample sampleFor(const Material &material, const Vec3f &d, const Vec3f &normal, float u1 = 0.3f,
					 float u2 = 0.6f)
{
	return sampleBrdf(material, -d, normal, u1, u2);
}
} // namespace

TEST_CASE("mirror sampling reflects about the normal like a perfect mirror")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f incoming[] = {normalize(Vec3f(1.f, -1.f, 0.f)), normalize(Vec3f(0.3f, -2.f, 0.5f)),
							  normalize(Vec3f(-1.f, -0.2f, 1.f))};
	const Material material = Material::mirror(Color(0.8f, 0.8f, 0.8f));
	for (const Vec3f &d : incoming)
	{
		const BrdfSample s = sampleFor(material, d, normal);
		const Vec3f expected = mirror(d, normal);
		CHECK(s.direction.x == doctest::Approx(expected.x).epsilon(1e-4));
		CHECK(s.direction.y == doctest::Approx(expected.y).epsilon(1e-4));
		CHECK(s.direction.z == doctest::Approx(expected.z).epsilon(1e-4));
		CHECK(s.isDelta);
	}
}

TEST_CASE("mirror sampling works for tilted normals")
{
	const Vec3f normal = normalize(Vec3f(1.f, 2.f, 0.5f));
	const Vec3f d = normalize(Vec3f(-0.3f, -1.f, 0.1f)); // arrives from the normal's side
	const Material material = Material::mirror(Color(1.f, 1.f, 1.f));
	const BrdfSample s = sampleFor(material, d, normal);
	CHECK(dot(s.direction, mirror(d, normal)) == doctest::Approx(1.f).epsilon(1e-4));
}

TEST_CASE("mirror sample weight is the colour")
{
	// The path tracer's throughput update is f * |cos| / pdf; for a mirror this must equal the
	// colour.
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f d = normalize(Vec3f(1.f, -1.f, 0.2f));
	const Material material = Material::mirror(Color(0.8f, 0.4f, 0.2f));
	const BrdfSample s = sampleFor(material, d, normal);
	const Color weight = s.f * (absDot(normal, s.direction) / s.pdf);
	CHECK(weight.r == doctest::Approx(0.8f).epsilon(1e-4));
	CHECK(weight.g == doctest::Approx(0.4f).epsilon(1e-4));
	CHECK(weight.b == doctest::Approx(0.2f).epsilon(1e-4));
}

TEST_CASE("grazing mirror hits give finite values and a bounded path weight")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = Material::mirror(Color(1.f, 0.5f, 0.25f));
	for (float y : {0.f, -1e-8f, -1e-6f, -1e-3f})
	{
		const BrdfSample s = sampleFor(material, normalize(Vec3f(1.f, y, 0.f)), normal);
		const Color weight = s.f * (absDot(normal, s.direction) / s.pdf);
		CAPTURE(y);
		CHECK(std::isfinite(s.f.r));
		CHECK(s.f.r >= 0.f);
		// The path weight stays finite and never exceeds the colour.
		CHECK(std::isfinite(weight.r));
		CHECK(std::isfinite(weight.g));
		CHECK(std::isfinite(weight.b));
		CHECK(weight.r <= 1.f * 1.0001f);
		CHECK(weight.g <= 0.5f * 1.0001f);
	}
}

TEST_CASE("diffuse sampling returns the Lambertian BRDF and a cosine pdf")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Material material = Material::diffuse(Color(0.5f, 0.5f, 0.5f));
	const BrdfSample s = sampleFor(material, Vec3f(0.f, -1.f, 0.f), normal);
	const float cosine = dot(s.direction, normal);
	CHECK(cosine > 0.f);
	CHECK(s.f.r == doctest::Approx(0.5f / 3.14159265f).epsilon(1e-4));
	CHECK(s.pdf == doctest::Approx(cosine / 3.14159265f).epsilon(1e-4));
	CHECK_FALSE(s.isDelta);
}

TEST_CASE(
	"diffuse sampling never returns a direction in the surface plane, even for u1 at the top of its range")
{
	// With u1 = 1 (or the largest float below 1) the sample used to lie exactly in the tangent
	// plane: cos = 0, so pdf = 0 and the path tracer's f * cos / pdf became NaN, which turned a
	// pixel black.
	const Material material = Material::diffuse(Color(0.8f, 0.8f, 0.8f));
	const Vec3f normal(0.f, 1.f, 0.f);
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float u1 : {1.f, belowOne, 0.9999f, 0.f})
	{
		for (float u2 : {0.f, 0.25f, 0.5f, 0.99f})
		{
			CAPTURE(u1);
			CAPTURE(u2);
			const BrdfSample s = sampleFor(material, Vec3f(0.f, -1.f, 0.f), normal, u1, u2);
			CHECK(std::isfinite(s.pdf));
			CHECK(s.pdf > 0.f);
			CHECK(dot(s.direction, normal) > 0.f);
		}
	}
}

TEST_CASE("brdf: sampleBrdf, evalBrdf and pdfBrdf agree with each other for diffuse")
{
	// What sampleBrdf returns for a direction must equal what evalBrdf and pdfBrdf say about that
	// same direction, whatever the normal; MIS will rely on it.
	const Material material = Material::diffuse(Color(0.7f, 0.5f, 0.3f));
	std::mt19937 gen(42);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	std::uniform_real_distribution<float> signedUnit(-1.f, 1.f);
	for (int i = 0; i < 500; ++i)
	{
		const Vec3f normal = normalize(Vec3f(signedUnit(gen), signedUnit(gen), signedUnit(gen)));
		const Vec3f wo = normal; // the incoming side; diffuse does not depend on it
		const BrdfSample s = sampleBrdf(material, wo, normal, unit(gen), unit(gen));
		const Color f = evalBrdf(material, s.direction, wo, normal);
		CHECK(f.r == doctest::Approx(s.f.r).epsilon(1e-4));
		CHECK(f.g == doctest::Approx(s.f.g).epsilon(1e-4));
		CHECK(f.b == doctest::Approx(s.f.b).epsilon(1e-4));
		CHECK(pdfBrdf(material, s.direction, wo, normal) == doctest::Approx(s.pdf).epsilon(1e-4));
	}
}

TEST_CASE("brdf: diffuse and mirror below the surface or for a delta lobe")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f wo = normal;
	const Material diffuse = Material::diffuse(Color(1.f, 1.f, 1.f));
	const Vec3f below = normalize(Vec3f(1.f, -1.f, 0.f));
	CHECK(evalBrdf(diffuse, below, wo, normal).isBlack());
	CHECK(pdfBrdf(diffuse, below, wo, normal) == 0.f);

	const Material mirror = Material::mirror(Color(1.f, 1.f, 1.f));
	const Vec3f above = normalize(Vec3f(1.f, 1.f, 0.f));
	CHECK(isDelta(mirror));
	CHECK_FALSE(isDelta(diffuse));
	CHECK(evalBrdf(mirror, above, wo, normal).isBlack());
	CHECK(pdfBrdf(mirror, above, wo, normal) == 0.f);
}

TEST_CASE("brdf: the average sample weight of a diffuse surface is its colour")
{
	// The estimate of the reflected share of the light, the mean of f * cos / pdf over samples, is
	// the albedo (here the colour), whatever the surface orientation.
	const Material material = Material::diffuse(Color(0.8f, 0.4f, 0.2f));
	const Vec3f normal = normalize(Vec3f(0.2f, 1.f, -0.4f));
	std::mt19937 gen(7);
	std::uniform_real_distribution<float> unit(0.f, 1.f);
	Color sum(0.f, 0.f, 0.f);
	const int n = 20000;
	for (int i = 0; i < n; ++i)
	{
		const BrdfSample s = sampleBrdf(material, normal, normal, unit(gen), unit(gen));
		sum = sum + s.f * (absDot(normal, s.direction) / s.pdf);
	}
	CHECK(sum.r / n == doctest::Approx(0.8f).epsilon(1e-3));
	CHECK(sum.g / n == doctest::Approx(0.4f).epsilon(1e-3));
	CHECK(sum.b / n == doctest::Approx(0.2f).epsilon(1e-3));
}

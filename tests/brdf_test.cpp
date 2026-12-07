#include <doctest/doctest.h>

#include <cmath>

#include "geometry.h"
#include "material.h"
#include "renderer.h"

namespace
{
// Mirror reflection of an incoming direction about a unit normal.
Vec3f mirror(const Vec3f &d, const Vec3f &n)
{
	return d - n * (2.f * dot(d, n));
}
} // namespace

TEST_CASE("specular sampling reflects about the normal like a perfect mirror, whatever kd")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f incoming[] = {normalize(Vec3f(1.f, -1.f, 0.f)), normalize(Vec3f(0.3f, -2.f, 0.5f)),
							  normalize(Vec3f(-1.f, -0.2f, 1.f))};
	for (float kd : {0.f, 0.25f, 0.5f, 0.9f})
	{
		Material material(Color(0.8f, 0.8f, 0.8f), kd);
		for (const Vec3f &d : incoming)
		{
			BRDFSample s = sampleSpecularBrdf(material, Ray(Vec3f(0.f, 0.f, 0.f), d),
											  Vec3f(0.f, 0.f, 0.f), normal);
			Vec3f expected = mirror(d, normal);
			CAPTURE(kd);
			CHECK(s.reflected.direction.x == doctest::Approx(expected.x).epsilon(1e-4));
			CHECK(s.reflected.direction.y == doctest::Approx(expected.y).epsilon(1e-4));
			CHECK(s.reflected.direction.z == doctest::Approx(expected.z).epsilon(1e-4));
		}
	}
}

TEST_CASE("specular sampling works for tilted normals")
{
	const Vec3f normal = normalize(Vec3f(1.f, 2.f, 0.5f));
	const Vec3f d = normalize(Vec3f(-0.3f, -1.f, 0.1f)); // arrives from the normal's side
	Material material(Color(1.f, 1.f, 1.f), 0.f);
	BRDFSample s =
		sampleSpecularBrdf(material, Ray(Vec3f(0.f, 0.f, 0.f), d), Vec3f(0.f, 0.f, 0.f), normal);
	Vec3f expected = mirror(d, normal);
	CHECK(dot(s.reflected.direction, expected) == doctest::Approx(1.f).epsilon(1e-4));
}

TEST_CASE("specular sample weight is colour divided by the lobe probability")
{
	// Throughput update in the path tracer is brdf * |cos| / pdf; for a mirror lobe chosen with
	// probability ks this must equal colour / ks.
	const Vec3f normal(0.f, 1.f, 0.f);
	const Vec3f d = normalize(Vec3f(1.f, -1.f, 0.2f));
	Material material(Color(0.8f, 0.4f, 0.2f), 0.25f); // ks = 0.75
	BRDFSample s = sampleSpecularBrdf(material, Ray(Vec3f(0.f), d), Vec3f(0.f), normal);
	float cosine = absDot(normal, s.reflected.direction);
	Color weight = s.brdf * (cosine / s.pdf);
	CHECK(weight.r == doctest::Approx(0.8f / 0.75f).epsilon(1e-4));
	CHECK(weight.g == doctest::Approx(0.4f / 0.75f).epsilon(1e-4));
	CHECK(weight.b == doctest::Approx(0.2f / 0.75f).epsilon(1e-4));
}

TEST_CASE("grazing specular hits give finite values and a bounded path weight")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	Material material(Color(1.f, 0.5f, 0.25f), 0.25f); // ks = 0.75
	for (float y : {0.f, -1e-8f, -1e-6f, -1e-3f})
	{
		BRDFSample s = sampleSpecularBrdf(material, Ray(Vec3f(0.f), normalize(Vec3f(1.f, y, 0.f))),
										  Vec3f(0.f), normal);
		Color weight = s.brdf * (absDot(normal, s.reflected.direction) / s.pdf);
		CAPTURE(y);
		CHECK(std::isfinite(s.brdf.r));
		CHECK(s.brdf.r >= 0.f);
		// The path weight stays finite and never exceeds colour / ks.
		CHECK(std::isfinite(weight.r));
		CHECK(std::isfinite(weight.g));
		CHECK(std::isfinite(weight.b));
		CHECK(weight.r <= 1.f / 0.75f * 1.0001f);
		CHECK(weight.g <= 0.5f / 0.75f * 1.0001f);
	}
}

TEST_CASE("diffuse sampling returns the Lambertian BRDF and a cosine pdf")
{
	const Vec3f normal(0.f, 1.f, 0.f);
	Material material(Color(0.5f, 0.5f, 0.5f), 1.f);
	BRDFSample s = sampleDiffuseBrdf(material, 0.3f, 0.6f, Ray(Vec3f(0.f), Vec3f(0.f, -1.f, 0.f)),
									 Vec3f(0.f), normal);
	float cosine = dot(s.reflected.direction, normal);
	CHECK(cosine > 0.f);
	CHECK(s.brdf.r == doctest::Approx(0.5f / 3.14159265f).epsilon(1e-4));
	CHECK(s.pdf == doctest::Approx(cosine / 3.14159265f).epsilon(1e-4));
}

TEST_CASE("diffuse sampling never returns a direction in the surface plane, even for u1 at the top "
		  "of its range")
{
	// With u1 = 1 (or the largest float below 1) the sample used to lie exactly in the tangent
	// plane: cos = 0, so pdf = 0 and the path tracer's brdf * cos / pdf became NaN, which turned a
	// pixel black.
	const Material material(Color(0.8f, 0.8f, 0.8f), 1.f);
	const Vec3f normal(0.f, 1.f, 0.f);
	const float belowOne = std::nextafter(1.f, 0.f);
	for (float u1 : {1.f, belowOne, 0.9999f, 0.f})
	{
		for (float u2 : {0.f, 0.25f, 0.5f, 0.99f})
		{
			CAPTURE(u1);
			CAPTURE(u2);
			BRDFSample s = sampleDiffuseBrdf(
				material, u1, u2, Ray(Vec3f(0.f), Vec3f(0.f, -1.f, 0.f)), Vec3f(0.f), normal);
			CHECK(std::isfinite(s.pdf));
			CHECK(s.pdf > 0.f);
			CHECK(dot(s.reflected.direction, normal) > 0.f);
		}
	}
}

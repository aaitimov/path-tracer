#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>

#include "geometry.h"
#include "material.h"
#include "objects.h"
#include "test_random.h"
#include "scene.h"

namespace
{
Material mirror()
{
	return Material::mirror(Color(0.5f, 0.6f, 0.7f));
}

// The id the mirror gets in a scene whose first material it is. Spheres alone never look it up.
const MaterialId kMirror = 0;

// Unit sphere centred at (0, 0, 5).
Sphere unitSphere()
{
	return Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, kMirror);
}
} // namespace

TEST_CASE("a ray hits a sphere at the near surface, with the normal facing the ray")
{
	Sphere s = unitSphere();
	auto hit = s.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->normal.x == doctest::Approx(0.f));
	CHECK(hit->normal.y == doctest::Approx(0.f));
	CHECK(hit->normal.z == doctest::Approx(-1.f));
	CHECK(hit->material == kMirror);
}

TEST_CASE("an off-centre hit has the radial normal")
{
	Sphere s = unitSphere();
	// Hits at (0.6, 0, 5 - 0.8): normal = (0.6, 0, -0.8).
	auto hit = s.intersect(Ray(Vec3f(0.6f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.2f));
	CHECK(hit->normal.x == doctest::Approx(0.6f));
	CHECK(hit->normal.z == doctest::Approx(-0.8f));
}

TEST_CASE("rays that miss, point away from or start beyond the sphere do not hit")
{
	Sphere s = unitSphere();
	CHECK_FALSE(s.intersect(Ray(Vec3f(1.001f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
	CHECK(s.intersect(Ray(Vec3f(0.999f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
	CHECK_FALSE(s.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, -1.f))).has_value());
	CHECK_FALSE(s.intersect(Ray(Vec3f(0.f, 0.f, 10.f), Vec3f(0.f, 0.f, 1.f))).has_value());
}

TEST_CASE("a ray starting inside hits the far side, with the normal facing the ray")
{
	Sphere s = unitSphere();
	auto hit = s.intersect(Ray(Vec3f(0.f, 0.f, 5.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(1.f));
	CHECK(dot(hit->normal, Vec3f(0.f, 0.f, 1.f)) < 0.f);
}

TEST_CASE("occluded only counts hits inside the open interval")
{
	Sphere s = unitSphere(); // surfaces at t = 4 and t = 6 for a ray along +z from the origin
	Ray ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f));
	CHECK(s.occluded(ray, 1e-3f, 100.f));
	CHECK(s.occluded(ray, 1e-3f, 4.5f));
	CHECK(s.occluded(ray, 4.5f, 100.f)); // the far surface at t = 6
	CHECK_FALSE(s.occluded(ray, 1e-3f, 3.5f));
	CHECK_FALSE(s.occluded(ray, 6.5f, 100.f));
	CHECK_FALSE(s.occluded(Ray(Vec3f(2.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)), 1e-3f, 100.f));
}

TEST_CASE("a sphere needs a positive, finite radius")
{
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), 0.f, kMirror), std::invalid_argument);
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), -1.f, kMirror), std::invalid_argument);
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), std::numeric_limits<float>::quiet_NaN(), kMirror),
					std::invalid_argument);
}

TEST_CASE("the scene returns the nearest of a sphere and a triangle")
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(mirror()); // kMirror
	const MaterialId white = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene->addMesh(
		{{Vec3f(-50.f, -50.f, 8.f), Vec3f(50.f, -50.f, 8.f), Vec3f(0.f, 50.f, 8.f), white}});
	scene->addSphere(unitSphere());

	auto hit = scene->intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->material == kMirror);
	CHECK(scene->material(hit->material).type() == Material::Type::Mirror);

	// A ray beside the sphere reaches the triangle behind it.
	auto behind = scene->intersect(Ray(Vec3f(3.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(behind.has_value());
	CHECK(behind->t == doctest::Approx(8.f));
}

TEST_CASE("a sphere casts shadows")
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(mirror());
	scene->addSphere(unitSphere());
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 10.f)));
	CHECK(scene->isPointVisible(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 3.f)));
	CHECK(scene->isPointVisible(Vec3f(3.f, 0.f, 0.f), Vec3f(3.f, 0.f, 10.f)));
}

TEST_CASE("rays leaving a sphere surface never hit the sphere again")
{
	// The renderer starts secondary rays 1e-3 off the surface, on the side the incoming ray came
	// from. Check that float error at Cornell box scale (coordinates around 500) cannot make them
	// re-hit.
	const float radius = 55.f;
	const float offset = 1e-3f;
	const Vec3f center(240.f, 55.f, 225.f);
	Sphere s(center, radius, kMirror);
	rng::seed(1234);

	int tested = 0;
	for (int i = 0; i < 20000; i++)
	{
		// A random point on the sphere and a random direction in the outward hemisphere.
		Vec3f n = normalize(
			Vec3f(rng::nextFloat() - 0.5f, rng::nextFloat() - 0.5f, rng::nextFloat() - 0.5f));
		if (!(glm::length(n) > 0.f))
		{
			continue;
		}
		Vec3f d = normalize(
			Vec3f(rng::nextFloat() - 0.5f, rng::nextFloat() - 0.5f, rng::nextFloat() - 0.5f));
		if (dot(d, n) <= 0.f)
		{
			d = -d;
		}
		Vec3f origin = center + n * radius + n * offset;
		CAPTURE(i);
		CHECK_FALSE(s.intersect(Ray(origin, d)).has_value());
		CHECK_FALSE(s.occluded(Ray(origin, d), 1e-3f, 1e9f));
		tested++;
	}
	CHECK(tested > 19000);
}

TEST_CASE("a ray that misses a sphere is not blocked by it, whatever the range")
{
	const Sphere s(Vec3f(0.f, 0.f, 5.f), 1.f, 0);
	const Ray miss(Vec3f(0.f, 0.f, 0.f), Vec3f(1.f, 0.f, 0.f));
	CHECK_FALSE(s.occluded(miss, -5.f, 10.f));
	CHECK_FALSE(s.occluded(miss, 1e-3f, 10.f));
	CHECK_FALSE(s.intersect(miss).has_value());
}

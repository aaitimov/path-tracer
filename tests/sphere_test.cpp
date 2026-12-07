#include <doctest/doctest.h>

#include <limits>
#include <stdexcept>

#include "geometry.h"
#include "material.h"
#include "objects.h"
#include "scene.h"
#include "sphere.h"

namespace
{
Material mirror()
{
	return Material(Color(0.5f, 0.6f, 0.7f), 0.f, 1);
}

// Unit sphere centred at (0, 0, 5).
Sphere unitSphere()
{
	return Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, mirror());
}
} // namespace

TEST_CASE("a ray hits a sphere at the near surface, with the normal facing the ray")
{
	Sphere s = unitSphere();
	auto hit = s.getIntersection(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->normal.x == doctest::Approx(0.f));
	CHECK(hit->normal.y == doctest::Approx(0.f));
	CHECK(hit->normal.z == doctest::Approx(-1.f));
	REQUIRE(hit->material != nullptr);
	CHECK(hit->material->getColor().g == doctest::Approx(0.6f));
}

TEST_CASE("an off-centre hit has the radial normal")
{
	Sphere s = unitSphere();
	// Hits at (0.6, 0, 5 - 0.8): normal = (0.6, 0, -0.8).
	auto hit = s.getIntersection(Ray(Vec3f(0.6f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.2f));
	CHECK(hit->normal.x == doctest::Approx(0.6f));
	CHECK(hit->normal.z == doctest::Approx(-0.8f));
}

TEST_CASE("rays that miss, point away from or start beyond the sphere do not hit")
{
	Sphere s = unitSphere();
	CHECK_FALSE(s.getIntersection(Ray(Vec3f(1.001f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
	CHECK(s.getIntersection(Ray(Vec3f(0.999f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
	CHECK_FALSE(s.getIntersection(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, -1.f))).has_value());
	CHECK_FALSE(s.getIntersection(Ray(Vec3f(0.f, 0.f, 10.f), Vec3f(0.f, 0.f, 1.f))).has_value());
}

TEST_CASE("a ray starting inside hits the far side, with the normal facing the ray")
{
	Sphere s = unitSphere();
	auto hit = s.getIntersection(Ray(Vec3f(0.f, 0.f, 5.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(1.f));
	CHECK(dot(hit->normal, Vec3f(0.f, 0.f, 1.f)) < 0.f);
}

TEST_CASE("hasIntersection only counts hits inside the open interval")
{
	Sphere s = unitSphere(); // surfaces at t = 4 and t = 6 for a ray along +z from the origin
	Ray ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f));
	CHECK(s.hasIntersection(ray, 1e-3f, 100.f));
	CHECK(s.hasIntersection(ray, 1e-3f, 4.5f));
	CHECK(s.hasIntersection(ray, 4.5f, 100.f)); // the far surface at t = 6
	CHECK_FALSE(s.hasIntersection(ray, 1e-3f, 3.5f));
	CHECK_FALSE(s.hasIntersection(ray, 6.5f, 100.f));
	CHECK_FALSE(s.hasIntersection(Ray(Vec3f(2.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)), 1e-3f, 100.f));
}

TEST_CASE("a sphere needs a positive, finite radius")
{
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), 0.f, mirror()), std::invalid_argument);
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), -1.f, mirror()), std::invalid_argument);
	CHECK_THROWS_AS(Sphere(Vec3f(0.f), std::numeric_limits<float>::quiet_NaN(), mirror()), std::invalid_argument);
}

TEST_CASE("the scene returns the nearest of a sphere and a triangle")
{
	Material m(Color(1.f, 1.f, 1.f), 1.f, 1);
	auto scene = std::make_unique<Scene>();
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-50.f, -50.f, 8.f), Vec3f(50.f, -50.f, 8.f), Vec3f(0.f, 50.f, 8.f), m).build());
	scene->addSphere(unitSphere());

	auto hit = scene->getIntersection(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->material->getKs() == doctest::Approx(1.f));

	// A ray beside the sphere reaches the triangle behind it.
	auto behind = scene->getIntersection(Ray(Vec3f(3.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(behind.has_value());
	CHECK(behind->t == doctest::Approx(8.f));
}

TEST_CASE("a sphere casts shadows")
{
	auto scene = std::make_unique<Scene>();
	scene->addSphere(unitSphere());
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 10.f)));
	CHECK(scene->isPointVisible(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 3.f)));
	CHECK(scene->isPointVisible(Vec3f(3.f, 0.f, 0.f), Vec3f(3.f, 0.f, 10.f)));
}

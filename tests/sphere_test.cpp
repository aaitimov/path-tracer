#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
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
	CHECK(hit->frontFace); // from outside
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
	CHECK_FALSE(hit->frontFace); // from inside: glass needs this to know it is leaving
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

TEST_CASE(
	"a sphere seen from afar: hits lie on the surface, and a reflection does not hit it again")
{
	// The mirror sphere the Cornell scene with mirror spheres had
	// (scenes/cornell-mirror-spheres.gltf now has a mesh in its place), seen from that scene's
	// camera, over 1000 units away. The textbook formula takes b^2 - c, two numbers near 10^6 here,
	// whose difference loses most of its digits near the silhouette: a hit point could land several
	// thousandths inside the sphere, more than the 1e-3 that the path tracer lifts the next ray off
	// the surface (kSurfaceOffset in shaders/path.slang). The reflected ray then started inside and
	// hit the sphere again, and a reflection of the light came out black.
	const Point3f center(240.f, 55.f, 225.f);
	const float radius = 55.f;
	const Sphere sphere(center, radius, kMirror);
	const Point3f eye(278.f, 273.f, -800.f);
	rng::seed(11);
	int hits = 0;
	float worst = 0.f;
	int reflectionsHittingAgain = 0;
	for (int i = 0; i < 20000; ++i)
	{
		// Aim at a random point of the sphere's bounding box, so that many rays pass near the
		// silhouette.
		const Point3f target(center.x + rng::nextFloat(-radius, radius),
							 center.y + rng::nextFloat(-radius, radius),
							 center.z + rng::nextFloat(-radius, radius));
		const Ray ray(eye, target - eye);
		const auto hit = sphere.intersect(ray);
		if (!hit)
		{
			continue;
		}
		++hits;
		const Point3f point = ray.origin + ray.direction * hit->t;
		worst = std::max(worst, std::fabs(length(point - center) - radius));
		const Vec3f &n = hit->normal;
		const Vec3f reflected = ray.direction - n * (2.f * dot(ray.direction, n));
		const Ray bounce(point + n * 1e-3f, reflected);
		reflectionsHittingAgain += sphere.intersect(bounce).has_value() ? 1 : 0;
	}
	REQUIRE(hits > 5000);
	// float precision at a distance of 1000 is about 6e-5.
	CHECK(worst < 2e-4f);
	CHECK(reflectionsHittingAgain == 0);
}

TEST_CASE("sphere texture coordinates: longitude and latitude")
{
	Scene scene;
	scene.addMaterial(mirror());
	scene.addSphere(unitSphere());
	const Point3f centre(0.f, 0.f, 5.f);
	const auto uvAt = [&](const Vec3f &direction) {
		// A ray from far out along `direction`, towards the centre: it hits where the normal is
		// `direction`.
		const auto hit = scene.intersect(Ray(centre + direction * 5.f, -direction));
		REQUIRE(hit);
		return hit->uv;
	};
	CHECK(uvAt(Vec3f(0.f, 1.f, 0.f)).y == doctest::Approx(1.f));  // top
	CHECK(uvAt(Vec3f(0.f, -1.f, 0.f)).y == doctest::Approx(0.f)); // bottom
	const TexCoord px = uvAt(Vec3f(1.f, 0.f, 0.f));
	CHECK(px.x == doctest::Approx(0.5f));
	CHECK(px.y == doctest::Approx(0.5f));
	CHECK(uvAt(Vec3f(0.f, 0.f, 1.f)).x == doctest::Approx(0.75f));
	CHECK(uvAt(Vec3f(0.f, 0.f, -1.f)).x == doctest::Approx(0.25f));
	const auto hit = scene.intersect(Ray(Vec3f(0.3f, 0.2f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit);
	CHECK(hit->shadingNormal == hit->normal);
}

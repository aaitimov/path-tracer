#include <doctest/doctest.h>

#include <cmath>
#include <memory>

#include "cornell_box.h"
#include "random.h"
#include "renderer.h"

namespace
{
std::unique_ptr<Scene> mirrorSpheresScene()
{
	auto scene = std::make_unique<Scene>();
	buildCornellBoxMirrorSpheres(*scene);
	return scene;
}

// A ray from the camera position through a point in the scene.
Ray rayThrough(const Vec3f &target)
{
	const Vec3f camera(278.f, 273.f, -800.f);
	return Ray(camera, target - camera);
}
} // namespace

TEST_CASE("the mirror spheres scene has two mirror spheres where the short block was")
{
	auto scene = mirrorSpheresScene();
	// Aimed at the two sphere centres: both are hit, and the surface is a perfect mirror (kd = 0).
	for (const Vec3f &center : {Vec3f(135.f, 55.f, 115.f), Vec3f(240.f, 55.f, 225.f)})
	{
		auto hit = scene->getIntersection(rayThrough(center));
		REQUIRE(hit.has_value());
		CHECK(hit->material->getKs() == doctest::Approx(1.f));
		CHECK(hit->material->getKd() == doctest::Approx(0.f));
		// The hit is on the sphere's near side, not at the centre.
		const Vec3f point = rayThrough(center).origin + rayThrough(center).direction * hit->t;
		CHECK(glm::length(point - center) == doctest::Approx(55.f).epsilon(0.01));
	}
}

TEST_CASE("the mirror spheres scene keeps the tall block and has no short block")
{
	auto scene = mirrorSpheresScene();
	// The top of the old short block (y = 165) between the spheres is now empty: a ray aimed at it
	// travels on to the floor behind it, which is diffuse.
	auto between = scene->getIntersection(rayThrough(Vec3f(188.f, 165.f, 170.f)));
	REQUIRE(between.has_value());
	CHECK(between->material->getKd() == doctest::Approx(1.f));
	// The tall block (x 265-472, up to y = 330) is still there.
	auto tall = scene->getIntersection(rayThrough(Vec3f(380.f, 300.f, 330.f)));
	REQUIRE(tall.has_value());
	CHECK(tall->t < 1200.f);
}

TEST_CASE("the mirror spheres scene renders to finite colours that reflect light")
{
	static const Image *image = [] {
		static Renderer renderer(cornellBoxCamera(48, 48), mirrorSpheresScene());
		Random::seed(7);
		renderer.render(32);
		return &renderer.getImage();
	}();

	double total = 0;
	for (unsigned y = 0; y < 48; y++)
	{
		for (unsigned x = 0; x < 48; x++)
		{
			const Color &c = image->at(x, y);
			REQUIRE(std::isfinite(c.r + c.g + c.b));
			REQUIRE(c.r >= 0.f);
			total += c.r + c.g + c.b;
		}
	}
	CHECK(total > 0.0);
}

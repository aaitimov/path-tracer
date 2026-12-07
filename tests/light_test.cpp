#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <stdexcept>

#include "light.h"
#include "material.h"
#include "objects.h"
#include "renderer.h"
#include "scene.h"

namespace
{
// Every scene below registers this first, so it has id kWhite.
const Material kWhiteMaterial = Material::diffuse(Color(1.f, 1.f, 1.f));
const MaterialId kWhite = 0;

// A 2x2 square light at height y = 10. facingDown selects the winding, and so the normal direction.
std::unique_ptr<TriangleMesh> lightQuad(bool facingDown)
{
	TriangleMesh::Builder builder;
	if (facingDown)
	{
		builder.addTriangle(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f),
							kWhite);
		builder.addTriangle(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f), Vec3f(-1.f, 10.f, 1.f),
							kWhite);
	}
	else
	{
		builder.addTriangle(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f), Vec3f(1.f, 10.f, -1.f),
							kWhite);
		builder.addTriangle(Vec3f(-1.f, 10.f, -1.f), Vec3f(-1.f, 10.f, 1.f), Vec3f(1.f, 10.f, 1.f),
							kWhite);
	}
	return builder.build();
}
} // namespace

TEST_CASE("an area light emits towards the side its normal faces, with a finite pdf")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	AreaLight light(lightQuad(true), Color(5.f, 5.f, 5.f));
	Ray lightRay;
	float pdf = -1.f;
	Color emission =
		light.sampleEmission(scene, Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay);
	CHECK(emission.r == doctest::Approx(5.f));
	CHECK(std::isfinite(pdf));
	CHECK(pdf > 0.f);
	CHECK(lightRay.origin.y == doctest::Approx(0.f));
	CHECK(lightRay.direction.y > 0.f);
}

TEST_CASE("an area light does not emit from its back side, and reports pdf 0")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	AreaLight light(lightQuad(false), Color(5.f, 5.f, 5.f));
	Ray lightRay;
	float pdf = -1.f;
	Color emission =
		light.sampleEmission(scene, Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay);
	CHECK(emission.isBlack());
	CHECK(pdf == 0.f);
}

TEST_CASE("an area light sampled edge-on (cos = 0) gives pdf 0, never inf or NaN")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	AreaLight light(lightQuad(true), Color(5.f, 5.f, 5.f));
	Ray lightRay;
	float pdf = -1.f;
	// The shaded point is in the plane of the light, so every sample direction is edge-on.
	Color emission =
		light.sampleEmission(scene, Vec3f(5.f, 10.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay);
	CHECK(emission.isBlack());
	CHECK(std::isfinite(pdf));
	CHECK(pdf == 0.f);
}

TEST_CASE("a point light's ray starts at the shaded point and points at the light")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	PointLight light(Vec3f(0.f, 4.f, 0.f), Color(1.f, 1.f, 1.f), 2.f);
	Ray lightRay;
	float pdf = 0.f;
	Color emission =
		light.sampleEmission(scene, Vec3f(3.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay);
	CHECK(lightRay.origin.x == doctest::Approx(3.f));
	CHECK(lightRay.origin.y == doctest::Approx(0.f));
	CHECK(lightRay.direction.x == doctest::Approx(-0.6f));
	CHECK(lightRay.direction.y == doctest::Approx(0.8f));
	// intensity / (4 pi r^2) with r^2 = 25
	CHECK(emission.r == doctest::Approx(2.f / (4.f * 3.14159265f * 25.f)).epsilon(1e-4));
	CHECK(pdf == doctest::Approx(1.f));
}

TEST_CASE("a point light is blocked by an occluder")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addObject(TriangleMesh::Builder()
						.addTriangle(Vec3f(-50.f, 2.f, -50.f), Vec3f(50.f, 2.f, -50.f),
									 Vec3f(0.f, 2.f, 50.f), kWhite)
						.build());
	PointLight light(Vec3f(0.f, 4.f, 0.f), Color(1.f, 1.f, 1.f), 2.f);
	Ray lightRay;
	float pdf = 0.f;
	CHECK(light.sampleEmission(scene, Vec3f(1.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay)
			  .isBlack());
	// A point above the occluder sees the light.
	CHECK_FALSE(
		light.sampleEmission(scene, Vec3f(1.f, 3.f, 0.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay)
			.isBlack());
}

TEST_CASE("choosing a light with none in the scene throws instead of reading out of bounds")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	CHECK_THROWS_AS(scene.chooseRandomLight(), std::logic_error);
}

TEST_CASE("rendering a scene without lights does not crash and stays finite")
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(kWhiteMaterial);
	scene->addObject(TriangleMesh::Builder()
						 .addTriangle(Vec3f(-5.f, -5.f, 0.f), Vec3f(5.f, -5.f, 0.f),
									  Vec3f(0.f, 5.f, 0.f), kWhite)
						 .build());
	Renderer renderer(
		Camera(Vec3f(0.f, 0.f, -5.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f, 4, 4),
		std::move(scene));
	renderer.render(2);
	for (unsigned y = 0; y < 4; y++)
	{
		for (unsigned x = 0; x < 4; x++)
		{
			CHECK(std::isfinite(renderer.image().at(x, y).r));
		}
	}
}

TEST_CASE("a point light behind a surface does not light that surface")
{
	// A large floor in the y = 0 plane seen from above, with a point light *below* it. The floor is
	// not shadowed at its own start, so the cosine term must reject the light being behind it.
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(kWhiteMaterial);
	scene->addObject(TriangleMesh::Builder()
						 .addTriangle(Vec3f(-50.f, 0.f, -50.f), Vec3f(50.f, 0.f, -50.f),
									  Vec3f(0.f, 0.f, 50.f), kWhite)
						 .build());
	scene->addLightSource(
		std::make_unique<PointLight>(Vec3f(0.f, -5.f, 0.f), Color(1.f, 1.f, 1.f), 500.f));
	Renderer renderer(
		Camera(Vec3f(0.f, 5.f, -5.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f, 8, 8),
		std::move(scene));
	renderer.render(4);
	for (unsigned y = 0; y < 8; y++)
	{
		for (unsigned x = 0; x < 8; x++)
		{
			CAPTURE(x);
			CAPTURE(y);
			CHECK(renderer.image().at(x, y).g == doctest::Approx(0.f).scale(1.0).epsilon(1e-6));
		}
	}
}

TEST_CASE("a point light in front of a surface does light it")
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(kWhiteMaterial);
	scene->addObject(TriangleMesh::Builder()
						 .addTriangle(Vec3f(-50.f, 0.f, -50.f), Vec3f(50.f, 0.f, -50.f),
									  Vec3f(0.f, 0.f, 50.f), kWhite)
						 .build());
	scene->addLightSource(
		std::make_unique<PointLight>(Vec3f(0.f, 5.f, 0.f), Color(1.f, 1.f, 1.f), 500.f));
	Renderer renderer(
		Camera(Vec3f(0.f, 5.f, -5.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f, 8, 8),
		std::move(scene));
	renderer.render(4);
	CHECK(renderer.image().at(4, 5).g > 0.001f);
}

TEST_CASE("a point light coinciding with the shaded point gives no emission instead of inf")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	PointLight light(Vec3f(1.f, 2.f, 3.f), Color(1.f, 1.f, 1.f), 2.f);
	Ray lightRay;
	float pdf = 0.f;
	Color emission =
		light.sampleEmission(scene, Vec3f(1.f, 2.f, 3.f), Vec3f(0.f, 1.f, 0.f), pdf, lightRay);
	CHECK(std::isfinite(emission.r));
	CHECK(emission.isBlack());
}

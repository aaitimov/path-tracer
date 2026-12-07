#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>

#include "brdf.h"
#include "light.h"
#include "material.h"
#include "mis.h"
#include "objects.h"
#include "random.h"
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

namespace
{
// The same 2x2 light as lightQuad(true), cut at x = 0.5 into a 1.5-wide and a 0.5-wide strip of two
// triangles each, so the four triangles have areas 1.5, 1.5, 0.5 and 0.5 (not all alike).
std::unique_ptr<TriangleMesh> unevenLightQuad()
{
	TriangleMesh::Builder builder;
	for (const auto &strip :
		 {std::pair<float, float>(-1.f, 0.5f), std::pair<float, float>(0.5f, 1.f)})
	{
		builder.addTriangle(Vec3f(strip.first, 10.f, -1.f), Vec3f(strip.second, 10.f, -1.f),
							Vec3f(strip.second, 10.f, 1.f), kWhite);
		builder.addTriangle(Vec3f(strip.first, 10.f, -1.f), Vec3f(strip.second, 10.f, 1.f),
							Vec3f(strip.first, 10.f, 1.f), kWhite);
	}
	return builder.build();
}

// The average of emission * cos / pdf over light samples: an estimate of the light arriving at the
// point (the irradiance), which must not depend on how the light is cut into triangles.
float estimatedIrradiance(std::unique_ptr<TriangleMesh> shape)
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	AreaLight light(std::move(shape), Color(1.f, 1.f, 1.f));
	// Close below the light (it is at y = 10), so the lighting changes a lot across its surface;
	// from far away it is nearly constant and even a wrong weighting would average out.
	const Point3f point(0.3f, 9.f, -0.2f);
	const Normal3f normal(0.f, 1.f, 0.f);
	rng::seed(99);
	const int samples = 60000;
	double sum = 0.0;
	for (int i = 0; i < samples; ++i)
	{
		Ray lightRay;
		float pdf = 0.f;
		const Color emission = light.sampleEmission(scene, point, normal, pdf, lightRay);
		if (pdf > 0.f && !emission.isBlack())
		{
			sum += emission.r * dot(lightRay.direction, normal) / pdf;
		}
	}
	return static_cast<float>(sum / samples);
}
} // namespace

TEST_CASE("an area light gives the same lighting however its triangles are cut")
{
	// Triangles of unequal area must be picked in proportion to their area, or the 1 / area pdf
	// is wrong and the estimate is biased.
	const float even = estimatedIrradiance(lightQuad(true));
	const float uneven = estimatedIrradiance(unevenLightQuad());
	CHECK(even > 0.f);
	CHECK(uneven == doctest::Approx(even).epsilon(0.02));
}

TEST_CASE("an area light needs a shape with a positive area")
{
	TriangleMesh::Builder flat; // three points on a line: no area
	flat.addTriangle(Vec3f(0.f, 10.f, 0.f), Vec3f(1.f, 10.f, 0.f), Vec3f(2.f, 10.f, 0.f), kWhite);
	CHECK_THROWS_AS(AreaLight(flat.build(), Color(1.f, 1.f, 1.f)), std::invalid_argument);
	CHECK_THROWS_AS(AreaLight(nullptr, Color(1.f, 1.f, 1.f)), std::invalid_argument);
	CHECK_NOTHROW(AreaLight(lightQuad(true), Color(1.f, 1.f, 1.f)));
}

TEST_CASE("mis: the power heuristic weights of two strategies sum to 1")
{
	for (float a : {0.f, 0.1f, 1.f, 25.f})
	{
		for (float b : {0.05f, 1.f, 3.f})
		{
			CHECK(powerHeuristic(a, b) + powerHeuristic(b, a) == doctest::Approx(1.f));
		}
	}
	CHECK(powerHeuristic(2.f, 0.f) == 1.f);
	CHECK(powerHeuristic(0.f, 2.f) == 0.f);
	CHECK(powerHeuristic(0.f, 0.f) == 0.f); // no NaN when neither strategy could find it
}

TEST_CASE("an area light emits to its front side only, also when a ray hits it")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addLightSource(std::make_unique<AreaLight>(lightQuad(true), Color(5.f, 5.f, 5.f)));
	// The quad faces down. From below, a ray hits its front; from above, its back.
	const auto front = scene.intersect(Ray(Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(front.has_value());
	CHECK(front->frontFace);
	CHECK(front->emission.r == doctest::Approx(5.f));
	CHECK(front->light != nullptr);
	const auto back = scene.intersect(Ray(Point3f(0.f, 20.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(back.has_value());
	CHECK_FALSE(back->frontFace);
	CHECK(back->emission.isBlack());
	CHECK(back->light == nullptr);
}

namespace
{
// The integral of (emission * f * cos) over the directions towards the light, for a point close
// below a square light, found three ways. Each strategy alone is an unbiased estimate; if the
// light's pdf for a direction disagreed with how sampleEmission picks it, or the material's pdf
// with how sampleBrdf picks, the weighted sum would not match them.
void checkStrategiesAgree(const Material &material, const Vec3f &wo, double tolerance)
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addLightSource(std::make_unique<AreaLight>(unevenLightQuad(), Color(1.f, 1.f, 1.f)));
	const Point3f point(0.3f, 9.f, -0.2f);
	const Normal3f normal(0.f, 1.f, 0.f);
	const Light &light = scene.chooseRandomLight(); // the only light

	rng::seed(2024);
	const int samples = 150000;
	double viaLight = 0.0, viaBrdf = 0.0, viaMis = 0.0;
	for (int i = 0; i < samples; ++i)
	{
		// Strategy 1: sample the light.
		Ray lightRay;
		float lightPdf = 0.f;
		const Color emission = light.sampleEmission(scene, point, normal, lightPdf, lightRay);
		const float cosLight = dot(lightRay.direction, normal);
		if (lightPdf > 0.f && cosLight > 0.f && !emission.isBlack())
		{
			const float f = evalBrdf(material, lightRay.direction, wo, normal).r;
			const float value = emission.r * f * cosLight / lightPdf;
			const float weight =
				powerHeuristic(lightPdf, pdfBrdf(material, lightRay.direction, wo, normal));
			viaLight += value;
			viaMis += value * weight;
		}

		// Strategy 2: sample the BRDF and see whether the ray hits the light.
		const float u1 = rng::nextFloat();
		const float u2 = rng::nextFloat();
		const BrdfSample s = sampleBrdf(material, wo, normal, u1, u2);
		const auto hit = scene.intersect(Ray::withUnitDirection(point, s.direction));
		if (hit.has_value() && hit->light != nullptr)
		{
			const Point3f hitPoint = point + s.direction * hit->t;
			const float pdfLight = hit->light->pdfSolidAngle(point, hitPoint, hit->normal);
			const float value = hit->emission.r * s.f.r * dot(s.direction, normal) / s.pdf;
			viaBrdf += value;
			viaMis += value * powerHeuristic(s.pdf, pdfLight);
		}
	}
	viaLight /= samples;
	viaBrdf /= samples;
	viaMis /= samples;
	CHECK(viaLight > 0.0);
	CHECK(viaBrdf == doctest::Approx(viaLight).epsilon(tolerance));
	CHECK(viaMis == doctest::Approx(viaLight).epsilon(tolerance));
}
} // namespace

TEST_CASE("mis: light sampling, BRDF sampling and their weighted sum agree, for a diffuse surface")
{
	checkStrategiesAgree(Material::diffuse(Color(1.f, 1.f, 1.f)), Vec3f(0.f, 1.f, 0.f), 0.02);
}

TEST_CASE("mis: light sampling, BRDF sampling and their weighted sum agree, for a glossy surface")
{
	// Seen from the side, so the reflection of the light lands near the middle of it.
	const Vec3f wo = normalize(Vec3f(0.3f, 1.f, 0.1f));
	checkStrategiesAgree(Material::glossy(Color(1.f, 1.f, 1.f), 0.5f), wo, 0.03);
	checkStrategiesAgree(Material::glossy(Color(0.9f, 0.6f, 0.3f), 0.8f), wo, 0.03);
}

#include <doctest/doctest.h>

#include <cmath>
#include <memory>
#include <stdexcept>
#include <utility>

#include "bsdf.h"
#include "light.h"
#include "material.h"
#include "mis.h"
#include "objects.h"
#include "random.h"
#include "test_random.h"
#include "renderer.h"
#include "scene.h"

namespace
{
// Every scene below registers this first, so it has id kWhite.
const Material kWhiteMaterial = Material::diffuse(Color(1.f, 1.f, 1.f));
const MaterialId kWhite = 0;

// Registers an emitting white material.
MaterialId addLamp(Scene &scene, float strength)
{
	return scene.addMaterial(kWhiteMaterial.emitting(Color(strength, strength, strength)));
}

// A 2x2 square light at height y = 10. facingDown selects the winding, and so the normal direction.
std::vector<Triangle> lightQuad(bool facingDown, MaterialId material)
{
	std::vector<Triangle> builder;
	if (facingDown)
	{
		builder.emplace_back(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f),
							 material);
		builder.emplace_back(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f), Vec3f(-1.f, 10.f, 1.f),
							 material);
	}
	else
	{
		builder.emplace_back(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f), Vec3f(1.f, 10.f, -1.f),
							 material);
		builder.emplace_back(Vec3f(-1.f, 10.f, -1.f), Vec3f(-1.f, 10.f, 1.f), Vec3f(1.f, 10.f, 1.f),
							 material);
	}
	return builder;
}

// A scene with the white material and an area light of the given strength.
void addQuadLight(Scene &scene, bool facingDown, float strength)
{
	scene.addMaterial(kWhiteMaterial);
	scene.addMesh(lightQuad(facingDown, addLamp(scene, strength)));
}

PointLight pointLight(const Point3f &position, float intensity)
{
	return {position, intensity, Color(1.f, 1.f, 1.f)};
}
} // namespace

TEST_CASE("an area light emits towards the side its normal faces, with a finite pdf")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	addQuadLight(scene, true, 5.f);
	const LightSample light = scene.sampleLight(Vec3f(0.f, 0.f, 0.f), stream);
	CHECK(light.emission.r == doctest::Approx(5.f));
	CHECK(std::isfinite(light.pdf));
	CHECK(light.pdf > 0.f);
	CHECK_FALSE(light.isDelta);
	CHECK(light.ray.origin.y == doctest::Approx(0.f));
	CHECK(light.ray.direction.y > 0.f);
}

TEST_CASE("an area light does not emit from its back side, and reports pdf 0")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	addQuadLight(scene, false, 5.f);
	const LightSample light = scene.sampleLight(Vec3f(0.f, 0.f, 0.f), stream);
	CHECK(light.emission.isBlack());
	CHECK(light.pdf == 0.f);
}

TEST_CASE("an area light sampled edge-on (cos = 0) gives pdf 0, never inf or NaN")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	addQuadLight(scene, true, 5.f);
	// The shaded point is in the plane of the light, so every sample direction is edge-on.
	const LightSample light = scene.sampleLight(Vec3f(5.f, 10.f, 0.f), stream);
	CHECK(light.emission.isBlack());
	CHECK(std::isfinite(light.pdf));
	CHECK(light.pdf == 0.f);
}

TEST_CASE("a point light's ray starts at the shaded point and points at the light")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addPointLight(pointLight(Vec3f(0.f, 4.f, 0.f), 2.f));
	const LightSample light = scene.sampleLight(Vec3f(3.f, 0.f, 0.f), stream);
	const Ray &lightRay = light.ray;
	const Color &emission = light.emission;
	CHECK(light.isDelta);
	CHECK(lightRay.origin.x == doctest::Approx(3.f));
	CHECK(lightRay.origin.y == doctest::Approx(0.f));
	CHECK(lightRay.direction.x == doctest::Approx(-0.6f));
	CHECK(lightRay.direction.y == doctest::Approx(0.8f));
	// intensity / (4 pi r^2) with r^2 = 25
	CHECK(emission.r == doctest::Approx(2.f / (4.f * 3.14159265f * 25.f)).epsilon(1e-4));
	CHECK(light.pdf == doctest::Approx(1.f));
}

TEST_CASE("a point light is blocked by an occluder")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addMesh(
		{{Vec3f(-50.f, 2.f, -50.f), Vec3f(50.f, 2.f, -50.f), Vec3f(0.f, 2.f, 50.f), kWhite}});
	scene.addPointLight(pointLight(Vec3f(0.f, 4.f, 0.f), 2.f));
	CHECK(scene.sampleLight(Vec3f(1.f, 0.f, 0.f), stream).emission.isBlack());
	// A point above the occluder sees the light.
	CHECK_FALSE(scene.sampleLight(Vec3f(1.f, 3.f, 0.f), stream).emission.isBlack());
}

TEST_CASE("choosing a light with none in the scene throws instead of reading out of bounds")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	CHECK_THROWS_AS(scene.sampleLight(Point3f(0.f), stream), std::logic_error);
}

TEST_CASE("rendering a scene without lights does not crash and stays finite")
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(kWhiteMaterial);
	scene->addMesh({{Vec3f(-5.f, -5.f, 0.f), Vec3f(5.f, -5.f, 0.f), Vec3f(0.f, 5.f, 0.f), kWhite}});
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
	scene->addMesh(
		{{Vec3f(-50.f, 0.f, -50.f), Vec3f(50.f, 0.f, -50.f), Vec3f(0.f, 0.f, 50.f), kWhite}});
	scene->addPointLight(pointLight(Vec3f(0.f, -5.f, 0.f), 500.f));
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
	scene->addMesh(
		{{Vec3f(-50.f, 0.f, -50.f), Vec3f(50.f, 0.f, -50.f), Vec3f(0.f, 0.f, 50.f), kWhite}});
	scene->addPointLight(pointLight(Vec3f(0.f, 5.f, 0.f), 500.f));
	Renderer renderer(
		Camera(Vec3f(0.f, 5.f, -5.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f, 8, 8),
		std::move(scene));
	renderer.render(4);
	CHECK(renderer.image().at(4, 5).g > 0.001f);
}

TEST_CASE("a point light coinciding with the shaded point gives no emission instead of inf")
{
	Rng stream(1, 0, 0, 0);
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addPointLight(pointLight(Vec3f(1.f, 2.f, 3.f), 2.f));
	const Color emission = scene.sampleLight(Vec3f(1.f, 2.f, 3.f), stream).emission;
	CHECK(std::isfinite(emission.r));
	CHECK(emission.isBlack());
}

namespace
{
// The same 2x2 light as lightQuad(true), cut at x = 0.5 into a 1.5-wide and a 0.5-wide strip of two
// triangles each, so the four triangles have areas 1.5, 1.5, 0.5 and 0.5 (not all alike).
std::vector<Triangle> unevenLightQuad(MaterialId material)
{
	std::vector<Triangle> builder;
	for (const auto &strip :
		 {std::pair<float, float>(-1.f, 0.5f), std::pair<float, float>(0.5f, 1.f)})
	{
		builder.emplace_back(Vec3f(strip.first, 10.f, -1.f), Vec3f(strip.second, 10.f, -1.f),
							 Vec3f(strip.second, 10.f, 1.f), material);
		builder.emplace_back(Vec3f(strip.first, 10.f, -1.f), Vec3f(strip.second, 10.f, 1.f),
							 Vec3f(strip.first, 10.f, 1.f), material);
	}
	return builder;
}

// The average of emission * cos / pdf over light samples: an estimate of the light arriving at the
// point (the irradiance), which must not depend on how the light is cut into triangles.
float estimatedIrradiance(bool uneven)
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	const MaterialId lamp = addLamp(scene, 1.f);
	scene.addMesh(uneven ? unevenLightQuad(lamp) : lightQuad(true, lamp));
	// Close below the light (it is at y = 10), so the lighting changes a lot across its surface;
	// from far away it is nearly constant and even a wrong weighting would average out.
	const Point3f point(0.3f, 9.f, -0.2f);
	const Normal3f normal(0.f, 1.f, 0.f);
	Rng stream(99, 0, 0, 0);
	const int samples = 60000;
	double sum = 0.0;
	for (int i = 0; i < samples; ++i)
	{
		const LightSample light = scene.sampleLight(point, stream);
		if (light.pdf > 0.f && !light.emission.isBlack())
		{
			sum += light.emission.r * dot(light.ray.direction, normal) / light.pdf;
		}
	}
	return static_cast<float>(sum / samples);
}
} // namespace

TEST_CASE("an area light gives the same lighting however its triangles are cut")
{
	// Triangles of unequal area must be picked in proportion to their area, or the 1 / area pdf
	// is wrong and the estimate is biased.
	const float even = estimatedIrradiance(false);
	const float uneven = estimatedIrradiance(true);
	CHECK(even > 0.f);
	CHECK(uneven == doctest::Approx(even).epsilon(0.02));
}

TEST_CASE("an emitting triangle without area is not a light")
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	const MaterialId lamp = addLamp(scene, 1.f);
	std::vector<Triangle> flat; // three points on a line: no area
	flat.emplace_back(Vec3f(0.f, 10.f, 0.f), Vec3f(1.f, 10.f, 0.f), Vec3f(2.f, 10.f, 0.f), lamp);
	scene.addMesh(flat);
	CHECK(scene.numberOfLights() == 0);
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
	// A pdf whose square overflows (a small surface seen edge-on from far away): still a weight.
	CHECK(powerHeuristic(1e20f, 1.f) == 1.f);
	CHECK(powerHeuristic(1.f, 1e20f) < 1e-30f);
	CHECK(powerHeuristic(1e20f, 2e20f) == doctest::Approx(0.2f));
	CHECK(powerHeuristic(3e38f, 3e38f) == doctest::Approx(0.5f));
}

TEST_CASE("an area light emits to its front side only, also when a ray hits it")
{
	Scene scene;
	addQuadLight(scene, true, 5.f);
	// The quad faces down. From below, a ray hits its front; from above, its back.
	const auto front = scene.intersect(Ray(Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(front.has_value());
	CHECK(front->frontFace);
	CHECK(front->emission.r == doctest::Approx(5.f));
	const auto back = scene.intersect(Ray(Point3f(0.f, 20.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(back.has_value());
	CHECK_FALSE(back->frontFace);
	CHECK(back->emission.isBlack());
}

namespace
{
// The integral of (emission * f * cos) over the directions towards the light, for a point close
// below a square light, found three ways. Each strategy alone is an unbiased estimate; if the
// light's pdf for a direction disagreed with how sampleEmission picks it, or the material's pdf
// with how sampleBsdf picks, the weighted sum would not match them.
void checkStrategiesAgree(const Material &material, const Vec3f &wo, double tolerance)
{
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	scene.addMesh(unevenLightQuad(addLamp(scene, 1.f)));
	const Point3f point(0.3f, 9.f, -0.2f);
	const Normal3f normal(0.f, 1.f, 0.f);

	rng::seed(2024);
	Rng stream(2024, 0, 0, 0);
	const int samples = 150000;
	double viaLight = 0.0, viaBsdf = 0.0, viaMis = 0.0;
	for (int i = 0; i < samples; ++i)
	{
		// Strategy 1: sample the light.
		const LightSample light = scene.sampleLight(point, stream);
		const Ray &lightRay = light.ray;
		const float lightPdf = light.pdf;
		const Color &emission = light.emission;
		const float cosLight = dot(lightRay.direction, normal);
		if (lightPdf > 0.f && cosLight > 0.f && !emission.isBlack())
		{
			const float f = evalBsdf(material, lightRay.direction, wo, normal, true).r;
			const float value = emission.r * f * cosLight / lightPdf;
			const float weight =
				powerHeuristic(lightPdf, pdfBsdf(material, lightRay.direction, wo, normal, true));
			viaLight += value;
			viaMis += value * weight;
		}

		// Strategy 2: sample the BSDF and see whether the ray hits the light.
		const float u1 = rng::nextFloat();
		const float u2 = rng::nextFloat();
		const float u3 = rng::nextFloat();
		const BsdfSample s = sampleBsdf(material, wo, normal, u1, u2, u3, true);
		const auto hit = scene.intersect(Ray::withUnitDirection(point, s.direction));
		if (hit.has_value() && !hit->emission.isBlack())
		{
			const Point3f hitPoint = point + s.direction * hit->t;
			const float pdfLight = scene.lightPdfSolidAngle(point, hitPoint, hit->normal);
			const float value = hit->emission.r * s.f.r * dot(s.direction, normal) / s.pdf;
			viaBsdf += value;
			viaMis += value * powerHeuristic(s.pdf, pdfLight);
		}
	}
	viaLight /= samples;
	viaBsdf /= samples;
	viaMis /= samples;
	CHECK(viaLight > 0.0);
	CHECK(viaBsdf == doctest::Approx(viaLight).epsilon(tolerance));
	CHECK(viaMis == doctest::Approx(viaLight).epsilon(tolerance));
}
} // namespace

TEST_CASE("mis: light sampling, BSDF sampling and their weighted sum agree, for a diffuse surface")
{
	checkStrategiesAgree(Material::diffuse(Color(1.f, 1.f, 1.f)), Vec3f(0.f, 1.f, 0.f), 0.02);
}

TEST_CASE("mis: light sampling, BSDF sampling and their weighted sum agree, for a glossy surface")
{
	// Seen from the side, so the reflection of the light lands near the middle of it.
	const Vec3f wo = normalize(Vec3f(0.3f, 1.f, 0.1f));
	checkStrategiesAgree(Material::standard(Color(1.f, 1.f, 1.f), 1.f, 0.5f), wo, 0.03);
	checkStrategiesAgree(Material::standard(Color(0.9f, 0.6f, 0.3f), 1.f, 0.8f), wo, 0.03);
}

TEST_CASE("an emitting surface blocks light from other lights")
{
	Rng stream(3, 0, 0, 0);
	// A lamp between the shaded point and a point light: the point light must not shine through.
	Scene scene;
	addQuadLight(scene, false, 1.f); // at y = 10, emitting upwards, away from the point below
	scene.addPointLight(pointLight(Point3f(0.f, 20.f, 0.f), 100.f));
	REQUIRE(scene.numberOfLights() == 2);
	CHECK_FALSE(scene.isPointVisible(Point3f(0.f, 0.f, 0.f), Point3f(0.f, 20.f, 0.f)));
	for (int i = 0; i < 50; ++i)
	{
		// Neither the lamp (seen from behind) nor the point light behind it lights this point.
		CHECK(scene.sampleLight(Point3f(0.f, 0.f, 0.f), stream).emission.isBlack());
	}
}

TEST_CASE("the light pdf includes the choice between lights")
{
	Rng stream(8, 0, 0, 0);
	Scene one;
	addQuadLight(one, true, 1.f);
	Scene two;
	addQuadLight(two, true, 1.f);
	two.addPointLight(pointLight(Point3f(5.f, 5.f, 0.f), 1.f));
	const Point3f from(0.f, 0.f, 0.f);
	const Point3f onLight(0.2f, 10.f, 0.1f);
	const Normal3f normal(0.f, -1.f, 0.f);
	CHECK(two.lightPdfSolidAngle(from, onLight, normal) ==
		  doctest::Approx(one.lightPdfSolidAngle(from, onLight, normal) / 2.f));
	int points = 0;
	for (int i = 0; i < 4000; ++i)
	{
		const LightSample light = two.sampleLight(from, stream);
		points += light.isDelta;
		if (light.isDelta)
		{
			CHECK(light.pdf == doctest::Approx(0.5f));
		}
		else
		{
			// The sampled direction must carry the same pdf as a bounce that hits it there.
			const auto hit = two.intersect(light.ray);
			REQUIRE(hit.has_value());
			const Point3f hitPoint = from + light.ray.direction * hit->t;
			CHECK(
				light.pdf ==
				doctest::Approx(two.lightPdfSolidAngle(from, hitPoint, hit->normal)).epsilon(1e-3));
		}
	}
	CHECK(points == doctest::Approx(2000).epsilon(0.08));
}

TEST_CASE("a light lying in a surface shows, whatever order they were added in")
{
	for (bool lampFirst : {true, false})
	{
		Scene scene;
		scene.addMaterial(kWhiteMaterial);
		const MaterialId lamp = addLamp(scene, 5.f);
		// The same quad twice: once emitting, once an ordinary ceiling.
		if (lampFirst)
		{
			scene.addMesh(lightQuad(true, lamp));
			scene.addMesh(lightQuad(true, kWhite));
		}
		else
		{
			scene.addMesh(lightQuad(true, kWhite));
			scene.addMesh(lightQuad(true, lamp));
		}
		const auto hit = scene.intersect(Ray(Point3f(0.3f, 0.f, 0.1f), Vec3f(0.f, 1.f, 0.f)));
		REQUIRE(hit.has_value());
		CAPTURE(lampFirst);
		CHECK(hit->material == lamp);
		CHECK(hit->emission.r == doctest::Approx(5.f));
	}
}

TEST_CASE("only the emitting triangles of a mesh are lights")
{
	Rng stream(4, 0, 0, 0);
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	const MaterialId lamp = addLamp(scene, 2.f);
	std::vector<Triangle> builder;
	builder.emplace_back(Vec3f(-1.f, 10.f, -1.f), Vec3f(1.f, 10.f, -1.f), Vec3f(1.f, 10.f, 1.f),
						 lamp);
	builder.emplace_back(Vec3f(20.f, 10.f, -1.f), Vec3f(22.f, 10.f, -1.f), Vec3f(22.f, 10.f, 1.f),
						 kWhite);
	scene.addMesh(builder);
	REQUIRE(scene.numberOfLights() == 1);
	for (int i = 0; i < 200; ++i)
	{
		const LightSample light = scene.sampleLight(Point3f(0.f, 0.f, 0.f), stream);
		// Towards the lamp triangle (x in [-1, 1] at height 10), never the other one.
		CHECK(std::abs(light.ray.direction.x / light.ray.direction.y) < 0.11f);
		CHECK(light.emission.r == doctest::Approx(2.f));
	}
}

TEST_CASE("a light does not shadow itself in a scene with large coordinates")
{
	Rng stream(17, 0, 0, 0);
	// Emitting triangles block shadow rays, including the one being sampled: the ray must stop
	// short of it by more than the rounding error of the hit distance, which grows with the size of
	// the coordinates. Nothing else is in the scene, so no sample may be blocked.
	for (const float scale : {1.f, 100.f, 3000.f, 30000.f})
	{
		Scene scene;
		scene.addMaterial(kWhiteMaterial);
		const MaterialId lamp = addLamp(scene, 1.f);
		const Vec3f centre = Vec3f(1.3f, 1.7f, 0.9f) * scale;
		const auto corner = [&](float x, float z) {
			return centre + Vec3f(x, 0.13f * x + 0.07f * z, z) * scale;
		}; // tilted
		std::vector<Triangle> builder;
		builder.emplace_back(corner(-1.f, -1.f), corner(1.f, -1.f), corner(1.f, 1.f), lamp);
		builder.emplace_back(corner(-1.f, -1.f), corner(1.f, 1.f), corner(-1.f, 1.f), lamp);
		scene.addMesh(builder);

		rng::seed(17);
		int blocked = 0;
		const int samples = 20000;
		for (int i = 0; i < samples; ++i)
		{
			const Point3f from =
				centre +
				Vec3f(rng::nextFloat() * 4.f - 2.f, -3.f, rng::nextFloat() * 4.f - 2.f) * scale;
			const LightSample light = scene.sampleLight(from, stream);
			REQUIRE(light.pdf > 0.f);
			blocked += light.emission.isBlack();
		}
		CAPTURE(scale);
		CHECK(blocked == 0);
	}
}

TEST_CASE("sampling the lights picks triangles in proportion to their area")
{
	// Areas 0.5 and 3, both facing down (-y) in the plane y = 0: the large triangle should receive
	// 3 / 3.5 = 86% of the points. The light sampling pdf (1 / total area) is only correct if this
	// holds.
	Scene scene;
	scene.addMaterial(kWhiteMaterial);
	const MaterialId dim = addLamp(scene, 1.f);
	const MaterialId bright = addLamp(scene, 2.f);
	scene.addMesh({Triangle(Point3f(0, 0, 0), Point3f(1, 0, 0), Point3f(0, 0, 1), dim)});
	scene.addMesh({Triangle(Point3f(10, 0, 0), Point3f(13, 0, 0), Point3f(10, 0, 2), bright)});

	const Point3f from(5.f, -10.f, 0.f);
	Rng stream(123, 0, 0, 0);
	const int samples = 40000;
	int inLarge = 0;
	for (int i = 0; i < samples; ++i)
	{
		const LightSample light = scene.sampleLight(from, stream);
		// Where the ray towards the light crosses the plane y = 0.
		const Point3f p = from + light.ray.direction * (-from.y / light.ray.direction.y);
		const bool large = p.x >= 5.f;
		inLarge += large;
		CHECK(p.x >= (large ? 10.f : 0.f) - 1e-3f);
		CHECK(p.x <= (large ? 13.f : 1.f) + 1e-3f);
		// Each point comes with its triangle's emission.
		CHECK(light.emission.r == (large ? 2.f : 1.f));
	}
	CHECK(static_cast<double>(inLarge) / samples == doctest::Approx(3.0 / 3.5).epsilon(0.01));
}

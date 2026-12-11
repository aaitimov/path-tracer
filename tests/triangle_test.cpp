#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>

#include "geometry.h"
#include "material.h"
#include "light.h"
#include "objects.h"
#include "scene.h"
#include "random.h"
#include "test_random.h"

namespace
{
// Triangles only carry a material id; these tests never look it up.
const MaterialId kMaterial = 0;

// Right triangle in the z = 0 plane with legs of length 2 (area 2), counter-clockwise seen from +z.
Triangle makeTriangle()
{
	return Triangle(Vec3f(0.f, 0.f, 0.f), Vec3f(2.f, 0.f, 0.f), Vec3f(0.f, 2.f, 0.f), kMaterial);
}
} // namespace

TEST_CASE("triangle area and normal")
{
	Triangle t = makeTriangle();
	CHECK(t.area() == doctest::Approx(2.f));
	CHECK(t.normal().x == doctest::Approx(0.f));
	CHECK(t.normal().y == doctest::Approx(0.f));
	CHECK(t.normal().z == doctest::Approx(1.f));
}

TEST_CASE("ray hits the triangle at the expected distance")
{
	Triangle t = makeTriangle();
	auto hit = t.intersect(Ray(Vec3f(0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(3.f));
}

TEST_CASE("ray hits from the back side as well")
{
	Triangle t = makeTriangle();
	auto hit = t.intersect(Ray(Vec3f(0.5f, 0.5f, -2.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f));
}

TEST_CASE("ray misses outside the triangle")
{
	Triangle t = makeTriangle();
	CHECK_FALSE(t.intersect(Ray(Vec3f(1.5f, 1.5f, 3.f), Vec3f(0.f, 0.f, -1.f))).has_value());
	CHECK_FALSE(t.intersect(Ray(Vec3f(-0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, -1.f))).has_value());
}

TEST_CASE("ray pointing away from the triangle misses")
{
	Triangle t = makeTriangle();
	CHECK_FALSE(t.intersect(Ray(Vec3f(0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, 1.f))).has_value());
}

TEST_CASE("ray parallel to the triangle plane misses")
{
	Triangle t = makeTriangle();
	CHECK_FALSE(t.intersect(Ray(Vec3f(-1.f, 0.5f, 1.f), Vec3f(1.f, 0.f, 0.f))).has_value());
	CHECK_FALSE(t.intersect(Ray(Vec3f(-1.f, 0.5f, 0.f), Vec3f(1.f, 0.f, 0.f))).has_value());
}

TEST_CASE("sampled points lie inside the triangle")
{
	Triangle t = makeTriangle();
	rng::seed(3);
	for (int i = 0; i < 1000; i++)
	{
		Vec3f normal;
		const float u1 = rng::nextFloat();
		const float u2 = rng::nextFloat();
		Vec3f p = t.samplePoint(u1, u2, normal);
		CHECK(p.z == doctest::Approx(0.f));
		CHECK(p.x >= -1e-5f);
		CHECK(p.y >= -1e-5f);
		CHECK(p.x + p.y <= 2.f + 1e-5f);
		CHECK(normal.z == doctest::Approx(1.f));
	}
}

TEST_CASE("intersection returns the nearest triangle of a mesh")
{
	const MaterialId m = kMaterial;
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene.addMesh({{Vec3f(0.f, 0.f, 0.f), Vec3f(2.f, 0.f, 0.f), Vec3f(0.f, 2.f, 0.f), m},
				   {Vec3f(0.f, 0.f, 1.f), Vec3f(2.f, 0.f, 1.f), Vec3f(0.f, 2.f, 1.f), m}});
	auto hit = scene.intersect(Ray(Vec3f(0.5f, 0.5f, 5.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
}

TEST_CASE("near-parallel rays (determinant below epsilon) are treated as misses")
{
	// The ray travels almost exactly in the plane of the triangle. Mathematically it crosses the
	// plane at t = 2 inside the triangle, but |det| is ~4e-12, so the hit is numerically
	// meaningless and must be rejected by the parallel-ray guard.
	Triangle t = makeTriangle();
	Ray grazing(Vec3f(-1.f, 0.5f, -2e-12f), Vec3f(1.f, 0.f, 1e-12f));
	CHECK_FALSE(t.intersect(grazing).has_value());
}

TEST_CASE("a perpendicular ray hits a very small triangle")
{
	// Edges of 5e-5 give |det| of 2.5e-9: the guard must be scale invariant, not an absolute
	// threshold.
	Triangle small(Vec3f(0.f, 0.f, 0.f), Vec3f(5e-5f, 0.f, 0.f), Vec3f(0.f, 5e-5f, 0.f), kMaterial);
	auto hit = small.intersect(Ray(Vec3f(1e-5f, 1e-5f, 1.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(1.f));
}

TEST_CASE("a slightly oblique ray still hits")
{
	// About 1e-4 rad to the plane: well above the parallel threshold, so it is a legitimate hit.
	Triangle t = makeTriangle();
	auto hit = t.intersect(Ray(Vec3f(-1.f, 0.5f, -2e-4f), Vec3f(1.f, 0.f, 1e-4f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f).epsilon(1e-3));
}

TEST_CASE("the intersection normal always faces the incoming ray")
{
	Triangle t = makeTriangle(); // geometric normal is +z
	auto front = t.intersect(Ray(Vec3f(0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(front.has_value());
	CHECK(dot(front->normal, Vec3f(0.f, 0.f, -1.f)) < 0.f);
	CHECK(front->normal.z == doctest::Approx(1.f));

	// Hit from behind: the shading normal must flip so that bounces leave on the ray's side.
	auto back = t.intersect(Ray(Vec3f(0.5f, 0.5f, -3.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(back.has_value());
	CHECK(dot(back->normal, Vec3f(0.f, 0.f, 1.f)) < 0.f);
	CHECK(back->normal.z == doctest::Approx(-1.f));
}

TEST_CASE("every face of a closed box shades from the side the ray arrives on")
{
	// Faces with arbitrary winding, as in the hard-coded scene: orientation must not matter.
	const MaterialId m = kMaterial;
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene.addMesh({
		{Vec3f(-1.f, -1.f, 1.f), Vec3f(1.f, -1.f, 1.f), Vec3f(0.f, 1.f, 1.f), m}, // normal +z
		{Vec3f(-1.f, -1.f, -1.f), Vec3f(0.f, 1.f, -1.f), Vec3f(1.f, -1.f, -1.f),
		 m} // normal -z (opposite winding)
	});
	for (float z : {5.f, -5.f})
	{
		Vec3f dir(0.f, 0.f, z > 0 ? -1.f : 1.f);
		auto hit = scene.intersect(Ray(Vec3f(0.f, 0.f, z), dir));
		REQUIRE(hit.has_value());
		CHECK(dot(hit->normal, dir) < 0.f);
	}
}

TEST_CASE("oriented normals for oblique rays from both sides, geometric normal unchanged")
{
	Triangle t = makeTriangle(); // geometric normal +z
	const Vec3f origins[] = {Vec3f(0.2f, 0.3f, 2.f), Vec3f(1.f, 0.2f, 0.5f),
							 Vec3f(0.3f, 0.3f, -1.f), Vec3f(0.1f, 1.f, -4.f)};
	const Vec3f targets[] = {Vec3f(0.7f, 0.4f, 0.f), Vec3f(0.5f, 0.9f, 0.f), Vec3f(0.9f, 0.2f, 0.f),
							 Vec3f(0.4f, 0.4f, 0.f)};
	for (int i = 0; i < 4; i++)
	{
		Vec3f dir = normalize(targets[i] - origins[i]);
		auto hit = t.intersect(Ray(origins[i], dir));
		REQUIRE(hit.has_value());
		CAPTURE(i);
		CHECK(dot(hit->normal, dir) < 0.f);
		CHECK(std::abs(hit->normal.z) == doctest::Approx(1.f));
	}
	// The stored geometric normal is not affected by which side was hit.
	CHECK(t.normal().z == doctest::Approx(1.f));
}

TEST_CASE("rays aimed at the edge two triangles share hit at least one of them")
{
	// A slanted wall made of two triangles, like a side of the Cornell box blocks. Rays that pass
	// exactly through the shared diagonal must not slip through the crack between the triangles
	// (float error used to make both reject it), because the path then ends up inside a closed box.
	const MaterialId m = kMaterial;
	const Vec3f a(265.f, 330.f, 296.f), b(265.f, 0.f, 296.f), c(314.f, 0.f, 456.f),
		d(314.f, 330.f, 456.f);
	Triangle t1(a, b, c, m);
	Triangle t2(c, d, a, m);

	const Vec3f cameras[] = {Vec3f(278.f, 273.f, -800.f), Vec3f(100.f, 50.f, -300.f),
							 Vec3f(-200.f, 400.f, 100.f)};
	int misses = 0;
	const int steps = 20000;
	for (const Vec3f &camera : cameras)
	{
		for (int i = 1; i < steps; i++)
		{
			const float s = static_cast<float>(i) / steps;
			const Vec3f onEdge = a + (c - a) * s; // the diagonal shared by both triangles
			Ray ray(camera, onEdge - camera);
			if (!t1.intersect(ray).has_value() && !t2.intersect(ray).has_value())
			{
				misses++;
			}
		}
	}
	CHECK(misses == 0);
}

TEST_CASE("rays aimed at a vertex shared by triangles hit at least one of them")
{
	const MaterialId m = kMaterial;
	// A fan of four triangles around the origin in the z = 0 plane.
	const Vec3f o(0.f, 0.f, 0.f);
	const Vec3f p[] = {Vec3f(100.f, 0.f, 0.f), Vec3f(0.f, 100.f, 0.f), Vec3f(-100.f, 0.f, 0.f),
					   Vec3f(0.f, -100.f, 0.f)};
	const Triangle fan[] = {Triangle(o, p[0], p[1], m), Triangle(o, p[1], p[2], m),
							Triangle(o, p[2], p[3], m), Triangle(o, p[3], p[0], m)};

	int misses = 0;
	for (int i = 0; i < 2000; i++)
	{
		const Vec3f origin(0.01f * static_cast<float>(i - 1000),
						   0.007f * static_cast<float>(i - 1000), -50.f - static_cast<float>(i));
		Ray ray(origin, o - origin);
		bool hit = false;
		for (const Triangle &t : fan)
		{
			hit = hit || t.intersect(ray).has_value();
		}
		misses += hit ? 0 : 1;
	}
	CHECK(misses == 0);
}

namespace
{
// makeTriangle with vertex normals and texture coordinates, in a scene of its own.
std::unique_ptr<Scene> shadedTriangleScene(const std::array<Normal3f, 3> &normals)
{
	auto scene = std::make_unique<Scene>();
	scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({makeTriangle()},
				   {TriangleShading(normals, {TexCoord(0.1f, 0.2f), TexCoord(0.5f, 0.2f),
											  TexCoord(0.1f, 0.9f)})});
	return scene;
}
} // namespace

TEST_CASE("shading: normals and texture coordinates are interpolated at the hit")
{
	const Normal3f na = glm::normalize(Vec3f(-1.f, -1.f, 2.f));
	const Normal3f nb = glm::normalize(Vec3f(1.f, 0.f, 2.f));
	const Normal3f nc = glm::normalize(Vec3f(0.f, 1.f, 2.f));
	const auto scene = shadedTriangleScene({na, nb, nc});
	// The point a + 0.25 e1 + 0.5 e2 = (0.5, 1): weights 0.25 for a, 0.25 for b, 0.5 for c.
	const auto hit = scene->intersect(Ray(Vec3f(0.5f, 1.f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit);
	const Normal3f expected = glm::normalize(0.25f * na + 0.25f * nb + 0.5f * nc);
	CHECK(hit->shadingNormal.x == doctest::Approx(expected.x));
	CHECK(hit->shadingNormal.y == doctest::Approx(expected.y));
	CHECK(hit->shadingNormal.z == doctest::Approx(expected.z));
	CHECK(hit->normal.z == doctest::Approx(1.f)); // the geometric normal is unchanged
	CHECK(hit->uv.x == doctest::Approx(0.25f * 0.1f + 0.25f * 0.5f + 0.5f * 0.1f));
	CHECK(hit->uv.y == doctest::Approx(0.25f * 0.2f + 0.25f * 0.2f + 0.5f * 0.9f));

	// From behind, both normals turn to face the ray.
	const auto back = scene->intersect(Ray(Vec3f(0.5f, 1.f, -3.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(back);
	CHECK_FALSE(back->frontFace);
	CHECK(back->normal.z == doctest::Approx(-1.f));
	CHECK(back->shadingNormal.x == doctest::Approx(-expected.x));
	CHECK(back->shadingNormal.z == doctest::Approx(-expected.z));
}

TEST_CASE("shading: normals pointing against the winding still face the ray")
{
	// Files often have normals on the other side from the winding; they shade the same.
	const Normal3f tilted = glm::normalize(Vec3f(1.f, 0.f, -2.f));
	const auto scene = shadedTriangleScene({tilted, tilted, tilted});
	const auto hit = scene->intersect(Ray(Vec3f(0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit);
	CHECK(hit->frontFace);
	CHECK(hit->shadingNormal.x == doctest::Approx(-tilted.x));
	CHECK(hit->shadingNormal.z == doctest::Approx(-tilted.z));
}

TEST_CASE("shading: normals that cancel out or lie in the surface give the geometric normal")
{
	const Vec3f up(0.f, 0.f, 1.f);
	for (const std::array<Normal3f, 3> &normals :
		 {std::array<Normal3f, 3>{Vec3f(1.f, 0.f, 0.f), Vec3f(1.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f)},
		  std::array<Normal3f, 3>{up, -up, up}})
	{
		// The hit (1, 0) has weights 0.5 for a, 0.5 for b and 0 for c: the first set interpolates
		// to a normal in the surface, the second to zero.
		const auto scene = shadedTriangleScene(normals);
		const auto hit = scene->intersect(Ray(Vec3f(1.f, 0.f, 3.f), Vec3f(0.f, 0.f, -1.f)));
		REQUIRE(hit);
		CHECK(hit->shadingNormal.z == doctest::Approx(1.f));
	}
}

TEST_CASE("shading: a triangle without shading data is flat, with default texture coordinates")
{
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene.addMesh({makeTriangle()});
	const auto hit = scene.intersect(Ray(Vec3f(0.5f, 1.f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit);
	CHECK(hit->shadingNormal == hit->normal);
	CHECK(hit->uv.x == doctest::Approx(0.25f)); // (0, 0), (1, 0), (0, 1) at a, b, c
	CHECK(hit->uv.y == doctest::Approx(0.5f));
}

TEST_CASE("shading: invalid shading data is rejected")
{
	const Normal3f up(0.f, 0.f, 1.f);
	const std::array<TexCoord, 3> uvs{};
	CHECK_THROWS_AS(TriangleShading({up, Vec3f(0.f), up}, uvs), std::invalid_argument);
	CHECK_THROWS_AS(TriangleShading({up, up, Vec3f(NAN, 0.f, 1.f)}, uvs), std::invalid_argument);
	CHECK_THROWS_AS(
		TriangleShading({up, up, up}, {TexCoord(0.f), TexCoord(INFINITY, 0.f), TexCoord(0.f)}),
		std::invalid_argument);
	// Not unit length is fine: they are normalised.
	CHECK(TriangleShading({up * 3.f, up, up}, uvs).normal(0).z == doctest::Approx(1.f));

	Scene scene;
	scene.addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	const TriangleShading flat = TriangleShading::flat(makeTriangle());
	CHECK_THROWS_AS(scene.addMesh({makeTriangle(), makeTriangle()}, {flat}), std::invalid_argument);
}

TEST_CASE("shading: a ray from behind the smooth normal (near a silhouette) gets the geometric one")
{
	// Normals leaning 60 degrees towards +x. A ray coming down steeply sees them; one grazing in
	// from -x is in front of the surface but behind the leaning normal.
	const Normal3f leaning(std::sqrt(3.f) / 2.f, 0.f, 0.5f);
	const auto scene = shadedTriangleScene({leaning, leaning, leaning});
	const auto steep = scene->intersect(Ray(Vec3f(0.5f, 0.5f, 3.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(steep);
	CHECK(steep->shadingNormal.x == doctest::Approx(leaning.x));
	const Vec3f grazing = glm::normalize(Vec3f(1.f, 0.f, -0.3f));
	const auto hit = scene->intersect(Ray(Vec3f(0.5f, 0.5f, 0.f) - grazing * 3.f, grazing));
	REQUIRE(hit);
	CHECK(hit->frontFace);
	CHECK(hit->shadingNormal == hit->normal);
}

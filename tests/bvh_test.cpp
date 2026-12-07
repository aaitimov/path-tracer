#include <doctest/doctest.h>
#include <limits>
#include <optional>
#include <random>
#include <vector>
#include "bvh.h"
#include "objects.h"

namespace
{
struct Soup
{
	std::unique_ptr<TriangleMesh> mesh;
	std::vector<Triangle>
		triangles; // the same triangles, in the same order, for the reference loop
};

// `count` small random triangles in a cube of side 100, with material ids 0..2.
Soup randomSoup(std::mt19937 &gen, int count, float size)
{
	std::uniform_real_distribution<float> position(0.f, 100.f);
	std::uniform_real_distribution<float> offset(-size, size);
	TriangleMesh::Builder builder;
	Soup soup;
	for (int i = 0; i < count; ++i)
	{
		const Point3f a(position(gen), position(gen), position(gen));
		const Point3f b = a + Vec3f(offset(gen), offset(gen), offset(gen));
		const Point3f c = a + Vec3f(offset(gen), offset(gen), offset(gen));
		const MaterialId material = static_cast<MaterialId>(i % 3);
		builder.addTriangle(a, b, c, material);
		soup.triangles.emplace_back(a, b, c, material);
	}
	soup.mesh = builder.build();
	return soup;
}

// What TriangleMesh::intersect did before the BVH: the first of the nearest hits.
std::optional<Intersection> bruteForce(const std::vector<Triangle> &triangles, const Ray &ray)
{
	std::optional<Intersection> first;
	for (const Triangle &triangle : triangles)
	{
		auto hit = triangle.intersect(ray);
		if (hit.has_value() && (!first.has_value() || hit->t < first->t))
		{
			first.emplace(hit.value());
		}
	}
	return first;
}

bool bruteForceOccluded(const std::vector<Triangle> &triangles, const Ray &ray, float tMin,
						float tMax)
{
	for (const Triangle &triangle : triangles)
	{
		auto hit = triangle.intersect(ray);
		if (hit.has_value() && hit->t > tMin && hit->t < tMax)
		{
			return true;
		}
	}
	return false;
}

Ray randomRay(std::mt19937 &gen)
{
	std::uniform_real_distribution<float> position(-20.f, 120.f);
	std::uniform_real_distribution<float> direction(-1.f, 1.f);
	return Ray(Point3f(position(gen), position(gen), position(gen)),
			   Vec3f(direction(gen), direction(gen), direction(gen)));
}
} // namespace

TEST_CASE("bvh: nearest hit matches a loop over all triangles, on random triangle soups")
{
	std::mt19937 gen(12345);
	for (int count : {1, 2, 3, 5, 17, 200, 3000})
	{
		const Soup soup = randomSoup(gen, count, count > 200 ? 6.f : 30.f);
		int hits = 0;
		for (int i = 0; i < 2000; ++i)
		{
			const Ray ray = randomRay(gen);
			const auto expected = bruteForce(soup.triangles, ray);
			const auto actual = soup.mesh->intersect(ray);
			REQUIRE(actual.has_value() == expected.has_value());
			if (expected.has_value())
			{
				++hits;
				CHECK(actual->t == expected->t);
				CHECK(actual->material == expected->material);
				CHECK(actual->normal == expected->normal);
			}
		}
		CHECK(hits > 0); // the soup is dense enough that the test exercises hits
	}
}

TEST_CASE("bvh: shadow queries match a loop over all triangles")
{
	std::mt19937 gen(777);
	std::uniform_real_distribution<float> distance(1.f, 150.f);
	const Soup soup = randomSoup(gen, 1500, 8.f);
	int blocked = 0;
	for (int i = 0; i < 3000; ++i)
	{
		const Ray ray = randomRay(gen);
		const float tMax = distance(gen);
		const bool expected = bruteForceOccluded(soup.triangles, ray, 1e-3f, tMax);
		CHECK(soup.mesh->occluded(ray, 1e-3f, tMax) == expected);
		blocked += expected;
	}
	CHECK(blocked > 0);
	CHECK(blocked < 3000);
}

TEST_CASE("bvh: of equally distant hits the lowest triangle index wins, whatever the tree order")
{
	// 40 triangles in the plane y = 0, each with its own material and each covering the point
	// (0, 0, 0), so a ray straight down hits all of them at exactly t = 5 (the coordinates are
	// small integers, so the arithmetic is exact). Triangle i extends 39 - i units further to
	// the right than the last, so the centroids differ, and the tree visits the high indices (on
	// the left) first. A plain loop over the triangles reports index 0.
	TriangleMesh::Builder builder;
	for (int i = 0; i < 40; ++i)
	{
		const float extra = static_cast<float>(39 - i);
		builder.addTriangle(Point3f(-1, 0, -1), Point3f(1 + extra, 0, -1), Point3f(0, 0, 1),
							static_cast<MaterialId>(i));
	}
	const auto mesh = builder.build();
	const auto hit = mesh->intersect(Ray(Point3f(0, 5, 0), Vec3f(0, -1, 0)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == 5.f);
	CHECK(hit->material == 0);
}

TEST_CASE("bvh: flat axis-aligned triangles are found (their boxes have no thickness)")
{
	// The walls of the Cornell box are like this: a triangle in the plane y = 0 has a box of zero
	// height. Rays straight down, along an axis, and at a slant must all find it.
	TriangleMesh::Builder builder;
	builder.addTriangle(Point3f(0, 0, 0), Point3f(10, 0, 0), Point3f(0, 0, 10), 0);
	const auto mesh = builder.build();
	CHECK(mesh->intersect(Ray(Point3f(2, 5, 2), Vec3f(0, -1, 0))).has_value());
	CHECK(mesh->intersect(Ray(Point3f(2, 5, 2), Vec3f(0.1f, -1, 0.1f))).has_value());
	CHECK_FALSE(mesh->intersect(Ray(Point3f(20, 5, 20), Vec3f(0, -1, 0))).has_value());
	// Parallel to the plane: never a hit.
	CHECK_FALSE(mesh->intersect(Ray(Point3f(-5, 0, 2), Vec3f(1, 0, 0))).has_value());
}

TEST_CASE("bvh: an empty mesh and a mesh behind the ray have no hits")
{
	const auto empty = TriangleMesh::Builder().build();
	CHECK_FALSE(empty->intersect(Ray(Point3f(0, 0, 0), Vec3f(0, 0, 1))).has_value());
	CHECK_FALSE(empty->occluded(Ray(Point3f(0, 0, 0), Vec3f(0, 0, 1)), 0.f, 100.f));

	TriangleMesh::Builder builder;
	builder.addTriangle(Point3f(-1, -1, -5), Point3f(1, -1, -5), Point3f(0, 1, -5), 0);
	const auto behind = builder.build();
	CHECK_FALSE(behind->intersect(Ray(Point3f(0, 0, 0), Vec3f(0, 0, 1))).has_value());
}

TEST_CASE("bvh: thousands of triangles at one point build and are traversed correctly")
{
	// Identical centroids cannot be separated by any split; the build must still end and keep
	// every triangle reachable (a leaf holds at most 65535).
	TriangleMesh::Builder builder;
	for (int i = 0; i < 70000; ++i)
	{
		builder.addTriangle(Point3f(-1, 0, -1), Point3f(1, 0, -1), Point3f(0, 0, 1), 0);
	}
	const auto mesh = builder.build();
	const auto hit = mesh->intersect(Ray(Point3f(0, 5, 0), Vec3f(0, -1, 0)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(5.f));
}

TEST_CASE("bvh: the tree has fewer than two nodes per primitive")
{
	std::mt19937 gen(5);
	std::vector<Aabb> boxes;
	std::uniform_real_distribution<float> position(0.f, 100.f);
	for (int i = 0; i < 1000; ++i)
	{
		Aabb box;
		const Point3f p(position(gen), position(gen), position(gen));
		box.grow(p);
		box.grow(p + Vec3f(1.f));
		boxes.push_back(box);
	}
	const Bvh bvh(boxes);
	CHECK(bvh.nodeCount() < 2 * boxes.size());
	CHECK(bvh.nodeCount() > 1);
}

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <random>
#include <vector>
#include "bvh.h"
#include "objects.h"
#include "test_random.h"
#include "scene.h"
#include "shaders.h"
#include <thread>

namespace
{
// A scene has the materials 0 .. count - 1, so that triangles can be told apart by their id.
void addMaterials(Scene &scene, int count)
{
	for (int i = 0; i < count; ++i)
	{
		scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	}
}

struct Soup
{
	std::unique_ptr<Scene> scene;
	std::vector<Triangle>
		triangles; // the same triangles, in the same order, for the reference loop
};

// `count` small random triangles in a cube of side 100, with material ids 0..2.
Soup randomSoup(std::mt19937 &gen, int count, float size)
{
	std::uniform_real_distribution<float> position(0.f, 100.f);
	std::uniform_real_distribution<float> offset(-size, size);
	std::vector<Triangle> builder;
	Soup soup;
	for (int i = 0; i < count; ++i)
	{
		const Point3f a(position(gen), position(gen), position(gen));
		const Point3f b = a + Vec3f(offset(gen), offset(gen), offset(gen));
		const Point3f c = a + Vec3f(offset(gen), offset(gen), offset(gen));
		const MaterialId material = static_cast<MaterialId>(i % 3);
		builder.emplace_back(a, b, c, material);
		soup.triangles.emplace_back(a, b, c, material);
	}
	soup.scene = std::make_unique<Scene>();
	addMaterials(*soup.scene, 3);
	soup.scene->addMesh(builder);
	return soup;
}

// Without a BVH: test everything, keep the first of the nearest hits.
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
			const auto actual = soup.scene->intersect(ray);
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
		// isPointVisible ignores hits within 1e-3 of either end.
		const Point3f target = ray.origin + ray.direction * (tMax + 1e-3f);
		CHECK(soup.scene->isPointVisible(ray.origin, target) == !expected);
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
	std::vector<Triangle> builder;
	for (int i = 0; i < 40; ++i)
	{
		const float extra = static_cast<float>(39 - i);
		builder.emplace_back(Point3f(-1, 0, -1), Point3f(1 + extra, 0, -1), Point3f(0, 0, 1),
							 static_cast<MaterialId>(i));
	}
	Scene scene;
	addMaterials(scene, 40);
	scene.addMesh(builder);
	const auto hit = scene.intersect(Ray(Point3f(0, 5, 0), Vec3f(0, -1, 0)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == 5.f);
	CHECK(hit->material == 0);
}

TEST_CASE("bvh: flat axis-aligned triangles are found (their boxes have no thickness)")
{
	// The walls of the Cornell box are like this: a triangle in the plane y = 0 has a box of zero
	// height. Rays straight down, along an axis, and at a slant must all find it.
	std::vector<Triangle> builder;
	builder.emplace_back(Point3f(0, 0, 0), Point3f(10, 0, 0), Point3f(0, 0, 10), 0);
	Scene scene;
	addMaterials(scene, 1);
	scene.addMesh(builder);
	CHECK(scene.intersect(Ray(Point3f(2, 5, 2), Vec3f(0, -1, 0))).has_value());
	CHECK(scene.intersect(Ray(Point3f(2, 5, 2), Vec3f(0.1f, -1, 0.1f))).has_value());
	CHECK_FALSE(scene.intersect(Ray(Point3f(20, 5, 20), Vec3f(0, -1, 0))).has_value());
	// Parallel to the plane: never a hit.
	CHECK_FALSE(scene.intersect(Ray(Point3f(-5, 0, 2), Vec3f(1, 0, 0))).has_value());
}

TEST_CASE("bvh: an empty scene and a triangle behind the ray have no hits")
{
	Scene empty;
	CHECK_FALSE(empty.intersect(Ray(Point3f(0, 0, 0), Vec3f(0, 0, 1))).has_value());
	CHECK(empty.isPointVisible(Point3f(0, 0, 0), Point3f(0, 0, 100)));

	std::vector<Triangle> builder;
	builder.emplace_back(Point3f(-1, -1, -5), Point3f(1, -1, -5), Point3f(0, 1, -5), 0);
	Scene behind;
	addMaterials(behind, 1);
	behind.addMesh(builder);
	CHECK_FALSE(behind.intersect(Ray(Point3f(0, 0, 0), Vec3f(0, 0, 1))).has_value());
}

TEST_CASE("bvh: thousands of triangles at one point build and are traversed correctly")
{
	// Identical centroids cannot be separated by any split; the build must still end and keep
	// every triangle reachable.
	std::vector<Triangle> builder;
	for (int i = 0; i < 70000; ++i)
	{
		builder.emplace_back(Point3f(-1, 0, -1), Point3f(1, 0, -1), Point3f(0, 0, 1), 0);
	}
	Scene scene;
	addMaterials(scene, 1);
	scene.addMesh(builder);
	const auto hit = scene.intersect(Ray(Point3f(0, 5, 0), Vec3f(0, -1, 0)));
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

TEST_CASE("bvh: after collapsing, children lie in their parents and some nodes have more than two")
{
	std::mt19937 gen(7);
	std::vector<Aabb> boxes;
	std::uniform_real_distribution<float> position(0.f, 100.f);
	for (int i = 0; i < 2000; ++i)
	{
		Aabb box;
		const Point3f p(position(gen), position(gen), position(gen));
		box.grow(p);
		box.grow(p + Vec3f(0.5f, 2.f, 0.5f));
		boxes.push_back(box);
	}
	const Bvh bvh(boxes);
	const std::vector<Bvh::Node> &nodes = bvh.nodes();
	const auto end = [&](std::size_t i) {
		return nodes[i].count > 0 ? i + 1 : static_cast<std::size_t>(nodes[i].offset);
	};
	CHECK(end(0) == nodes.size());
	std::size_t wide = 0;
	std::vector<int> seen(boxes.size(), 0);
	for (std::size_t i = 0; i < nodes.size(); ++i)
	{
		if (nodes[i].count > 0)
		{
			for (std::uint32_t k = 0; k < nodes[i].count; ++k)
			{
				++seen[bvh.order()[nodes[i].offset + k]];
			}
			continue;
		}
		// The children: the first follows the node, each next one follows the previous one's
		// subtree, up to the node's own end.
		REQUIRE(end(i) > i + 1);
		REQUIRE(end(i) <= nodes.size());
		std::size_t children = 0;
		for (std::size_t c = i + 1; c < end(i); c = end(c))
		{
			REQUIRE(end(c) <= end(i));
			++children;
			for (int axis = 0; axis < 3; ++axis)
			{
				CHECK(nodes[c].boxMin[axis] >= nodes[i].boxMin[axis]);
				CHECK(nodes[c].boxMax[axis] <= nodes[i].boxMax[axis]);
			}
		}
		CHECK(children >= 2);
		wide += children > 2;
	}
	CHECK(wide > 0);
	CHECK(std::count(seen.begin(), seen.end(), 1) == static_cast<long>(boxes.size()));
}

TEST_CASE("bvh: several meshes in one tree match a loop over all of them")
{
	std::mt19937 gen(31);
	std::uniform_real_distribution<float> position(0.f, 100.f);
	std::uniform_real_distribution<float> offset(-8.f, 8.f);
	Scene scene;
	addMaterials(scene, 1);
	std::vector<Triangle> triangles;
	for (int mesh = 0; mesh < 5; ++mesh)
	{
		std::vector<Triangle> builder;
		for (int i = 0; i < 60; ++i)
		{
			const Point3f a(position(gen), position(gen), position(gen));
			const Point3f b = a + Vec3f(offset(gen), offset(gen), offset(gen));
			const Point3f c = a + Vec3f(offset(gen), offset(gen), offset(gen));
			builder.emplace_back(a, b, c, 0);
			triangles.emplace_back(a, b, c, 0);
		}
		scene.addMesh(builder);
	}

	int hits = 0;
	for (int i = 0; i < 4000; ++i)
	{
		const Ray ray = randomRay(gen);
		const auto expected = bruteForce(triangles, ray);
		const auto actual = scene.intersect(ray);
		REQUIRE(actual.has_value() == expected.has_value());
		if (expected.has_value())
		{
			++hits;
			CHECK(actual->t == expected->t);
			CHECK(actual->normal == expected->normal);
		}

		const float tMax = 40.f;
		const bool blocked = bruteForceOccluded(triangles, ray, 1e-3f, tMax);
		const Point3f target = ray.origin + ray.direction * (tMax + 1e-3f);
		CHECK(scene.isPointVisible(ray.origin, target) == !blocked);
	}
	CHECK(hits > 50);
}

TEST_CASE("bvh: something added after a query is found by the next one")
{
	Scene scene;
	addMaterials(scene, 2);
	const Ray ray(Point3f(0, 0, 0), Vec3f(0, 0, 1));
	std::vector<Triangle> far;
	far.emplace_back(Point3f(-1, -1, 10), Point3f(1, -1, 10), Point3f(0, 1, 10), 0);
	scene.addMesh(far);
	REQUIRE(scene.intersect(ray).has_value());

	std::vector<Triangle> near;
	near.emplace_back(Point3f(-1, -1, 5), Point3f(1, -1, 5), Point3f(0, 1, 5), 1);
	scene.addMesh(near);
	CHECK(scene.intersect(ray)->material == 1);
	CHECK_FALSE(scene.isPointVisible(Point3f(0, 0, 0), Point3f(0, 0, 7)));

	// And again after the tree was rebuilt once.
	std::vector<Triangle> nearer;
	nearer.emplace_back(Point3f(-1, -1, 2), Point3f(1, -1, 2), Point3f(0, 1, 2), 0);
	scene.addMesh(nearer);
	CHECK(scene.intersect(ray)->t == doctest::Approx(2.f));
	CHECK_FALSE(scene.isPointVisible(Point3f(0, 0, 0), Point3f(0, 0, 3)));
}

TEST_CASE("bvh: the first queries may come from many threads at once")
{
	std::mt19937 gen(99);
	const Soup soup = randomSoup(gen, 3000, 6.f);
	std::vector<Ray> rays;
	std::vector<bool> expected;
	for (int i = 0; i < 200; ++i)
	{
		rays.push_back(randomRay(gen));
		expected.push_back(bruteForce(soup.triangles, rays.back()).has_value());
	}
	std::vector<int> wrong(8, 0);
	std::vector<std::thread> threads;
	for (int t = 0; t < 8; ++t)
	{
		threads.emplace_back([&, t] {
			for (std::size_t i = 0; i < rays.size(); ++i)
			{
				wrong[t] += soup.scene->intersect(rays[i]).has_value() != expected[i];
			}
		});
	}
	for (std::thread &thread : threads)
	{
		thread.join();
	}
	for (int count : wrong)
	{
		CHECK(count == 0);
	}
}

TEST_CASE("bvh: of equally distant hits the mesh added first wins")
{
	Scene scene;
	addMaterials(scene, 2);
	for (MaterialId material : {0u, 1u})
	{
		std::vector<Triangle> builder;
		builder.emplace_back(Point3f(-1, 0, -1), Point3f(1, 0, -1), Point3f(0, 0, 1), material);
		scene.addMesh(builder);
	}
	CHECK(scene.intersect(Ray(Point3f(0, 5, 0), Vec3f(0, -1, 0)))->material == 0);
}

TEST_CASE("bvh: a ray along a box face, starting exactly on it, enters the box")
{
	// The slab of the axis the ray is parallel to gives 0 * infinity = NaN. The ray lies in the
	// face, which is part of the box, so that slab must not reject it.
	Aabb box;
	box.grow(Point3f(0.f, 0.f, 0.f));
	box.grow(Point3f(1.f, 1.f, 1.f));
	CHECK(rayEntersBox(box, Ray(Point3f(0.f, 2.f, 0.5f), Vec3f(0.f, -1.f, 0.f)), 10.f));
	CHECK(rayEntersBox(box, Ray(Point3f(1.f, 2.f, 0.5f), Vec3f(0.f, -1.f, 0.f)), 10.f));
	CHECK(rayEntersBox(box, Ray(Point3f(0.f, 2.f, 1.f), Vec3f(0.f, -1.f, 0.f)), 10.f));
	// Beside the box it still misses, and in front of it within tMax only.
	CHECK_FALSE(rayEntersBox(box, Ray(Point3f(-0.1f, 2.f, 0.5f), Vec3f(0.f, -1.f, 0.f)), 10.f));
	CHECK_FALSE(rayEntersBox(box, Ray(Point3f(0.5f, 2.f, 0.5f), Vec3f(0.f, -1.f, 0.f)), 0.5f));
}

TEST_CASE("bvh: a skewed scene stops splitting at a bounded depth, and keeps every box")
{
	// Boxes spaced exponentially along one axis: the SAH splits off one at a time, so without a
	// limit the tree would be as deep as there are boxes, and so would the recursion of the build.
	std::vector<Aabb> boxes;
	for (int i = 0; i < 300; ++i)
	{
		Aabb box;
		const float x = std::pow(1.2f, static_cast<float>(i));
		box.grow(Point3f(x, 0.f, 0.f));
		box.grow(Point3f(x * 1.01f, 1.f, 1.f));
		boxes.push_back(box);
	}
	const Bvh bvh(boxes);
	CHECK(bvh.depth() <= 64);
	// Every box is still in some leaf.
	std::vector<int> seen(boxes.size(), 0);
	for (const Bvh::Node &node : bvh.nodes())
	{
		for (std::uint32_t i = 0; i < node.count; ++i)
		{
			++seen[bvh.order()[node.offset + i]];
		}
	}
	CHECK(std::count(seen.begin(), seen.end(), 1) == static_cast<long>(boxes.size()));
}

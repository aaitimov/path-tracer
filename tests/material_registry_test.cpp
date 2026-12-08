#include <doctest/doctest.h>
#include <stdexcept>
#include <vector>
#include "light.h"
#include "objects.h"
#include "scene.h"

namespace
{
std::vector<Triangle> triangleWithMaterial(MaterialId id)
{
	return {{Vec3f(-1.f, -1.f, 5.f), Vec3f(1.f, -1.f, 5.f), Vec3f(0.f, 1.f, 5.f), id}};
}
} // namespace

TEST_CASE("material registry: ids are handed out in order and look up the material")
{
	Scene scene;
	const MaterialId red = scene.addMaterial(Material::diffuse(Color(1.f, 0.f, 0.f)));
	const MaterialId mirror = scene.addMaterial(Material::mirror(Color(1.f, 1.f, 1.f)));
	CHECK(red == 0);
	CHECK(mirror == 1);
	CHECK(scene.material(red).color().r == 1.f);
	CHECK(scene.material(mirror).type() == Material::Type::Mirror);
}

TEST_CASE("material registry: a hit carries the id of the surface it hit")
{
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 0.f, 0.f)));
	const MaterialId green = scene.addMaterial(Material::diffuse(Color(0.f, 1.f, 0.f)));
	scene.addMesh(triangleWithMaterial(green));
	auto hit = scene.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->material == green);
	CHECK(scene.material(hit->material).color().g == 1.f);
}

TEST_CASE("material registry: a mesh or sphere that uses a missing material is rejected")
{
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f))); // only id 0 exists
	CHECK_NOTHROW(scene.addMesh(triangleWithMaterial(0)));
	CHECK_THROWS_AS(scene.addMesh(triangleWithMaterial(1)), std::invalid_argument);
	CHECK_NOTHROW(scene.addSphere(Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, 0)));
	CHECK_THROWS_AS(scene.addSphere(Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, 1)), std::invalid_argument);
}

TEST_CASE("material registry: a rejected mesh adds none of its triangles")
{
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f))); // only id 0 exists
	std::vector<Triangle> mesh = triangleWithMaterial(0);
	mesh.push_back(triangleWithMaterial(1).front()); // the second triangle is the bad one
	CHECK_THROWS_AS(scene.addMesh(mesh), std::invalid_argument);
	CHECK_FALSE(scene.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
}

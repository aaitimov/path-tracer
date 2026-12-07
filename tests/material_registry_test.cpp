#include <doctest/doctest.h>
#include <memory>
#include <stdexcept>
#include "light.h"
#include "objects.h"
#include "scene.h"

namespace
{
std::unique_ptr<TriangleMesh> triangleWithMaterial(MaterialId id)
{
	return TriangleMesh::Builder()
		.addTriangle(Vec3f(-1.f, -1.f, 5.f), Vec3f(1.f, -1.f, 5.f), Vec3f(0.f, 1.f, 5.f), id)
		.build();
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
	scene.addObject(triangleWithMaterial(green));
	auto hit = scene.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->material == green);
	CHECK(scene.material(hit->material).color().g == 1.f);
}

TEST_CASE("material registry: triangles may share one material")
{
	Scene scene;
	const MaterialId white = scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	const auto mesh =
		TriangleMesh::Builder()
			.addTriangle(Vec3f(0.f, 0.f, 0.f), Vec3f(1.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), white)
			.addTriangle(Vec3f(0.f, 0.f, 1.f), Vec3f(1.f, 0.f, 1.f), Vec3f(0.f, 1.f, 1.f), white)
			.build();
	CHECK(mesh->allMaterialIdsValid(1));
	CHECK_FALSE(mesh->allMaterialIdsValid(0));
}

TEST_CASE("material registry: a mesh, sphere or light that uses a missing material is rejected")
{
	Scene scene;
	scene.addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f))); // only id 0 exists
	CHECK_NOTHROW(scene.addObject(triangleWithMaterial(0)));
	CHECK_THROWS_AS(scene.addObject(triangleWithMaterial(1)), std::invalid_argument);
	CHECK_NOTHROW(scene.addSphere(Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, 0)));
	CHECK_THROWS_AS(scene.addSphere(Sphere(Vec3f(0.f, 0.f, 5.f), 1.f, 1)), std::invalid_argument);
	CHECK_NOTHROW(scene.addLightSource(
		std::make_unique<AreaLight>(triangleWithMaterial(0), Color(1.f, 1.f, 1.f))));
	CHECK_THROWS_AS(scene.addLightSource(
						std::make_unique<AreaLight>(triangleWithMaterial(7), Color(1.f, 1.f, 1.f))),
					std::invalid_argument);
	CHECK_NOTHROW(scene.addLightSource(
		std::make_unique<PointLight>(Vec3f(0.f, 4.f, 0.f), Color(1.f, 1.f, 1.f), 1.f)));
}

TEST_CASE("material registry: a rejected object is not added")
{
	Scene scene;
	CHECK_THROWS_AS(scene.addObject(triangleWithMaterial(0)),
					std::invalid_argument); // the table is empty
	CHECK_FALSE(scene.intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f))).has_value());
}

TEST_CASE("scene: a null mesh is rejected")
{
	Scene scene;
	CHECK_THROWS_AS(scene.addObject(nullptr), std::invalid_argument);
}

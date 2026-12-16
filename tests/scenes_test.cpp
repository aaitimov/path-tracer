#include <doctest/doctest.h>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include "renderer.h"
#include "scene_file.h"
#include "shaders.h"
#include "test_scenes.h"

// The scenes in scenes/: that they load, and what they hold.

TEST_CASE("scenes: the shipped scenes load, with their lights, and the camera sees something")
{
	// The outdoor spheres' one light is their environment map; the night room has the moon and the
	// lamp's bulb.
	for (const char *name :
		 {"cornell", "cornell-mirror-spheres", "cornell-glass", "cornell-teapot", "cornell-glossy",
		  "cornell-plastic", "sunlit-room", "sunlit-room-morning", "sunlit-room-sunset",
		  "sunlit-room-night", "outdoor-spheres"})
	{
		CAPTURE(name);
		LoadedScene loaded = loadSceneByName(name);
		CHECK(loaded.scene->numberOfLights() ==
			  (std::string(name) == "sunlit-room-night" ? 2u : 1u));
		Camera camera = loaded.camera.makeCamera(16, 16);
		CHECK(loaded.scene->intersect(camera.generateRay(8.f, 8.f)).has_value());
	}
}

TEST_CASE("scenes: the sunlit room's times of day differ only in the sun, the sky and the lamp")
{
	// scripts/make_sunlit_room.py writes all four from one room; a change to the room by hand has
	// to go into all four.
	const LoadedScene noon = loadSceneByName("sunlit-room");
	const SceneArrays room = noon.scene->arrays();
	CHECK(room.areaLights.empty()); // the lamp is off by day
	for (const char *name : {"sunlit-room-morning", "sunlit-room-sunset", "sunlit-room-night"})
	{
		CAPTURE(name);
		const bool night = std::string(name) == "sunlit-room-night";
		const LoadedScene other = loadSceneByName(name);
		const SceneArrays arrays = other.scene->arrays();
		REQUIRE(arrays.triangles.size() == room.triangles.size());
		// The same triangles, but at night light sampling aims at the lampshade, which holds the
		// glowing bulb: one flag differs there (Triangle::flags, 4).
		std::size_t aimed = 0;
		for (std::size_t i = 0; i < room.triangles.size(); ++i)
		{
			const Triangle &a = arrays.triangles[i];
			const Triangle &b = room.triangles[i];
			aimed += (a.flags() & 4u) != 0u ? 1u : 0u;
			CHECK((a.flags() & ~4u) == b.flags());
			CHECK(std::memcmp(&a, &b, 28) == 0); // up to the flags
			CHECK(std::memcmp(reinterpret_cast<const char *>(&a) + 32,
							  reinterpret_cast<const char *>(&b) + 32, sizeof(Triangle) - 32) == 0);
		}
		CHECK((aimed > 0u) == night);
		REQUIRE(arrays.materials.size() == room.materials.size());
		// At night the lamp's bulb glows: one material differs, by its emission only.
		std::size_t glowing = 0;
		for (std::size_t i = 0; i < room.materials.size(); ++i)
		{
			Material material = arrays.materials[i];
			if (night && std::memcmp(&material.emission(), &room.materials[i].emission(),
									 sizeof(Color)) != 0)
			{
				++glowing;
				material = material.emitting(room.materials[i].emission());
			}
			CHECK(std::memcmp(&material, &room.materials[i], sizeof(Material)) == 0);
		}
		CHECK(glowing == (night ? 1u : 0u));
		CHECK(arrays.areaLights.empty() == !night);
		REQUIRE(arrays.shading.size() == room.shading.size());
		CHECK(std::memcmp(arrays.shading.data(), room.shading.data(),
						  room.shading.size() * sizeof(TriangleShading)) == 0);
		REQUIRE(arrays.textures.size() == room.textures.size());
		REQUIRE(arrays.texels.size() == room.texels.size());
		CHECK(std::memcmp(arrays.texels.data(), room.texels.data(),
						  room.texels.size() * sizeof(room.texels[0])) == 0);
		CHECK(other.camera.position == noon.camera.position);
		CHECK(other.camera.target == noon.camera.target);
		// The sun and the sky are what differ.
		REQUIRE(arrays.pointLights.size() == 1);
		CHECK(arrays.pointLights[0].distant == 1u);
		CHECK(arrays.pointLights[0].position != room.pointLights[0].position);
		CHECK(arrays.sky.horizon.r != room.sky.horizon.r);
	}
}

TEST_CASE("scenes: in the Cornell scenes the camera sees the whole light panel")
{
	// The light panel spans x 213..343, z 227..332 just below the ceiling (y 548.8). If it lies in
	// the ceiling plane, rounding decides which of the two a ray hits, and parts of the light show
	// as ceiling. Aim from the camera at a grid of points on the panel, a little inside its edges.
	for (const char *name : {"cornell", "cornell-mirror-spheres", "cornell-glass", "cornell-teapot",
							 "cornell-glossy", "cornell-plastic"})
	{
		CAPTURE(name);
		LoadedScene loaded = loadSceneByName(name);
		int missed = 0;
		for (int i = 0; i < 40; ++i)
		{
			for (int j = 0; j < 40; ++j)
			{
				const Point3f onPanel(214.f + 128.f * static_cast<float>(i) / 39.f, 548.75f,
									  228.f + 103.f * static_cast<float>(j) / 39.f);
				const Point3f &eye = loaded.camera.position;
				const auto hit = loaded.scene->intersect(Ray(eye, onPanel - eye));
				missed += !hit.has_value() || hit->emission.isBlack();
			}
		}
		CHECK(missed == 0);
	}
}

TEST_CASE("scenes: a ray hits the teapot before the back wall, and the teapot is smooth")
{
	LoadedScene loaded = loadSceneByName("cornell-teapot");
	// Straight at the middle of the teapot body, whose front is near z = 185 (t about 985); the
	// back wall is at z = 559.2.
	std::optional<Intersection> hit =
		loaded.scene->intersect(Ray(Point3f(278, 60, -800), Vec3f(0, 0, 1)));
	REQUIRE(hit.has_value());
	CHECK(hit->t > 900.0f);
	CHECK(hit->t < 1100.0f);
	// Smooth: the shading normal is not the triangle's.
	CHECK(hit->shadingNormal != hit->normal);
}

namespace
{
// Aims from the Cornell camera at the teapot body and at the centres of the two spheres, and
// checks each `check(material)`; then renders a small image and checks that it is finite.
template <typename Check> void checkTeapotAndSpheres(const char *name, Check check)
{
	LoadedScene loaded = loadSceneByName(name);
	const Point3f eye(278.f, 273.f, -800.f);
	for (const Point3f &target :
		 {Point3f(278.f, 60.f, 330.f), Point3f(100.f, 55.f, 140.f), Point3f(450.f, 55.f, 140.f)})
	{
		const auto hit = loaded.scene->intersect(Ray(eye, target - eye));
		REQUIRE(hit.has_value());
		check(loaded.scene->material(hit->material));
	}
	Renderer renderer(loaded.camera.makeCamera(24, 24), std::move(loaded.scene));
	renderer.render(4);
	for (unsigned y = 0; y < 24; ++y)
	{
		for (unsigned x = 0; x < 24; ++x)
		{
			const Color &c = renderer.image().at(x, y);
			CHECK(std::isfinite(c.r + c.g + c.b));
			CHECK(c.r >= 0.f);
		}
	}
}
} // namespace

TEST_CASE("scenes: the glossy Cornell scene has metals, and renders finite values")
{
	checkTeapotAndSpheres("cornell-glossy", [](const Material &m) {
		CHECK(m.type() == Material::Type::Standard);
		CHECK(m.metallic() == 1.f);
		CHECK(m.roughness() > 0.f);
	});
}

TEST_CASE("scenes: the plastic Cornell scene has coated dielectrics, and renders finite values")
{
	checkTeapotAndSpheres("cornell-plastic", [](const Material &m) {
		CHECK(m.type() == Material::Type::Standard);
		CHECK(m.metallic() == 0.f);
		CHECK(m.roughness() > 0.f);
	});
}

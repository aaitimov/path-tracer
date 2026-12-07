#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include "scene_file.h"

namespace
{
const char *const kCamera = R"("camera": {"position": [0, 0, -5], "target": [0, 0, 0], "fov": 50})";
const char *const kLight = R"("lights": [{"type": "point", "position": [0, 4, 0], "intensity": 10}])";

LoadedScene parse(const std::string &text, const std::string &baseDir = ".")
{
	std::istringstream in(text);
	return parseScene(in, "scene.json", baseDir);
}

std::string errorOf(const std::string &text)
{
	try
	{
		parse(text);
	}
	catch (const std::runtime_error &e)
	{
		return e.what();
	}
	return "";
}

bool mentions(const std::string &message, const std::string &text)
{
	return message.find(text) != std::string::npos;
}

std::string scene(const std::string &body)
{
	return "{" + std::string(kCamera) + "," + kLight + (body.empty() ? "" : "," + body) + "}";
}
} // namespace

TEST_CASE("scene file: a minimal scene")
{
	LoadedScene loaded = parse(scene(""));
	CHECK(loaded.scene->numberOfLights() == 1);
	CHECK(loaded.camera.position == Vec3f(0.f, 0.f, -5.f));
	CHECK(loaded.camera.up == Vec3f(0.f, 1.f, 0.f));
	CHECK(loaded.camera.fov == 50.f);
	Camera camera = loaded.camera.makeCamera(8, 4);
	CHECK(camera.getWidth() == 8);
	CHECK(camera.getHeight() == 4);
}

TEST_CASE("scene file: a sphere and a triangle mesh, with materials by name")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"red": {"color": [0.7, 0.1, 0.1]}, "mirror": {"color": [1, 1, 1], "kd": 0}},
		"spheres": [{"center": [0, 0, 3], "radius": 1, "material": "mirror"}],
		"meshes": [{"triangles": [[[-5, -1, 0], [5, -1, 0], [0, -1, 10]]], "material": "red"}])"));

	// A ray straight at the sphere hits the mirror; one aimed down hits the floor triangle (diffuse).
	auto sphereHit = loaded.scene->getIntersection(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(sphereHit.has_value());
	CHECK(sphereHit->t == doctest::Approx(2.f));
	CHECK(loaded.scene->material(sphereHit->material).getKd() == 0.f);
	auto floorHit = loaded.scene->getIntersection(Ray(Vec3f(0.f, 0.f, 2.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(floorHit.has_value());
	CHECK(floorHit->t == doctest::Approx(1.f));
	CHECK(loaded.scene->material(floorHit->material).getKd() == 1.f);
	CHECK(loaded.scene->material(floorHit->material).getColor().r == doctest::Approx(0.7f));
}

TEST_CASE("scene file: scale and translate apply to a mesh")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"m": {"color": [1, 1, 1]}},
		"meshes": [{"triangles": [[[-1, 0, 0], [1, 0, 0], [0, 0, 1]]], "material": "m", "scale": [2, 1, 2], "translate": [0, 5, 0]}])"));
	// The triangle now spans x in [-2, 2] at y = 5.
	auto hit = loaded.scene->getIntersection(Ray(Vec3f(1.5f, 0.f, 0.1f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(5.f));
	CHECK_FALSE(loaded.scene->getIntersection(Ray(Vec3f(2.5f, 0.f, 0.1f), Vec3f(0.f, 1.f, 0.f))).has_value());
}

TEST_CASE("scene file: an OBJ mesh, found relative to the base directory")
{
	const std::filesystem::path dir = std::filesystem::temp_directory_path() / "pt_scene_file_test";
	std::filesystem::create_directories(dir);
	{
		std::ofstream obj(dir / "quad.obj");
		obj << "v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nf 1 2 3 4\n";
	}
	LoadedScene loaded = parse(scene(R"("materials": {"m": {"color": [1, 1, 1]}}, "meshes": [{"obj": "quad.obj", "material": "m", "translate": [0, 2, 0], "scale": 2}])"),
							   dir.string());
	auto hit = loaded.scene->getIntersection(Ray(Vec3f(1.5f, 0.f, 1.5f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f));
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: an area light is an emitter that rays can hit")
{
	LoadedScene loaded = parse(R"({
		"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"lights": [{"type": "area", "emission": [3, 3, 3], "triangles": [[[-1, 4, -1], [1, 4, -1], [0, 4, 1]]]}]})");
	REQUIRE(loaded.scene->numberOfLights() == 1);
	auto hit = loaded.scene->getIntersection(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->emission.r == doctest::Approx(3.f));
}

TEST_CASE("scene file: problems are reported with the place in the file")
{
	CHECK(mentions(errorOf("{"), "invalid JSON"));
	CHECK(mentions(errorOf("[]"), "expected an object"));
	CHECK(mentions(errorOf(R"({"lights": []})"), "missing \"camera\""));
	CHECK(mentions(errorOf(scene(R"("sphers": [])")), "unknown key \"sphers\""));
	CHECK(mentions(errorOf(scene(R"("spheres": [{"center": [0, 0, 0], "radius": 1, "material": "nope"}])")), "unknown material \"nope\""));
	CHECK(mentions(errorOf(scene(R"("spheres": [{"center": [0, 0], "radius": 1, "material": "m"}])")), "spheres[0].center"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1], "kd": 2}})")), "materials.m.kd"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [-1, 1, 1]}})")), "must not be negative"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1], "gloss": 1}})")), "unknown key \"gloss\""));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1]}}, "spheres": [{"center": [0, 0, 0], "radius": -1, "material": "m"}])")), "spheres[0]"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1]}}, "meshes": [{"material": "m"}])")), "exactly one of"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1]}}, "meshes": [{"triangles": [], "material": "m"}])")), "no triangles"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1]}}, "meshes": [{"obj": "missing.obj", "material": "m"}])")), "missing.obj"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, 0], "target": [0, 0, 0]}, "lights": []})"), "must differ"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0], "fov": 0}, "lights": []})"), "camera.fov"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]}})"), "at least one light"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]}, "lights": [{"type": "spot"}]})"), "unknown light type"));
}

TEST_CASE("scene file: a missing file is an error that names the path")
{
	try
	{
		loadSceneFile("/nonexistent/dir/scene.json");
		FAIL("expected an exception");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(mentions(e.what(), "/nonexistent/dir/scene.json"));
	}
}

TEST_CASE("scene file: a name resolves to a file under scenes/, a path is used as given")
{
	const std::string byName = resolveSceneName("cornell");
	CHECK(std::filesystem::is_regular_file(byName));
	CHECK(std::filesystem::path(byName).filename() == "cornell.json");
	CHECK(resolveSceneName(byName) == byName);
}

TEST_CASE("scene file: an unknown name lists the available scenes")
{
	try
	{
		resolveSceneName("cornel");
		FAIL("expected an exception");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(mentions(e.what(), "Unknown scene 'cornel'"));
		CHECK(mentions(e.what(), "cornell, cornell-mirror-spheres"));
	}
}

TEST_CASE("scene file: the shipped scenes load")
{
	for (const char *name : {"cornell", "cornell-mirror-spheres"})
	{
		LoadedScene loaded = loadSceneFile(resolveSceneName(name));
		CHECK(loaded.scene->numberOfLights() == 1);
		// Looking at the middle of the back wall from the camera, something is hit.
		Camera camera = loaded.camera.makeCamera(16, 16);
		CHECK(loaded.scene->getIntersection(camera.generateRay(8.f, 8.f)).has_value());
	}
}

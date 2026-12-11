#include <doctest/doctest.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "image.h"
#include "renderer.h"
#include "scene_file.h"
#include "shaders.h"
#include "texture.h"

namespace
{
const char *const kCamera = R"("camera": {"position": [0, 0, -5], "target": [0, 0, 0], "fov": 50})";
const char *const kLight =
	R"("lights": [{"type": "point", "position": [0, 4, 0], "intensity": 10}])";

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
	CHECK(camera.width() == 8);
	CHECK(camera.height() == 4);
}

TEST_CASE("scene file: a glossy material with a roughness")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"gold": {"type": "glossy", "color": [0.9, 0.7, 0.3], "roughness": 0.25}},
		"spheres": [{"center": [0, 0, 3], "radius": 1, "material": "gold"}])"));
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	const Material &material = loaded.scene->material(hit->material);
	CHECK(material.type() == Material::Type::Glossy);
	CHECK(material.roughness() == doctest::Approx(0.25f));
	CHECK(material.color().g == doctest::Approx(0.7f));
}

TEST_CASE("scene file: a plastic material with a roughness")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"toy": {"type": "plastic", "color": [0.8, 0.1, 0.1], "roughness": 0.15}},
		"spheres": [{"center": [0, 0, 3], "radius": 1, "material": "toy"}])"));
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	const Material &material = loaded.scene->material(hit->material);
	CHECK(material.type() == Material::Type::Plastic);
	CHECK(material.roughness() == doctest::Approx(0.15f));
	CHECK(material.color().r == doctest::Approx(0.8f));
}

TEST_CASE("scene file: a plastic material needs a roughness above 0 and at most 1")
{
	CHECK_THROWS_AS(parse(scene(R"(
		"materials": {"toy": {"type": "plastic", "color": [0.8, 0.1, 0.1]}})")),
					std::runtime_error);
	CHECK_THROWS_AS(parse(scene(R"(
		"materials": {"toy": {"type": "plastic", "color": [0.8, 0.1, 0.1], "roughness": 0}})")),
					std::runtime_error);
}

TEST_CASE("scene file: a sphere and a triangle mesh, with materials by name")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"red": {"type": "diffuse", "color": [0.7, 0.1, 0.1]}, "mirror": {"type": "mirror", "color": [1, 1, 1]}},
		"spheres": [{"center": [0, 0, 3], "radius": 1, "material": "mirror"}],
		"meshes": [{"triangles": [[[-5, -1, 0], [5, -1, 0], [0, -1, 10]]], "material": "red"}])"));

	// A ray straight at the sphere hits the mirror; one aimed down hits the floor triangle
	// (diffuse).
	auto sphereHit = loaded.scene->intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(sphereHit.has_value());
	CHECK(sphereHit->t == doctest::Approx(2.f));
	CHECK(loaded.scene->material(sphereHit->material).type() == Material::Type::Mirror);
	auto floorHit = loaded.scene->intersect(Ray(Vec3f(0.f, 0.f, 2.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(floorHit.has_value());
	CHECK(floorHit->t == doctest::Approx(1.f));
	CHECK(loaded.scene->material(floorHit->material).type() == Material::Type::Diffuse);
	CHECK(loaded.scene->material(floorHit->material).color().r == doctest::Approx(0.7f));
}

TEST_CASE("scene file: scale and translate apply to a mesh")
{
	LoadedScene loaded = parse(scene(R"(
		"materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}},
		"meshes": [{"triangles": [[[-1, 0, 0], [1, 0, 0], [0, 0, 1]]], "material": "m", "scale": [2, 1, 2], "translate": [0, 5, 0]}])"));
	// The triangle now spans x in [-2, 2] at y = 5.
	auto hit = loaded.scene->intersect(Ray(Vec3f(1.5f, 0.f, 0.1f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(5.f));
	CHECK_FALSE(
		loaded.scene->intersect(Ray(Vec3f(2.5f, 0.f, 0.1f), Vec3f(0.f, 1.f, 0.f))).has_value());
}

TEST_CASE("scene file: an OBJ mesh, found relative to the base directory")
{
	const std::filesystem::path dir = std::filesystem::temp_directory_path() / "pt_scene_file_test";
	std::filesystem::create_directories(dir);
	{
		std::ofstream obj(dir / "quad.obj");
		obj << "v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nf 1 2 3 4\n";
	}
	LoadedScene loaded = parse(
		scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"obj": "quad.obj", "material": "m", "translate": [0, 2, 0], "scale": 2}])"),
		dir.string());
	auto hit = loaded.scene->intersect(Ray(Vec3f(1.5f, 0.f, 1.5f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f));
	std::filesystem::remove_all(dir);
}

namespace
{
// Loads a scene whose one mesh is `obj` (OBJ text, written to a file) with the mesh options
// `options` (JSON members, or "").
LoadedScene objScene(const std::string &obj, const std::string &options)
{
	// A directory per scene: ctest runs the test cases in parallel.
	const std::filesystem::path dir =
		std::filesystem::temp_directory_path() /
		("pt_scene_file_test_" + std::to_string(std::hash<std::string>()(obj + options)));
	std::filesystem::create_directories(dir);
	{
		std::ofstream file(dir / "mesh.obj");
		file << obj;
	}
	LoadedScene loaded = parse(
		scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"obj": "mesh.obj", "material": "m")" +
			(options.empty() ? "" : ", " + options) + "}]"),
		dir.string());
	std::filesystem::remove_all(dir);
	return loaded;
}

// A roof: two triangles meeting at a ridge along the z axis, sloping down to x = -1 and x = 1,
// facing up (+y). Seen from above, the left slope's normal leans to -x, the right one's to +x.
const char *const kRoof = "v -1 0 -1\nv 0 1 -1\nv 0 1 1\nv -1 0 1\nv 1 0 -1\nv 1 0 1\n"
						  "f 1 4 3 2\nf 2 3 6 5\n";

std::optional<Intersection> hitFromAbove(const LoadedScene &loaded, float x)
{
	return loaded.scene->intersect(Ray(Vec3f(x, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
}
} // namespace

TEST_CASE("scene file: an OBJ's vertex normals and texture coordinates shade the mesh")
{
	// One quad in y = 0 with normals leaning +x and -x at its two sides, and texture coordinates.
	const LoadedScene loaded =
		objScene("v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nvn -1 1 0\nvn 1 1 0\n"
				 "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf 1/1/1 4/4/1 3/3/2 2/2/2\n",
				 "");
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.5f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(hit);
	// Three quarters of the way from the -x side to the +x side.
	const Normal3f expected = glm::normalize(Vec3f(0.25f * -1.f + 0.75f * 1.f, 1.f, 0.f));
	CHECK(hit->shadingNormal.x == doctest::Approx(expected.x));
	CHECK(hit->shadingNormal.y == doctest::Approx(expected.y));
	CHECK(hit->normal.y == doctest::Approx(1.f));
	CHECK(hit->uv.x == doctest::Approx(0.75f));
	CHECK(hit->uv.y == doctest::Approx(0.5f));
}

TEST_CASE("scene file: a scaled mesh's normals are scaled inversely")
{
	// A normal leaning 45 degrees towards +x on a mesh stretched 2x along x leans less: (1/2, 1).
	const LoadedScene loaded =
		objScene("v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nvn 1 1 0\nf 1//1 4//1 3//1 2//1\n",
				 R"("scale": [2, 1, 1])");
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(hit);
	const Normal3f expected = glm::normalize(Vec3f(0.5f, 1.f, 0.f));
	CHECK(hit->shadingNormal.x == doctest::Approx(expected.x));
	CHECK(hit->shadingNormal.y == doctest::Approx(expected.y));
}

TEST_CASE("scene file: smooth meshes average the normals at shared vertices")
{
	// Flat, each slope has its own normal right up to the ridge.
	const LoadedScene flat = objScene(kRoof, "");
	const auto left = hitFromAbove(flat, -0.01f);
	REQUIRE(left);
	CHECK(left->shadingNormal == left->normal);
	CHECK(left->shadingNormal.x == doctest::Approx(-std::sqrt(0.5f)));

	// Smooth, the normal at the ridge is the average of the two: straight up, and it turns
	// gradually towards each slope's own at the eaves, where no other face shares the vertices.
	const LoadedScene smooth = objScene(kRoof, R"("smooth": true)");
	const auto nearRidge = hitFromAbove(smooth, -0.01f);
	REQUIRE(nearRidge);
	CHECK(std::fabs(nearRidge->shadingNormal.x) < 0.02f);
	CHECK(nearRidge->normal.x == doctest::Approx(-std::sqrt(0.5f))); // geometry unchanged
	const auto midSlope = hitFromAbove(smooth, -0.5f);
	REQUIRE(midSlope);
	const Normal3f expected =
		glm::normalize(0.5f * Vec3f(0.f, 1.f, 0.f) + 0.5f * glm::normalize(Vec3f(-1.f, 1.f, 0.f)));
	CHECK(midSlope->shadingNormal.x == doctest::Approx(expected.x).epsilon(1e-3));
}

TEST_CASE("scene file: an OBJ's own normals win over smooth, and bad options are errors")
{
	const LoadedScene loaded =
		objScene("v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nvn 1 1 0\nf 1//1 4//1 3//1 2//1\n",
				 R"("smooth": true)");
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(hit);
	CHECK(hit->shadingNormal.x == doctest::Approx(std::sqrt(0.5f)));

	const std::string tri =
		R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"material": "m", "triangles": [[[0, 0, 0], [1, 0, 0], [0, 1, 0]]])";
	CHECK(mentions(errorOf(scene(tri + R"(, "smooth": 1}])")), "meshes[0].smooth: expected true"));
	CHECK_NOTHROW(parse(scene(tri + R"(, "smooth": true}])")));
}

TEST_CASE("scene file: a mesh flattened by a zero scale keeps normals out of its plane")
{
	// Normals leaning towards +x, on a quad in y = 0 squashed to nothing along y: what is left of
	// them points straight up, out of the plane, and the mesh loads as before.
	const LoadedScene loaded =
		objScene("v -1 0 -1\nv 1 0 -1\nv 1 0 1\nv -1 0 1\nvn 1 1 0\nf 1//1 4//1 3//1 2//1\n",
				 R"("scale": [0.5, 0, 1])");
	const auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, -1.f, 0.f)));
	REQUIRE(hit);
	CHECK(hit->shadingNormal.y == doctest::Approx(1.f));
	// A normal with nothing left after the scale ((1, 0, 0), squashed along y and z) falls back
	// to the face's.
	CHECK_NOTHROW(objScene("v -1 0 -1\nv 1 0 -1\nv 1 0 1\nvn 1 0 0\nf 1//1 3//1 2//1\n",
						   R"("scale": [1, 0, 0])"));
}

namespace
{
// Writes a two-quad OBJ (quad "left" at x in [-3, -1], quad "right" at x in [1, 3], both at z = 5,
// seen from -z) and returns the directory. `usemtl` lines can be left out through the arguments.
std::filesystem::path writeTwoQuadObj(const std::string &name, const std::string &beforeLeft,
									  const std::string &beforeRight)
{
	const std::filesystem::path dir =
		std::filesystem::temp_directory_path() / ("pt_scene_file_test_" + name);
	std::filesystem::create_directories(dir);
	std::ofstream obj(dir / "two.obj");
	obj << "v -3 -1 5\nv -1 -1 5\nv -1 1 5\nv -3 1 5\nv 1 -1 5\nv 3 -1 5\nv 3 1 5\nv 1 1 5\n";
	obj << beforeLeft << "f 1 2 3 4\n" << beforeRight << "f 5 6 7 8\n";
	return dir;
}

const char *const kTwoMaterials =
	R"("materials": {"red": {"type": "diffuse", "color": [1, 0, 0]}, "green": {"type": "diffuse", "color": [0, 1, 0]}, "grey": {"type": "diffuse", "color": [0.5, 0.5, 0.5]}})";

std::string meshScene(const std::string &mesh)
{
	return scene(std::string(kTwoMaterials) + R"(, "meshes": [)" + mesh + "]");
}

float redOf(const LoadedScene &loaded, float x)
{
	auto hit = loaded.scene->intersect(Ray(Vec3f(x, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	return loaded.scene->material(hit->material).color().r;
}
} // namespace

TEST_CASE("scene file: OBJ materials map to scene materials by name")
{
	const auto dir = writeTwoQuadObj("map", "usemtl left_wall\n", "usemtl right_wall\n");
	LoadedScene loaded = parse(
		meshScene(
			R"({"obj": "two.obj", "materials": {"left_wall": "red", "right_wall": "green"}})"),
		dir.string());
	CHECK(redOf(loaded, -2.f) == 1.f);
	CHECK(redOf(loaded, 2.f) == 0.f);
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: the default material covers faces that are not mapped")
{
	const auto dir = writeTwoQuadObj("default", "usemtl left_wall\n", "usemtl other\n");
	LoadedScene loaded = parse(
		meshScene(R"({"obj": "two.obj", "material": "grey", "materials": {"left_wall": "red"}})"),
		dir.string());
	CHECK(redOf(loaded, -2.f) == 1.f); // mapped
	CHECK(redOf(loaded, 2.f) == 0.5f); // "other" is not mapped: the default
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: faces before any usemtl take the default material")
{
	const auto dir = writeTwoQuadObj("nofirst", "", "usemtl right_wall\n");
	LoadedScene loaded = parse(
		meshScene(
			R"({"obj": "two.obj", "material": "grey", "materials": {"right_wall": "green"}})"),
		dir.string());
	CHECK(redOf(loaded, -2.f) == 0.5f);
	CHECK(redOf(loaded, 2.f) == 0.f);
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: an OBJ without usemtl works as before, with a single material")
{
	const auto dir = writeTwoQuadObj("plain", "", "");
	LoadedScene loaded = parse(meshScene(R"({"obj": "two.obj", "material": "red"})"), dir.string());
	CHECK(redOf(loaded, -2.f) == 1.f);
	CHECK(redOf(loaded, 2.f) == 1.f);
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: OBJ material problems are errors that say what to fix")
{
	const auto dir = writeTwoQuadObj("errors", "usemtl left_wall\n", "usemtl right_wall\n");
	const auto errorIn = [&](const std::string &mesh) {
		try
		{
			parse(meshScene(mesh), dir.string());
		}
		catch (const std::runtime_error &e)
		{
			return std::string(e.what());
		}
		return std::string();
	};
	// A name with no mapping and no default.
	CHECK(mentions(errorIn(R"({"obj": "two.obj", "materials": {"left_wall": "red"}})"),
				   "\"right_wall\" is not in \"materials\""));
	// A mapping for a name the OBJ does not use: lists the ones it does.
	const std::string unused =
		errorIn(R"({"obj": "two.obj", "materials": {"left_wal": "red", "right_wall": "green"}})");
	CHECK(mentions(unused, "no material named \"left_wal\""));
	CHECK(mentions(unused, "left_wall, right_wall"));
	// A mapping to a scene material that does not exist.
	CHECK(mentions(
		errorIn(R"({"obj": "two.obj", "materials": {"left_wall": "nope", "right_wall": "red"}})"),
		"unknown material \"nope\""));
	// "materials" only makes sense for an OBJ.
	CHECK(mentions(
		errorIn(R"({"triangles": [[[0, 0, 1], [1, 0, 1], [0, 1, 1]]], "materials": {"a": "red"}})"),
		"only a mesh from an \"obj\""));
	// Inline triangles still need "material".
	CHECK(mentions(errorIn(R"({"triangles": [[[0, 0, 1], [1, 0, 1], [0, 1, 1]]]})"),
				   "missing \"material\""));
	std::filesystem::remove_all(dir);

	const auto noUsemtl = writeTwoQuadObj("nousemtl", "", "");
	try
	{
		parse(meshScene(R"({"obj": "two.obj"})"), noUsemtl.string());
		FAIL("expected an exception");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(mentions(e.what(), "before any usemtl"));
	}
	std::filesystem::remove_all(noUsemtl);
}

TEST_CASE("scene file: a mapping for a usemtl that no face uses is rejected")
{
	const auto dir = writeTwoQuadObj("ghost", "usemtl left_wall\n", "usemtl right_wall\n");
	{
		std::ofstream obj(dir / "two.obj", std::ios::app);
		obj << "usemtl ghost\n"; // after the last face: no triangle has this material
	}
	try
	{
		parse(
			meshScene(
				R"({"obj": "two.obj", "materials": {"left_wall": "red", "right_wall": "green", "ghost": "grey"}})"),
			dir.string());
		FAIL("expected an exception");
	}
	catch (const std::runtime_error &e)
	{
		CHECK(mentions(e.what(), "no material named \"ghost\""));
	}
	std::filesystem::remove_all(dir);
}

TEST_CASE("scene file: an area light of the old form says what to write instead")
{
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"lights": [{"type": "area", "emission": [1, 1, 1], "triangles": []}]})"),
				   "a mesh whose material has an \"emission\""));
}

TEST_CASE("scene file: glass and thin glass, with an index of refraction")
{
	LoadedScene loaded = parse(scene(R"("materials": {
		"a-water": {"type": "glass", "color": [1, 1, 1], "ior": 1.33},
		"b-plain": {"type": "glass", "color": [1, 1, 1]},
		"c-pane": {"type": "thin-glass", "color": [1, 1, 1]}},
		"spheres": [{"center": [0, 0, 0], "radius": 1, "material": "a-water"},
					{"center": [3, 0, 0], "radius": 1, "material": "b-plain"},
					{"center": [6, 0, 0], "radius": 1, "material": "c-pane"}])"));
	const auto &materials = loaded.scene->arrays().materials;
	REQUIRE(materials.size() == 3); // in the order of their names
	CHECK(materials[0].type() == Material::Type::Glass);
	CHECK(materials[0].ior() == doctest::Approx(1.33f));
	CHECK(materials[1].ior() == 1.5f); // the default
	CHECK(materials[2].type() == Material::Type::ThinGlass);
	CHECK(materials[2].ior() == 1.5f);

	const auto material = [](const std::string &body) {
		return scene(R"("materials": {"m": )" + body + "}");
	};
	// Only glass has an IOR, whatever the other type.
	for (const std::string type : {"diffuse", "mirror"})
	{
		const std::string error =
			errorOf(material(R"({"type": ")" + type + R"(", "color": [1, 1, 1], "ior": 1.3})"));
		CHECK(mentions(error, "materials.m.ior"));
	}
	CHECK(mentions(
		errorOf(material(R"({"type": "glossy", "color": [1, 1, 1], "roughness": 0.5, "ior": 2})")),
		"materials.m.ior"));
	// Out of range: the error says where.
	const std::string low =
		errorOf(material(R"({"type": "glass", "color": [1, 1, 1], "ior": 0.5})"));
	CHECK(mentions(low, "materials.m.ior"));
	CHECK(mentions(low, "[1, 4]"));
	CHECK(mentions(errorOf(material(R"({"type": "thin-glass", "color": [1, 1, 1], "ior": 5})")),
				   "materials.m.ior"));
	CHECK(mentions(errorOf(material(R"({"type": "glas", "color": [1, 1, 1]})")), "thin-glass"));
}

TEST_CASE("scene file: a sun has a direction towards it, an irradiance and a colour")
{
	LoadedScene loaded = parse(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"lights": [{"type": "sun", "direction": [0, 3, 4], "irradiance": 5}]})");
	REQUIRE(loaded.scene->numberOfLights() == 1);
	const PointLight &sun = loaded.scene->arrays().pointLights[0];
	CHECK(sun.distant == 1u);
	CHECK(sun.position.x == doctest::Approx(0.f)); // normalised
	CHECK(sun.position.y == doctest::Approx(0.6f));
	CHECK(sun.position.z == doctest::Approx(0.8f));
	CHECK(sun.intensity == 5.f);
	CHECK(sun.color.r == 1.f); // white unless given

	const std::string camera = R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"lights": [)";
	CHECK(
		mentions(errorOf(camera + R"({"type": "sun", "direction": [0, 0, 0], "irradiance": 5}]})"),
				 "must not be zero"));
	CHECK(mentions(
		errorOf(camera + R"({"type": "sun", "direction": [0, 1e20, 0], "irradiance": 5}]})"),
		"finite length"));
	CHECK(
		mentions(errorOf(camera + R"({"type": "sun", "direction": [0, 1, 0], "irradiance": 0}]})"),
				 "must be positive"));
	CHECK(mentions(
		errorOf(
			camera +
			R"({"type": "sun", "direction": [0, 1, 0], "irradiance": 1, "position": [0, 1, 0]}]})"),
		"position"));
}

TEST_CASE("scene file: a sky has a horizon and a zenith colour, and is not a light")
{
	LoadedScene loaded = parse(scene(R"("sky": {"horizon": [1, 0.5, 0.25], "zenith": [0, 0, 1]})"));
	const Sky &sky = loaded.scene->arrays().sky;
	CHECK(sky.horizon.g == 0.5f);
	CHECK(sky.zenith.b == 1.f);
	CHECK(loaded.scene->numberOfLights() == 1); // the point light only

	CHECK(parse(scene("")).scene->arrays().sky.zenith.b == 0.f); // no sky: black
	CHECK(mentions(errorOf(scene(R"("sky": {"horizon": [1, 1, 1]})")), "zenith"));
	CHECK(mentions(
		errorOf(scene(R"("sky": {"horizon": [1, 1, 1], "zenith": [1, 1, 1], "sun": 1})")), "sun"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"sky": {"horizon": [1, 1, 1], "zenith": [1, 1, 1]}})"),
				   "at least one light"));
}

TEST_CASE("scene file: a mesh with an emitting material is a light that rays can hit")
{
	LoadedScene loaded = parse(R"({
		"camera": {"position": [0, 0, -5], "target": [0, 0, 0]},
		"materials": {"lamp": {"type": "diffuse", "color": [1, 1, 1], "emission": [3, 3, 3]}},
		"meshes": [{"material": "lamp", "triangles": [[[-1, 4, -1], [1, 4, -1], [0, 4, 1]]]}]})");
	REQUIRE(loaded.scene->numberOfLights() == 1);
	auto hit = loaded.scene->intersect(Ray(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(4.f));
	CHECK(hit->emission.r == doctest::Approx(3.f));
}

TEST_CASE("scene file: bad or unsupported emission is reported")
{
	const std::string camera = R"("camera": {"position": [0, 0, -5], "target": [0, 0, 0]})";
	CHECK(mentions(errorOf("{" + camera + R"(,
		"materials": {"lamp": {"type": "diffuse", "color": [1, 1, 1], "emission": [-1, 0, 0]}}})"),
				   "materials.lamp.emission"));
	CHECK(mentions(errorOf("{" + camera + R"(,
		"materials": {"lamp": {"type": "diffuse", "color": [1, 1, 1], "emission": [1, 1, 1]}},
		"spheres": [{"center": [0, 0, 0], "radius": 1, "material": "lamp"}]})"),
				   "emitting sphere is not supported"));
	// A material that emits nothing does not make a light.
	CHECK(mentions(errorOf("{" + camera + R"(,
		"materials": {"off": {"type": "diffuse", "color": [1, 1, 1], "emission": [0, 0, 0]}},
		"meshes": [{"material": "off", "triangles": [[[-1, 4, -1], [1, 4, -1], [0, 4, 1]]]}]})"),
				   "at least one light"));
}

TEST_CASE("scene file: problems are reported with the place in the file")
{
	CHECK(mentions(errorOf("{"), "invalid JSON"));
	CHECK(mentions(errorOf("[]"), "expected an object"));
	CHECK(mentions(errorOf(R"({"lights": []})"), "missing \"camera\""));
	CHECK(mentions(errorOf(scene(R"("sphers": [])")), "unknown key \"sphers\""));
	CHECK(mentions(
		errorOf(scene(R"("spheres": [{"center": [0, 0, 0], "radius": 1, "material": "nope"}])")),
		"unknown material \"nope\""));
	CHECK(
		mentions(errorOf(scene(R"("spheres": [{"center": [0, 0], "radius": 1, "material": "m"}])")),
				 "spheres[0].center"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"type": "shiny", "color": [1, 1, 1]}})")),
				   "unknown material type \"shiny\""));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"type": 3, "color": [1, 1, 1]}})")),
				   "materials.m.type"));
	CHECK(mentions(errorOf(scene(R"("materials": {"m": {"color": [1, 1, 1]}})")),
				   "missing \"type\""));
	CHECK(mentions(
		errorOf(scene(R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1], "kd": 1}})")),
		"unknown key \"kd\"")); // the diffuse/mirror blend is gone
	CHECK(
		mentions(errorOf(scene(R"("materials": {"m": {"type": "diffuse", "color": [-1, 1, 1]}})")),
				 "must not be negative"));
	CHECK(
		mentions(errorOf(scene(
					 R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1], "gloss": 1}})")),
				 "unknown key \"gloss\""));
	CHECK(mentions(
		errorOf(scene(R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1], "n": 1}})")),
		"unknown key \"n\"")); // the old Phong exponent is gone
	CHECK(mentions(
		errorOf(scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "spheres": [{"center": [0, 0, 0], "radius": -1, "material": "m"}])")),
		"spheres[0]"));
	CHECK(mentions(
		errorOf(scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"material": "m"}])")),
		"exactly one of"));
	CHECK(mentions(
		errorOf(scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"triangles": [], "material": "m"}])")),
		"no triangles"));
	CHECK(mentions(
		errorOf(scene(
			R"("materials": {"m": {"type": "diffuse", "color": [1, 1, 1]}}, "meshes": [{"obj": "missing.obj", "material": "m"}])")),
		"missing.obj"));
	CHECK(mentions(
		errorOf(R"({"camera": {"position": [0, 0, 0], "target": [0, 0, 0]}, "lights": []})"),
		"must differ"));
	CHECK(mentions(
		errorOf(
			R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0], "fov": 0}, "lights": []})"),
		"camera.fov"));
	CHECK(mentions(errorOf(R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]}})"),
				   "at least one light"));
	CHECK(mentions(
		errorOf(
			R"({"camera": {"position": [0, 0, -5], "target": [0, 0, 0]}, "lights": [{"type": "spot"}]})"),
		"unknown light type"));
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

TEST_CASE("scene file: the sunlit room's times of day differ only in the sun and the sky")
{
	// They are copies of sunlit-room.json with the "sky" line and the sun's line changed; a change
	// to the room has to go into all three.
	const auto lines = [](const char *name) {
		std::ifstream file(std::string(PT_SCENES_DIR) + "/" + name + ".json");
		std::vector<std::string> result;
		for (std::string line; std::getline(file, line);)
		{
			result.push_back(line);
		}
		return result;
	};
	const std::vector<std::string> noon = lines("sunlit-room");
	REQUIRE(noon.size() > 10);
	for (const char *name : {"sunlit-room-morning", "sunlit-room-sunset"})
	{
		CAPTURE(name);
		const std::vector<std::string> other = lines(name);
		REQUIRE(other.size() == noon.size());
		int differing = 0;
		for (std::size_t i = 0; i < noon.size(); ++i)
		{
			if (other[i] != noon[i])
			{
				CAPTURE(other[i]);
				CHECK((other[i].find("\"sky\"") != std::string::npos ||
					   other[i].find("\"type\": \"sun\"") != std::string::npos));
				++differing;
			}
		}
		CHECK(differing == 2);
	}
}

TEST_CASE("scene file: the shipped scenes load")
{
	for (const char *name :
		 {"cornell", "cornell-mirror-spheres", "cornell-glass", "cornell-teapot", "cornell-glossy",
		  "cornell-plastic", "sunlit-room", "sunlit-room-morning", "sunlit-room-sunset"})
	{
		CAPTURE(name);
		LoadedScene loaded = loadSceneFile(std::string(PT_SCENES_DIR) + "/" + name + ".json");
		CHECK(loaded.scene->numberOfLights() == 1);
		// Looking at the middle of the back wall from the camera, something is hit.
		Camera camera = loaded.camera.makeCamera(16, 16);
		CHECK(loaded.scene->intersect(camera.generateRay(8.f, 8.f)).has_value());
	}
}

TEST_CASE("scene file: in the shipped scenes the camera sees the whole light panel")
{
	// The light panel spans x 213..343, z 227..332 just below the ceiling (y 548.8). If it lies in
	// the ceiling plane, rounding decides which of the two a ray hits, and parts of the light show
	// as ceiling. Aim from the camera at a grid of points on the panel, a little inside its edges.
	for (const char *name : {"cornell", "cornell-mirror-spheres", "cornell-glass", "cornell-teapot",
							 "cornell-glossy", "cornell-plastic"})
	{
		CAPTURE(name);
		LoadedScene loaded = loadSceneFile(std::string(PT_SCENES_DIR) + "/" + name + ".json");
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

TEST_CASE(
	"scene file: the teapot scene loads its OBJ and a ray hits the teapot before the back wall")
{
	LoadedScene loaded = loadSceneFile(std::string(PT_SCENES_DIR) + "/cornell-teapot.json");
	// Straight at the middle of the teapot body, whose front is near z = 185 (t about 985); the
	// back wall is at z = 559.2.
	std::optional<Intersection> hit =
		loaded.scene->intersect(Ray(Point3f(278, 60, -800), Vec3f(0, 0, 1)));
	REQUIRE(hit.has_value());
	CHECK(hit->t > 900.0f);
	CHECK(hit->t < 1100.0f);
}

TEST_CASE("scene file: the glossy Cornell scene has glossy objects and renders finite values")
{
	LoadedScene loaded = loadSceneFile(std::string(PT_SCENES_DIR) + "/cornell-glossy.json");
	const Point3f eye(278.f, 273.f, -800.f);
	// Aimed at the teapot body and at the centres of the two spheres.
	for (const Point3f &target :
		 {Point3f(278.f, 60.f, 330.f), Point3f(100.f, 55.f, 140.f), Point3f(450.f, 55.f, 140.f)})
	{
		const auto hit = loaded.scene->intersect(Ray(eye, target - eye));
		REQUIRE(hit.has_value());
		CHECK(loaded.scene->material(hit->material).type() == Material::Type::Glossy);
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

TEST_CASE("scene file: the plastic Cornell scene has plastic objects and renders finite values")
{
	LoadedScene loaded = loadSceneFile(std::string(PT_SCENES_DIR) + "/cornell-plastic.json");
	const Point3f eye(278.f, 273.f, -800.f);
	// Aimed at the teapot body and at the centres of the two spheres.
	for (const Point3f &target :
		 {Point3f(278.f, 60.f, 330.f), Point3f(100.f, 55.f, 140.f), Point3f(450.f, 55.f, 140.f)})
	{
		const auto hit = loaded.scene->intersect(Ray(eye, target - eye));
		REQUIRE(hit.has_value());
		CHECK(loaded.scene->material(hit->material).type() == Material::Type::Plastic);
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

namespace
{
// A scene with these materials, next to a 2 x 1 texture "tex.bmp" (red, blue), in a directory
// of its own; or the error loading it gave.
std::string loadTextured(const std::string &materials, LoadedScene *loaded)
{
	const std::filesystem::path dir =
		std::filesystem::temp_directory_path() /
		("pt_scene_file_test_" + std::to_string(std::hash<std::string>()(materials)));
	std::filesystem::create_directories(dir);
	Image image(2, 1);
	image.set(0, 0, Color(1.f, 0.f, 0.f));
	image.set(1, 0, Color(0.f, 0.f, 1.f));
	{
		std::ofstream file(dir / "tex.bmp", std::ios::binary);
		encodeBmp(image, file);
	}
	std::string error;
	try
	{
		*loaded = parse(scene(R"("materials": )" + materials), dir.string());
	}
	catch (const std::runtime_error &e)
	{
		error = e.what();
	}
	std::filesystem::remove_all(dir);
	return error;
}
} // namespace

TEST_CASE("scene file: a material's texture is read relative to the scene file, once per file")
{
	LoadedScene loaded;
	REQUIRE(loadTextured(R"({"a": {"type": "diffuse", "texture": "tex.bmp"},
		"b": {"type": "plastic", "color": [0.5, 0.5, 0.5], "roughness": 0.3, "texture": "./tex.bmp"},
		"c": {"type": "diffuse", "color": [0.5, 0.5, 0.5]}})",
						 &loaded)
				.empty());
	const Scene &scene = *loaded.scene;
	// One texture for both materials; the colour defaults to white with a texture.
	CHECK(scene.arrays().textures.size() == 1);
	const Material &a = scene.material(0);
	const Material &b = scene.material(1);
	CHECK(a.texture() == 0);
	CHECK(a.color().r == 1.f);
	CHECK(b.texture() == 0);
	CHECK(b.color().r == 0.5f);
	CHECK(scene.material(2).texture() == kNoTexture);
	const Color left = textureColorInScene(scene.arrays(), 0, TexCoord(0.25f, 0.5f));
	CHECK(left.r == doctest::Approx(1.f));
	CHECK(left.b == doctest::Approx(0.f));
}

TEST_CASE("scene file: bad textures are errors that say where")
{
	LoadedScene loaded;
	CHECK(mentions(loadTextured(R"({"m": {"type": "diffuse", "texture": "missing.png"}})", &loaded),
				   "materials.m.texture: cannot read the image"));
	CHECK(mentions(loadTextured(R"({"m": {"type": "diffuse", "texture": 3}})", &loaded),
				   "materials.m.texture: expected a file name"));
	CHECK(mentions(
		loadTextured(R"({"m": {"type": "glass", "color": [1, 1, 1], "texture": "tex.bmp"}})",
					 &loaded),
		"materials.m.texture: glass cannot have a texture"));
	// Without a texture, the colour is still required.
	CHECK(mentions(loadTextured(R"({"m": {"type": "diffuse"}})", &loaded), "materials.m"));
}

#include <doctest/doctest.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "gltf.h"
#include "image.h"
#include "scene_file.h"
#include "shaders.h"

namespace
{
std::string base64(const std::string &bytes)
{
	static const char *const kDigits =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	std::size_t i = 0;
	for (; i + 2 < bytes.size(); i += 3)
	{
		const auto n = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << 16u |
					   static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i + 1])) << 8u |
					   static_cast<unsigned char>(bytes[i + 2]);
		out += {kDigits[n >> 18u], kDigits[(n >> 12u) & 63u], kDigits[(n >> 6u) & 63u],
				kDigits[n & 63u]};
	}
	if (i + 1 == bytes.size())
	{
		const auto n = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << 16u;
		out += {kDigits[n >> 18u], kDigits[(n >> 12u) & 63u], '=', '='};
	}
	else if (i + 2 == bytes.size())
	{
		const auto n = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << 16u |
					   static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i + 1])) << 8u;
		out += {kDigits[n >> 18u], kDigits[(n >> 12u) & 63u], kDigits[(n >> 6u) & 63u], '='};
	}
	return out;
}

// One square of two triangles in the xy plane, x and y in [-1, 1], facing +z, with normals
// leaning towards +x and texture coordinates (glTF's: v down) from (0, 0) at the top left. Its
// data is a base64 buffer in the file; `nodes`, `materials` and `extra` (more top-level members)
// are glTF JSON. Node 0's mesh is the square, with material 0 if there is one.
struct Square
{
	std::string nodes = R"([{"mesh": 0}])";
	std::string materials;
	std::string extra;
	bool normals = true;
	bool uvs = true;

	std::string json() const
	{
		const std::vector<float> positions{-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
		const float s = std::sqrt(0.5f);
		const std::vector<float> normalData{s, 0, s, s, 0, s, s, 0, s, s, 0, s};
		const std::vector<float> uvData{0, 1, 1, 1, 1, 0, 0, 0};
		const std::vector<std::uint16_t> indices{0, 1, 2, 0, 2, 3};
		std::string bytes;
		const auto append = [&](const void *data, std::size_t size) {
			bytes.append(static_cast<const char *>(data), size);
		};
		append(positions.data(), positions.size() * 4);
		append(normalData.data(), normalData.size() * 4);
		append(uvData.data(), uvData.size() * 4);
		append(indices.data(), indices.size() * 2);

		std::string attributes = R"("POSITION": 0)";
		if (normals)
		{
			attributes += R"(, "NORMAL": 1)";
		}
		if (uvs)
		{
			attributes += R"(, "TEXCOORD_0": 2)";
		}
		const std::string material = materials.empty() ? "" : R"(, "material": 0)";
		return std::string(
				   R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],)") +
			   R"("nodes": )" + nodes + "," + R"("meshes": [{"primitives": [{"attributes": {)" +
			   attributes + R"(}, "indices": 3)" + material + "}]}]," +
			   R"("buffers": [{"byteLength": )" + std::to_string(bytes.size()) +
			   R"(, "uri": "data:application/octet-stream;base64,)" + base64(bytes) + R"("}],)" +
			   R"("bufferViews": [{"buffer": 0, "byteOffset": 0, "byteLength": 48},)" +
			   R"({"buffer": 0, "byteOffset": 48, "byteLength": 48},)" +
			   R"({"buffer": 0, "byteOffset": 96, "byteLength": 32},)" +
			   R"({"buffer": 0, "byteOffset": 128, "byteLength": 12}],)" + R"("accessors": [)" +
			   R"({"bufferView": 0, "componentType": 5126, "count": 4, "type": "VEC3", "min": [-1, -1, 0], "max": [1, 1, 0]},)" +
			   R"({"bufferView": 1, "componentType": 5126, "count": 4, "type": "VEC3"},)" +
			   R"({"bufferView": 2, "componentType": 5126, "count": 4, "type": "VEC2"},)" +
			   R"({"bufferView": 3, "componentType": 5123, "count": 6, "type": "SCALAR"}])" +
			   (materials.empty() ? "" : R"(, "materials": )" + materials) +
			   (extra.empty() ? "" : ", " + extra) + "}";
	}
};

// A directory of its own per test (ctest runs them in parallel), removed at the end.
struct TempDir
{
	std::filesystem::path path;

	explicit TempDir(const std::string &key)
		: path(std::filesystem::temp_directory_path() /
			   ("pt_gltf_test_" + std::to_string(std::hash<std::string>()(key))))
	{
		std::filesystem::create_directories(path);
	}
	TempDir(const TempDir &) = delete;
	TempDir &operator=(const TempDir &) = delete;
	~TempDir()
	{
		std::error_code ignored;
		std::filesystem::remove_all(path, ignored);
	}

	std::string write(const std::string &name, const std::string &contents) const
	{
		std::ofstream(path / name, std::ios::binary) << contents;
		return (path / name).string();
	}
};

LoadedScene load(const Square &square)
{
	const std::string json = square.json();
	const TempDir dir(json);
	return loadSceneFile(dir.write("scene.gltf", json));
}

std::string errorOf(const std::string &path)
{
	try
	{
		loadGltfFile(path);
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

const Ray kDown(Point3f(0.25f, 0.5f, 5.f), Vec3f(0.f, 0.f, -1.f)); // onto the square
} // namespace

TEST_CASE(
	"gltf: a mesh is placed by its node's transform, with its normals and texture coordinates")
{
	Square square;
	// Moved 10 along x, and stretched to twice its width: a stretched normal leans less.
	square.nodes = R"([{"mesh": 0, "translation": [10, 0, 0], "scale": [2, 1, 1]}])";
	const LoadedScene loaded = load(square);
	const Scene &scene = *loaded.scene;
	CHECK(scene.arrays().triangles.size() == 2);
	CHECK_FALSE(scene.intersect(kDown));
	// World x = 10 + 2 * local x, so x = 10.5 is local x = 0.25.
	const auto hit = scene.intersect(Ray(Point3f(10.5f, 0.5f, 5.f), Vec3f(0.f, 0.f, -1.f)));
	REQUIRE(hit);
	// The normal (1, 0, 1) through the inverse transpose of the scale: (1/2, 0, 1).
	const Normal3f expected = glm::normalize(Normal3f(0.5f, 0.f, 1.f));
	CHECK(hit->shadingNormal.x == doctest::Approx(expected.x));
	CHECK(hit->shadingNormal.z == doctest::Approx(expected.z));
	// Local (0.25, 0.5): u = (0.25 + 1) / 2, and glTF's v = (1 - 0.5) / 2 down from the top, so
	// v = 0.75 up from the bottom.
	CHECK(hit->uv.x == doctest::Approx(0.625f));
	CHECK(hit->uv.y == doctest::Approx(0.75f));
}

TEST_CASE("gltf: a mirroring transform keeps each triangle facing the way it did")
{
	// The square faces +z. Mirrored along x, its corners run the other way round, which would
	// turn its winding, and with it the side an emitting surface shines from, to -z.
	Square square;
	square.nodes = R"([{"mesh": 0, "scale": [-1, 1, 1]}])";
	const LoadedScene loaded = load(square);
	for (const Triangle &triangle : loaded.scene->arrays().triangles)
	{
		CHECK(triangle.normal().z == doctest::Approx(1.f));
	}
}

TEST_CASE("gltf: materials map onto the nearest type")
{
	// One square per material.
	struct Case
	{
		const char *material;
		Material::Type type;
		float roughness;
		float ior;
	};
	const Case cases[] = {
		{R"({"pbrMetallicRoughness": {"metallicFactor": 1, "roughnessFactor": 0.3}})",
		 Material::Type::Glossy, 0.3f, 1.5f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 1, "roughnessFactor": 0}})",
		 Material::Type::Mirror, 0.f, 1.5f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0, "roughnessFactor": 0.4}})",
		 Material::Type::Plastic, 0.4f, 1.5f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0}, "extensions": {"KHR_materials_specular": {"specularFactor": 0}}})",
		 Material::Type::Diffuse, 0.f, 1.5f},
		{R"({"extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_ior": {"ior": 1.33}}})",
		 Material::Type::ThinGlass, 0.f, 1.33f},
		{R"({"extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_volume": {"thicknessFactor": 0.1}}})",
		 Material::Type::Glass, 0.f, 1.5f},
	};
	for (const Case &c : cases)
	{
		CAPTURE(c.material);
		Square square;
		square.materials = std::string("[") + c.material + "]";
		const LoadedScene loaded = load(square);
		const Material &m = loaded.scene->material(0);
		CHECK(m.type() == c.type);
		CHECK(m.roughness() == doctest::Approx(c.roughness));
		if (c.type == Material::Type::Glass || c.type == Material::Type::ThinGlass)
		{
			CHECK(m.ior() == doctest::Approx(c.ior));
		}
	}
}

TEST_CASE("gltf: base colour, emission, and the default material")
{
	Square square;
	square.materials =
		R"([{"pbrMetallicRoughness": {"baseColorFactor": [0.5, 0.25, 1, 1], "metallicFactor": 0},)"
		R"( "emissiveFactor": [1, 0.5, 0], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 4}}}])";
	const LoadedScene loaded = load(square);
	const Material &m = loaded.scene->material(0);
	CHECK(m.color().r == 0.5f);
	CHECK(m.color().g == 0.25f);
	CHECK(m.emission().r == doctest::Approx(4.f));
	CHECK(m.emission().g == doctest::Approx(2.f));
	// The square emits, so it is a light, and there is no default sky.
	CHECK(loaded.scene->numberOfLights() == 1);
	CHECK(loaded.scene->arrays().sky.horizon.r == 0.f);

	// Without a material: glTF's default, white metal of roughness 1; and with no light at all,
	// a uniform white sky.
	const LoadedScene plain = load(Square());
	CHECK(plain.scene->material(0).type() == Material::Type::Glossy);
	CHECK(plain.scene->material(0).roughness() == 1.f);
	CHECK(plain.scene->numberOfLights() == 0);
	CHECK(plain.scene->arrays().sky.horizon.r == 1.f);
	CHECK(plain.scene->arrays().sky.zenith.g == 1.f);
}

TEST_CASE("gltf: a base colour texture from a file next to the scene, or embedded")
{
	// A 2 x 1 image, red and blue, as a BMP: once as a file and once as a data URI.
	Image image(2, 1);
	image.set(0, 0, Color(1.f, 0.f, 0.f));
	image.set(1, 0, Color(0.f, 0.f, 1.f));
	std::ostringstream bmp;
	encodeBmp(image, bmp);
	for (const std::string &uri :
		 {std::string("tex%20ture.bmp"), "data:image/bmp;base64," + base64(bmp.str())})
	{
		CAPTURE(uri.substr(0, 20));
		Square square;
		square.materials =
			R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0}}])";
		square.extra = R"("textures": [{"source": 0}], "images": [{"uri": ")" + uri + R"("}])";
		const std::string json = square.json();
		const TempDir dir(json);
		dir.write("tex ture.bmp", bmp.str()); // the file's name has a space: %20 in the URI
		const LoadedScene loaded = loadSceneFile(dir.write("scene.gltf", json));
		const Scene &scene = *loaded.scene;
		REQUIRE(scene.material(0).texture() == 0);
		const Color left = textureColorInScene(scene.arrays(), 0, TexCoord(0.25f, 0.5f));
		CHECK(left.r == doctest::Approx(1.f));
		CHECK(left.b == doctest::Approx(0.f));
	}
}

TEST_CASE("gltf: the camera comes from its node, or is placed to see the whole scene")
{
	Square square;
	// A camera 5 along +z (a glTF camera looks down its -z), with a 60 degree field of view.
	square.nodes = R"([{"mesh": 0, "children": [1]}, {"camera": 0, "translation": [0, 0, 5]}])";
	square.extra =
		R"("cameras": [{"type": "perspective", "perspective": {"yfov": 1.0471976, "znear": 0.1}}])";
	const LoadedScene loaded = load(square);
	CHECK(loaded.camera.position.z == doctest::Approx(5.f));
	CHECK(loaded.camera.target.z == doctest::Approx(4.f));
	CHECK(loaded.camera.fov == doctest::Approx(60.f));

	// Without one, the camera looks at the middle of the scene, from far enough to see it all.
	const LoadedScene framed = load(Square());
	CHECK(framed.camera.target.x == doctest::Approx(0.f));
	CHECK(framed.camera.target.y == doctest::Approx(0.f));
	const Camera camera = framed.camera.makeCamera(64, 64);
	CHECK(framed.scene->intersect(camera.generateRay(32.f, 32.f)));
}

TEST_CASE("gltf: point and directional lights, placed by their nodes")
{
	Square square;
	// A point light at (1, 2, 3), and a directional light turned to shine straight down: a
	// rotation of -90 degrees about x takes its -z to -y, so the sun is straight up.
	square.nodes =
		R"([{"mesh": 0}, {"extensions": {"KHR_lights_punctual": {"light": 0}}, "translation": [1, 2, 3]},)"
		R"( {"extensions": {"KHR_lights_punctual": {"light": 1}}, "rotation": [-0.7071068, 0, 0, 0.7071068]}])";
	square.extra =
		R"("extensionsUsed": ["KHR_lights_punctual"], "extensions": {"KHR_lights_punctual": {"lights": [)"
		R"({"type": "point", "intensity": 20, "color": [1, 0.5, 0.5]}, {"type": "directional", "intensity": 3}]}})";
	// Every node in the scene, not only node 0.
	const std::string json = square.json();
	std::string withAll = json;
	const std::string nodes0 = R"("scenes": [{"nodes": [0]}])";
	withAll.replace(withAll.find(nodes0), nodes0.size(), R"("scenes": [{"nodes": [0, 1, 2]}])");
	const TempDir dir(withAll);
	const LoadedScene loaded = loadSceneFile(dir.write("scene.gltf", withAll));
	const auto &lights = loaded.scene->arrays().pointLights;
	REQUIRE(lights.size() == 2);
	CHECK(lights[0].position.x == doctest::Approx(1.f));
	CHECK(lights[0].position.z == doctest::Approx(3.f));
	CHECK(lights[0].intensity == 20.f);
	CHECK(lights[0].color.g == 0.5f);
	CHECK(lights[0].distant == 0);
	CHECK(lights[1].distant == 1);
	CHECK(lights[1].intensity == 3.f);
	CHECK(lights[1].position.y == doctest::Approx(1.f)); // towards the sun: straight up
	CHECK(loaded.scene->arrays().sky.horizon.r == 0.f);	 // lights, so no default sky
}

TEST_CASE("gltf: errors name the file")
{
	const TempDir dir("errors");
	CHECK(mentions(errorOf((dir.path / "missing.gltf").string()), "missing.gltf: file not found"));
	CHECK(mentions(errorOf(dir.write("bad.gltf", R"({"asset": {"version": "2.0"}, oops})")),
				   "bad.gltf: invalid JSON"));
	CHECK(mentions(errorOf(dir.write("short.gltf", "{")), "short.gltf: not a glTF file"));
	std::string noTriangles = Square().json();
	const std::string attributes = R"("indices": 3)";
	noTriangles.replace(noTriangles.find(attributes), attributes.size(),
						R"("indices": 3, "mode": 1)"); // lines
	CHECK(mentions(errorOf(dir.write("lines.gltf", noTriangles)), "the scene has no triangles"));
	Square textured;
	textured.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
	textured.extra = R"("textures": [{"source": 0}], "images": [{"uri": "nowhere.png"}])";
	CHECK(mentions(errorOf(dir.write("textured.gltf", textured.json())), "nowhere.png"));
}

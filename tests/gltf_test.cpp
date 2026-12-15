#include <doctest/doctest.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "gltf.h"
#include "gltf_extras.h"
#include "image.h"
#include "scene_file.h"
#include "shaders.h"
#include "test_hdr.h"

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
	int mode = 4; // triangles; 5 is a strip, 6 a fan
	std::vector<std::uint16_t> indices{0, 1, 2, 0, 2, 3};
	bool secondUvs = false;	   // TEXCOORD_1, (0.75, 0.5) at every corner
	bool sparseCorner = false; // positions sparse: corner 2 moved from (1, 1) to (3, 3)

	std::string json() const
	{
		std::string bytes;
		std::string views;
		std::string accessors;
		int viewCount = 0;
		int accessorCount = 0;
		// Appends data as a buffer view (4-byte aligned) and returns its index.
		const auto view = [&](const void *data, std::size_t size) {
			const int index = viewCount++;
			views += std::string(views.empty() ? "" : ",") + R"({"buffer": 0, "byteOffset": )" +
					 std::to_string(bytes.size()) + R"(, "byteLength": )" + std::to_string(size) +
					 "}";
			bytes.append(static_cast<const char *>(data), size);
			bytes.append((4 - size % 4) % 4, '\0');
			return index;
		};
		const auto accessor = [&](const std::string &json) {
			const int index = accessorCount++;
			accessors += (accessors.empty() ? "" : ",") + json;
			return index;
		};
		const auto floats = [&](const std::vector<float> &v) {
			return view(v.data(), v.size() * sizeof(float));
		};

		const float s = std::sqrt(0.5f);
		std::string positions = R"({"bufferView": )" +
								std::to_string(floats({-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0})) +
								R"(, "componentType": 5126, "count": 4, "type": "VEC3")";
		if (sparseCorner)
		{
			const std::vector<std::uint16_t> which{2};
			const int indexView = view(which.data(), 2);
			const int valueView = floats({3, 3, 0});
			positions += R"(, "sparse": {"count": 1, "indices": {"bufferView": )" +
						 std::to_string(indexView) +
						 R"(, "componentType": 5123}, "values": {"bufferView": )" +
						 std::to_string(valueView) + "}}";
		}
		std::string attributes =
			R"("POSITION": )" +
			std::to_string(accessor(positions + R"(, "min": [-1, -1, 0], "max": )" +
									(sparseCorner ? "[3, 3, 0]}" : "[1, 1, 0]}")));
		const auto vectors = [&](const std::vector<float> &v, const char *type, int count) {
			return std::to_string(accessor(R"({"bufferView": )" + std::to_string(floats(v)) +
										   R"(, "componentType": 5126, "count": )" +
										   std::to_string(count) + R"(, "type": ")" + type +
										   "\"}"));
		};
		if (normals)
		{
			attributes +=
				R"(, "NORMAL": )" + vectors({s, 0, s, s, 0, s, s, 0, s, s, 0, s}, "VEC3", 4);
		}
		if (uvs)
		{
			attributes += R"(, "TEXCOORD_0": )" + vectors({0, 1, 1, 1, 1, 0, 0, 0}, "VEC2", 4);
		}
		if (secondUvs)
		{
			attributes += R"(, "TEXCOORD_1": )" +
						  vectors({0.75f, 0.5f, 0.75f, 0.5f, 0.75f, 0.5f, 0.75f, 0.5f}, "VEC2", 4);
		}
		const int indexAccessor = accessor(
			R"({"bufferView": )" + std::to_string(view(indices.data(), indices.size() * 2)) +
			R"(, "componentType": 5123, "count": )" + std::to_string(indices.size()) +
			R"(, "type": "SCALAR"})");
		const std::string material = materials.empty() ? "" : R"(, "material": 0)";
		return std::string(
				   R"({"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}],)") +
			   R"("nodes": )" + nodes + "," + R"("meshes": [{"primitives": [{"attributes": {)" +
			   attributes + R"(}, "mode": )" + std::to_string(mode) + R"(, "indices": )" +
			   std::to_string(indexAccessor) + material + "}]}]," +
			   R"("buffers": [{"byteLength": )" + std::to_string(bytes.size()) +
			   R"(, "uri": "data:application/octet-stream;base64,)" + base64(bytes) + R"("}],)" +
			   R"("bufferViews": [)" + views + "]," + R"("accessors": [)" + accessors + "]" +
			   (materials.empty() ? "" : R"(, "materials": )" + materials) +
			   (extra.empty() ? "" : ", " + extra) + "}";
	}
};

// A directory of its own per test (ctest runs them in parallel), removed at the end.
struct TempDir
{
	std::filesystem::path path;

	// ctest runs each test case in a process of its own, and several load the same scene: the
	// name has a random part as well as the key's hash.
	explicit TempDir(const std::string &key)
		: path(std::filesystem::temp_directory_path() /
			   ("pt_gltf_test_" + std::to_string(std::hash<std::string>()(key)) + "_" +
				std::to_string(std::random_device()()) + "_" + std::to_string(counter()++)))
	{
		std::filesystem::create_directories(path);
	}
	static unsigned &counter()
	{
		static unsigned count = 0;
		return count;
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

TEST_CASE("gltf: metallic-roughness materials are standard, with a specular weight; glass is glass")
{
	// One square per material.
	struct Case
	{
		const char *material;
		Material::Type type;
		float metallic;
		float roughness;
		float ior;
		float specular = 1.f;
	};
	const Case cases[] = {
		{R"({"pbrMetallicRoughness": {"metallicFactor": 1, "roughnessFactor": 0.3}})",
		 Material::Type::Standard, 1.f, 0.3f, 0.f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0.25, "roughnessFactor": 0}})",
		 Material::Type::Standard, 0.25f, 0.f, 0.f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 1, "roughnessFactor": 0}})",
		 Material::Type::Standard, 1.f, 0.f, 0.f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0, "roughnessFactor": 0.4}})",
		 Material::Type::Standard, 0.f, 0.4f, 0.f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0}, "extensions": {"KHR_materials_specular": {"specularFactor": 0}}})",
		 Material::Type::Standard, 0.f, 1.f, 0.f, 0.f},
		{R"({"pbrMetallicRoughness": {"metallicFactor": 0.5}, "extensions": {"KHR_materials_specular": {"specularFactor": 0.3}}})",
		 Material::Type::Standard, 0.5f, 1.f, 0.f, 0.3f},
		{R"({"extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_ior": {"ior": 1.33}}})",
		 Material::Type::ThinGlass, 0.f, 0.f, 1.33f},
		{R"({"extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_volume": {"thicknessFactor": 0.1}}})",
		 Material::Type::Glass, 0.f, 1.f, 1.5f},
		{R"({"pbrMetallicRoughness": {"roughnessFactor": 0.4}, "extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}, "KHR_materials_volume": {"thicknessFactor": 0.1}}})",
		 Material::Type::Glass, 0.f, 0.4f, 1.5f},
		// A pane is always smooth, whatever its roughness.
		{R"({"pbrMetallicRoughness": {"roughnessFactor": 0.4}, "extensions": {"KHR_materials_transmission": {"transmissionFactor": 1}}})",
		 Material::Type::ThinGlass, 0.f, 0.f, 1.5f},
	};
	for (const Case &c : cases)
	{
		CAPTURE(c.material);
		Square square;
		square.materials = std::string("[") + c.material + "]";
		const LoadedScene loaded = load(square);
		const Material &m = loaded.scene->material(0);
		CHECK(m.type() == c.type);
		CHECK(m.metallic() == doctest::Approx(c.metallic));
		CHECK(m.roughness() == doctest::Approx(c.roughness));
		if (c.type == Material::Type::Glass || c.type == Material::Type::ThinGlass)
		{
			CHECK(m.ior() == doctest::Approx(c.ior));
		}
		else
		{
			CHECK(m.specular() == doctest::Approx(c.specular));
		}
	}
}

TEST_CASE("gltf: KHR_materials_diffuse_transmission lets a standard material's diffuse light "
		  "through")
{
	struct Case
	{
		const char *extensions;
		float transmission;
		Color color;
	};
	const Case cases[] = {
		{R"({"KHR_materials_diffuse_transmission": {"diffuseTransmissionFactor": 0.4, "diffuseTransmissionColorFactor": [1, 0.5, 0.25]}})",
		 0.4f, Color(1.f, 0.5f, 0.25f)},
		// The extension's defaults, and no extension: nothing let through, white.
		{R"({"KHR_materials_diffuse_transmission": {}})", 0.f, Color(1.f, 1.f, 1.f)},
		{"{}", 0.f, Color(1.f, 1.f, 1.f)},
	};
	for (const Case &c : cases)
	{
		CAPTURE(c.extensions);
		Square square;
		square.materials =
			std::string(R"([{"pbrMetallicRoughness": {"metallicFactor": 0}, "extensions": )") +
			c.extensions + "}]";
		const LoadedScene loaded = load(square);
		const Material &m = loaded.scene->material(0);
		CHECK(m.type() == Material::Type::Standard);
		CHECK(m.diffuseTransmission() == doctest::Approx(c.transmission));
		CHECK(m.diffuseTransmissionColor().r == doctest::Approx(c.color.r));
		CHECK(m.diffuseTransmissionColor().g == doctest::Approx(c.color.g));
		CHECK(m.diffuseTransmissionColor().b == doctest::Approx(c.color.b));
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
	CHECK(plain.scene->material(0).type() == Material::Type::Standard);
	CHECK(plain.scene->material(0).metallic() == 1.f);
	CHECK(plain.scene->material(0).roughness() == 1.f);
	CHECK(plain.scene->numberOfLights() == 0);
	CHECK(plain.scene->arrays().sky.horizon.r == 1.f);
	CHECK(plain.scene->arrays().sky.zenith.g == 1.f);
}

TEST_CASE("gltf: a base colour texture from a file next to the scene, or embedded")
{
	// A 2 x 1 image, red and blue, as a PNG: once as a file and once as a data URI.
	Image image(2, 1);
	image.set(0, 0, Color(1.f, 0.f, 0.f));
	image.set(1, 0, Color(0.f, 0.f, 1.f));
	std::ostringstream bmp;
	encodePng(image, bmp);
	std::string unpadded = base64(bmp.str());
	unpadded.erase(unpadded.find_last_not_of('=') + 1);
	REQUIRE(unpadded.size() % 4 != 0); // the test is only worth something if padding was cut
	for (const std::string &uri :
		 {std::string("tex%20ture.png"), "data:image/png;base64," + base64(bmp.str()),
		  "data:image/png;base64," + unpadded})
	{
		CAPTURE(uri.substr(0, 20));
		Square square;
		square.materials =
			R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0}}])";
		square.extra = R"("textures": [{"source": 0}], "images": [{"uri": ")" + uri + R"("}])";
		const std::string json = square.json();
		const TempDir dir(json);
		dir.write("tex ture.png", bmp.str()); // the file's name has a space: %20 in the URI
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
	// Only glTF: any other file is an error that says what a scene is.
	CHECK(mentions(errorOf(dir.write("old.json", "{}")), "old.json: not a glTF file"));
	CHECK(mentions(errorOf(dir.write("bad.gltf", R"({"asset": {"version": "2.0"}, oops})")),
				   "bad.gltf: invalid JSON"));
	CHECK(mentions(errorOf(dir.write("short.gltf", "{")), "short.gltf: not a glTF file"));
	Square lines;
	lines.mode = 1;
	CHECK(mentions(errorOf(dir.write("lines.gltf", lines.json())), "the scene has no triangles"));
	// A compressed mesh cannot be read without its extension: an error, not an empty scene.
	Square draco;
	draco.extra = R"("extensionsUsed": ["KHR_draco_mesh_compression"], )"
				  R"("extensionsRequired": ["KHR_draco_mesh_compression"])";
	CHECK(mentions(errorOf(dir.write("draco.gltf", draco.json())),
				   "needs the glTF extension KHR_draco_mesh_compression"));
	Square textured;
	textured.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
	textured.extra = R"("textures": [{"source": 0}], "images": [{"uri": "nowhere.png"}])";
	CHECK(mentions(errorOf(dir.write("textured.gltf", textured.json())), "nowhere.png"));
}

TEST_CASE("gltf: triangle strips and fans, and sparse accessors")
{
	// The square's corners as a fan (0, 1, 2, 3) and as a strip (0, 1, 3, 2): two triangles
	// either way, both facing +z, covering the square.
	Square fan;
	fan.mode = 6;
	fan.indices = {0, 1, 2, 3};
	Square strip;
	strip.mode = 5;
	strip.indices = {0, 1, 3, 2};
	for (const Square *square : {&fan, &strip})
	{
		CAPTURE(square->mode);
		const LoadedScene loaded = load(*square);
		const auto &triangles = loaded.scene->arrays().triangles;
		REQUIRE(triangles.size() == 2);
		for (const Triangle &triangle : triangles)
		{
			CHECK(triangle.normal().z == doctest::Approx(1.f));
		}
		CHECK(loaded.scene->intersect(Ray(Point3f(0.8f, -0.5f, 5.f), Vec3f(0.f, 0.f, -1.f))));
		CHECK(loaded.scene->intersect(Ray(Point3f(-0.8f, 0.5f, 5.f), Vec3f(0.f, 0.f, -1.f))));
	}

	// Positions whose corner 2 is replaced by sparse data, at (3, 3): (1.2, 1.4) is then inside.
	Square sparse;
	sparse.sparseCorner = true;
	const LoadedScene loaded = load(sparse);
	CHECK(loaded.scene->intersect(Ray(Point3f(1.2f, 1.4f, 5.f), Vec3f(0.f, 0.f, -1.f))));
}

TEST_CASE("gltf: a metallic-roughness texture varies them across the surface; specular-glossiness")
{
	// A 2 x 1 texture: green is roughness, blue is metalness, and the factors multiply them.
	// Left: green 128 of 255, blue 0, a dielectric; right: green 0, blue 1, a smooth metal. The
	// values are plain numbers, not sRGB colour (which would make 128 about 0.22). encodePng
	// gamma-encodes, so the left texel is given as the colour whose byte is 128.
	Image image(2, 1);
	image.set(0, 0, Color(0.f, std::pow(128.f / 255.f, 2.2f), 0.f));
	image.set(1, 0, Color(0.f, 0.f, 1.f));
	std::ostringstream bmp;
	encodePng(image, bmp);
	Square square;
	square.materials =
		R"([{"pbrMetallicRoughness": {"metallicRoughnessTexture": {"index": 0}, "roughnessFactor": 0.5}}])";
	square.extra = R"("textures": [{"source": 0}], "images": [{"uri": "data:image/png;base64,)" +
				   base64(bmp.str()) + R"("}])";
	const LoadedScene loaded = load(square);
	const Scene &scene = *loaded.scene;
	REQUIRE(scene.material(0).metallicRoughness() == 0);
	const Material left = materialAtInScene(scene.arrays(), 0, TexCoord(0.25f, 0.5f));
	CHECK(left.roughness() == doctest::Approx(0.5f * 128.f / 255.f));
	CHECK(left.metallic() == doctest::Approx(0.f));
	const Material right = materialAtInScene(scene.arrays(), 0, TexCoord(0.75f, 0.5f));
	CHECK(right.roughness() == doctest::Approx(0.f));
	CHECK(right.metallic() == doctest::Approx(1.f));
	// Its mipmaps average the values as numbers too: the 1 x 1 level after the two texels has green
	// 64, half of 128 (as sRGB colour, the mean of 0.22 and 0 in linear light would be about 92).
	REQUIRE(scene.arrays().textures[0].levels == 2);
	CHECK(((scene.arrays().texels[2] >> 8u) & 0xffu) == 64u);
	// The same image as a base colour as well: a second texture, whose mipmaps average colour.
	Square both;
	both.materials =
		R"([{"pbrMetallicRoughness": {"metallicRoughnessTexture": {"index": 0}, "baseColorTexture": {"index": 0}}}])";
	both.extra = square.extra;
	const LoadedScene bothLoaded = load(both);
	CHECK(bothLoaded.scene->arrays().textures.size() == 2);
	CHECK(bothLoaded.scene->material(0).texture() !=
		  bothLoaded.scene->material(0).metallicRoughness());

	// An emissive texture: details that glow. It multiplies the emission, and unlike a surface that
	// glows all over it leaves the studio sky on.
	Square glowing;
	glowing.materials = R"([{"emissiveFactor": [1, 1, 1], "emissiveTexture": {"index": 0}}])";
	glowing.extra = square.extra;
	const LoadedScene glowingLoaded = load(glowing);
	CHECK(glowingLoaded.scene->material(0).emissiveMap() == 0);
	CHECK(glowingLoaded.scene->material(0).emission().g == 1.f);
	CHECK(glowingLoaded.scene->arrays().sky.horizon.r == 1.f);

	// A light that gives no light, or a lamp with no area, does not take the sky away.
	Square dark;
	dark.extra =
		R"("extensionsUsed": ["KHR_lights_punctual"], "extensions": {"KHR_lights_punctual": {"lights": [{"type": "point", "intensity": 0}]}})";
	dark.nodes = R"([{"mesh": 0}, {"extensions": {"KHR_lights_punctual": {"light": 0}}}])";
	std::string darkJson = dark.json();
	const std::string node0 = R"("scenes": [{"nodes": [0]}])";
	darkJson.replace(darkJson.find(node0), node0.size(), R"("scenes": [{"nodes": [0, 1]}])");
	TempDir darkDir("dark");
	CHECK(loadSceneFile(darkDir.write("dark.gltf", darkJson)).scene->arrays().sky.horizon.r == 1.f);
	Square flatLamp;
	flatLamp.materials = R"([{"emissiveFactor": [1, 1, 1]}])";
	flatLamp.indices = {0, 0, 1, 0, 0, 2};
	CHECK(load(flatLamp).scene->arrays().sky.horizon.r == 1.f);

	// A normal map, with its scale.
	Square bumpy;
	bumpy.materials = R"([{"normalTexture": {"index": 0, "scale": 0.5}}])";
	bumpy.extra = square.extra;
	const LoadedScene bumpyLoaded = load(bumpy);
	CHECK(bumpyLoaded.scene->material(0).normalMap() == 0);
	CHECK(bumpyLoaded.scene->material(0).normalScale() == 0.5f);

	Square old;
	old.materials =
		R"([{"extensions": {"KHR_materials_pbrSpecularGlossiness": {"diffuseFactor": [0.2, 0.4, 0.6, 1], "glossinessFactor": 0.75}}}])";
	const LoadedScene oldLoaded = load(old);
	const Material &m = oldLoaded.scene->material(0);
	CHECK(m.type() == Material::Type::Standard);
	CHECK(m.metallic() == 0.f);
	CHECK(m.color().r == doctest::Approx(0.2f));
	CHECK(m.roughness() == doctest::Approx(0.25f));
}

TEST_CASE("gltf: a base colour texture is placed by the texture coordinates it names")
{
	// texCoord 1: every corner's TEXCOORD_1 is (0.75, 0.5), which is (0.75, 0.5) here too after
	// turning v round.
	Square square;
	square.secondUvs = true;
	square.materials =
		R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0, "texCoord": 1}, "metallicFactor": 0}}])";
	Image image(1, 1);
	image.set(0, 0, Color(1.f, 1.f, 1.f));
	std::ostringstream bmp;
	encodePng(image, bmp);
	square.extra = R"("textures": [{"source": 0}], "images": [{"uri": "data:image/png;base64,)" +
				   base64(bmp.str()) + R"("}])";
	const LoadedScene loaded = load(square);
	const auto hit = loaded.scene->intersect(kDown);
	REQUIRE(hit);
	CHECK(hit->uv.x == doctest::Approx(0.75f));
	CHECK(hit->uv.y == doctest::Approx(0.5f));

	// Without a base colour texture, the set the metallic-roughness texture names, and the set a
	// specular-glossiness diffuse texture names.
	for (
		const char *materials :
		{R"([{"pbrMetallicRoughness": {"metallicRoughnessTexture": {"index": 0, "texCoord": 1}}}])",
		 R"([{"extensions": {"KHR_materials_pbrSpecularGlossiness": {"diffuseTexture": {"index": 0, "texCoord": 1}}}}])"})
	{
		CAPTURE(materials);
		Square other;
		other.secondUvs = true;
		other.materials = materials;
		other.extra = square.extra;
		const LoadedScene otherLoaded = load(other);
		const auto otherHit = otherLoaded.scene->intersect(kDown);
		REQUIRE(otherHit);
		CHECK(otherHit->uv.x == doctest::Approx(0.75f));
	}
}

TEST_CASE("gltf: base64 sizes, with and without padding")
{
	CHECK(base64DecodedSize("") == 0);
	CHECK(base64DecodedSize("QQ==") == 1);
	CHECK(base64DecodedSize("QQ") == 1);
	CHECK(base64DecodedSize("QUI=") == 2);
	CHECK(base64DecodedSize("QUI") == 2);
	CHECK(base64DecodedSize("QUJD") == 3);
	CHECK(base64DecodedSize("QUJDRA") == 4);
}

TEST_CASE("gltf extras: arrays of numbers by their path of keys")
{
	const char *json =
		R"({"a": 1, "sky": {"x": [true], "horizon": [0.5, 1e2, -3], "n": {"q": [1]}},)"
		R"( "target": [1, 2, 3], "text": ["1"]})";
	CHECK(extrasNumbers(json, {"sky", "horizon"}) == std::vector<double>{0.5, 100.0, -3.0});
	CHECK(extrasNumbers(json, {"target"}) == std::vector<double>{1.0, 2.0, 3.0});
	CHECK(extrasNumbers(json, {"sky", "n", "q"}) == std::vector<double>{1.0});
	CHECK(extrasNumbers(json, {"sky", "x"}).empty());	   // not numbers
	CHECK(extrasNumbers(json, {"text"}).empty());		   // strings
	CHECK(extrasNumbers(json, {"a"}).empty());			   // not an array
	CHECK(extrasNumbers(json, {"sky", "zenith"}).empty()); // missing
	CHECK(extrasNumbers(json, {"zenith", "sky"}).empty());
	CHECK(extrasNumbers("[1, 2]", {"sky"}).empty());
	CHECK(extrasNumbers("{not json", {"sky"}).empty());
	CHECK(extrasNumbers(nullptr, {"sky"}).empty());
	CHECK(extrasNumbers(R"({"e": []})", {"e"}).empty());
	// JSON's numbers only: not hexadecimal, a leading zero or a bare dot.
	CHECK(extrasNumbers(R"({"e": [-0.5e3, 0, 1E+2]})", {"e"}) ==
		  std::vector<double>{-500.0, 0.0, 100.0});
	CHECK(extrasNumbers(R"({"e": [0x10]})", {"e"}).empty());
	CHECK(extrasNumbers(R"({"e": [00.5]})", {"e"}).empty());
	CHECK(extrasNumbers(R"({"e": [.5]})", {"e"}).empty());
	CHECK(extrasHas(json, {"sky", "x"}));
	CHECK_FALSE(extrasHas(json, {"sky", "zenith"}));
	// Values before the wanted key, nested, are skipped whole. (Skipping does not recurse into
	// them, but a test cannot show that: nesting deep enough to overflow a stack takes jsmn, and
	// cgltf reading the whole file, quadratic time.)
	const int depth = 2000;
	const std::string deep = R"({"a": )" + std::string(depth, '[') + std::string(depth, ']') +
							 R"(, "b": {"c": "d"}, "target": [4]})";
	CHECK(extrasNumbers(deep.c_str(), {"target"}) == std::vector<double>{4.0});
}

TEST_CASE("gltf: an environment map from extras, relative to the file, with intensity and rotation")
{
	Square square;
	const std::string scene0 = R"("scenes": [{"nodes": [0]}])";
	const auto withExtras = [&](const std::string &extras) {
		std::string json = square.json();
		json.replace(json.find(scene0), scene0.size(),
					 R"("scenes": [{"nodes": [0], "extras": )" + extras + "}]");
		return json;
	};
	TempDir dir("environment");
	std::filesystem::create_directories(dir.path / "maps");
	dir.write("maps/sky.hdr", hdrFile(2, 1, {1, 1, 1, 2, 2, 2}));

	const LoadedScene loaded = loadSceneFile(dir.write(
		"scene.gltf",
		withExtras(
			R"({"environment": {"image": "maps/sky.hdr", "intensity": 2.5, "rotation": -30}})")));
	const Environment &map = loaded.scene->environment();
	CHECK(map.width == 2);
	CHECK(map.height == 1);
	CHECK(map.intensity == 2.5f);
	CHECK(map.rotation == -30.f);
	// The map lights the model: no studio sky is added.
	CHECK(loaded.scene->arrays().sky.horizon.r == 0.f);

	// Intensity and rotation are optional.
	const LoadedScene plain = loadSceneFile(
		dir.write("plain.gltf", withExtras(R"({"environment": {"image": "maps/sky.hdr"}})")));
	CHECK(plain.scene->environment().intensity == 1.f);
	CHECK(plain.scene->environment().rotation == 0.f);

	// The command line's map replaces the file's, whose image is then not read (here it is
	// missing); the file's intensity and rotation stay unless the command line gives others.
	const std::string missing = dir.write(
		"missing.gltf",
		withExtras(R"({"environment": {"image": "gone.hdr", "intensity": 4, "rotation": 10}})"));
	CHECK(mentions(errorOf(missing), "gone.hdr"));
	const LoadedScene replaced =
		loadSceneFile(missing, {(dir.path / "maps/sky.hdr").string(), std::nullopt, std::nullopt});
	CHECK(replaced.scene->environment().width == 2);
	CHECK(replaced.scene->environment().intensity == 4.f);
	CHECK(replaced.scene->environment().rotation == 10.f);
	const LoadedScene brighter =
		loadSceneFile(missing, {(dir.path / "maps/sky.hdr").string(), 0.5f, std::nullopt});
	CHECK(brighter.scene->environment().intensity == 0.5f);
	CHECK(brighter.scene->environment().rotation == 10.f);

	// Errors name what is wrong: no image, a missing file, a bad intensity or rotation.
	for (const auto &entry :
		 {std::pair<const char *, const char *>{R"({"environment": {}})", "extras.environment"},
		  {R"({"environment": {"image": "nope.hdr"}})", "nope.hdr"},
		  {R"({"environment": {"image": "maps/sky.hdr", "intensity": -1}})", "intensity"},
		  {R"({"environment": {"image": "maps/sky.hdr", "intensity": "a lot"}})", "intensity"},
		  {R"({"environment": {"image": "maps/sky.hdr", "rotation": [90]}})", "rotation"},
		  // Finite, but no float: it would turn every sky-lit pixel NaN.
		  {R"({"environment": {"image": "maps/sky.hdr", "rotation": 1e300}})", "rotation"}})
	{
		const char *extras = entry.first; // not a structured binding: CAPTURE needs C++20 for one
		const char *expected = entry.second;
		CAPTURE(extras);
		CHECK(mentions(errorOf(dir.write("bad.gltf", withExtras(extras))), expected));
	}
}

TEST_CASE("gltf: a sky and a camera target from extras")
{
	// The camera at (0, 0, 5) looking down -z, orbiting (0, 0, 1).
	Square square;
	square.nodes =
		R"([{"mesh": 0}, {"camera": 0, "translation": [0, 0, 5], "extras": {"target": [0, 0, 1]}}])";
	square.extra =
		R"("cameras": [{"type": "perspective", "perspective": {"yfov": 0.5, "znear": 0.1}}])";
	std::string json = square.json();
	const std::string scene0 = R"("scenes": [{"nodes": [0]}])";
	json.replace(
		json.find(scene0), scene0.size(),
		R"("scenes": [{"nodes": [0, 1], "extras": {"sky": {"horizon": [0.25, 0.5, 1], "zenith": [0, 0, 0.5]}}}])");
	TempDir dir("extras");
	const LoadedScene loaded = loadSceneFile(dir.write("scene.gltf", json));
	const Sky &sky = loaded.scene->arrays().sky;
	CHECK(sky.horizon.r == 0.25f);
	CHECK(sky.horizon.b == 1.f);
	CHECK(sky.zenith.b == 0.5f);
	CHECK(loaded.camera.target.z == doctest::Approx(1.f));
	CHECK(loaded.camera.position.z == doctest::Approx(5.f));

	// A black sky is no sky, even in a file with no lights: it is said explicitly.
	std::string black = square.json();
	black.replace(
		black.find(scene0), scene0.size(),
		R"("scenes": [{"nodes": [0], "extras": {"sky": {"horizon": [0, 0, 0], "zenith": [0, 0, 0]}}}])");
	CHECK(loadSceneFile(dir.write("black.gltf", black)).scene->arrays().sky.horizon.r == 0.f);

	// A malformed sky is an error, not ignored: colours as strings, or misspelled keys.
	for (const char *sky : {R"({"horizon": "blue", "zenith": [0, 0, 1]})",
							R"({"horizn": [0, 0, 1], "zenit": [0, 0, 1]})"})
	{
		CAPTURE(sky);
		std::string bad = square.json();
		bad.replace(bad.find(scene0), scene0.size(),
					std::string(R"("scenes": [{"nodes": [0], "extras": {"sky": )") + sky + "}}]");
		CHECK(mentions(errorOf(dir.write("bad.gltf", bad)), "extras.sky"));
	}

	// The target only says how far ahead the orbit point is: the node's rotation keeps the view.
	// Off the view's axis, it is moved onto it; behind the camera, it is one unit ahead.
	for (const auto &entry :
		 {std::pair<const char *, float>{"[3, 0, 1]", 1.f}, {"[0, 0, 10]", 4.f}})
	{
		const char *target = entry.first; // not a structured binding: CAPTURE needs C++20 for one
		const float expectedZ = entry.second;
		CAPTURE(target);
		Square aside = square;
		aside.nodes =
			std::string(
				R"([{"mesh": 0}, {"camera": 0, "translation": [0, 0, 5], "extras": {"target": )") +
			target + "}}]";
		std::string asideJson = aside.json();
		asideJson.replace(asideJson.find(scene0), scene0.size(),
						  R"("scenes": [{"nodes": [0, 1]}])");
		const LoadedScene asideLoaded = loadSceneFile(dir.write("aside.gltf", asideJson));
		CHECK(asideLoaded.camera.target.x == doctest::Approx(0.f));
		CHECK(asideLoaded.camera.target.z == doctest::Approx(expectedZ));
	}

	// A sky that is not three numbers is an error that says where.
	std::string broken = square.json();
	broken.replace(
		broken.find(scene0), scene0.size(),
		R"("scenes": [{"nodes": [0], "extras": {"sky": {"horizon": [1, 1], "zenith": [0, 0, 0]}}}])");
	CHECK(mentions(errorOf(dir.write("broken.gltf", broken)), "extras.sky"));
}

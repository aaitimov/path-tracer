#include "scene_file.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <optional>
#include <stdexcept>
#include <nlohmann/json.hpp>
#include "light.h"
#include "obj.h"

using nlohmann::json;

Camera CameraSettings::makeCamera(unsigned width, unsigned height) const
{
	return Camera(position, target, up, fov, width, height);
}

namespace
{
/* Raised with a message that already names the place in the file. */
[[noreturn]] void fail(const std::string &where, const std::string &message)
{
	throw std::runtime_error(where + ": " + message);
}

const json &member(const json &object, const char *key, const std::string &where)
{
	const auto it = object.find(key);
	if (it == object.end())
	{
		fail(where, std::string("missing \"") + key + "\"");
	}
	return *it;
}

void requireObject(const json &value, const std::string &where)
{
	if (!value.is_object())
	{
		fail(where, "expected an object");
	}
}

/* Rejects keys that are not in `allowed`, so a typo is an error and not silently ignored. */
void checkKeys(const json &object, std::initializer_list<const char *> allowed,
			   const std::string &where)
{
	for (const auto &item : object.items())
	{
		if (std::none_of(allowed.begin(), allowed.end(),
						 [&](const char *key) { return item.key() == key; }))
		{
			fail(where, "unknown key \"" + item.key() + "\"");
		}
	}
}

float readNumber(const json &value, const std::string &where)
{
	if (!value.is_number())
	{
		fail(where, "expected a number");
	}
	const float number = value.get<float>();
	if (!std::isfinite(number))
	{
		fail(where, "number is not finite");
	}
	return number;
}

Vec3f readVec3(const json &value, const std::string &where)
{
	if (!value.is_array() || value.size() != 3)
	{
		fail(where, "expected an array of 3 numbers");
	}
	return Vec3f(readNumber(value[0], where + "[0]"), readNumber(value[1], where + "[1]"),
				 readNumber(value[2], where + "[2]"));
}

Color readColor(const json &value, const std::string &where)
{
	const Vec3f v = readVec3(value, where);
	if (v.x < 0.f || v.y < 0.f || v.z < 0.f)
	{
		fail(where, "colour components must not be negative");
	}
	return Color(v.x, v.y, v.z);
}

/* A member of an object, with its place in the file for error messages ("...: lights[0].color").
 * The key is written once, so the two cannot disagree. */
struct Field
{
	const json &value;
	std::string where;
};

Field field(const json &object, const char *key, const std::string &where)
{
	return {member(object, key, where), where + "." + key};
}

// A Field refers into the object, so the object must outlive it: not a temporary.
Field field(json &&object, const char *key, const std::string &where) = delete;

float readNumber(const Field &f)
{
	return readNumber(f.value, f.where);
}

Vec3f readVec3(const Field &f)
{
	return readVec3(f.value, f.where);
}

Color readColor(const Field &f)
{
	return readColor(f.value, f.where);
}

/* An optional member: `fallback` if the object does not have it. */
float readNumberOr(const json &object, const char *key, const std::string &where, float fallback)
{
	return object.contains(key) ? readNumber(field(object, key, where)) : fallback;
}

Color readColorOr(const json &object, const char *key, const std::string &where,
				  const Color &fallback)
{
	return object.contains(key) ? readColor(field(object, key, where)) : fallback;
}

/* A name from a fixed list (a material or light type), as `T`. The error for any other name lists
 * the names there are. */
template <typename T> struct Named
{
	const char *name;
	T value;
};

template <typename T, std::size_t N>
T readName(const Field &f, const std::array<Named<T>, N> &names, const char *what)
{
	const auto list = [&] {
		std::string result;
		for (std::size_t i = 0; i < N; ++i)
		{
			result += std::string(i == 0	   ? ""
								  : i + 1 == N ? " or "
											   : ", ") +
					  "\"" + names[i].name + "\"";
		}
		return result;
	};
	if (!f.value.is_string())
	{
		fail(f.where, "expected " + list());
	}
	const std::string name = f.value.get<std::string>();
	for (const Named<T> &named : names)
	{
		if (name == named.name)
		{
			return named.value;
		}
	}
	fail(f.where, std::string("unknown ") + what + " \"" + name + "\" (use " + list() + ")");
}

using Type = Material::Type;
constexpr std::array<Named<Type>, 6> kMaterialTypes{{{"diffuse", Type::Diffuse},
													 {"mirror", Type::Mirror},
													 {"glossy", Type::Glossy},
													 {"plastic", Type::Plastic},
													 {"glass", Type::Glass},
													 {"thin-glass", Type::ThinGlass}}};

/* Material names in the file, mapped to ids in the scene's material table. */
using MaterialTable = std::map<std::string, MaterialId>;

// The index of refraction of glass when a scene file gives none.
constexpr float kGlassIor = 1.5f;

Material readSurface(const json &value, const std::string &where)
{
	const Type type = readName(field(value, "type", where), kMaterialTypes, "material type");
	const Color color = readColor(field(value, "color", where));
	const bool hasRoughness = type == Type::Glossy || type == Type::Plastic;
	const bool hasIor = type == Type::Glass || type == Type::ThinGlass;
	if (value.contains("roughness") && !hasRoughness)
	{
		fail(where + ".roughness", "only a glossy or plastic material has a roughness");
	}
	if (value.contains("ior") && !hasIor)
	{
		fail(where + ".ior", "only glass has an index of refraction");
	}
	float roughness = 0.f;
	if (hasRoughness)
	{
		roughness = readNumber(field(value, "roughness", where));
		if (!(roughness > 0.f && roughness <= 1.f))
		{
			fail(where + ".roughness", "must be in (0, 1]; use a mirror for none");
		}
	}
	float ior = kGlassIor;
	if (hasIor)
	{
		ior = readNumberOr(value, "ior", where, kGlassIor);
		if (!(ior >= 1.f && ior <= 4.f))
		{
			fail(where + ".ior", "must be in [1, 4]");
		}
	}
	switch (type)
	{
	case Type::Diffuse:
		return Material::diffuse(color);
	case Type::Mirror:
		return Material::mirror(color);
	case Type::Glossy:
		return Material::glossy(color, roughness);
	case Type::Plastic:
		return Material::plastic(color, roughness);
	case Type::Glass:
		return Material::glass(color, ior);
	case Type::ThinGlass:
		return Material::thinGlass(color, ior);
	}
	fail(where + ".type", "unhandled material type"); // not reached: the switch covers them all
}

/* A surface, and the light it gives off if any. */
Material readMaterial(const json &value, const std::string &where)
{
	requireObject(value, where);
	checkKeys(value, {"type", "color", "roughness", "emission", "ior"}, where);
	const Material surface = readSurface(value, where);
	if (!value.contains("emission"))
	{
		return surface;
	}
	return surface.emitting(readColor(field(value, "emission", where)));
}

MaterialId lookUpMaterial(const json &name, const MaterialTable &materials,
						  const std::string &where)
{
	if (!name.is_string())
	{
		fail(where, "expected a material name");
	}
	const auto it = materials.find(name.get<std::string>());
	if (it == materials.end())
	{
		fail(where, "unknown material \"" + name.get<std::string>() + "\"");
	}
	return it->second;
}

MaterialId lookUpMaterial(const Field &f, const MaterialTable &materials)
{
	return lookUpMaterial(f.value, materials, f.where);
}

/* A uniform scale, or one factor per axis. */
Vec3f readScale(const Field &f)
{
	if (f.value.is_number())
	{
		const float s = readNumber(f);
		return Vec3f(s, s, s);
	}
	return readVec3(f);
}

/*
 * Builds a mesh from `triangles` (a list of [a, b, c] vertex triples) or `obj` (a file), then
 * scales and translates it. Material: inline triangles use `material`. An OBJ's faces use the scene
 * material that `materials` maps their `usemtl` name to; faces with no name, or a name that is not
 * mapped, use `material` if there is one, and are an error if not.
 */
std::vector<Triangle> readMesh(const json &value, const MaterialTable &materials,
							   const std::string &baseDir, const std::string &where)
{
	requireObject(value, where);
	checkKeys(value, {"obj", "triangles", "material", "materials", "scale", "translate"}, where);

	std::optional<MaterialId> defaultMaterial;
	if (value.contains("material"))
	{
		defaultMaterial = lookUpMaterial(field(value, "material", where), materials);
	}
	std::map<std::string, MaterialId> objMaterials; // OBJ material name to scene material
	if (value.contains("materials"))
	{
		if (!value.contains("obj"))
		{
			fail(where + ".materials",
				 "only a mesh from an \"obj\" file has material names to map");
		}
		requireObject(value["materials"], where + ".materials");
		for (const auto &item : value["materials"].items())
		{
			objMaterials.emplace(item.key(), lookUpMaterial(item.value(), materials,
															where + ".materials." + item.key()));
		}
	}
	const Vec3f scale =
		value.contains("scale") ? readScale(field(value, "scale", where)) : Vec3f(1.f, 1.f, 1.f);
	const Vec3f translate = value.contains("translate") ? readVec3(field(value, "translate", where))
														: Vec3f(0.f, 0.f, 0.f);
	const auto transform = [&](const Point3f &p) { return p * scale + translate; };

	if (value.contains("obj") == value.contains("triangles"))
	{
		fail(where, "give exactly one of \"obj\" and \"triangles\"");
	}

	std::vector<Triangle> mesh;
	std::size_t triangleCount = 0;
	if (value.contains("obj"))
	{
		if (!value["obj"].is_string())
		{
			fail(where + ".obj", "expected a file path");
		}
		const std::filesystem::path path =
			std::filesystem::path(baseDir) / value["obj"].get<std::string>();
		const ObjData obj = loadObjFile(path.string());
		for (const auto &entry : objMaterials)
		{
			if (std::find(obj.materialNames.begin(), obj.materialNames.end(), entry.first) ==
				obj.materialNames.end())
			{
				std::string known;
				for (const std::string &name : obj.materialNames)
				{
					known += (known.empty() ? "" : ", ") + name;
				}
				fail(where + ".materials", "the OBJ has no material named \"" + entry.first +
											   "\" (it uses: " + (known.empty() ? "none" : known) +
											   ")");
			}
		}
		for (std::size_t i = 0; i < obj.triangles.size(); ++i)
		{
			std::optional<MaterialId> id = defaultMaterial;
			const int named = obj.triangleMaterials[i];
			if (named != ObjData::kNoMaterial)
			{
				const auto mapped =
					objMaterials.find(obj.materialNames[static_cast<std::size_t>(named)]);
				if (mapped != objMaterials.end())
				{
					id = mapped->second;
				}
				else if (!id.has_value())
				{
					fail(
						where,
						"the OBJ material \"" + obj.materialNames[static_cast<std::size_t>(named)] +
							"\" is not in \"materials\", and the mesh has no default \"material\"");
				}
			}
			else if (!id.has_value())
			{
				fail(
					where,
					"the OBJ has faces before any usemtl, and the mesh has no default \"material\"");
			}
			const auto &t = obj.triangles[i];
			mesh.emplace_back(transform(obj.positions[t[0]]), transform(obj.positions[t[1]]),
							  transform(obj.positions[t[2]]), *id);
		}
		triangleCount = obj.triangles.size();
	}
	else
	{
		const MaterialId material =
			defaultMaterial.has_value()
				? *defaultMaterial
				: lookUpMaterial(field(value, "material", where), materials);
		const json &triangles = value["triangles"];
		if (!triangles.is_array())
		{
			fail(where + ".triangles", "expected an array of triangles");
		}
		for (std::size_t i = 0; i < triangles.size(); ++i)
		{
			const std::string at = where + ".triangles[" + std::to_string(i) + "]";
			if (!triangles[i].is_array() || triangles[i].size() != 3)
			{
				fail(at, "expected 3 vertices");
			}
			const Point3f a = readVec3(triangles[i][0], at + "[0]");
			const Point3f b = readVec3(triangles[i][1], at + "[1]");
			const Point3f c = readVec3(triangles[i][2], at + "[2]");
			mesh.emplace_back(transform(a), transform(b), transform(c), material);
		}
		triangleCount = triangles.size();
	}
	if (triangleCount == 0)
	{
		fail(where, "the mesh has no triangles");
	}
	return mesh;
}

void readCamera(const json &value, CameraSettings &camera, const std::string &where)
{
	requireObject(value, where);
	checkKeys(value, {"position", "target", "up", "fov"}, where);
	camera.position = readVec3(field(value, "position", where));
	camera.target = readVec3(field(value, "target", where));
	if (value.contains("up"))
	{
		camera.up = readVec3(field(value, "up", where));
	}
	if (value.contains("fov"))
	{
		camera.fov = readNumber(field(value, "fov", where));
	}
	if (!(camera.fov > 0.f && camera.fov < 180.f))
	{
		fail(where + ".fov", "must be between 0 and 180 degrees");
	}
	// Reject a degenerate camera now, with the file's context, rather than when the image is made.
	camera.makeCamera(1, 1);
}

/* Lights without a surface. An area light is a mesh whose material has an "emission". */
enum class LightType : std::uint8_t
{
	Point,
	Sun
};

constexpr std::array<Named<LightType>, 2> kLightTypes{
	{{"point", LightType::Point}, {"sun", LightType::Sun}}};

void readLight(const json &value, Scene &scene, const std::string &where)
{
	requireObject(value, where);
	const Field typeField = field(value, "type", where);
	if (typeField.value == "area")
	{
		fail(typeField.where, "an area light is now a mesh whose material has an \"emission\"");
	}
	const Color white(1.f, 1.f, 1.f);
	if (readName(typeField, kLightTypes, "light type") == LightType::Sun)
	{
		checkKeys(value, {"type", "direction", "color", "irradiance"}, where);
		const Vec3f towards = glm::normalize(readVec3(field(value, "direction", where)));
		if (!(lengthSquared(towards) > 0.5f)) // zero, or so long that its length overflows
		{
			fail(where + ".direction", "must not be zero, and must have a finite length");
		}
		const Color color = readColorOr(value, "color", where, white);
		const float irradiance = readNumber(field(value, "irradiance", where));
		if (!(irradiance > 0.f))
		{
			fail(where + ".irradiance", "must be positive");
		}
		scene.addPointLight({towards, irradiance, color, 1});
		return;
	}
	checkKeys(value, {"type", "position", "color", "intensity"}, where);
	const Point3f position = readVec3(field(value, "position", where));
	const Color color = readColorOr(value, "color", where, white);
	const float intensity = readNumber(field(value, "intensity", where));
	if (!(intensity > 0.f))
	{
		fail(where + ".intensity", "must be positive");
	}
	scene.addPointLight({position, intensity, color});
}

LoadedScene build(const json &root, const std::string &source, const std::string &baseDir)
{
	requireObject(root, source);
	checkKeys(root, {"camera", "materials", "spheres", "meshes", "lights", "sky"}, source);

	LoadedScene loaded;
	loaded.scene = std::make_unique<Scene>();
	readCamera(member(root, "camera", source), loaded.camera, source + ": camera");

	MaterialTable materials;
	if (root.contains("materials"))
	{
		const json &list = root["materials"];
		requireObject(list, source + ": materials");
		for (const auto &item : list.items())
		{
			materials.emplace(item.key(), loaded.scene->addMaterial(readMaterial(
											  item.value(), source + ": materials." + item.key())));
		}
	}

	const auto arrayOf = [&](const char *key) -> const json & {
		static const json empty = json::array();
		if (!root.contains(key))
		{
			return empty;
		}
		if (!root[key].is_array())
		{
			fail(source + ": " + key, "expected an array");
		}
		return root[key];
	};

	const json &spheres = arrayOf("spheres");
	for (std::size_t i = 0; i < spheres.size(); ++i)
	{
		const std::string where = source + ": spheres[" + std::to_string(i) + "]";
		requireObject(spheres[i], where);
		checkKeys(spheres[i], {"center", "radius", "material"}, where);
		const Point3f center = readVec3(field(spheres[i], "center", where));
		const float radius = readNumber(field(spheres[i], "radius", where));
		const MaterialId material = lookUpMaterial(field(spheres[i], "material", where), materials);
		try
		{
			loaded.scene->addSphere(Sphere(center, radius, material));
		}
		catch (const std::invalid_argument &e)
		{
			fail(where, e.what());
		}
	}

	const json &meshes = arrayOf("meshes");
	for (std::size_t i = 0; i < meshes.size(); ++i)
	{
		const std::string where = source + ": meshes[" + std::to_string(i) + "]";
		loaded.scene->addMesh(readMesh(meshes[i], materials, baseDir, where));
	}

	const json &lights = arrayOf("lights");
	for (std::size_t i = 0; i < lights.size(); ++i)
	{
		readLight(lights[i], *loaded.scene, source + ": lights[" + std::to_string(i) + "]");
	}
	if (root.contains("sky"))
	{
		const std::string where = source + ": sky";
		const json &sky = root["sky"];
		requireObject(sky, where);
		checkKeys(sky, {"horizon", "zenith"}, where);
		loaded.scene->setSky(
			{readColor(field(sky, "horizon", where)), readColor(field(sky, "zenith", where))});
	}
	if (loaded.scene->numberOfLights() == 0)
	{
		fail(
			source,
			"the scene needs at least one light: a mesh with an emitting material, or a point light");
	}
	return loaded;
}
} // namespace

LoadedScene parseScene(std::istream &in, const std::string &source, const std::string &baseDir)
{
	json root;
	try
	{
		root = json::parse(in);
	}
	catch (const json::parse_error &e)
	{
		throw std::runtime_error(source + ": invalid JSON: " + e.what());
	}
	try
	{
		return build(root, source, baseDir);
	}
	catch (const json::exception &e)
	{
		// A value of the right JSON type but out of range for the C++ type, and similar.
		throw std::runtime_error(source + ": " + e.what());
	}
	catch (const std::invalid_argument &e)
	{
		throw std::runtime_error(source + ": " + e.what());
	}
}

LoadedScene loadSceneFile(const std::string &path)
{
	std::ifstream in(path);
	if (!in)
	{
		throw std::runtime_error("Could not open " + path);
	}
	return parseScene(in, path, std::filesystem::path(path).parent_path().string());
}

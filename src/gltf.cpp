#include "gltf.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <glm/glm.hpp> // IWYU pragma: keep (the umbrella header: glm::mat4, glm::vec3, ...)
#include <glm/gtc/type_ptr.hpp>
#include "gltf_extras.h"
#include "light.h"
#include "material.h"
#include "objects.h"
#include "texture.h"

// cgltf's implementation is compiled in src/cgltf.cpp.
#include <cgltf.h>

namespace
{
[[noreturn]] void fail(const std::string &source, const std::string &message)
{
	throw std::runtime_error(source + ": " + message);
}

std::string describe(cgltf_result result)
{
	switch (result)
	{
	case cgltf_result_data_too_short:
	case cgltf_result_unknown_format:
		return "not a glTF file";
	case cgltf_result_invalid_json:
		return "invalid JSON";
	case cgltf_result_invalid_gltf:
		return "not valid glTF";
	case cgltf_result_file_not_found:
		return "file not found";
	case cgltf_result_io_error:
		return "cannot read it";
	case cgltf_result_out_of_memory:
		return "out of memory";
	case cgltf_result_legacy_gltf:
		return "glTF 1.0, which is not supported (only 2.0)";
	default:
		return "cannot load it";
	}
}

struct Data
{
	cgltf_data *data = nullptr;
	Data() = default;
	Data(const Data &) = delete;
	Data &operator=(const Data &) = delete;
	~Data()
	{
		cgltf_free(data);
	}
};

class Loader
{
	const std::string m_source;
	const std::filesystem::path m_dir;
	const cgltf_data &m_data;
	Scene &m_scene;
	std::map<const cgltf_material *, MaterialId> m_materials;
	// One texture per image and encoding: an image used both as colour and as numbers has its
	// mipmaps averaged both ways.
	std::map<std::pair<const cgltf_image *, TextureEncoding>, TextureId> m_textures;
	bool m_haveCamera = false;
	bool m_haveSky = false;
	const bool m_skipEnvironmentImage; // another environment map replaces the file's
	CameraSettings m_camera;
	Point3f m_min{std::numeric_limits<float>::infinity()};
	Point3f m_max{-std::numeric_limits<float>::infinity()};
	std::size_t m_triangleCount = 0;

public:
	Loader(std::string source, const cgltf_data &data, Scene &scene, bool skipEnvironmentImage)
		: m_source(std::move(source)), m_dir(std::filesystem::u8path(m_source).parent_path()),
		  m_data(data), m_scene(scene), m_skipEnvironmentImage(skipEnvironmentImage)
	{
	}

	void loadScene()
	{
		const cgltf_scene *scene = m_data.scene != nullptr
									   ? m_data.scene
									   : (m_data.scenes_count > 0 ? &m_data.scenes[0] : nullptr);
		if (scene == nullptr)
		{
			fail(m_source, "the file has no scene");
		}
		for (cgltf_size i = 0; i < scene->nodes_count; ++i)
		{
			visit(*scene->nodes[i]);
		}
		if (m_triangleCount == 0)
		{
			fail(m_source, "the scene has no triangles");
		}
		readSky(scene->extras.data);
		readEnvironment(scene->extras.data);
	}

	/* Whether the scene's extras give a sky or an environment map (readSky, readEnvironment). */
	bool haveSky() const
	{
		return m_haveSky;
	}

	CameraSettings camera() const
	{
		return m_haveCamera ? m_camera : framingCamera();
	}

private:
	void visit(const cgltf_node &node)
	{
		std::array<float, 16> matrix{};
		cgltf_node_transform_world(&node, matrix.data());
		const glm::mat4 world = glm::make_mat4(matrix.data());
		if (node.mesh != nullptr)
		{
			addMesh(*node.mesh, world);
		}
		if (node.camera != nullptr && !m_haveCamera)
		{
			setCamera(*node.camera, world, node.extras.data);
		}
		if (node.light != nullptr)
		{
			addLight(*node.light, world);
		}
		for (cgltf_size i = 0; i < node.children_count; ++i)
		{
			visit(*node.children[i]);
		}
	}

	static const cgltf_accessor *attribute(const cgltf_primitive &primitive,
										   cgltf_attribute_type type, cgltf_int set = 0)
	{
		for (cgltf_size i = 0; i < primitive.attributes_count; ++i)
		{
			const cgltf_attribute &a = primitive.attributes[i];
			if (a.type == type && a.index == set)
			{
				return a.data;
			}
		}
		return nullptr;
	}

	/* The first N components of each element (sparse accessors included). */
	template <int N> std::vector<glm::vec<N, float>> read(const cgltf_accessor *accessor)
	{
		const cgltf_size components = cgltf_num_components(accessor->type);
		std::vector<float> floats(accessor->count * components);
		if (components < static_cast<cgltf_size>(N) ||
			cgltf_accessor_unpack_floats(accessor, floats.data(), floats.size()) != floats.size())
		{
			fail(m_source, "cannot read a vertex attribute");
		}
		std::vector<glm::vec<N, float>> values(accessor->count);
		for (cgltf_size i = 0; i < accessor->count; ++i)
		{
			for (int k = 0; k < N; ++k)
			{
				values[i][k] = floats[i * components + static_cast<cgltf_size>(k)];
			}
		}
		return values;
	}

	std::vector<cgltf_size> readIndices(const cgltf_accessor &accessor)
	{
		std::vector<std::uint32_t> packed(accessor.count);
		if (cgltf_accessor_unpack_indices(&accessor, packed.data(), sizeof(std::uint32_t),
										  packed.size()) == packed.size())
		{
			return {packed.begin(), packed.end()};
		}
		// cgltf unpacks sparse indices only as floats: exact up to 2^24.
		const auto floats = read<1>(&accessor);
		std::vector<cgltf_size> indices(floats.size());
		std::transform(floats.begin(), floats.end(), indices.begin(),
					   [](const glm::vec1 &f) { return static_cast<cgltf_size>(f.x); });
		return indices;
	}

	/* Each triangle's three corners, as indices, from a list of triangles, a strip or a fan. */
	static std::vector<cgltf_size> triangleCorners(cgltf_primitive_type type,
												   const std::vector<cgltf_size> &v)
	{
		if (type == cgltf_primitive_type_triangles)
		{
			return v;
		}
		std::vector<cgltf_size> corners;
		for (std::size_t i = 0; i + 2 < v.size(); ++i)
		{
			if (type == cgltf_primitive_type_triangle_fan)
			{
				corners.insert(corners.end(), {v[0], v[i + 1], v[i + 2]});
			}
			else if (i % 2 == 0) // a strip turns its winding round every other triangle
			{
				corners.insert(corners.end(), {v[i], v[i + 1], v[i + 2]});
			}
			else
			{
				corners.insert(corners.end(), {v[i + 1], v[i], v[i + 2]});
			}
		}
		return corners;
	}

	void addMesh(const cgltf_mesh &mesh, const glm::mat4 &world)
	{
		// Normals go through the inverse transpose; a mirroring transform turns the winding round,
		// which only matters for a surface that emits (on the side its winding faces).
		const glm::mat3 linear(world);
		const float determinant = glm::determinant(linear);
		const bool canTransformNormals = std::isfinite(determinant) && determinant != 0.f;
		const glm::mat3 normalMatrix =
			canTransformNormals ? glm::transpose(glm::inverse(linear)) : glm::mat3(1.f);
		const bool mirrored = determinant < 0.f;

		for (cgltf_size p = 0; p < mesh.primitives_count; ++p)
		{
			const cgltf_primitive &primitive = mesh.primitives[p];
			const cgltf_accessor *positionData =
				attribute(primitive, cgltf_attribute_type_position);
			const bool surface = primitive.type == cgltf_primitive_type_triangles ||
								 primitive.type == cgltf_primitive_type_triangle_strip ||
								 primitive.type == cgltf_primitive_type_triangle_fan;
			if (!surface || positionData == nullptr)
			{
				continue; // points and lines, or nothing to draw
			}
			const auto positions = read<3>(positionData);
			const cgltf_accessor *normalData = attribute(primitive, cgltf_attribute_type_normal);
			const cgltf_int uvSet = uvSetOf(primitive.material);
			const cgltf_accessor *uvData =
				attribute(primitive, cgltf_attribute_type_texcoord, uvSet);
			const auto normals = normalData != nullptr && canTransformNormals
									 ? read<3>(normalData)
									 : std::vector<glm::vec3>{};
			const auto uvs = uvData != nullptr ? read<2>(uvData) : std::vector<glm::vec2>{};
			const bool hasNormals = normals.size() == positions.size();
			const bool hasUvs = uvs.size() == positions.size();

			std::vector<cgltf_size> vertices;
			if (primitive.indices != nullptr)
			{
				vertices = readIndices(*primitive.indices);
			}
			else
			{
				vertices.resize(positions.size());
				for (cgltf_size i = 0; i < vertices.size(); ++i)
				{
					vertices[i] = i;
				}
			}
			const std::vector<cgltf_size> indices = triangleCorners(primitive.type, vertices);

			const MaterialId material = materialOf(primitive.material);
			std::vector<Triangle> triangles;
			std::vector<TriangleShading> shading;
			for (std::size_t t = 0; t + 2 < indices.size(); t += 3)
			{
				std::array<cgltf_size, 3> corner{indices[t], indices[t + 1], indices[t + 2]};
				if (mirrored)
				{
					std::swap(corner[1], corner[2]);
				}
				if (std::any_of(corner.begin(), corner.end(),
								[&](cgltf_size i) { return i >= positions.size(); }))
				{
					fail(m_source, "a triangle's vertex index is out of range");
				}
				std::array<Point3f, 3> world3{};
				for (int k = 0; k < 3; ++k)
				{
					world3[k] = Point3f(world * glm::vec4(positions[corner[k]], 1.f));
					m_min = glm::min(m_min, world3[k]);
					m_max = glm::max(m_max, world3[k]);
				}
				triangles.emplace_back(world3[0], world3[1], world3[2], material);
				if (!hasNormals && !hasUvs)
				{
					continue;
				}
				const Normal3f face = triangles.back().normal();
				std::array<Normal3f, 3> n{face, face, face};
				std::array<TexCoord, 3> uv{TexCoord(0.f, 0.f), TexCoord(1.f, 0.f),
										   TexCoord(0.f, 1.f)};
				for (int k = 0; k < 3; ++k)
				{
					if (hasNormals)
					{
						const glm::vec3 m = normalMatrix * normals[corner[k]];
						const float length = glm::length(m);
						if (length > 0.f && std::isfinite(length))
						{
							n[k] = m / length;
						}
					}
					if (hasUvs)
					{
						// glTF's v runs down the image; this renderer's runs up.
						uv[k] = TexCoord(uvs[corner[k]].x, 1.f - uvs[corner[k]].y);
					}
				}
				const bool degenerate = !(triangles.back().area() > 0.f) ||
										!std::isfinite(face.x) || !std::isfinite(face.y) ||
										!std::isfinite(face.z);
				shading.push_back(degenerate ? TriangleShading::flat(triangles.back())
											 : TriangleShading(n, uv));
			}
			if (!triangles.empty())
			{
				m_triangleCount += triangles.size();
				m_scene.addMesh(triangles, shading);
			}
		}
	}

	/* The image, read from its file, data URI or buffer view. */
	Texture imageOf(const cgltf_image &image)
	{
		const std::string name = image.name != nullptr ? image.name : "an image";
		if (image.buffer_view != nullptr)
		{
			const unsigned char *bytes = cgltf_buffer_view_data(image.buffer_view);
			if (bytes == nullptr)
			{
				fail(m_source, "the data of " + name + " is missing");
			}
			return Texture::decode(bytes, image.buffer_view->size, name);
		}
		if (image.uri == nullptr)
		{
			fail(m_source, name + " has neither data nor a file");
		}
		const std::string uri = image.uri;
		if (uri.rfind("data:", 0) == 0)
		{
			return decodeDataUri(uri, name);
		}
		std::string decoded = uri;
		decoded.resize(cgltf_decode_uri(decoded.data()));
		return Texture::load((m_dir / std::filesystem::u8path(decoded)).u8string());
	}

	TextureId textureOf(const cgltf_image &image, TextureEncoding encoding)
	{
		const auto key = std::make_pair(&image, encoding);
		const auto known = m_textures.find(key);
		if (known != m_textures.end())
		{
			return known->second;
		}
		const TextureId id = m_scene.addTexture(imageOf(image), encoding);
		m_textures.emplace(key, id);
		return id;
	}

	Texture decodeDataUri(const std::string &uri, const std::string &name)
	{
		const std::size_t comma = uri.find(',');
		if (comma == std::string::npos || uri.find(";base64") > comma)
		{
			fail(m_source, name + ": only base64 data URIs are supported");
		}
		const std::string base64 = uri.substr(comma + 1);
		const std::size_t size = base64DecodedSize(base64);
		cgltf_options options{};
		void *bytes = nullptr;
		if (cgltf_load_buffer_base64(&options, size, base64.c_str(), &bytes) !=
			cgltf_result_success)
		{
			fail(m_source, name + ": invalid base64 data");
		}
		const std::unique_ptr<void, void (*)(void *)> owned(bytes, std::free);
		return Texture::decode(static_cast<const unsigned char *>(bytes), size, name);
	}

	MaterialId materialOf(const cgltf_material *gltf)
	{
		const auto known = m_materials.find(gltf);
		if (known != m_materials.end())
		{
			return known->second;
		}
		const MaterialId id = m_scene.addMaterial(convert(gltf));
		m_materials.emplace(gltf, id);
		return id;
	}

	/* glTF's metallic-roughness material (or an older specular-glossiness one), mapped onto the
	 * nearest of this renderer's types. */
	/* The texture coordinate set a material's textures use. A triangle holds one set, so it is
	 * the first textured slot's: the base colour (or specular-glossiness diffuse) texture's, else
	 * the metallic-roughness texture's, else the normal or emissive texture's; set 0 without
	 * textures. */
	static cgltf_int uvSetOf(const cgltf_material *m)
	{
		if (m == nullptr)
		{
			return 0;
		}
		for (const cgltf_texture_view *view :
			 {&m->pbr_metallic_roughness.base_color_texture,
			  &m->pbr_specular_glossiness.diffuse_texture,
			  &m->pbr_metallic_roughness.metallic_roughness_texture, &m->normal_texture,
			  &m->emissive_texture})
		{
			if (view->texture != nullptr)
			{
				return view->texcoord;
			}
		}
		return 0;
	}

	Material convert(const cgltf_material *gltf)
	{
		if (gltf == nullptr)
		{
			// The glTF default: white, metallic 1, roughness 1.
			return Material::standard(Color(1.f, 1.f, 1.f), 1.f, 1.f);
		}
		const cgltf_material &m = *gltf;
		Color base(1.f, 1.f, 1.f);
		float metallic = 1.f;
		float roughness = 1.f;
		const cgltf_image *baseImage = nullptr;
		const cgltf_image *valuesImage = nullptr; // metallic (blue) and roughness (green)
		if (m.has_pbr_metallic_roughness != 0)
		{
			const cgltf_pbr_metallic_roughness &pbr = m.pbr_metallic_roughness;
			base =
				Color(pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2]);
			metallic = pbr.metallic_factor;
			roughness = pbr.roughness_factor;
			if (pbr.base_color_texture.texture != nullptr)
			{
				baseImage = pbr.base_color_texture.texture->image;
			}
			if (pbr.metallic_roughness_texture.texture != nullptr)
			{
				valuesImage = pbr.metallic_roughness_texture.texture->image;
			}
		}
		else if (m.has_pbr_specular_glossiness != 0)
		{
			// The older KHR_materials_pbrSpecularGlossiness: a diffuse colour, and a glossiness
			// (1 - roughness) for its specular reflection, taken as a dielectric's coat.
			const cgltf_pbr_specular_glossiness &sg = m.pbr_specular_glossiness;
			base = Color(sg.diffuse_factor[0], sg.diffuse_factor[1], sg.diffuse_factor[2]);
			metallic = 0.f;
			roughness = 1.f - sg.glossiness_factor;
			if (sg.diffuse_texture.texture != nullptr)
			{
				baseImage = sg.diffuse_texture.texture->image;
			}
		}
		roughness = std::clamp(roughness, 0.f, 1.f);
		metallic = std::clamp(metallic, 0.f, 1.f);

		Material material = Material::diffuse(base);
		bool textured = true;
		if (m.has_transmission != 0 && m.transmission.transmission_factor > 0.f)
		{
			// Glass: a volume makes it solid; without one it is thin-walled, a pane.
			const float ior = m.has_ior != 0 ? std::clamp(m.ior.ior, 1.f, 4.f) : 1.5f;
			const bool solid = m.has_volume != 0 && m.volume.thickness_factor > 0.f;
			// Solid glass is as rough as the material says; a pane is always smooth.
			material =
				solid ? Material::glass(base, ior, roughness) : Material::thinGlass(base, ior);
			textured = false;
		}
		else
		{
			material = Material::standard(base, metallic, roughness);
			if (m.has_specular != 0)
			{
				// KHR_materials_specular's factor scales the dielectric's coat (0: none, a matt
				// surface). Its colour and textures are not read.
				material = material.withSpecular(std::clamp(m.specular.specular_factor, 0.f, 1.f));
			}
			if (m.has_diffuse_transmission != 0)
			{
				// KHR_materials_diffuse_transmission: the share of the diffuse light let through,
				// and its colour. Its textures are not read.
				const cgltf_diffuse_transmission &dt = m.diffuse_transmission;
				const float *c = dt.diffuse_transmission_color_factor;
				material = material.withDiffuseTransmission(
					std::clamp(dt.diffuse_transmission_factor, 0.f, 1.f),
					Color(std::max(c[0], 0.f), std::max(c[1], 0.f), std::max(c[2], 0.f)));
			}
			if (valuesImage != nullptr)
			{
				material = material.withMetallicRoughness(
					textureOf(*valuesImage, TextureEncoding::linear));
			}
		}
		if (textured && baseImage != nullptr)
		{
			material = material.textured(textureOf(*baseImage, TextureEncoding::srgb));
		}
		if (m.normal_texture.texture != nullptr && m.normal_texture.texture->image != nullptr &&
			std::isfinite(m.normal_texture.scale))
		{
			material = material.withNormalMap(
				textureOf(*m.normal_texture.texture->image, TextureEncoding::linear),
				m.normal_texture.scale);
		}

		const float strength =
			m.has_emissive_strength != 0 ? m.emissive_strength.emissive_strength : 1.f;
		const Color emission(m.emissive_factor[0] * strength, m.emissive_factor[1] * strength,
							 m.emissive_factor[2] * strength);
		if (emission.r > 0.f || emission.g > 0.f || emission.b > 0.f)
		{
			material = material.emitting(emission);
			const cgltf_texture *glow = m.emissive_texture.texture;
			if (glow != nullptr && glow->image != nullptr)
			{
				// Details that glow (a display, a visor) rather than a lamp: they do not stop the
				// file from getting the studio sky (litByItself).
				material = material.withEmissiveMap(textureOf(*glow->image, TextureEncoding::srgb));
			}
		}
		return material;
	}

	/* This renderer's own extension of glTF, in the scene's extras: {"sky": {"horizon": [r, g, b],
	 * "zenith": [r, g, b]}}, the gradient sky (Scene::setSky). Black is no sky. */
	void readSky(const char *extras)
	{
		if (!extrasHas(extras, {"sky"}))
		{
			return;
		}
		const std::vector<double> horizon = extrasNumbers(extras, {"sky", "horizon"});
		const std::vector<double> zenith = extrasNumbers(extras, {"sky", "zenith"});
		const auto colorOf = [this](const std::vector<double> &rgb, const char *name) {
			if (rgb.size() != 3 || !std::all_of(rgb.begin(), rgb.end(), [](double c) {
					return std::isfinite(c) && c >= 0.0 && c <= 1e6;
				}))
			{
				fail(m_source, std::string("the sky's ") + name +
								   " must be three numbers in [0, 1e6] (extras.sky)");
			}
			return Color(static_cast<float>(rgb[0]), static_cast<float>(rgb[1]),
						 static_cast<float>(rgb[2]));
		};
		m_scene.setSky({colorOf(horizon, "horizon"), colorOf(zenith, "zenith")});
		m_haveSky = true;
	}

	/* Also in the scene's extras: {"environment": {"image": "sky.hdr", "intensity": 1,
	 * "rotation": 0}}, an environment map (Environment), which replaces the sky. The image's path
	 * is relative to the glTF file; intensity (default 1, in [0, 1e6]) scales it, and rotation
	 * (degrees, default 0, in [-1e6, 1e6]) turns it about the vertical axis. With
	 * m_skipEnvironmentImage only the intensity and rotation are read. */
	void readEnvironment(const char *extras)
	{
		if (!extrasHas(extras, {"environment"}))
		{
			return;
		}
		const std::optional<std::string> image = extrasString(extras, {"environment", "image"});
		if (!image || image->empty())
		{
			fail(m_source, "the environment needs an image: the path of a .hdr file, relative to "
						   "the glTF file (extras.environment.image)");
		}
		Environment environment;
		if (!m_skipEnvironmentImage)
		{
			environment = Environment::load((m_dir / std::filesystem::u8path(*image)).u8string());
		}
		const auto number = [&](const char *key, double fallback) {
			if (!extrasHas(extras, {"environment", key}))
			{
				return fallback;
			}
			const std::optional<double> value = extrasNumber(extras, {"environment", key});
			if (!value || !std::isfinite(*value))
			{
				fail(m_source, std::string("the environment's ") + key +
								   " must be a number (extras.environment." + key + ")");
			}
			return *value;
		};
		const double intensity = number("intensity", 1.0);
		if (!(intensity >= 0.0 && intensity <= 1e6))
		{
			fail(m_source, "the environment's intensity must be in [0, 1e6] "
						   "(extras.environment.intensity)");
		}
		const double rotation = number("rotation", 0.0);
		if (!(std::abs(rotation) <= 1e6))
		{
			fail(m_source, "the environment's rotation must be in [-1e6, 1e6] degrees "
						   "(extras.environment.rotation)");
		}
		environment.intensity = static_cast<float>(intensity);
		environment.rotation = static_cast<float>(rotation);
		m_scene.setEnvironment(std::move(environment));
		m_haveSky = true;
	}

	/* The point the viewer orbits around can be in the camera node's extras, as
	 * {"target": [x, y, z]} in world space: how far ahead of the camera it is counts, so that the
	 * node's rotation alone sets the view; without it, or behind the camera, one unit ahead. */
	void setCamera(const cgltf_camera &camera, const glm::mat4 &world, const char *extras)
	{
		if (camera.type != cgltf_camera_type_perspective)
		{
			return; // orthographic: not supported, so framed automatically unless another exists
		}
		// A glTF camera looks down its -z axis, with +y up.
		const glm::vec3 position(world * glm::vec4(0.f, 0.f, 0.f, 1.f));
		const glm::vec3 forward(world * glm::vec4(0.f, 0.f, -1.f, 0.f));
		const glm::vec3 up(world * glm::vec4(0.f, 1.f, 0.f, 0.f));
		const float fov = glm::degrees(camera.data.perspective.yfov);
		if (!(glm::length(forward) > 0.f && glm::length(up) > 0.f && fov > 0.f && fov < 180.f))
		{
			return;
		}
		m_camera.position = position;
		m_camera.target = position + glm::normalize(forward);
		const std::vector<double> target = extrasNumbers(extras, {"target"});
		if (target.size() == 3 &&
			std::all_of(target.begin(), target.end(), [](double c) { return std::isfinite(c); }))
		{
			const Point3f t(static_cast<float>(target[0]), static_cast<float>(target[1]),
							static_cast<float>(target[2]));
			const Vec3f ahead = glm::normalize(forward);
			const float distance = glm::dot(t - position, ahead);
			if (distance > 0.f && std::isfinite(distance))
			{
				m_camera.target = position + ahead * distance;
			}
		}
		m_camera.up = glm::normalize(up);
		m_camera.fov = fov;
		m_haveCamera = true;
	}

	void addLight(const cgltf_light &light, const glm::mat4 &world)
	{
		const Color color(light.color[0], light.color[1], light.color[2]);
		if (!(light.intensity > 0.f))
		{
			return;
		}
		if (light.type == cgltf_light_type_directional)
		{
			// It shines down its -z axis; a sun's direction points the other way, towards it.
			const glm::vec3 towards(world * glm::vec4(0.f, 0.f, 1.f, 0.f));
			if (glm::length(towards) > 0.f)
			{
				m_scene.addPointLight({glm::normalize(towards), light.intensity, color, 1});
			}
			return;
		}
		// A point light, and a spot light as a point light (its cone is ignored).
		m_scene.addPointLight(
			{Point3f(world * glm::vec4(0.f, 0.f, 0.f, 1.f)), light.intensity, color});
	}

	/* Looking at the middle of the scene from the front (+z) and a little above, far enough back
	 * to see all of it in a square or wider image (the field of view is vertical, and the image's
	 * shape is not known yet: a taller image crops the sides). */
	CameraSettings framingCamera() const
	{
		CameraSettings camera;
		const Point3f centre = (m_min + m_max) * 0.5f;
		const float radius = std::max(0.5f * glm::length(m_max - m_min), 1e-3f);
		const float distance = radius / std::sin(glm::radians(camera.fov) / 2.f);
		camera.target = centre;
		camera.position = centre + glm::normalize(glm::vec3(0.f, 0.3f, 1.f)) * distance;
		return camera;
	}
};
} // namespace

namespace
{
// Whether the scene has a light of its own: a point light or sun, or an emitting triangle whose
// material glows all over (a lamp). One with an emissive texture only has glowing details (a
// display, a visor), which would not light a model, however bright the texture is.
bool litByItself(const Scene &scene)
{
	const SceneArrays arrays = scene.arrays();
	if (!arrays.pointLights.empty())
	{
		return true;
	}
	const auto &emitting = arrays.areaLights.triangles();
	return std::any_of(emitting.begin(), emitting.end(), [&arrays](std::uint32_t index) {
		return arrays.materials[arrays.triangles[index].material()].emissiveMap() == kNoTexture;
	});
}
} // namespace

LoadedScene loadGltfFile(const std::string &path, bool skipEnvironmentImage)
{
	cgltf_options options{};
	Data data;
	cgltf_result result = cgltf_parse_file(&options, path.c_str(), &data.data);
	if (result == cgltf_result_success)
	{
		result = cgltf_load_buffers(&options, data.data, path.c_str());
		if (result == cgltf_result_file_not_found || result == cgltf_result_io_error)
		{
			fail(path, "cannot read one of its buffers");
		}
	}
	if (result == cgltf_result_success)
	{
		result = cgltf_validate(data.data);
	}
	if (result != cgltf_result_success)
	{
		fail(path, describe(result));
	}
	for (cgltf_size i = 0; i < data.data->extensions_required_count; ++i)
	{
		// A required extension changes what the data means (compressed meshes, other image
		// formats), so a file that needs one this reader lacks cannot be read without it. Those
		// that only add to materials and lights are read as far as docs/scene-format.md says.
		const std::string name = data.data->extensions_required[i];
		const bool known = name == "KHR_lights_punctual" || name == "KHR_mesh_quantization" ||
						   name == "KHR_texture_transform" || name.rfind("KHR_materials_", 0) == 0;
		if (!known)
		{
			fail(path, "it needs the glTF extension " + name + ", which is not supported");
		}
	}

	LoadedScene loaded;
	loaded.scene = std::make_unique<Scene>();
	Loader loader(path, *data.data, *loaded.scene, skipEnvironmentImage);
	try
	{
		loader.loadScene();
	}
	catch (const std::exception &e)
	{
		const std::string message = e.what();
		throw std::runtime_error(message.rfind(path, 0) == 0 ? message : path + ": " + message);
	}
	loaded.camera = loader.camera();
	if (!loader.haveSky() && !litByItself(*loaded.scene))
	{
		// No light, nor a lamp-like material: a uniform white sky, as a studio would light a model.
		loaded.scene->setSky({Color(1.f, 1.f, 1.f), Color(1.f, 1.f, 1.f)});
	}
	return loaded;
}

std::size_t base64DecodedSize(const std::string &base64)
{
	// Each 4 characters are 3 bytes; padding stands for missing bytes at the end, and text without
	// it ends after 2 or 3 characters of a group (1 or 2 bytes).
	std::size_t length = base64.size();
	std::size_t padding = 0;
	while (padding < 2 && length > 0 && base64[length - 1] == '=')
	{
		--length;
		++padding;
	}
	return length / 4 * 3 + (length % 4 == 0 ? 0 : length % 4 - 1);
}

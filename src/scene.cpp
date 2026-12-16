#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include "scene.h"
#include "shaders.h"

TextureId Scene::addTexture(const Texture &texture, TextureEncoding encoding)
{
	const std::vector<Texture> levels = mipmapLevels(texture, encoding);
	std::size_t count = 0;
	for (const Texture &level : levels)
	{
		count += level.texels().size();
	}
	if (count > std::numeric_limits<std::uint32_t>::max() - m_texels.size() ||
		m_textures.size() >= kNoTexture)
	{
		throw std::length_error("The scene's textures are too large");
	}
	m_textures.push_back({static_cast<std::uint32_t>(m_texels.size()), texture.width(),
						  texture.height(), static_cast<std::uint32_t>(levels.size())});
	for (const Texture &level : levels)
	{
		m_texels.insert(m_texels.end(), level.texels().begin(), level.texels().end());
	}
	return static_cast<TextureId>(m_textures.size() - 1);
}

MaterialId Scene::addMaterial(const Material &material)
{
	const auto missing = [this](TextureId t) { return t != kNoTexture && t >= m_textures.size(); };
	if (missing(material.texture()) || missing(material.metallicRoughness()) ||
		missing(material.normalMap()) || missing(material.emissiveMap()))
	{
		throw std::invalid_argument("A material uses a texture the scene does not have");
	}
	m_materials.push_back(material);
	return static_cast<MaterialId>(m_materials.size() - 1);
}

void Scene::addMesh(const std::vector<Triangle> &mesh, const std::vector<TriangleShading> &shading)
{
	if (!shading.empty() && shading.size() != mesh.size())
	{
		throw std::invalid_argument("A mesh needs shading data for every triangle, or none");
	}
	// Check the whole mesh first, so that a rejected one leaves the scene as it was.
	if (!std::all_of(mesh.begin(), mesh.end(), [this](const Triangle &triangle) {
			return triangle.material() < m_materials.size();
		}))
	{
		throw std::invalid_argument("A mesh uses a material that is not in the scene");
	}
	for (std::size_t i = 0; i < mesh.size(); ++i)
	{
		const Triangle &triangle = mesh[i];
		if (!m_materials[triangle.material()].emission().isBlack())
		{
			m_areaLights.add(static_cast<std::uint32_t>(m_triangles.size()), triangle);
		}
		m_triangles.push_back(triangle);
		m_triangles.back().m_id = static_cast<std::uint32_t>(m_triangles.size() - 1);
		// Bit 1: shading data; bit 2: also a normal map, so that a hit need not read the material
		// to find out (about 2% of a GPU render of a scene with texture coordinates).
		const bool normalMapped = m_materials[triangle.material()].normalMap() != kNoTexture;
		m_triangles.back().m_smooth = shading.empty() ? 0u : normalMapped ? 3u : 1u;
		m_shading.push_back(shading.empty() ? TriangleShading::flat(triangle) : shading[i]);
	}
	m_bvhStale = true;
}

void Scene::addPointLight(const PointLight &light)
{
	m_pointLights.push_back(light);
	if (light.distant != 0u)
	{
		// The shaders use a sun's direction as it is, as the direction of light and shadow rays.
		m_pointLights.back().position = glm::normalize(light.position);
	}
	// Which translucent surfaces light sampling aims at depends on where the lights are
	// (updateBvh).
	m_bvhStale = true;
}

namespace
{
/* The translucent triangles (Material::isTranslucent) that light sampling should aim at: those of
 * a material whose triangles' bounding box holds a light (a point light, or the middle of an
 * emitting triangle), as a lampshade holds its bulb. There the light the surface lets through is
 * strong and the aiming pays; elsewhere its two extra shadow rays per bounce cost more than they
 * save (a lampshade in daylight). Unbiased either way: only the noise differs. */
AreaLights aimedTranslucent(const std::vector<Triangle> &triangles,
							const std::vector<Material> &materials,
							const std::vector<PointLight> &pointLights,
							const AreaLights &areaLights)
{
	std::vector<Aabb> boxes(materials.size());
	for (const Triangle &triangle : triangles)
	{
		if (materials[triangle.material()].isTranslucent())
		{
			boxes[triangle.material()].grow(triangle.bounds());
		}
	}
	std::vector<char> holdsLight(materials.size(), 0);
	const auto lightAt = [&](const Point3f &p) {
		for (std::size_t m = 0; m < boxes.size(); ++m)
		{
			if (glm::all(glm::greaterThanEqual(p, boxes[m].min)) &&
				glm::all(glm::lessThanEqual(p, boxes[m].max)))
			{
				holdsLight[m] = 1;
			}
		}
	};
	for (const PointLight &light : pointLights)
	{
		if (light.distant == 0u)
		{
			lightAt(light.position);
		}
	}
	for (const std::uint32_t index : areaLights.triangles())
	{
		lightAt(triangles[index].bounds().centroid());
	}
	AreaLights aimed;
	for (std::size_t i = 0; i < triangles.size(); ++i)
	{
		if (holdsLight[triangles[i].material()] != 0)
		{
			aimed.add(static_cast<std::uint32_t>(i), triangles[i]);
		}
	}
	return aimed;
}

void checkEnvironmentIntensity(float intensity)
{
	if (!(intensity >= 0.f && intensity <= 1e6f))
	{
		throw std::invalid_argument("An environment map's intensity must be in [0, 1e6]");
	}
}

void checkEnvironmentRotation(float degrees)
{
	if (!(std::abs(degrees) <= 1e6f))
	{
		throw std::invalid_argument("An environment map's rotation must be in [-1e6, 1e6] degrees");
	}
}
} // namespace

void Scene::updateBvh() const
{
	if (!m_bvhStale.load(std::memory_order_acquire))
	{
		return;
	}
	const std::lock_guard<std::mutex> lock(m_bvhMutex);
	if (!m_bvhStale.load(std::memory_order_relaxed))
	{
		return; // another thread built it while this one waited
	}
	std::vector<Aabb> bounds;
	bounds.reserve(m_triangles.size());
	for (const Triangle &triangle : m_triangles)
	{
		bounds.push_back(triangle.bounds());
	}
	m_bvh = Bvh(bounds);
	// Store the triangles in the tree's order: leaf i's are then at its offset in m_triangles.
	const std::vector<std::uint32_t> &order = m_bvh.order();
	std::vector<Triangle> triangles;
	std::vector<TriangleShading> shading;
	triangles.reserve(order.size());
	shading.reserve(order.size());
	std::vector<std::uint32_t> newIndex(order.size());
	for (std::size_t i = 0; i < order.size(); ++i)
	{
		triangles.push_back(m_triangles[order[i]]);
		shading.push_back(m_shading[order[i]]);
		newIndex[order[i]] = static_cast<std::uint32_t>(i);
	}
	m_triangles = std::move(triangles);
	m_shading = std::move(shading);
	m_areaLights.renumber(newIndex);
	m_translucent = aimedTranslucent(m_triangles, m_materials, m_pointLights, m_areaLights);
	// Flag 4 on the triangles light sampling aims at, for the MIS weight of a bounce that finds one
	// (shaders/path.slang).
	for (Triangle &triangle : m_triangles)
	{
		triangle.m_smooth &= ~4u;
	}
	for (const std::uint32_t index : m_translucent.triangles())
	{
		m_triangles[index].m_smooth |= 4u;
	}
	m_bvhStale.store(false, std::memory_order_release);
}

SceneArrays Scene::arrays() const
{
	updateBvh();
	return {m_triangles,   m_shading,
			m_materials,   m_textures,
			m_texels,	   m_bvh,
			m_areaLights,  m_translucentSampling ? m_translucent : AreaLights::none(),
			m_pointLights, m_sky,
			m_environment, m_environmentDistribution};
}

void Scene::setTranslucentSampling(bool on)
{
	m_translucentSampling = on;
}

void Scene::setSky(const Sky &sky)
{
	m_sky = sky;
}

void Scene::setEnvironment(Environment environment)
{
	const auto values = static_cast<std::uint64_t>(environment.width) * environment.height * 3;
	if ((environment.width == 0) != (environment.height == 0) ||
		environment.texels.size() != values || values > 0xffffffffu)
	{
		throw std::invalid_argument("An environment map's texels must be width x height x 3 "
									"values, at most 2^32 - 1, and both sizes 0 or neither");
	}
	checkEnvironmentIntensity(environment.intensity);
	checkEnvironmentRotation(environment.rotation);
	m_environmentDistribution = EnvironmentDistribution(environment);
	m_environment = std::move(environment);
}

void Scene::setEnvironmentIntensity(float intensity)
{
	checkEnvironmentIntensity(intensity);
	m_environment.intensity = intensity;
}

void Scene::setEnvironmentRotation(float degrees)
{
	checkEnvironmentRotation(degrees);
	m_environment.rotation = degrees;
}

const Environment &Scene::environment() const
{
	return m_environment;
}

std::optional<Intersection> Scene::intersect(const Ray &r) const
{
	return intersectScene(arrays(), r);
}

unsigned Scene::numberOfLights() const
{
	return static_cast<unsigned>(m_pointLights.size()) + (m_areaLights.empty() ? 0u : 1u) +
		   (m_environmentDistribution.empty() ? 0u : 1u);
}

LightSample Scene::sampleLight(const Point3f &from, Rng &rng) const
{
	if (numberOfLights() == 0)
	{
		throw std::logic_error("The scene has no light sources");
	}
	return sampleLightInScene(arrays(), from, rng);
}

float Scene::lightPdfSolidAngle(const Point3f &from, const Point3f &point,
								const Normal3f &normal) const
{
	return lightPdfInScene(arrays(), from, point, normal);
}

bool Scene::isPointVisible(const Point3f &pointFrom, const Point3f &point) const
{
	return pointVisibleInScene(arrays(), pointFrom, point);
}

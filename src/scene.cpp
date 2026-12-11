#include <algorithm>
#include <limits>
#include <stdexcept>
#include "scene.h"
#include "shaders.h"

TextureId Scene::addTexture(const Texture &texture)
{
	const std::vector<std::uint32_t> &texels = texture.texels();
	if (texels.size() > std::numeric_limits<std::uint32_t>::max() - m_texels.size() ||
		m_textures.size() >= kNoTexture)
	{
		throw std::length_error("The scene's textures are too large");
	}
	m_textures.push_back(
		{static_cast<std::uint32_t>(m_texels.size()), texture.width(), texture.height()});
	m_texels.insert(m_texels.end(), texels.begin(), texels.end());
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
		// Bit 1: shading data; bit 2: also a normal map, so that a hit need not read the material
		// to find out (about 2% of a GPU render of a scene with texture coordinates).
		const bool normalMapped = m_materials[triangle.material()].normalMap() != kNoTexture;
		m_triangles.back().m_smooth = shading.empty() ? 0u : normalMapped ? 3u : 1u;
		m_shading.push_back(shading.empty() ? TriangleShading::flat(triangle) : shading[i]);
	}
	m_bvhStale = true;
}

void Scene::addSphere(const Sphere &sphere)
{
	if (sphere.material() >= m_materials.size())
	{
		throw std::invalid_argument("A sphere uses a material that is not in the scene");
	}
	if (!m_materials[sphere.material()].emission().isBlack())
	{
		throw std::invalid_argument("An emitting sphere is not supported yet; use a mesh");
	}
	m_spheres.push_back(sphere);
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
}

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
	bounds.reserve(m_triangles.size() + m_spheres.size());
	for (const Triangle &triangle : m_triangles)
	{
		bounds.push_back(triangle.bounds());
	}
	for (const Sphere &sphere : m_spheres)
	{
		bounds.push_back(sphere.bounds());
	}
	m_bvh = Bvh(bounds);
	m_bvhStale.store(false, std::memory_order_release);
}

SceneArrays Scene::arrays() const
{
	updateBvh();
	return {m_triangles, m_shading, m_spheres,	  m_materials,	 m_textures,
			m_texels,	 m_bvh,		m_areaLights, m_pointLights, m_sky};
}

void Scene::setSky(const Sky &sky)
{
	m_sky = sky;
}

std::optional<Intersection> Scene::intersect(const Ray &r) const
{
	return intersectScene(arrays(), r);
}

unsigned Scene::numberOfLights() const
{
	return static_cast<unsigned>(m_pointLights.size()) + (m_areaLights.empty() ? 0u : 1u);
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

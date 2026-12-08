#include <algorithm>
#include <limits>
#include <stdexcept>
#include "scene.h"
#include "shaders.h"

MaterialId Scene::addMaterial(const Material &material)
{
	m_materials.push_back(material);
	return static_cast<MaterialId>(m_materials.size() - 1);
}

void Scene::addMesh(const std::vector<Triangle> &mesh)
{
	// Check the whole mesh first, so that a rejected one leaves the scene as it was.
	if (!std::all_of(mesh.begin(), mesh.end(), [this](const Triangle &triangle) {
			return triangle.material() < m_materials.size();
		}))
	{
		throw std::invalid_argument("A mesh uses a material that is not in the scene");
	}
	for (const Triangle &triangle : mesh)
	{
		m_triangles.push_back(triangle);
		const Color &emission = m_materials[triangle.material()].emission();
		if (!emission.isBlack())
		{
			m_areaLights.add(triangle, emission);
		}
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

std::optional<Intersection> Scene::intersect(const Ray &r) const
{
	updateBvh();
	return intersectScene({m_triangles, m_spheres, m_materials, m_bvh}, r);
}

unsigned Scene::numberOfLights() const
{
	return static_cast<unsigned>(m_pointLights.size()) + (m_areaLights.empty() ? 0u : 1u);
}

LightSample Scene::sampleLight(const Point3f &from, Rng &rng) const
{
	const unsigned count = numberOfLights();
	if (count == 0)
	{
		throw std::logic_error("The scene has no light sources");
	}
	// Index 0 is the emitting triangles, if there are any; the point lights follow.
	unsigned index = rng.nextIndex(count);
	LightSample sample;
	if (!m_areaLights.empty())
	{
		if (index == 0)
		{
			Normal3f lightNormal;
			Color emission;
			const Point3f point = m_areaLights.samplePoint(rng, lightNormal, emission);
			sample.ray = Ray(from, normalize(point - from));
			// The light emits only on the side its normal faces; edge-on samples (cos = 0) are
			// discarded too, since the solid angle pdf divides by cos.
			if (!(dot(lightNormal, sample.ray.direction * -1.f) > 0.f))
			{
				return sample;
			}
			sample.pdf = m_areaLights.pdfSolidAngle(from, point, lightNormal) / count;
			if (isPointVisible(from, point))
			{
				sample.emission = emission;
			}
			return sample;
		}
		--index;
	}

	const PointLight &light = m_pointLights[index];
	sample.isDelta = true;
	sample.pdf = 1.f / count;
	sample.ray = Ray(from, light.position - from);
	if (!isPointVisible(from, light.position))
	{
		return sample;
	}
	const float r2 = lengthSquared(light.position - from);
	if (r2 < 1e-12f)
	{
		return sample; // the shaded point is at the light: the 1/r^2 falloff would be infinite
	}
	sample.emission = light.color * light.intensity * kInvPi / (4 * r2);
	return sample;
}

float Scene::lightPdfSolidAngle(const Point3f &from, const Point3f &point,
								const Normal3f &normal) const
{
	if (m_areaLights.empty())
	{
		return 0.f;
	}
	return m_areaLights.pdfSolidAngle(from, point, normal) / numberOfLights();
}

namespace
{
// Occluders closer than this to either end of the segment are ignored. At the target end a point
// lying on a surface (a sample on a ceiling light that is coplanar with other geometry) is not
// shadowed by it; at the start it keeps the surface the ray leaves from from shadowing itself.
constexpr float kShadowEpsilon = 1e-3f;

// At the target end the margin also grows with the numbers involved, because the rounding error of
// a hit distance does: the target may be on an emitting triangle, which must not block the ray
// aimed at it.
constexpr float kShadowRelativeEpsilon = 2e-6f;
} // namespace

bool Scene::isPointVisible(const Point3f &pointFrom, const Point3f &point) const
{
	Vec3f toPoint = point - pointFrom;
	float distance = glm::length(toPoint);
	if (distance <= kShadowEpsilon)
	{
		return true;
	}

	Ray ray(pointFrom, toPoint / distance);
	const Vec3f magnitude = glm::abs(point);
	const float size = std::max(magnitude.x, std::max(magnitude.y, magnitude.z)) + distance;
	float maxT = distance - std::max(kShadowEpsilon, kShadowRelativeEpsilon * size);
	updateBvh();
	// Hits within epsilon of the start are the surface the ray leaves from.
	return !occludedInScene({m_triangles, m_spheres, m_materials, m_bvh}, ray, kShadowEpsilon,
							maxT);
}

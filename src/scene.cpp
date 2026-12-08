#include <algorithm>
#include <stdexcept>
#include "scene.h"

MaterialId Scene::addMaterial(const Material &material)
{
	m_materials.push_back(material);
	return static_cast<MaterialId>(m_materials.size() - 1);
}

void Scene::addObject(std::unique_ptr<TriangleMesh> objectPtr)
{
	if (objectPtr == nullptr)
	{
		throw std::invalid_argument("A null mesh cannot be added to the scene");
	}
	if (!objectPtr->allMaterialIdsValid(m_materials.size()))
	{
		throw std::invalid_argument("A mesh uses a material that is not in the scene");
	}
	for (const Triangle &triangle : objectPtr->triangles())
	{
		const Color &emission = m_materials[triangle.material()].emission();
		if (!emission.isBlack())
		{
			m_areaLights.add(triangle, emission);
		}
	}
	m_objects.push_back(std::move(*objectPtr));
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
}

void Scene::addPointLight(const PointLight &light)
{
	m_pointLights.push_back(light);
}

std::optional<Intersection> Scene::intersect(const Ray &r) const
{
	std::optional<Intersection> firstHit;
	bool firstEmits = false;
	const auto consider = [&](const std::optional<Intersection> &intersection) {
		if (!intersection.has_value())
		{
			return;
		}
		const bool emits = !m_materials[intersection->material].emission().isBlack();
		// Of exactly equally distant hits the emitting one wins, so that a light lying in a ceiling
		// shows whatever order they were added in.
		if (!firstHit.has_value() || intersection->t < firstHit->t ||
			(intersection->t == firstHit->t && emits && !firstEmits))
		{
			firstHit.emplace(intersection.value());
			firstEmits = emits;
		}
	};
	for (const TriangleMesh &object : m_objects)
	{
		consider(object.intersect(r));
	}
	for (const Sphere &sphere : m_spheres)
	{
		consider(sphere.intersect(r));
	}
	// Only the side the winding normal faces emits.
	if (firstEmits && firstHit->frontFace)
	{
		firstHit->emission = m_materials[firstHit->material].emission();
	}
	return firstHit;
}

unsigned Scene::numberOfLights() const
{
	return static_cast<unsigned>(m_pointLights.size()) + (m_areaLights.empty() ? 0u : 1u);
}

LightSample Scene::sampleLight(const Point3f &from) const
{
	const unsigned count = numberOfLights();
	if (count == 0)
	{
		throw std::logic_error("The scene has no light sources");
	}
	// Index 0 is the emitting triangles, if there are any; the point lights follow.
	unsigned index = static_cast<unsigned>(rng::nextInt(0, static_cast<int>(count) - 1));
	LightSample sample;
	if (!m_areaLights.empty())
	{
		if (index == 0)
		{
			Normal3f lightNormal;
			Color emission;
			const Point3f point = m_areaLights.samplePoint(lightNormal, emission);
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
	for (const TriangleMesh &object : m_objects)
	{
		// Any hit will do (no nearest-hit search), and hits within epsilon of the start are the
		// origin surface itself.
		if (object.occluded(ray, kShadowEpsilon, maxT))
		{
			return false;
		}
	}
	for (const Sphere &sphere : m_spheres)
	{
		if (sphere.occluded(ray, kShadowEpsilon, maxT))
		{
			return false;
		}
	}
	return true;
}

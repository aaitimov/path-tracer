#include <algorithm>
#include <iostream>
#include <exception>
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
	m_objects.push_back(std::move(*objectPtr));
}

void Scene::addSphere(const Sphere &sphere)
{
	if (sphere.getMaterial() >= m_materials.size())
	{
		throw std::invalid_argument("A sphere uses a material that is not in the scene");
	}
	m_spheres.push_back(sphere);
}

int Scene::addLightSource(std::unique_ptr<Light> lightSourcePtr)
{
	if (!lightSourcePtr->allMaterialIdsValid(m_materials.size()))
	{
		throw std::invalid_argument("A light uses a material that is not in the scene");
	}
	m_lights.push_back(std::move(lightSourcePtr));
	return m_lights.size() - 1;
}

std::optional<Intersection> Scene::getIntersection(const Ray &r) const
{
	std::optional<Intersection> firstHit;
	for (const auto &light : m_lights)
	{
		auto intersection = light->getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
		}
	}
	for (const TriangleMesh &object : m_objects)
	{
		auto intersection = object.getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
		}
	}
	for (const Sphere &sphere : m_spheres)
	{
		auto intersection = sphere.getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
		}
	}
	return firstHit;
}

namespace
{
// Occluders closer than this to either end of the segment are ignored. At the target end a point lying
// on a surface (a sample on a ceiling light that is coplanar with other geometry) is not shadowed by
// it; at the start it keeps the surface the ray leaves from from shadowing itself.
constexpr float kShadowEpsilon = 1e-3f;
} // namespace

bool Scene::isPointVisible(const Vec3f &pointFrom, const Vec3f &point) const
{
	Vec3f toPoint = point - pointFrom;
	float distance = glm::length(toPoint);
	if (distance <= kShadowEpsilon)
	{
		return true;
	}

	Ray ray(pointFrom, toPoint / distance);
	float maxT = distance - kShadowEpsilon;
	for (const TriangleMesh &object : m_objects)
	{
		// Any hit will do (no nearest-hit search), and hits within epsilon of the start are the
		// origin surface itself.
		if (object.hasIntersection(ray, kShadowEpsilon, maxT))
		{
			return false;
		}
	}
	for (const Sphere &sphere : m_spheres)
	{
		if (sphere.hasIntersection(ray, kShadowEpsilon, maxT))
		{
			return false;
		}
	}
	return true;
}

const Light &Scene::chooseRandomLight() const
{
	if (m_lights.empty())
	{
		throw std::logic_error("The scene has no light sources");
	}
	Random r;
	return *m_lights[r.nextInt(0, static_cast<int>(m_lights.size()) - 1)];
}

unsigned Scene::numberOfLights() const
{
	return m_lights.size();
}

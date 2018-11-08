#include <algorithm>
#include <iostream>
#include <exception>
#include "scene.h"

Scene::Scene(const Scene &scene)
{
	m_objects = scene.m_objects;
	m_lightSources = scene.m_lightSources;
}

void Scene::addObject(std::unique_ptr<TriangleMesh> objectPtr)
{
	m_objects.push_back(objectPtr);
}

void Scene::addLightSource(std::unique_ptr<LightSource> lightSourcePtr)
{
	m_lightSources.push_back(lightSourcePtr);
}

std::optional<Intersection> Scene::getIntersection(Ray r) const
{
	std::optional<Intersection> firstHit;
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || intersection->t < firstHit->t))
		{
			firstHit.emplace(intersection.value);
		}
	}
	for (auto i = 0; i < m_lightSources.size(); i++)
	{
		auto intersection = m_lightSources[i]->getShape().getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || intersection->t < firstHit->t))
		{
			firstHit.emplace(intersection.value);
			firstHit->lightSourceID = i;
		}
	}
	return firstHit;
}

bool Scene::isLightVisible(Vec3 point, LightSample sample) const
{
	auto sourceIntersection = sample.surface.getIntersection(sample.ray);
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(sample.ray);
		if (intersection.has_value() > 0 && intersection->t < sourceIntersection->t)
		{
			return false;
		}
	}
	return true;
}

const std::vector<std::unique_ptr<LightSource>> &Scene::getLightSources() const
{
	return m_lightSources;
}
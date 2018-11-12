#include <algorithm>
#include <iostream>
#include <exception>
#include "scene.h"

void Scene::addObject(std::unique_ptr<TriangleMesh> objectPtr)
{
	m_objects.push_back(std::move(objectPtr));
}

int Scene::addLightSource(std::unique_ptr<Light> lightSourcePtr)
{
	m_lightSources.push_back(std::move(lightSourcePtr));
	return m_lightSources.size() - 1;
}

std::optional<Intersection> Scene::getIntersection(Ray r) const
{
	std::optional<Intersection> firstHit;
	for (auto i = 0; i < m_lightSources.size(); i++)
	{
		auto intersection = m_lightSources[i]->getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
			firstHit->lightID = i;
		}
	}
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
		}
	}
	return firstHit;
}

bool Scene::isLightVisible(const Ray &ray, unsigned lightId) const
{
	auto sourceIntersection = m_lightSources[lightId]->getIntersection(ray);
	if (!sourceIntersection.has_value()) {
		return false;
	}
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(ray);
		if (intersection.has_value() && intersection->t < sourceIntersection->t)
		{
			return false;
		}
	}
	return true;
}

unsigned Scene::chooseRandomLight() const
{
	Random r;
	return r.nextInt(0, m_lightSources.size() - 1);
}

const Light &Scene::getLight(unsigned id) const
{
	return *m_lightSources[id];
}

unsigned Scene::numberOfLights() const
{
	return m_lightSources.size();
}
#include <algorithm>
#include <iostream>
#include <exception>
#include "scene.h"

Scene::Scene(const Scene &scene)
{
	m_objects = scene.m_objects;
	m_lightSources = scene.m_lightSources;
}

void Scene::addObject(std::shared_ptr<TriangleMesh> objectPtr)
{
	m_objects.push_back(objectPtr);
}

void Scene::addLightSource(std::shared_ptr<LightSource> lightSourcePtr)
{
	m_lightSources.push_back(lightSourcePtr);
}

Intersection Scene::getIntersection(Ray r) const
{
	double tmin = HUGE_VAL;
	Intersection firstHit = Intersection::none();
	for (int j = 0; j < m_objects.size(); j++)
	{
		Intersection i = m_objects[j]->getIntersection(r);
		if (i.t > 0 && i.t < tmin)
		{
			tmin = i.t;
			firstHit = i;
		}
	}
	for (int j = 0; j < m_lightSources.size(); j++)
	{
		Intersection i = m_lightSources[j]->getShape()->getIntersection(r);
		if (i.t > 0 && i.t < tmin)
		{
			tmin = i.t;
			firstHit = i;
			firstHit.lightSource = m_lightSources[j];
		}
	}
	return firstHit;
}

bool Scene::isLightVisible(Vec3 point, LightSample sample) const
{
	Intersection sourceIntersection = sample.surface->getIntersection(sample.ray);
	for (int j = 0; j < m_objects.size(); j++)
	{
		Intersection i = m_objects[j]->getIntersection(sample.ray);
		if (i.t > 0 && i.t < sourceIntersection.t)
		{
			return false;
		}
	}
	return true;
}

const std::vector<std::shared_ptr<LightSource>> &Scene::getLightSources() const
{
	return m_lightSources;
}
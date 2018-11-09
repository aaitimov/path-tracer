#include <algorithm>
#include <iostream>
#include <exception>
#include "scene.h"

void Scene::addObject(std::unique_ptr<TriangleMesh> objectPtr)
{
	m_objects.push_back(std::move(objectPtr));
}

int Scene::addLightSource(std::unique_ptr<LightSource> lightSourcePtr)
{
	m_lightSources.push_back(std::move(lightSourcePtr));
	return m_lightSources.size() - 1;
}

std::optional<Intersection> Scene::getIntersection(Ray r) const
{
	std::optional<Intersection> firstHit;
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t > 0 && intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
		}
	}
	for (auto i = 0; i < m_lightSources.size(); i++)
	{
		auto intersection = m_lightSources[i]->getShape().getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t > 0 && intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection.value());
			firstHit->lightSourceID = i;
		}
	}
	return firstHit;
}

bool Scene::isLightVisible(const Vec3 &point, const LightSample &sample) const
{
	auto sourceIntersection = sample.surface.getIntersection(sample.ray);
	for (auto i = 0; i < m_objects.size(); i++)
	{
		auto intersection = m_objects[i]->getIntersection(sample.ray);
		if (intersection.has_value() && intersection->t < sourceIntersection->t)
		{
			return false;
		}
	}
	return true;
}

const LightSource &Scene::randomLightSource() const
{
	Random r;
	return *m_lightSources[r.nextInt(0, m_lightSources.size() - 1)];
}

const LightSource &Scene::getLightSource(unsigned id) const
{
	return *m_lightSources[id];
}

unsigned Scene::getNumberOfLightSources() const
{
	return m_lightSources.size();
}
#pragma once
#include <vector>
#include <memory>s
#include "geometry.h"
#include "random.h"
#include "objects.h"
#include "light.h"

class Scene
{
private:
	std::vector<std::shared_ptr<TriangleMesh>> m_objects;
	std::vector<std::shared_ptr<LightSource>> m_lightSources;

public:
	Scene(){};

	Scene(const Scene &scene);

	void addObject(std::shared_ptr<TriangleMesh> objectPtr);

	void addLightSource(std::shared_ptr<LightSource> lightSourcePtr);

	Intersection getIntersection(Ray r) const;

	const std::vector<std::shared_ptr<LightSource>> &getLightSources() const;

	bool isLightVisible(Vec3 point, LightSample sample) const;
};

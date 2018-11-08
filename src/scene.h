#pragma once
#include <vector>
#include <memory>
#include <optional>
#include "geometry.h"
#include "random.h"
#include "objects.h"
#include "light.h"

class Scene
{
private:
	std::vector<std::unique_ptr<TriangleMesh>> m_objects;
	std::vector<std::unique_ptr<LightSource>> m_lightSources;

public:
	Scene(){};

	Scene(const Scene &scene);

	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	void addLightSource(std::unique_ptr<LightSource> lightSourcePtr);

	std::optional<Intersection> getIntersection(Ray r) const;

	const std::vector<std::unique_ptr<LightSource>> &getLightSources() const;

	bool isLightVisible(Vec3 point, LightSample sample) const;
};

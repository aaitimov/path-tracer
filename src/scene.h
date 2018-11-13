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
	std::vector<std::unique_ptr<Light>> m_lightSources;

  public:
	Scene(){};

	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	/* Returns light source ID */
	int addLightSource(std::unique_ptr<Light> lightSourcePtr);

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const Light &getLight(unsigned id) const;

	unsigned chooseRandomLight() const;

	unsigned numberOfLights() const;

	bool isPointVisible(const Vec3f &pointFrom, const Vec3f &point) const;
};

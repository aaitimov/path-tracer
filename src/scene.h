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

	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	/* Returns light source ID */
	int addLightSource(std::unique_ptr<LightSource> lightSourcePtr);

	std::optional<Intersection> getIntersection(Ray r) const;

	const LightSource &getLightSource(unsigned id) const;

	const LightSource &randomLightSource() const;

	unsigned getNumberOfLightSources() const;

	bool isLightVisible(const Vec3f &point, const LightSample &sample) const;
};

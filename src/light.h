#pragma once
#include <cstdint>
#include <vector>
#include "color.h"
#include "geometry.h"
#include "objects.h"

/* A light without a surface: it shines equally in all directions from one point, so only light
 * sampling can find it. Has the layout of PointLightData in shaders/lights.slang. */
struct PointLight
{
	Point3f position;
	float intensity;
	Color color;
	std::uint32_t pad = 0;
};

/* A direction towards a light, picked from a point (Scene::sampleLight). */
struct LightSample
{
	Ray ray;			  // from the point towards the light
	Color emission;		  // the light arriving along it; black if blocked or from the back
	float pdf = 0.f;	  // per unit solid angle (1 for a point light); includes choosing the light
	bool isDelta = false; // a point light: a bounce can never hit it
};

/* All the emitting triangles of a scene, as one light: shaders/lights.slang picks a triangle with
 * a probability proportional to its area and then a point on it, so every point of the emitting
 * surface is equally likely. A triangle emits only on the side its normal faces. This holds what
 * the sampling needs: which of the scene's triangles emit, and the running total of their areas. */
class AreaLights
{
private:
	std::vector<std::uint32_t> m_triangles; // indices into the scene's triangles
	std::vector<float> m_cumulativeArea;	// m_cumulativeArea[i]: areas of triangles 0..i added up
	float m_area = 0.f;

public:
	/* Triangle number `index` of the scene emits. A triangle without area is ignored: it has no
	 * points to sample. */
	void add(std::uint32_t index, const Triangle &triangle);

	bool empty() const
	{
		return m_triangles.empty();
	}

	const std::vector<std::uint32_t> &triangles() const
	{
		return m_triangles;
	}

	const std::vector<float> &cumulativeArea() const
	{
		return m_cumulativeArea;
	}

	float area() const
	{
		return m_area;
	}
};

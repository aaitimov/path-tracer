#pragma once
#include <cstdint>
#include <vector>
#include "color.h"
#include "geometry.h"
#include "objects.h"

/* A light without a surface, so only light sampling can find it. Has the layout of PointLightData
 * in shaders/lights.slang. Either
 *   - a point light (distant = 0): it shines equally in all directions from `position`, with
 *     `intensity` the power it emits in all, or
 *   - a sun (distant = 1): infinitely far away, so its light arrives from one direction everywhere,
 *     with parallel rays and hard shadows. `position` is then the unit direction towards it, and
 *     `intensity` its irradiance: the power per unit area on a surface facing it. */
struct PointLight
{
	Point3f position;
	float intensity;
	Color color;
	std::uint32_t distant = 0;
};

/* The light arriving along rays that hit nothing: `horizon` looking level (and below), blending
 * into `zenith` straight up (skyRadiance in shaders/lights.slang). Black, the default, is no sky.
 */
struct Sky
{
	Color horizon;
	Color zenith;
};

/* A direction towards a light, picked from a point (Scene::sampleLight). */
struct LightSample
{
	Ray ray;		// from the point towards the light
	Color emission; // the light arriving along it; black if blocked or from the back
	float pdf =
		0.f; // per unit solid angle (1 for a point light or a sun); includes choosing the light
	bool isDelta = false; // a point light or a sun: a bounce never hits it
};

/* All the emitting triangles of a scene, as one light: shaders/lights.slang picks a triangle with
 * a probability proportional to its area and then a point on it, so every point of the emitting
 * surface is equally likely. A triangle emits only on the side its normal faces. This holds what
 * the sampling needs: which of the scene's triangles emit, and the running total of their areas.
 * The translucent triangles that light sampling aims at too (Material::isTranslucent, with a
 * light inside) are kept the same way. */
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

	/* No triangles. */
	static const AreaLights &none()
	{
		static const AreaLights empty;
		return empty;
	}

	const std::vector<std::uint32_t> &triangles() const
	{
		return m_triangles;
	}

	/* The scene's triangles were reordered: the one at index i is now at newIndex[i]. */
	void renumber(const std::vector<std::uint32_t> &newIndex)
	{
		for (std::uint32_t &index : m_triangles)
		{
			index = newIndex[index];
		}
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

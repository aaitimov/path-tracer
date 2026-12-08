#pragma once
#include <vector>
#include "color.h"
#include "geometry.h"
#include "objects.h"
#include "random.h"

/* A light without a surface: it shines equally in all directions from one point, so only light
 * sampling can find it. */
struct PointLight
{
	Point3f position;
	Color color;
	float intensity;
};

/* A direction towards a light, picked from a point (Scene::sampleLight). */
struct LightSample
{
	Ray ray;			  // from the point towards the light
	Color emission;		  // the light arriving along it; black if blocked or from the back
	float pdf = 0.f;	  // per unit solid angle (1 for a point light); includes choosing the light
	bool isDelta = false; // a point light: a bounce can never hit it
};

/* All the emitting triangles of a scene, sampled as one light: a triangle is picked with a
 * probability proportional to its area and then a point on it, so every point of the emitting
 * surface is equally likely. A triangle emits only on the side its normal faces. */
class AreaLights
{
private:
	std::vector<Triangle> m_triangles;
	std::vector<Color> m_emission;		 // per triangle
	std::vector<float> m_cumulativeArea; // m_cumulativeArea[i]: areas of triangles 0..i added up
	float m_area = 0.f;

public:
	/* A triangle without area is ignored: it has no points to sample. */
	void add(const Triangle &triangle, const Color &emission);

	bool empty() const;

	/* A point of the emitting surface, with the surface normal and emission there. Draws three
	 * numbers from `rng`. Not to be called when empty(). */
	Point3f samplePoint(Rng &rng, Normal3f &normal, Color &emission) const;

	/* The density, per unit solid angle seen from `from`, with which samplePoint picks the
	 * direction towards `point` on the emitting surface. `normal` is the surface normal there, on
	 * the side facing `from`. 0 when seen edge-on. */
	float pdfSolidAngle(const Point3f &from, const Point3f &point, const Normal3f &normal) const;
};

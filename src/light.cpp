#include "light.h"
#include <algorithm>
#include <cmath>

void AreaLights::add(const Triangle &triangle, const Color &emission)
{
	const float area = triangle.area();
	if (!(area > 0.f))
	{
		return;
	}
	m_area += area;
	m_triangles.push_back(triangle);
	m_emission.push_back(emission);
	m_cumulativeArea.push_back(m_area);
}

bool AreaLights::empty() const
{
	return m_triangles.empty();
}

Point3f AreaLights::samplePoint(Rng &rng, Normal3f &normal, Color &emission) const
{
	// Pick a point of [0, total area) and find the triangle whose slice of the running total
	// contains it.
	const float target = rng.nextFloat() * m_area;
	const auto slice = std::upper_bound(m_cumulativeArea.begin(), m_cumulativeArea.end(), target);
	const std::size_t index = std::min(static_cast<std::size_t>(slice - m_cumulativeArea.begin()),
									   m_triangles.size() - 1);
	emission = m_emission[index];
	// Drawn in separate statements: the evaluation order of function arguments is unspecified.
	const float u1 = rng.nextFloat();
	const float u2 = rng.nextFloat();
	return m_triangles[index].samplePoint(u1, u2, normal);
}

float AreaLights::pdfSolidAngle(const Point3f &from, const Point3f &point,
								const Normal3f &normal) const
{
	// Points are picked uniformly by area (density 1 / area); converting to solid angle at `from`
	// multiplies by distance^2 / cos, with cos the angle between the light's normal and the
	// direction towards `from`.
	const Vec3f toFrom = from - point;
	const float distanceSquared = lengthSquared(toFrom);
	const float cosTheta = dot(normal, toFrom) / std::sqrt(distanceSquared);
	if (!(cosTheta > 0.f))
	{
		return 0.f;
	}
	return distanceSquared / (m_area * cosTheta);
}

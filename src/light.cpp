#include "light.h"

void AreaLights::add(std::uint32_t index, const Triangle &triangle)
{
	const float area = triangle.area();
	if (!(area > 0.f))
	{
		return;
	}
	m_area += area;
	m_triangles.push_back(index);
	m_cumulativeArea.push_back(m_area);
}

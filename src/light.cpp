#include <iostream>
#include "light.h"
#include "sample.h"
#include "random.h"

AreaLight::AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor)
	: m_shape(std::move(shape)), m_emissiveColor(emissiveColor) {}



Vec3f AreaLight::samplePoint(float &pdf) const
{
	pdf = 1.0f / m_shape->area();

	return m_shape->samplePoint();
}

Color AreaLight::emission(const Vec3f point) const
{
	return m_emissiveColor;
}

std::optional<Intersection> AreaLight::getIntersection(const Ray &ray) const {
	return m_shape->getIntersection(ray);
}
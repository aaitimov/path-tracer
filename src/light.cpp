#include <iostream>
#include <cmath>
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

std::optional<Intersection> AreaLight::getIntersection(const Ray &ray) const
{
	return m_shape->getIntersection(ray);
}

PointLight::PointLight(const Vec3f &point, const Color &emissiveColor, float intensity)
	: m_point(point), m_emissiveColor(emissiveColor), m_intensity(intensity) {}

Vec3f PointLight::samplePoint(float &pdf) const
{
	pdf = 1;
	return m_point;
}

Color PointLight::emission(const Vec3f point) const
{
	float r2 = (m_point - point).norm();
	return m_emissiveColor * m_intensity / (4 * M_PI * r2);
}

std::optional<Intersection> PointLight::getIntersection(const Ray &ray) const
{
	// float tx = (m_point.x - ray.origin.x) / ray.direction.x;
	// float ty = (m_point.y - ray.origin.y) / ray.direction.y;
	// float tz = (m_point.z - ray.origin.z) / ray.direction.z;

	// float threshold = 1.0f;

	// if (std::abs(tx - ty) < threshold && std::abs(ty - tz) < threshold) {
	// 	return std::optional<Intersection>(Intersection(tx, Triangle(Vec3f(), Vec3f(), Vec3f(), Material())));
	// }

	return std::nullopt;
}
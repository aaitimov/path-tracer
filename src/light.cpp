#include <cmath>
#include "light.h"
#include "sample.h"
#include "random.h"

AreaLight::AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor)
	: m_shape(std::move(shape)), m_emissiveColor(emissiveColor)
{
}

Color AreaLight::sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	Vec3f lightNormal;
	Vec3f pointSample = m_shape->samplePoint(lightNormal);
	lightRay = Ray(surfacePoint, normalize(pointSample - surfacePoint));

	float cosTheta = dot(lightNormal, lightRay.direction * -1.f);
	pdf = lengthSquared(pointSample - surfacePoint) / (m_shape->area() * std::abs(cosTheta));

	if (cosTheta >= 0 && scene.isPointVisible(surfacePoint, pointSample))
	{
		return m_emissiveColor;
	}
	return Color();
}

std::optional<Intersection> AreaLight::getIntersection(const Ray &ray) const
{
	auto intersection = m_shape->getIntersection(ray);
	if (intersection.has_value())
	{
		intersection->emission = m_emissiveColor;
	}
	return intersection;
}

PointLight::PointLight(const Vec3f &point, const Color &emissiveColor, float intensity)
	: m_point(point), m_emissiveColor(emissiveColor), m_intensity(intensity)
{
}

Color PointLight::sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	pdf = 1.f;
	lightRay = Ray(surfaceNormal, m_point - surfacePoint);
	float r2 = lengthSquared(m_point - surfacePoint);
	return m_emissiveColor * m_intensity * M_1_PI / (4 * r2);
}

std::optional<Intersection> PointLight::getIntersection(const Ray &ray) const
{
	return std::nullopt;
}

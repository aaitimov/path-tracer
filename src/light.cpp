#include <cmath>
#include "light.h"
#include "sample.h"
#include "random.h"

AreaLight::AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor)
	: m_shape(std::move(shape)), m_emissiveColor(emissiveColor) {}

Color AreaLight::sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	Vec3f lightNormal;
	Vec3f pointSample = m_shape->samplePoint(lightNormal);
	pdf = 1.0f / m_shape->area();

	lightRay = Ray(surfacePoint, normalize(pointSample - surfacePoint));
	if (dot(surfaceNormal, lightRay.direction) >= 0 && scene.isPointVisible(surfacePoint, pointSample))
	{
		return m_emissiveColor * absDot(lightNormal, lightRay.direction);
	}
	return Color();
}

std::optional<Intersection> AreaLight::getIntersection(const Ray &ray) const
{
	auto intersection = m_shape->getIntersection(ray);
	if (intersection.has_value())
	{
		intersection->emission = m_emissiveColor * absDot(intersection->normal, ray.direction);
	}
	return intersection;
}

PointLight::PointLight(const Vec3f &point, const Color &emissiveColor, float intensity)
	: m_point(point), m_emissiveColor(emissiveColor), m_intensity(intensity) {}


// Color PointLight::emission(const Vec3f point) const
// {
// 	float r2 = (m_point - point).norm();
// 	return m_emissiveColor * m_intensity / (4 * M_PI * r2);
// }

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
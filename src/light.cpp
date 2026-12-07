#include "light.h"
#include <stdexcept>

AreaLight::AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor)
	: m_shape(std::move(shape)), m_emissiveColor(emissiveColor)
{
	// The sampling pdf divides by the area, and a surface without area has no points to sample.
	if (m_shape == nullptr || !(m_shape->area() > 0.f))
	{
		throw std::invalid_argument("An area light needs a shape with a positive area");
	}
}

Color AreaLight::sampleEmission(const Scene &scene, const Point3f &surfacePoint,
								const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	Normal3f lightNormal;
	Point3f pointSample = m_shape->samplePoint(lightNormal);
	lightRay = Ray(surfacePoint, normalize(pointSample - surfacePoint));

	// The light emits only on the side its normal faces; edge-on samples (cos = 0) are discarded
	// too, since the solid angle pdf below divides by cos.
	float cosTheta = dot(lightNormal, lightRay.direction * -1.f);
	if (cosTheta <= 0.f)
	{
		pdf = 0.f;
		return Color();
	}
	pdf = lengthSquared(pointSample - surfacePoint) / (m_shape->area() * cosTheta);

	if (scene.isPointVisible(surfacePoint, pointSample))
	{
		return m_emissiveColor;
	}
	return Color();
}

std::optional<Intersection> AreaLight::intersect(const Ray &ray) const
{
	auto intersection = m_shape->intersect(ray);
	if (intersection.has_value())
	{
		intersection->emission = m_emissiveColor;
	}
	return intersection;
}

bool AreaLight::allMaterialIdsValid(std::size_t materialCount) const
{
	return m_shape->allMaterialIdsValid(materialCount);
}

PointLight::PointLight(const Point3f &point, const Color &emissiveColor, float intensity)
	: m_point(point), m_emissiveColor(emissiveColor), m_intensity(intensity)
{
}

Color PointLight::sampleEmission(const Scene &scene, const Point3f &surfacePoint,
								 const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	pdf = 1.f;
	lightRay = Ray(surfacePoint, m_point - surfacePoint);
	if (!scene.isPointVisible(surfacePoint, m_point))
	{
		return Color();
	}
	float r2 = lengthSquared(m_point - surfacePoint);
	if (r2 < 1e-12f)
	{
		return Color(); // the shaded point is at the light: the 1/r^2 falloff would be infinite
	}
	return m_emissiveColor * m_intensity * kInvPi / (4 * r2);
}

std::optional<Intersection> PointLight::intersect(const Ray &ray) const
{
	return std::nullopt;
}

bool PointLight::allMaterialIdsValid(std::size_t) const
{
	return true;
}

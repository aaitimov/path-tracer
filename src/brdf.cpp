#include "brdf.h"
#include <algorithm>
#include "sample.h"

namespace
{
BrdfSample sampleDiffuse(const Material &material, const Normal3f &normal, float u1, float u2)
{
	const Vec3f local = cosineWeightedHemisphereSample(u1, u2);
	const Vec3f direction = glm::normalize(sampleToWorldCoordinates(local, normal));
	const float pdf = absDot(direction, normal) / kPi;
	return {direction, material.color() / kPi, pdf, false};
}

BrdfSample sampleMirror(const Material &material, const Vec3f &wo, const Normal3f &normal)
{
	// The BRDF of a delta lobe is colour / |cos| so that f * |cos| / pdf is the colour; the cosine
	// is clamped so a grazing hit cannot give an infinite value (its |cos| factor then drives the
	// weight to zero instead of NaN).
	constexpr float kMinCosine = 1e-6f;
	const Vec3f direction = glm::normalize(glm::reflect(-wo, normal));
	const float cosine = std::max(absDot(direction, normal), kMinCosine);
	return {direction, material.color() / cosine, 1.f, true};
}
} // namespace

bool isDelta(const Material &material)
{
	return material.type() == Material::Type::Mirror;
}

BrdfSample sampleBrdf(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
					  float u2)
{
	switch (material.type())
	{
	case Material::Type::Diffuse:
		return sampleDiffuse(material, normal, u1, u2);
	case Material::Type::Mirror:
		return sampleMirror(material, wo, normal);
	}
	return sampleDiffuse(material, normal, u1, u2); // unreachable: every type is handled above
}

Color evalBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	(void)wo;
	switch (material.type())
	{
	case Material::Type::Diffuse:
		return glm::dot(wi, normal) > 0.f ? material.color() / kPi : Color(0.f, 0.f, 0.f);
	case Material::Type::Mirror:
		return Color(0.f, 0.f, 0.f);
	}
	return Color(0.f, 0.f, 0.f);
}

float pdfBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	(void)wo;
	switch (material.type())
	{
	case Material::Type::Diffuse:
		return std::max(glm::dot(wi, normal), 0.f) / kPi;
	case Material::Type::Mirror:
		return 0.f;
	}
	return 0.f;
}

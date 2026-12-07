#include "brdf.h"
#include <algorithm>
#include <cmath>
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

// ---- Glossy: a microfacet BRDF with the GGX distribution (Walter et al. 2007), a metal whose
// reflectance at normal incidence is the colour. See docs/techniques.md.

// The roughness a user gives (perceptual, 0 to 1) is squared to get the width alpha of the
// distribution; a floor keeps a nearly-mirror surface from producing enormous pdfs.
float ggxAlpha(const Material &material)
{
	constexpr float kMinAlpha = 1e-3f;
	return std::max(material.roughness() * material.roughness(), kMinAlpha);
}

// D: the share of the surface's microfacets that face the direction h (cosH is its cosine with the
// normal). Normalised so that the integral of D * cosH over the hemisphere is 1.
float ggxD(float cosH, float alpha)
{
	const float a2 = alpha * alpha;
	const float d = cosH * cosH * (a2 - 1.f) + 1.f;
	return a2 / (static_cast<float>(kPi) * d * d);
}

// Smith's masking term for one direction with cosine `cosV` to the normal: the share of the
// microfacets facing the half vector that are visible from that direction.
float smithG1(float cosV, float alpha)
{
	const float a2 = alpha * alpha;
	return 2.f * cosV / (cosV + std::sqrt(a2 + (1.f - a2) * cosV * cosV));
}

// Fresnel reflectance, Schlick's approximation: `f0` at normal incidence, rising to 1 at grazing.
Color schlickFresnel(const Color &f0, float cosTheta)
{
	const float m = 1.f - std::clamp(cosTheta, 0.f, 1.f);
	const float m5 = m * m * m * m * m;
	return Color(f0.r + (1.f - f0.r) * m5, f0.g + (1.f - f0.g) * m5, f0.b + (1.f - f0.b) * m5);
}

Color evalGlossy(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	const float cosI = glm::dot(wi, normal);
	const float cosO = glm::dot(wo, normal);
	if (!(cosI > 0.f && cosO > 0.f))
	{
		return Color(0.f, 0.f, 0.f);
	}
	const Vec3f h = glm::normalize(wi + wo);
	const float alpha = ggxAlpha(material);
	const float d = ggxD(glm::dot(normal, h), alpha);
	const float g = smithG1(cosI, alpha) * smithG1(cosO, alpha);
	const Color fresnel = schlickFresnel(material.color(), glm::dot(wo, h));
	return fresnel * (d * g / (4.f * cosI * cosO));
}

// The density with which sampleGlossy picks wi. It picks a half vector h among the microfacet
// normals that are visible from wo (density G1(wo) * max(0, wo . h) * D(h) / cos(wo), Heitz 2018)
// and reflects wo about it; the change of variables from h to wi divides by 4 * (wo . h), which
// leaves G1(wo) * D(h) / (4 * cos(wo)).
float pdfGlossy(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	const float cosO = glm::dot(wo, normal);
	if (!(glm::dot(wi, normal) > 0.f && cosO > 0.f))
	{
		return 0.f;
	}
	const Vec3f h = glm::normalize(wi + wo);
	const float alpha = ggxAlpha(material);
	return smithG1(cosO, alpha) * ggxD(glm::dot(normal, h), alpha) / (4.f * cosO);
}

// Sampling the distribution of visible normals (Heitz, "Sampling the GGX Distribution of Visible
// Normals", JCGT 2018). Compared with sampling all normals by D * cos it never wastes samples on
// facets the viewer cannot see, and the weight f * cos / pdf comes out as F * G1(wi), which is at
// most 1 (no fireflies at grazing angles).
BrdfSample sampleGlossy(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
						float u2)
{
	const float alpha = ggxAlpha(material);

	// A frame (t, b, normal) around the normal (Duff et al. 2017).
	const float sign = std::copysign(1.f, normal.z);
	const float a = -1.f / (sign + normal.z);
	const float c = normal.x * normal.y * a;
	const Vec3f t(1.f + sign * normal.x * normal.x * a, sign * c, -sign * normal.x);
	const Vec3f b(c, sign + normal.y * normal.y * a, -normal.y);

	// wo in that frame, stretched so that the surface looks like the one with alpha = 1.
	const Vec3f v = glm::normalize(
		Vec3f(alpha * glm::dot(wo, t), alpha * glm::dot(wo, b), glm::dot(wo, normal)));
	// A point on the projected disk of the stretched hemisphere, then lifted onto it.
	const float lengthSq = v.x * v.x + v.y * v.y;
	const Vec3f t1 =
		lengthSq > 0.f ? Vec3f(-v.y, v.x, 0.f) / std::sqrt(lengthSq) : Vec3f(1.f, 0.f, 0.f);
	const Vec3f t2 = glm::cross(v, t1);
	const float r = std::sqrt(u1);
	const float phi = u2 * 2.f * static_cast<float>(kPi);
	const float p1 = r * std::cos(phi);
	float p2 = r * std::sin(phi);
	const float s = 0.5f * (1.f + v.z);
	p2 = (1.f - s) * std::sqrt(std::max(0.f, 1.f - p1 * p1)) + s * p2;
	const Vec3f stretched =
		p1 * t1 + p2 * t2 + std::sqrt(std::max(0.f, 1.f - p1 * p1 - p2 * p2)) * v;
	// Back to the real surface: unstretch, in the frame, and out to world coordinates.
	const Vec3f local =
		glm::normalize(Vec3f(alpha * stretched.x, alpha * stretched.y, std::max(0.f, stretched.z)));
	const Vec3f h = glm::normalize(local.x * t + local.y * b + local.z * normal);
	const Vec3f direction = glm::normalize(2.f * glm::dot(wo, h) * h - wo);

	// A reflection that ends up below the surface carries no light: weight 0 (and a pdf of 1 so the
	// path tracer does not divide by 0).
	const float pdf = pdfGlossy(material, direction, wo, normal);
	if (!(pdf > 0.f))
	{
		return {direction, Color(0.f, 0.f, 0.f), 1.f, false};
	}
	return {direction, evalGlossy(material, direction, wo, normal), pdf, false};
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
	case Material::Type::Glossy:
		return sampleGlossy(material, wo, normal, u1, u2);
	}
	return sampleDiffuse(material, normal, u1, u2); // unreachable: every type is handled above
}

Color evalBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	switch (material.type())
	{
	case Material::Type::Diffuse:
		return glm::dot(wi, normal) > 0.f ? material.color() / kPi : Color(0.f, 0.f, 0.f);
	case Material::Type::Mirror:
		return Color(0.f, 0.f, 0.f);
	case Material::Type::Glossy:
		return evalGlossy(material, wi, wo, normal);
	}
	return Color(0.f, 0.f, 0.f);
}

float pdfBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	switch (material.type())
	{
	case Material::Type::Diffuse:
		return std::max(glm::dot(wi, normal), 0.f) / kPi;
	case Material::Type::Mirror:
		return 0.f;
	case Material::Type::Glossy:
		return pdfGlossy(material, wi, wo, normal);
	}
	return 0.f;
}

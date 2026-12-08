// The C++ side of shaders/brdf.slang: converts between the renderer's types and the C++ that the
// Slang compiler generates from that file. The BRDFs themselves are in the shader.
#include "brdf.h"
#include "sample.h"

#include "brdf_slang.inc" // generated from shaders/brdf.slang

namespace
{
using Float3 = Vector<float, 3>; // Slang's float3 in the generated code

// The shader's material type constants are these numbers.
static_assert(static_cast<int>(Material::Type::Diffuse) == 0);
static_assert(static_cast<int>(Material::Type::Mirror) == 1);
static_assert(static_cast<int>(Material::Type::Glossy) == 2);
static_assert(static_cast<int>(Material::Type::Plastic) == 3);

Float3 toSlang(const Vec3f &v)
{
	return {v.x, v.y, v.z};
}

Float3 toSlang(const Color &c)
{
	return {c.r, c.g, c.b};
}

Vec3f toVector(const Float3 &v)
{
	return Vec3f(v.x, v.y, v.z);
}

Color toColor(const Float3 &v)
{
	return Color(v.x, v.y, v.z);
}

std::uint32_t typeOf(const Material &material)
{
	return static_cast<std::uint32_t>(material.type());
}
} // namespace

bool isDelta(const Material &material)
{
	return material.type() == Material::Type::Mirror;
}

BrdfSample sampleBrdf(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
					  float u2)
{
	Float3 direction;
	Float3 f;
	float pdf = 0.f;
	bool delta = false;
	slangSampleBrdf(typeOf(material), toSlang(material.color()), material.roughness(), toSlang(wo),
					toSlang(normal), u1, u2, &direction, &f, &pdf, &delta);
	return {toVector(direction), toColor(f), pdf, delta};
}

Color evalBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	return toColor(slangEvalBrdf(typeOf(material), toSlang(material.color()), material.roughness(),
								 toSlang(wi), toSlang(wo), toSlang(normal)));
}

float pdfBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal)
{
	return slangPdfBrdf(typeOf(material), material.roughness(), toSlang(wi), toSlang(wo),
						toSlang(normal));
}

// Declared in sample.h; here because the generated code can be included in one file only.
Vec3f cosineWeightedHemisphereSample(float u1, float u2)
{
	return toVector(slangCosineWeightedHemisphere(u1, u2));
}

Vec3f sampleToWorldCoordinates(const Vec3f &sample, const Normal3f &normal)
{
	return toVector(slangToWorld(toSlang(sample), toSlang(normal)));
}

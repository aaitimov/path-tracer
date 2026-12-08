// The C++ side of the shaders: converts between the renderer's types and the C++ that the Slang
// compiler generates from shaders/cpu.slang. The code itself is in the shaders. The generated code
// can be included in one file only, so every wrapper is here.
#include "brdf.h"
#include "random.h"
#include "sample.h"

#include "shaders_cpu.inc" // generated from shaders/cpu.slang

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

using UInt4 = Vector<std::uint32_t, 4>;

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

Rng::Rng(std::uint64_t seed, unsigned x, unsigned y, unsigned pass)
{
	const UInt4 key = slangMakeRng(static_cast<std::uint32_t>(seed),
								   static_cast<std::uint32_t>(seed >> 32), x, y, pass);
	m_key[0] = key.x;
	m_key[1] = key.y;
	m_key[2] = key.z;
	m_key[3] = key.w;
}

float Rng::nextFloat()
{
	UInt4 key{m_key[0], m_key[1], m_key[2], m_key[3]};
	const float value = slangNextFloat(&key);
	m_key[3] = key.w; // only the draw counter changes
	return value;
}

float Rng::unitFloat(std::uint32_t bits)
{
	return slangUnitFloat(bits);
}

unsigned Rng::nextIndex(unsigned count)
{
	UInt4 key{m_key[0], m_key[1], m_key[2], m_key[3]};
	const unsigned value = slangNextIndex(&key, count);
	m_key[3] = key.w;
	return value;
}

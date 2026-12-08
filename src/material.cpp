#include "material.h"
#include <stdexcept>

Material::Material(Type type, const Color &color, float roughness)
	: m_color(color), m_type(type), m_roughness(roughness)
{
}

Material Material::diffuse(const Color &albedo)
{
	return Material(Type::Diffuse, albedo, 0.f);
}

Material Material::mirror(const Color &reflectance)
{
	return Material(Type::Mirror, reflectance, 0.f);
}

Material Material::glossy(const Color &reflectance, float roughness)
{
	// Written so that NaN is rejected too.
	if (!(roughness > 0.f && roughness <= 1.f))
	{
		throw std::invalid_argument("Roughness must be in (0, 1]; use a mirror for none");
	}
	return Material(Type::Glossy, reflectance, roughness);
}

Material Material::plastic(const Color &albedo, float roughness)
{
	if (!(roughness > 0.f && roughness <= 1.f))
	{
		throw std::invalid_argument("Roughness must be in (0, 1]");
	}
	return Material(Type::Plastic, albedo, roughness);
}

Material Material::emitting(const Color &emission) const
{
	Material material = *this;
	material.m_emission = emission;
	return material;
}

const Color &Material::emission() const
{
	return m_emission;
}

Material::Type Material::type() const
{
	return m_type;
}

float Material::roughness() const
{
	return m_roughness;
}

const Color &Material::color() const
{
	return m_color;
}

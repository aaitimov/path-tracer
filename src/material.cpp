#include "material.h"

Material::Material(Type type, const Color &color) : m_type(type), m_color(color) {}

Material Material::diffuse(const Color &albedo)
{
	return Material(Type::Diffuse, albedo);
}

Material Material::mirror(const Color &reflectance)
{
	return Material(Type::Mirror, reflectance);
}

Material::Type Material::type() const
{
	return m_type;
}

const Color &Material::color() const
{
	return m_color;
}

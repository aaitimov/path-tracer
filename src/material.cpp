#include "material.h"
#include <cmath>
#include <stdexcept>

Material::Material(Type type, const Color &color, float roughness, float ior)
	: m_color(color), m_type(type), m_roughness(roughness), m_ior(ior)
{
}

Material Material::standard(const Color &baseColor, float metallic, float roughness)
{
	// Written so that NaN is rejected too.
	if (!(metallic >= 0.f && metallic <= 1.f))
	{
		throw std::invalid_argument("Metallic must be in [0, 1]");
	}
	if (!(roughness >= 0.f && roughness <= 1.f))
	{
		throw std::invalid_argument("Roughness must be in [0, 1]");
	}
	Material material(Type::Standard, baseColor, roughness, 1.f);
	material.m_metallic = metallic;
	return material;
}

Material Material::diffuse(const Color &albedo)
{
	return standard(albedo, 0.f, 1.f).withSpecular(0.f);
}

Material Material::glass(const Color &color, float ior, float roughness)
{
	if (!(ior >= 1.f && ior <= 4.f))
	{
		throw std::invalid_argument("IOR must be in [1, 4]");
	}
	if (!(roughness >= 0.f && roughness <= 1.f))
	{
		throw std::invalid_argument("Roughness must be in [0, 1]");
	}
	return Material(Type::Glass, color, roughness, ior);
}

Material Material::thinGlass(const Color &color, float ior)
{
	Material material = glass(color, ior);
	material.m_type = Type::ThinGlass;
	return material;
}

Material Material::emitting(const Color &emission) const
{
	Material material = *this;
	material.m_emission = emission;
	return material;
}

Material Material::textured(TextureId texture) const
{
	if (m_type == Type::Glass || m_type == Type::ThinGlass)
	{
		throw std::invalid_argument("Glass cannot have a texture");
	}
	Material material = *this;
	material.m_texture = texture;
	return material;
}

TextureId Material::texture() const
{
	return m_texture;
}

Material Material::withMetallicRoughness(TextureId texture) const
{
	if (m_type != Type::Standard)
	{
		throw std::invalid_argument("Only a standard material has a metallic-roughness texture");
	}
	Material material = *this;
	material.m_metallicRoughness = texture;
	return material;
}

TextureId Material::metallicRoughness() const
{
	return m_metallicRoughness;
}

float Material::metallic() const
{
	return m_metallic;
}

Material Material::withSpecular(float specular) const
{
	if (m_type != Type::Standard)
	{
		throw std::invalid_argument("Only a standard material has a specular weight");
	}
	if (!(specular >= 0.f && specular <= 1.f))
	{
		throw std::invalid_argument("Specular must be in [0, 1]");
	}
	Material material = *this;
	material.m_specular = specular;
	return material;
}

float Material::specular() const
{
	return m_specular;
}

Material Material::withDiffuseTransmission(float transmission, const Color &color) const
{
	if (m_type != Type::Standard)
	{
		throw std::invalid_argument("Only a standard material has a diffuse transmission");
	}
	if (!(transmission >= 0.f && transmission <= 1.f))
	{
		throw std::invalid_argument("Diffuse transmission must be in [0, 1]");
	}
	Material material = *this;
	material.m_transmission = transmission;
	material.m_transmissionColor = color;
	return material;
}

float Material::diffuseTransmission() const
{
	return m_transmission;
}

bool Material::isTranslucent() const
{
	return type() == Type::Standard && m_transmission > 0.f && metallic() < 1.f;
}

const Color &Material::diffuseTransmissionColor() const
{
	return m_transmissionColor;
}

Material Material::withNormalMap(TextureId texture, float scale) const
{
	if (!std::isfinite(scale))
	{
		throw std::invalid_argument("The normal map's scale must be finite");
	}
	Material material = *this;
	material.m_normalMap = texture;
	material.m_normalScale = scale;
	return material;
}

Material Material::withEmissiveMap(TextureId texture) const
{
	Material material = *this;
	material.m_emissiveMap = texture;
	return material;
}

TextureId Material::emissiveMap() const
{
	return m_emissiveMap;
}

TextureId Material::normalMap() const
{
	return m_normalMap;
}

float Material::normalScale() const
{
	return m_normalScale;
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

float Material::ior() const
{
	return m_ior;
}

const Color &Material::color() const
{
	return m_color;
}

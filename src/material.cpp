#include "material.h"
#include <stdexcept>

namespace
{
/* kd must be in [0, 1]; written so that NaN is rejected too. */
float checkedKd(float kd)
{
	if (!(kd >= 0.f && kd <= 1.f))
	{
		throw std::invalid_argument("Kd value must be between 0 and 1");
	}
	return kd;
}
} // namespace

Material::Material() : m_color(0, 0, 0), m_kd(1.0), m_ks(0.0), m_n(1)
{
}

Material::Material(const Color &color, float kd, unsigned n)
	: m_color(color),
	  m_kd(checkedKd(kd)),
	  m_ks(1.0f - kd),
	  m_n(n)
{
}
const Color &Material::getColor() const
{
	return m_color;
}

float Material::getKd() const
{
	return m_kd;
}

float Material::getKs() const
{
	return m_ks;
}

unsigned Material::getN() const
{
	return m_n;
}

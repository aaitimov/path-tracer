#include <cmath>
#include <algorithm>
#include <iostream>
#include <exception>
#include "sample.h"
#include "material.h"

Material::Material() : m_color(0, 0, 0), m_kd(1.0), m_ks(0.0), m_n(1)
{
}

Material::Material(const Color &color, float kd, unsigned n)
	: m_color(color),
	  m_kd(!(kd >= 0.f && kd <= 1.f) ? throw std::invalid_argument("Kd value must be between 0 and 1") : kd),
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

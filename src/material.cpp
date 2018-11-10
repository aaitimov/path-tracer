#include <cmath>
#include <algorithm>
#include <iostream>
#include <exception>
#include "sample.h"
#include "material.h"

Material::Material() : m_color(0, 0, 0), m_kd(1.0), m_ks(0.0), m_n(1), m_emission(0, 0, 0) {}

Material::Material(const Color &color, double kd, unsigned n, const Color &emission)
	: m_color(color), m_kd(kd < 0.0 || kd > 1.0 ? throw std::invalid_argument("Kd value must be between 0 and 1") : kd),
	  m_n(n), m_ks(1.0 - kd), m_emission(emission)
{
}

Material::Material(const Material &other)
{
	m_color = other.m_color;
	m_kd = other.m_kd;
	m_ks = other.m_ks;
	m_n = other.m_n;
	m_emission = other.m_emission;
}

const Color &Material::getColor() const
{
	return m_color;
}

double Material::getKd() const
{
	return m_kd;
}

double Material::getKs() const
{
	return m_ks;
}

unsigned Material::getN() const
{
	return m_n;
}

const Color &Material::getEmission() const
{
	return m_emission;
}
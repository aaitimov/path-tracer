#pragma once
#include <memory>
#include "color.h"
#include "geometry.h"
#include "random.h"

class Material
{

private:
	Color m_color;
	Color m_emission;
	float m_kd;
	float m_ks;
	unsigned m_n;

public:
	Material();

	Material(const Color &color, float kd, unsigned n, const Color &emission);

	Material(const Material &);

	const Color &getColor() const;

	float getKd() const;

	float getKs() const;
	
	unsigned getN() const;

	const Color &getEmission() const;

};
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
	double m_kd;
	double m_ks;

public:
	Material();

	Material(const Color &color, double kd, const Color &emission);

	Material(const Material &);

	const Color &getColor() const;

	double getKd() const;

	double getKs() const;
	
	const Color &getEmission() const;

};
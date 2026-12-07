#pragma once
#include <cstdint>
#include <memory>
#include "color.h"
#include "geometry.h"
#include "random.h"

/* Index of a material in the scene's material table (Scene::addMaterial). */
using MaterialId = std::uint32_t;

class Material
{

private:
	Color m_color;
	float m_kd;
	float m_ks;
	unsigned m_n;

public:
	Material();

	Material(const Color &color, float kd, unsigned n);

	Material(const Material &) = default;

	const Color &getColor() const;

	float getKd() const;

	float getKs() const;

	unsigned getN() const;
};

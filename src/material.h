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

	const Color &color() const;

	float kd() const;

	float ks() const;

	unsigned getN() const;
};

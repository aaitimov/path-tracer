#pragma once
#include <cstdint>
#include "color.h"

/* Index of a material in the scene's material table (Scene::addMaterial). */
using MaterialId = std::uint32_t;

/* How a surface reflects light.
 *
 * A surface is of one type. Diffuse scatters light equally in all directions (matt paint, chalk).
 * Mirror reflects it in the one mirror direction. More types (glossy, ...) are added here. */
class Material
{
public:
	enum class Type : std::uint8_t
	{
		Diffuse,
		Mirror
	};

private:
	Type m_type;
	Color m_color;

	Material(Type type, const Color &color);

public:
	/* A perfectly diffuse (Lambertian) surface. `albedo` is the share of the light it reflects,
	 * per colour channel. */
	static Material diffuse(const Color &albedo);

	/* A perfect mirror. `reflectance` is the share of the light it reflects, per colour channel
	 * (1 is an ideal mirror). */
	static Material mirror(const Color &reflectance);

	Type type() const;

	const Color &color() const;
};

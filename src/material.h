#pragma once
#include <cstdint>
#include "color.h"

/* Index of a material in the scene's material table (Scene::addMaterial). */
using MaterialId = std::uint32_t;

/* How a surface reflects light.
 *
 * A surface is of one type. Diffuse scatters light equally in all directions (matt paint, chalk).
 * Mirror reflects it in the one mirror direction. Glossy is a rough metal: a blurred reflection
 * (brushed metal, a polished but not perfect surface). Plastic is a diffuse base under a glossy
 * coat (a billiard ball, a toy). */
class Material
{
public:
	enum class Type : std::uint8_t
	{
		Diffuse,
		Mirror,
		Glossy,
		Plastic
	};

private:
	Type m_type;
	Color m_color;
	float m_roughness;
	Color m_emission; // black unless set with emitting()

	Material(Type type, const Color &color, float roughness);

public:
	/* A perfectly diffuse (Lambertian) surface. `albedo` is the share of the light it reflects,
	 * per colour channel. */
	static Material diffuse(const Color &albedo);

	/* A perfect mirror. `reflectance` is the share of the light it reflects, per colour channel
	 * (1 is an ideal mirror). */
	static Material mirror(const Color &reflectance);

	/* A rough metal (microfacet model with the GGX distribution, see docs/techniques.md).
	 * `reflectance` is the share of the light reflected when looking straight at the surface, per
	 * colour channel; it rises towards 1 at grazing angles (Fresnel). `roughness` is in (0, 1]:
	 * small is a sharp reflection, 1 is very blurred. Throws std::invalid_argument otherwise;
	 * use mirror() for a perfect mirror. */
	static Material glossy(const Color &reflectance, float roughness);

	/* A coated diffuse surface: a diffuse base of colour `albedo` under a clear glossy coat that
	 * reflects 4% of the light when looking straight at it and more at grazing angles (an index of
	 * refraction of 1.5). The coat's highlight is white, not tinted by `albedo`. `roughness` is of
	 * the coat, in (0, 1], as for glossy(). Throws std::invalid_argument otherwise. */
	static Material plastic(const Color &albedo, float roughness);

	/* The same material, also giving off light of this colour and strength from the side the
	 * surface's normal faces. A mesh with such a material is an area light. */
	Material emitting(const Color &emission) const;

	/* Black for a material that does not emit. */
	const Color &emission() const;

	Type type() const;

	/* 0 for a type without a roughness. */
	float roughness() const;

	const Color &color() const;
};

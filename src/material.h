#pragma once
#include <cstdint>
#include "color.h"
#include "texture.h"

/* Index of a material in the scene's material table (Scene::addMaterial). */
using MaterialId = std::uint32_t;

/* How a surface reflects light.
 *
 * A surface is of one type. Diffuse scatters light equally in all directions (matt paint, chalk).
 * Mirror reflects it in the one mirror direction. Glossy is a rough metal: a blurred reflection
 * (brushed metal, a polished but not perfect surface). Plastic is a diffuse base under a glossy
 * coat (a billiard ball, a toy). Standard is glTF's metallic-roughness material, which covers
 * both and anything between them, with its values possibly varying across the surface. */
class Material
{
public:
	// NOLINTNEXTLINE(performance-enum-size): the shaders read it as a 32-bit uint (MaterialData).
	enum class Type : std::uint32_t
	{
		Diffuse,
		Mirror,
		Glossy,
		Plastic,
		Glass,
		ThinGlass,
		Standard
	};

private:
	// The layout is MaterialData in shaders/bsdf.slang (checked in src/shaders.cpp).
	friend struct ShaderLayout;
	Color m_color;
	Type m_type;
	Color m_emission; // black unless set with emitting()
	float m_roughness;
	float m_ior;
	TextureId m_texture = kNoTexture;
	float m_metallic = 0.f;
	TextureId m_metallicRoughness = kNoTexture;
	TextureId m_normalMap = kNoTexture;
	float m_normalScale = 1.f;
	TextureId m_emissiveMap = kNoTexture;
	std::uint32_t m_pad = 0;

	Material(Type type, const Color &color, float roughness, float ior);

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

	/* glTF's metallic-roughness material: a blend, by `metallic` in [0, 1], of glossy (a metal
	 * whose reflection is tinted by `baseColor`) and plastic (a diffuse base of `baseColor` under a
	 * clear coat), both of this `roughness` in [0, 1]. Throws std::invalid_argument outside those
	 * ranges. */
	static Material standard(const Color &baseColor, float metallic, float roughness);

	/* Smooth glass, or any clear dielectric: at each surface the light either reflects or refracts,
	 * with the Fresnel reflectance of index of refraction `ior` in [1, 4] (1.5 for glass, 1.33 for
	 * water) choosing between them. `color` multiplies the light at every crossing; [1, 1, 1] is
	 * clear. Light sampling cannot see through it, so lights behind solid glass reach the scene
	 * only through bounces. Throws std::invalid_argument for an `ior` out of range. */
	static Material glass(const Color &color, float ior);

	/* A thin pane of glass, such as a window: one surface that stands for both sides of the pane.
	 * Light passes straight through it (no refraction, as the two sides cancel) or reflects, with
	 * the reflectance of both sides together. Shadow rays pass through it, dimmed by its colour and
	 * by the light it reflects, so lights behind it, including the sun, light the scene. Same
	 * arguments as glass(). */
	static Material thinGlass(const Color &color, float ior);

	/* The same material, also giving off light of this colour and strength from the side the
	 * surface's normal faces. A mesh with such a material is an area light. */
	Material emitting(const Color &emission) const;

	/* The same material, with its colour multiplied by this texture's, read at each hit's texture
	 * coordinates (the id from Scene::addTexture). Throws std::invalid_argument for glass and thin
	 * glass, whose colour must be the same everywhere. */
	Material textured(TextureId texture) const;

	/* kNoTexture for a material without one. */
	TextureId texture() const;

	/* The same standard material, with its metallic and roughness multiplied by a texture's, as
	 * glTF's metallicRoughnessTexture: blue is metalness and green roughness, read as plain
	 * numbers (not sRGB). Throws std::invalid_argument for another type. */
	Material withMetallicRoughness(TextureId texture) const;

	/* kNoTexture for a material without one. */
	TextureId metallicRoughness() const;

	/* 0 for a type other than standard. */
	float metallic() const;

	/* The same material with a normal map, as glTF's normalTexture: a tangent-space normal per
	 * point that tilts the shading normal of a mesh with texture coordinates (normalMapped in
	 * shaders/scene.slang); `scale` multiplies the tilt. Read as plain numbers, not sRGB. Only
	 * meshes with shading data use it (Scene::addMesh): spheres and meshes without vertex normals
	 * or texture coordinates have no tangent frame, and render without it. Throws
	 * std::invalid_argument for a scale that is not finite. */
	Material withNormalMap(TextureId texture, float scale = 1.f) const;

	/* kNoTexture for a material without one. */
	TextureId normalMap() const;
	float normalScale() const;

	/* The same material with an emissive texture, as glTF's emissiveTexture: its colour (sRGB)
	 * multiplies the emission at each point, for details that glow (a display, a lamp's bulb).
	 * Light sampling still picks emitting triangles by area, so a texture that is mostly dark
	 * gives noisier lighting than its brightness would suggest. */
	Material withEmissiveMap(TextureId texture) const;

	/* kNoTexture for a material without one. */
	TextureId emissiveMap() const;

	/* Black for a material that does not emit. */
	const Color &emission() const;

	Type type() const;

	/* 0 for a type without a roughness. */
	float roughness() const;

	float ior() const;

	const Color &color() const;
};

#pragma once
#include <cstdint>
#include "color.h"
#include "texture.h"

/* Index of a material in the scene's material table (Scene::addMaterial). */
using MaterialId = std::uint32_t;

/* How a surface reflects light.
 *
 * A surface is of one type. Standard is glTF's metallic-roughness material, for every opaque
 * surface: a metal (a reflection, blurred by roughness: brushed or polished metal), a dielectric (a
 * diffuse base under a clear coat: paint, plastic; without the coat, matt chalk) or anything
 * between them, with its values possibly varying across the surface. Glass and thin glass let
 * light through. */
class Material
{
public:
	// NOLINTNEXTLINE(performance-enum-size): the shaders read it as a 32-bit uint (MaterialData).
	enum class Type : std::uint32_t
	{
		Standard,
		Glass,
		ThinGlass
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
	float m_specular = 1.f;
	Color m_transmissionColor = Color(1.f, 1.f, 1.f);
	float m_transmission = 0.f;

	Material(Type type, const Color &color, float roughness, float ior);

public:
	/* glTF's metallic-roughness material, the one material for opaque surfaces: a blend, by
	 * `metallic` in [0, 1], of
	 * - a metal: a microfacet reflection (GGX, see docs/techniques.md) tinted by `baseColor`, the
	 *   share of the light it reflects looking straight at it, rising towards 1 at grazing angles;
	 * - a dielectric: a diffuse base of colour `baseColor` under a clear coat that reflects 4% of
	 *   the light looking straight at it and more at grazing angles, with a white highlight;
	 * both of this `roughness` in [0, 1]: small is a sharp reflection, 1 very blurred. Roughness 0
	 * is as sharp as the GGX lobe gets (ggxAlpha in shaders/bsdf.slang), not a perfect mirror.
	 * Throws std::invalid_argument outside those ranges. */
	static Material standard(const Color &baseColor, float metallic, float roughness);

	/* A matt surface: standard(albedo, 0, 1) without the coat (withSpecular(0)), which reflects
	 * light equally in all directions (Lambertian). `albedo` is the share it reflects, per
	 * channel. */
	static Material diffuse(const Color &albedo);

	/* Glass, or any clear dielectric: at each surface the light either reflects or refracts, with
	 * the Fresnel reflectance of index of refraction `ior` in [1, 4] (1.5 for glass, 1.33 for
	 * water) choosing between them. `color` multiplies the light at every crossing; [1, 1, 1] is
	 * clear. Light sampling cannot see through it, so lights behind solid glass reach the scene
	 * only through bounces. `roughness` in [0, 1], on the same scale as the standard material's:
	 * 0 is smooth glass (exact reflection and refraction), above it frosted glass, a GGX
	 * microsurface that blurs both (at 0.0316 and below it is still smooth). Throws
	 * std::invalid_argument for an `ior` or `roughness` out of range. */
	static Material glass(const Color &color, float ior, float roughness = 0.f);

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

	/* The same standard material with its coat scaled by `specular` in [0, 1], as glTF's
	 * KHR_materials_specular factor: 0 removes it, leaving a diffuse base (the metal is
	 * unaffected). Throws std::invalid_argument outside [0, 1] or for another type. */
	Material withSpecular(float specular) const;

	/* 1 unless set with withSpecular. */
	float specular() const;

	/* The same standard material letting the share `transmission` in [0, 1] of its dielectric's
	 * diffuse light through to the other side, of colour `color`, instead of reflecting it, as
	 * glTF's KHR_materials_diffuse_transmission: a thin, translucent surface such as a lampshade,
	 * paper or a leaf, which glows on the side away from a light. The metal lets nothing through.
	 * Throws std::invalid_argument outside [0, 1] or for another type. */
	Material withDiffuseTransmission(float transmission, const Color &color) const;

	/* 0 unless set with withDiffuseTransmission. */
	float diffuseTransmission() const;

	/* White unless set with withDiffuseTransmission. */
	const Color &diffuseTransmissionColor() const;

	/* A standard material that lets light through (diffuseTransmission above 0, not all metal): a
	 * lampshade. Light sampling also aims at such surfaces, for the light they let through, if a
	 * light is inside them (Scene; isSampledTranslucent in shaders/path.slang must agree). */
	bool isTranslucent() const;

	/* The same material with a normal map, as glTF's normalTexture: a tangent-space normal per
	 * point that tilts the shading normal of a mesh with texture coordinates (normalMapped in
	 * shaders/scene.slang); `scale` multiplies the tilt. Read as plain numbers, not sRGB. Only
	 * meshes with shading data use it (Scene::addMesh): meshes without vertex normals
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

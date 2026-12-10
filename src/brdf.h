#pragma once
#include "color.h"
#include "geometry.h"
#include "material.h"

/* How a surface reflects light, per material type: pick a bounce direction (sampleBrdf), and
 * evaluate the BRDF and the probability of picking a direction (evalBrdf, pdfBrdf). See
 * docs/techniques.md for what a BRDF is and what to read about it.
 *
 * Conventions. `normal` is the unit surface normal on the side the ray arrived from. `wo` is the
 * unit direction from the surface back towards where the ray came from (minus the ray direction),
 * and `wi` the unit direction towards where the light comes from. Both point away from the
 * surface. */

struct BrdfSample
{
	Vec3f direction; // wi: the bounce direction, unit length
	Color f;		 // the BRDF value for (direction, wo); see isDelta
	float pdf;		 // the probability density of picking `direction` (per unit solid angle)
	bool isDelta; // a perfect mirror: one possible direction, so evalBrdf and pdfBrdf are 0 for it
};

/* True for materials whose BRDF is a delta function (a perfect mirror): the only bounce direction
 * that carries light is the mirror direction, so a light cannot be sampled for them. */
bool isDelta(const Material &material);

/* Picks a bounce direction. `u1` and `u2` are uniform random numbers in [0, 1); a delta material
 * ignores them. The weight a path tracer needs is f * |cos| / pdf, where cos is the angle between
 * `direction` and the normal. For a delta material `f` is colour / |cos| (and the pdf 1), so that
 * this weight comes out as the colour. * `frontFace`: the ray arrived from the side the surface
 * faces (outside, for glass), as SurfaceHit::frontFace. */
BrdfSample sampleBrdf(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
					  float u2, bool frontFace);

/* The BRDF value for light arriving from `wi` and leaving towards `wo`; black for a delta
 * material and for a `wi` below the surface. */
Color evalBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal);

/* The probability density with which sampleBrdf picks `wi`; 0 for a delta material and for a `wi`
 * below the surface. */
float pdfBrdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal);

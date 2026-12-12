#pragma once
#include "color.h"
#include "geometry.h"
#include "material.h"

/* How a surface scatters light, per material type: pick a bounce direction (sampleBsdf), and
 * evaluate the BSDF and the probability of picking a direction (evalBsdf, pdfBsdf). A BSDF covers
 * light that reflects and, for glass, light that goes through; see docs/techniques.md for what it
 * is and what to read about it.
 *
 * Conventions. `normal` is the unit surface normal on the side the ray arrived from. `wo` is the
 * unit direction from the surface back towards where the ray came from (minus the ray direction),
 * and `wi` the unit direction towards where the light comes from. Both point away from the
 * surface. */

struct BsdfSample
{
	Vec3f direction; // wi: the bounce direction, unit length
	Color f;		 // the BSDF value for (direction, wo); see isDelta
	float pdf;		 // the probability density of picking `direction` (per unit solid angle)
	bool isDelta;	 // smooth glass: a few possible directions, so evalBsdf and pdfBsdf are 0
};

/* True for materials whose BSDF is a delta function (smooth glass, thin glass): only the mirror and
 * refracted directions carry light, so a light cannot be sampled for them. Rough glass is not. */
bool isDelta(const Material &material);

/* Picks a bounce direction. `u1`, `u2` and `u3` are uniform random numbers in [0, 1): u1 and u2
 * pick the direction (smooth glass chooses between reflecting and refracting with u1), and only
 * rough glass uses u3, to make that choice once u1 and u2 have picked a microfacet. The weight a
 * path tracer needs is f * |cos| / pdf, where cos is the angle between `direction` and the normal.
 * For a delta material `f` is colour / |cos| (and the pdf 1), so that this weight comes out as the
 * colour. `frontFace`: the ray arrived from the side the surface faces (outside, for glass), as
 * SurfaceHit::frontFace. */
BsdfSample sampleBsdf(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
					  float u2, float u3, bool frontFace);

/* The BSDF value for light arriving from `wi` and leaving towards `wo`; black for a delta
 * material, and for a `wi` below the surface except through rough glass. `frontFace` as for
 * sampleBsdf (only rough glass reads it). */
Color evalBsdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal,
			   bool frontFace);

/* The probability density with which sampleBsdf picks `wi`; 0 where evalBsdf is black. */
float pdfBsdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal,
			  bool frontFace);

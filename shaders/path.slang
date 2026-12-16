// The path tracer itself, written once for CPU and GPU: what one pixel sees. renderPixel takes a
// number of samples through the pixel, and tracePath follows one path of light backwards from the
// camera. The techniques (path tracing, next-event estimation, multiple importance sampling,
// Russian roulette) and what to read about them are listed in docs/techniques.md.
module path;

import bsdf;
import camera;
import lights;
import random;
import scene;

// A path is cut off after this many bounces. Russian roulette ends paths with probability 1 -
// throughput, which is 0 for a path whose throughput stays at 1 (white matt surfaces, say): one
// trapped in a closed white box would bounce forever and hang the render. Real paths are far
// shorter (the chance of surviving 1000 bounces with albedo 0.95 is around 1e-22), so this adds no
// visible bias.
static const uint kMaxPathDepth = 1000u;

// The dimensions of a sample's random numbers (shaders/random.slang) each draw uses: the same kind
// of draw always takes the same dimension, so that a pixel's samples spread evenly in each, and the
// two numbers of a 2D draw take a pair (2n, 2n + 1), so that they spread evenly over the square.
// The camera jitter takes 0 and 1; bounce k takes the 8 from 2 + 8k: choosing a light and the
// triangle on it, the point on the triangle, the BSDF direction, Russian roulette, and rough glass's
// choice between reflecting and refracting.
static const uint kBounceDimensions = 8u;
uint bounceDimension(uint depth, uint offset)
{
	return 2u + kBounceDimensions * depth + offset;
}

// Light sampling aimed at a translucent surface (translucentLight) at bounce k takes 8 more, far
// from the others (a dimension only seeds a hash, so any number will do), so that a scene without
// translucent surfaces draws the same numbers as before: picking the triangle, the point on it,
// and then the light sampling from that point (as at offset 0 above).
static const uint kTranslucentDimensions = 0x40000000u;
uint translucentDimension(uint depth)
{
	return kTranslucentDimensions + kBounceDimensions * depth;
}

// Multiple importance sampling: a direction can be found by two strategies, sampling a light and
// sampling the surface's BSDF. Both contributions are added, each weighted so that the weights of
// all strategies that could have produced a direction sum to 1. This is the power heuristic with
// exponent 2 (Veach 1995): the weight of a strategy whose pdf for the direction is `pdf`, when the
// other strategy's pdf for it is `otherPdf`.
public float powerHeuristic(float pdf, float otherPdf)
{
	const float a = pdf * pdf;
	const float b = otherPdf * otherPdf;
	const float sum = a + b;
	if (isinf(sum))
	{
		// A square overflowed (a small surface seen edge-on from far away has a huge pdf per unit
		// solid angle), which would give inf / inf = NaN: the same weight from the pdfs scaled by
		// the larger, both finite.
		const float larger = max(pdf, otherPdf);
		const float x = pdf / larger;
		const float y = otherPdf / larger;
		return x * x / (x * x + y * y);
	}
	return sum > 0.0f ? a / sum : 0.0f;
}

bool isBlack(float3 color)
{
	return color.x == 0.0f && color.y == 0.0f && color.z == 0.0f;
}

// A standard material that lets light through (a lampshade), which is lit from both sides.
bool isTranslucent(MaterialData material)
{
	return material.type == kStandard && material.transmission > 0.0f && material.metallic < 1.0f;
}


// The BSDF of the surface at `hit` for light arriving along `wi` and leaving along `wo`, times the
// cosine at the surface: 0 for a direction from which light sampling takes no light. Lights are
// sampled on the side of the surface outside any glass: the side the ray came from, except at
// rough glass hit from inside, where the light is sampled for the refraction out of the glass (the
// light that makes a frosted object glow); a light inside glass is found by bounces only. A
// translucent surface is lit from both sides. One-sided otherwise: a light behind the surface
// must not light it, by either normal (a smooth normal can lean towards a light that the surface
// itself faces away from); for a translucent surface the two normals must agree on the side.
float3 bsdfCos(SurfaceHit hit, MaterialData material, float3 wi, float3 wo)
{
	const float side = isRoughGlass(material) && !hit.frontFace ? -1.0f : 1.0f;
	const float lightSide = isTranslucent(material) && dot(wi, hit.normal) < 0.0f ? -1.0f : side;
	const float cosSurface = lightSide * dot(wi, hit.shadingNormal);
	if (!(cosSurface > 0.0f && lightSide * dot(wi, hit.normal) > 0.0f))
	{
		return float3(0.0f);
	}
	return evalBsdf(material, wi, wo, hit.shadingNormal, hit.frontFace) * cosSurface;
}

// Where shadow rays from the surface at `hit` start (offsetFrom): on the side the ray came from,
// or just outside rough glass hit from inside (bsdfCos). `shift` takes them to the far side of a
// translucent surface, for a light there (shadowOrigin in shaders/lights.slang).
float3 shadowFrom(SurfaceHit hit, MaterialData material, out float3 shift)
{
	shift = isTranslucent(material) ? -2.0f * hit.offset * hit.normal : float3(0.0f);
	return offsetFrom(hit, isRoughGlass(material) && !hit.frontFace ? -hit.normal : hit.normal);
}

// Light sampling at `hit`: the light from a light picked at random that the surface sends along
// `wo`, weighted against a bounce that could find the same light (MIS). At a mirror-like metal
// only point lights and suns count (stepPath). Draws from the rng's current dimension on
// (sampleLight).
float3 directLight(SceneView scene, LightsView lights, SurfaceHit hit, MaterialData material,
				   float3 wo, inout Rng rng)
{
	float3 shift;
	const float3 from = shadowFrom(hit, material, shift);
	const LightSampleData light = sampleLight(scene, lights, from, shift, rng);
	if (!(light.pdf > 0.0f) || isBlack(light.emission) || (!light.isDelta && isMirrorLike(material)))
	{
		return float3(0.0f);
	}
	const float3 f = bsdfCos(hit, material, light.direction, wo);
	// A point light cannot be hit by a bounce, so light sampling is its only strategy.
	float weight = 1.0f;
	if (!light.isDelta)
	{
		weight = powerHeuristic(
			light.pdf, pdfBsdf(material, light.direction, wo, hit.shadingNormal, hit.frontFace));
	}
	return light.emission * f * weight / light.pdf;
}

// The pdf per unit solid angle, seen from `from`, of the point `point` of a translucent surface,
// picked by area (translucentLight), where the surface's normal makes the cosine `cosine` with the
// direction between them.
float translucentPdf(LightsView lights, float3 from, float3 point, float cosine)
{
	const float3 between = point - from;
	return dot(between, between) / (cosine * lights.translucentArea);
}

// Light sampling aimed at a translucent surface (a lampshade around a bulb) instead of at a light:
// the light a surface lets through or reflects comes from its whole area, which a bounce finds only
// now and then if it is small; a point on it, picked by area, catches that light more often. The
// light the point sends towards the surface at `hit` is what light sampling there gathers
// (directLight, which stepPath calls with `there`, `thereMaterial` and `thereWo`, times `factor`);
// weighted against a bounce from `hit` that finds the same point and samples a light there
// (stepPath). Only the light that reaches the translucent surface straight from a light is covered
// this way; the rest it sends is left to bounces. False if the point sends nothing this way.
// Draws from the 4 dimensions from `dimension`; directLight then takes the next 4.
bool aimAtTranslucent(SceneView scene, LightsView lights, SurfaceHit hit, MaterialData material,
					  float3 wo, inout Rng rng, uint dimension, out SurfaceHit there,
					  out MaterialData thereMaterial, out float3 thereWo, out float3 factor)
{
	there = noHit();
	thereMaterial = scene.materials[0];
	thereWo = float3(0.0f);
	factor = float3(0.0f);
	setDimension(rng, dimension);
	const float target = nextFloat(rng) * lights.translucentArea;
	const uint index = lights.translucentTriangles[findTriangle(
		lights.translucentCumulativeArea, lights.translucentTriangleCount, target)];
	const TriangleData triangle = scene.triangles[index];
	const float2 u = nextFloat2(rng);
	const float2 weights = triangleSampleWeights(u.x, u.y);
	const float3 point = triangle.a + triangle.e1 * weights.x + triangle.e2 * weights.y;
	float3 shift;
	const float3 from = shadowFrom(hit, material, shift);
	const float distance = length(point - from);
	const float3 wi = (point - from) / distance;
	const float cosine = abs(dot(triangle.normal, wi));
	if (!(distance > 0.0f) || !(cosine > 0.0f))
	{
		return false;
	}
	const float3 f = bsdfCos(hit, material, wi, wo);
	if (isBlack(f))
	{
		return false;
	}
	const float3 transmittance = pointTransmittance(scene, shadowOrigin(from, shift, wi), point);
	if (!any(transmittance > 0.0f))
	{
		return false;
	}
	there = surfaceAt(scene, index, weights, wi, distance, 0.0f);
	thereMaterial = surfaceMaterial(scene, there);
	thereWo = -wi;
	const float pdf = translucentPdf(lights, from, point, cosine);
	const float weight =
		powerHeuristic(pdf, pdfBsdf(material, wi, wo, hit.shadingNormal, hit.frontFace));
	factor = f * transmittance * weight / pdf;
	return true;
}

// One path of light, followed backwards from the camera one bounce at a time (stepPath). A GPU
// thread can start a new path as soon as one ends, instead of waiting for the longest path among
// the threads it runs in step with (shaders/gpu.slang).
public struct PathState
{
	// Of the next ray, which looks for hits beyond `tMin` along it. When the path passes straight
	// through a window pane (thin glass), the ray stays and only tMin moves past the pane: the
	// origin stays where light sampling last started, which the MIS weight of an emitter the ray
	// hits needs (light sampling sees through panes), and a point less to keep is fewer GPU
	// registers.
	public float3 origin;
	public float3 direction; // of the next ray, unit length
	public float tMin;
	public float3 color;	 // the light gathered so far
	public float3 throughput; // what the light reaching the next ray's origin is multiplied by
	// The BSDF sampling pdf of the last bounce direction, for the MIS weight of an emitter it hits.
	public float previousBsdfPdf;
	public uint depth; // bounces so far
	// Whether the last bounce was one without light sampling (glass, or a mirror-smooth metal).
	// Emission that light sampling did not look for is added in full after such a bounce, and at
	// the camera.
	public bool specularBounce;
	// How wide the cone around the next ray is at its origin (intersectScene). It starts at 0 at
	// the camera and widens by the pixel's angle over the length of the path, as if every bounce
	// were off a flat mirror: narrower than the cone after a rough bounce really is, so textures
	// are averaged over less than they could be, never over more.
	public float coneWidth;
}

// A path starting with a ray from `origin` towards `direction` (unit length).
public PathState startPath(float3 origin, float3 direction)
{
	PathState path;
	path.origin = origin;
	path.direction = direction;
	path.color = float3(0.0f);
	path.throughput = float3(1.0f);
	path.previousBsdfPdf = 0.0f;
	path.depth = 0u;
	path.specularBounce = false;
	path.tMin = 0.0f;
	path.coneWidth = 0.0f;
	return path;
}

// Follows the path for one bounce: finds the surface its ray hits, adds the light seen there and
// the light sampled from it, and picks the next direction. Returns false when the path ends, with
// its estimate in `color` (a return value rather than a member, so that the GPU keeps no register
// for it from one bounce to the next). The path's cone widens by `coneSpread` per unit of distance
// (pixelSpread; 0: no texture filtering). `translucentAiming` false leaves out light sampling aimed
// at translucent surfaces, for a scene that has none: a constant in the GPU kernel, whose code for
// it then takes no registers (shaders/gpu.slang).
public bool stepPath(SceneView scene, LightsView lights, inout PathState path, inout Rng rng,
					 float coneSpread, bool translucentAiming)
{
	const SurfaceHit hit =
		intersectScene(scene, path.origin, path.direction, path.tMin, path.coneWidth, coneSpread);
	if (!hit.found)
	{
		// The ray leaves the scene and sees the sky. Light sampling never picks the gradient sky,
		// so its light counts in full; an environment map it may have picked, so weight the two
		// strategies against each other, as for an emitting surface (not after a bounce without
		// light sampling, nor at the camera).
		float weight = 1.0f;
		if (path.depth > 0u && !path.specularBounce && lights.environmentSampled != 0u)
		{
			const float lightPdf =
				environmentPdf(lights, path.direction) / float(numberOfLights(lights));
			weight = powerHeuristic(path.previousBsdfPdf, lightPdf);
		}
		path.color = path.color + path.throughput * skyRadiance(lights, path.direction) * weight;
		return false;
	}

	// Secondary rays start from the hit point pushed slightly off the surface, on the side the ray
	// arrived from (the normal faces the ray), or on the other side for one that goes through, so
	// float error cannot place their origin behind the surface and make them hit the surface they
	// just left (offsetFrom: the offset grows with the coordinates, so any scale works). Worked
	// out where they are needed rather than kept from here, which would take GPU registers.
	// The BSDF sees the shading normal (smooth on a mesh with vertex normals); offsets and the
	// sides of the surface go by the geometric one, hit.normal.
	const float3 normal = hit.shadingNormal;
	const MaterialData material = surfaceMaterial(scene, hit);
	const float3 wo = -path.direction;

	if (!isBlack(hit.emission))
	{
		if (path.depth == 0u || path.specularBounce)
		{
			path.color = path.color + path.throughput * hit.emission;
		}
		else
		{
			// A bounce found a light, which light sampling could have found too: weight the two
			// strategies against each other (the light's side of this is below). The normal faces
			// the ray, i.e. the ray's origin, where light sampling would have started from as well;
			// for a light's emitting side it is the winding normal.
			const float lightPdf =
				lightPdfSolidAngle(lights, path.origin, hit.position, hit.normal);
			const float weight = powerHeuristic(path.previousBsdfPdf, lightPdf);
			path.color = path.color + path.throughput * hit.emission * weight;
		}
	}

	// For a pass straight through a pane, below: how the light at the next hit would have counted.
	const bool countedInFull = path.depth == 0u || path.specularBounce;
	const float previousBsdfPdf = path.previousBsdfPdf;
	// No light sampling at smooth glass (delta lobes). At a mirror-like metal, whose lobe is so narrow that
	// a light sample on an area light almost never lands in it, only point lights and suns are
	// sampled, which a bounce can never hit; area lights and the sky are left to the bounce, and
	// count in full when it finds them (unbiased either way; only the noise differs).
	const bool roughGlass = isRoughGlass(material);
	const bool glass = (material.type == kGlass || material.type == kThinGlass) && !roughGlass;
	const bool mirrorLike = isMirrorLike(material);
	path.specularBounce = glass || mirrorLike;

	// Light sampling (directLight, bsdfCos), and then light sampling aimed at a translucent surface
	// (aimAtTranslucent): wherever the first leaves the path's next bounce weighted against it (so
	// not at a mirror-like metal, whose bounce counts in full), as the weight below assumes. Both
	// end in directLight, called from one place in a loop that is not unrolled: inlined twice, it
	// took the GPU kernel more registers.
	if (!glass && numberOfLights(lights) > 0u)
	{
		// A translucent surface that the last bounce found could have been picked by light
		// sampling aimed at translucent surfaces there instead: weight the light sampled here
		// against that (MIS). Not after a bounce without it, nor at the camera.
		float3 factor = path.throughput;
		if (translucentAiming && !countedInFull && hit.aimedAt)
		{
			const float pdf = translucentPdf(lights, path.origin, hit.position,
											 abs(dot(hit.normal, path.direction)));
			factor *= powerHeuristic(path.previousBsdfPdf, pdf);
		}
		SurfaceHit at = hit;
		MaterialData atMaterial = material;
		float3 atWo = wo;
		uint dimension = bounceDimension(path.depth, 0u);
		const uint passes =
			translucentAiming && !mirrorLike && lights.translucentTriangleCount > 0u ? 2u : 1u;
		[loop]
		for (uint pass = 0u; pass < passes; ++pass)
		{
			if (pass == 1u)
			{
				float3 aimed;
				if (!aimAtTranslucent(scene, lights, hit, material, wo, rng,
									  translucentDimension(path.depth), at, atMaterial, atWo, aimed))
				{
					break;
				}
				factor = path.throughput * aimed;
				dimension = translucentDimension(path.depth) + 4u;
			}
			// At a mirror-like metal only point lights and suns are sampled (above).
			if (isMirrorLike(atMaterial) && lights.pointLightCount == 0u)
			{
				continue;
			}
			setDimension(rng, dimension);
			path.color = path.color + factor * directLight(scene, lights, at, atMaterial, atWo, rng);
		}
	}

	// BSDF sampling (smooth glass uses only u1, to choose between reflecting and refracting; rough
	// glass makes that choice with u3, after u1 and u2 have picked a microfacet; a metal's
	// multiple-scattering lobe uses u3 too). u3 has a dimension of its own, so drawing it for every
	// material changes no other number.
	setDimension(rng, bounceDimension(path.depth, 4u));
	const float2 u = nextFloat2(rng);
	const float u1 = u.x;
	const float u2 = u.y;
	setDimension(rng, bounceDimension(path.depth, 7u));
	const float u3 = nextFloat(rng);
	float3 f;
	float pdf;
	bool isDelta;
	float3 direction;
	sampleBsdf(material, wo, normal, hit.frontFace, u1, u2, u3, direction, f, pdf, isDelta);
	// A direction on one side of the shading normal but the other side of the surface itself (a
	// reflection that would go into the surface, or a refraction out of it) would let light leak
	// through: the path ends.
	if ((dot(direction, normal) > 0.0f) != (dot(direction, hit.normal) > 0.0f))
	{
		return false;
	}

	const bool through = dot(direction, hit.normal) < 0.0f;
	if (through && material.type == kThinGlass)
	{
		// Straight through a pane (the direction is the ray's), which light sampling sees through:
		// the same ray goes on past it, for the light at the next hit as if the pane were not
		// there. Past it by as far from its plane as a bounce's origin is (offsetFrom), plus the
		// rounding error of the hit distance itself, which grows with it; along the ray that is
		// 1 / cos times as far, but never more than 4 times, so that a ray almost along the pane
		// cannot skip a frame or wall just behind it (it passes closer to the pane's plane then, a
		// little more likely to find the pane again).
		path.tMin = hit.t + (hit.offset + kRelativeOffset * hit.t) /
								max(abs(dot(direction, hit.normal)), 0.25f);
		path.specularBounce = countedInFull;
		path.previousBsdfPdf = previousBsdfPdf;
	}
	else
	{
		// A direction through the surface (refraction) starts on the far side of it.
		path.origin = offsetFrom(hit, through ? -hit.normal : hit.normal);
		path.direction = direction;
		path.tMin = 0.0f;
		path.coneWidth += coneSpread * hit.t;
		path.previousBsdfPdf = pdf;
		// At rough glass light sampling covers only the directions out of the glass (above): a
		// light found by a bounce into the glass, or kept inside it, counts in full.
		if (roughGlass && through == hit.frontFace)
			path.specularBounce = true;
	}
	path.throughput = path.throughput * f * abs(dot(normal, direction)) / pdf;

	// Russian roulette
	const float p = max(path.throughput.x, max(path.throughput.y, path.throughput.z));
	// A path that carries no light (for example a glossy reflection that went below the surface)
	// ends here; dividing by p = 0 below would give NaN. So does a path whose weight went NaN in
	// some channel, which would otherwise stay in the pixel for good (max skips a NaN, so p does
	// not show it).
	if (!(p > 0.0f) || any(isnan(path.throughput)))
	{
		return false;
	}
	if (path.depth > 3u)
	{
		setDimension(rng, bounceDimension(path.depth, 6u));
		if (nextFloat(rng) > p)
		{
			return false;
		}
		path.throughput = path.throughput / p;
	}
	++path.depth;
	return path.depth < kMaxPathDepth;
}

// The light arriving at `origin` from `direction` (unit length), estimated with one random path
// whose cone widens by `coneSpread` (stepPath).
public float3 tracePath(SceneView scene, LightsView lights, float3 origin, float3 direction,
						inout Rng rng, float coneSpread)
{
	PathState path = startPath(origin, direction);
	while (stepPath(scene, lights, path, rng, coneSpread, lights.translucentTriangleCount > 0u))
	{
	}
	return path.color;
}

// The path of the next sample of pixel (x, y): a camera ray through a random point of the pixel.
public PathState startCameraPath(CameraData camera, uint x, uint y, inout Rng rng)
{
	setDimension(rng, 0u);
	const float2 jitter = nextFloat2(rng);
	// The jitter spans -0.5 to 0.5 around the centre of the pixel.
	const float3 direction =
		cameraRayDirection(camera, float(x) + jitter.x - 0.5f, float(y) + jitter.y - 0.5f);
	return startPath(camera.position, direction);
}

// The running mean of a pixel after sample number n (counted from 1) brought colour c.
public float3 addSample(float3 mean, uint n, float3 c)
{
	return (mean * float(n - 1u) + c) / float(n);
}

// Adds `samples` samples to pixel (x, y), whose mean over `before` earlier samples is `mean`, and
// returns the new mean, in a render with the 64-bit seed (seedLow, seedHigh).
public float3 renderPixel(SceneView scene, LightsView lights, CameraData camera, uint x, uint y,
						  uint before, uint samples, float3 mean, uint seedLow, uint seedHigh)
{
	for (uint i = 1u; i <= samples; ++i)
	{
		Rng rng = makeRng(seedLow, seedHigh, x, y, before + i - 1u);
		const PathState start = startCameraPath(camera, x, y, rng);
		const float3 c =
			tracePath(scene, lights, start.origin, start.direction, rng, pixelSpread(camera));
		mean = addSample(mean, before + i, c);
	}
	return mean;
}

// What a denoiser needs besides the noisy image (src/denoiser.h): the colour of the surface a pixel
// sees (its albedo) and which way that surface faces, both free of noise. Averaged over the first
// `samples` samples of the pixel, through the same points of the pixel as those samples, so that
// edges in them line up with edges in the image. Black and zero where the camera sees nothing.
// Mirror-smooth metals (isMirrorLike) are followed to the first surface that is not one, whose
// albedo counts, tinted by their colours (as OIDN's manual recommends, so that reflections keep
// their detail); a light's albedo is 1.
static const uint kFeatureMirrorBounces = 8u;

public struct PixelFeatures
{
	public float3 albedo;
	public float3 normal;
}

public PixelFeatures pixelFeatures(SceneView scene, LightsView lights, CameraData camera, uint x,
								   uint y, uint samples, uint seedLow, uint seedHigh)
{
	PixelFeatures features;
	features.albedo = float3(0.0f);
	features.normal = float3(0.0f);
	for (uint i = 0u; i < samples; ++i)
	{
		Rng rng = makeRng(seedLow, seedHigh, x, y, i);
		const PathState start = startCameraPath(camera, x, y, rng);
		float3 origin = start.origin;
		float3 direction = start.direction;
		float3 tint = float3(1.0f);
		// The same cone as the path's, so that the albedo is the colour the image averages to.
		float coneWidth = 0.0f;
		for (uint bounce = 0u; bounce < kFeatureMirrorBounces; ++bounce)
		{
			const SurfaceHit hit =
				intersectScene(scene, origin, direction, 0.0f, coneWidth, pixelSpread(camera));
			if (!hit.found)
			{
				// The sky, like any light, has albedo 1 (and no normal); no sky stays black.
				if (!isBlack(skyRadiance(lights, direction)))
				{
					features.albedo += tint;
				}
				break;
			}
			const MaterialData material = surfaceMaterial(scene, hit);
			if (material.type == kGlass || material.type == kThinGlass)
			{
				// Glass, as the OIDN manual suggests: albedo 1, and the normal of its surface.
				features.albedo += tint;
				features.normal += hit.shadingNormal;
				break;
			}
			// A reflection about a smooth normal can point into the surface; stop at the mirror
			// then, as a path would end there.
			const float3 reflected = reflect(direction, hit.shadingNormal);
			if (!isMirrorLike(material) || bounce + 1u == kFeatureMirrorBounces ||
				!(dot(reflected, hit.normal) > 0.0f))
			{
				features.albedo += tint * (isBlack(hit.emission) ? material.color : float3(1.0f));
				features.normal += hit.shadingNormal;
				break;
			}
			tint *= material.color;
			coneWidth += pixelSpread(camera) * hit.t;
			origin = offsetFrom(hit, hit.normal);
			direction = reflected;
		}
	}
	if (samples > 0u)
	{
		features.albedo /= float(samples);
		features.normal /= float(samples);
	}
	return features;
}

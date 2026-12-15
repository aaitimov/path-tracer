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

// Distance secondary rays start off the surface. Absolute, tuned for scenes of a few hundred units
// (float error at coordinates around 500 is about 6e-5); it should become relative to the scene's
// size.
static const float kSurfaceOffset = 1e-3f;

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
	return sum > 0.0f ? a / sum : 0.0f;
}

bool isBlack(float3 color)
{
	return color.x == 0.0f && color.y == 0.0f && color.z == 0.0f;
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
// (pixelSpread; 0: no texture filtering).
public bool stepPath(SceneView scene, LightsView lights, inout PathState path, inout Rng rng,
					 float coneSpread)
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

	// The hit point pushed slightly off the surface, on the side the ray arrived from (the normal
	// faces the ray). Secondary rays start here so float error cannot place their origin behind
	// the surface and make them hit the surface they just left.
	const float3 point = path.origin + path.direction * hit.t + hit.normal * kSurfaceOffset;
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
			const float3 hitPoint = path.origin + path.direction * hit.t;
			const float lightPdf =
				lightPdfSolidAngle(lights, path.origin, hitPoint, hit.normal);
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

	// Light sampling. Lights are sampled on the side of the surface outside any glass: the side the
	// ray came from, except at rough glass hit from inside, where the shadow ray starts just
	// outside the surface and the light is sampled for the refraction out of the glass (the light
	// that makes a frosted object glow). A light inside glass is found by bounces only.
	// A standard material that lets light through (a lampshade) is lit from both sides: a light on
	// the far side is seen by a shadow ray that starts on that side.
	const bool sampleThrough = roughGlass && !hit.frontFace;
	const float side = sampleThrough ? -1.0f : 1.0f;
	const bool translucent =
		material.type == kStandard && material.transmission > 0.0f && material.metallic < 1.0f;
	const float3 shift = translucent ? -2.0f * kSurfaceOffset * hit.normal : float3(0.0f);
	if (!glass && numberOfLights(lights) > 0u && (!mirrorLike || lights.pointLightCount > 0u))
	{
		setDimension(rng, bounceDimension(path.depth, 0u));
		const float3 from = sampleThrough ? point - 2.0f * kSurfaceOffset * hit.normal : point;
		const LightSampleData light = sampleLight(scene, lights, from, shift, rng);
		const float3 wi = light.direction;
		// One-sided: a light behind the surface (on the wrong side) must not light it, by either
		// normal (a smooth normal can lean towards a light that the surface itself faces away from).
		// Both sides for a translucent surface, as long as the two normals agree on the side.
		const float lightSide = translucent && dot(wi, hit.normal) < 0.0f ? -1.0f : side;
		const float cosSurface = lightSide * dot(wi, normal);
		if (light.pdf > 0.0f && cosSurface > 0.0f && lightSide * dot(wi, hit.normal) > 0.0f &&
			!isBlack(light.emission) && (light.isDelta || !mirrorLike))
		{
			const float3 f = evalBsdf(material, wi, wo, normal, hit.frontFace) * cosSurface;
			// A point light cannot be hit by a bounce, so light sampling is its only strategy.
			float weight = 1.0f;
			if (!light.isDelta)
			{
				weight = powerHeuristic(light.pdf, pdfBsdf(material, wi, wo, normal, hit.frontFace));
			}
			path.color = path.color + path.throughput * light.emission * f * weight / light.pdf;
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
		// there. Past it by kSurfaceOffset from its plane, as a bounce's origin is, which along
		// the ray is 1 / cos times as far; but never more than 4 kSurfaceOffset along the ray, so
		// that a ray almost along the pane cannot skip a frame or wall just behind it (it passes
		// closer to the pane's plane then, a little more likely to find the pane again).
		path.tMin = hit.t + kSurfaceOffset / max(abs(dot(direction, hit.normal)), 0.25f);
		path.specularBounce = countedInFull;
		path.previousBsdfPdf = previousBsdfPdf;
	}
	else
	{
		// A direction through the surface (refraction) starts on the far side of it.
		path.origin = through ? point - 2.0f * kSurfaceOffset * hit.normal : point;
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
	while (stepPath(scene, lights, path, rng, coneSpread))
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
			origin = origin + direction * hit.t + hit.normal * kSurfaceOffset;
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

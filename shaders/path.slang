// The path tracer itself, written once for CPU and GPU: what one pixel sees. renderPixel takes a
// number of samples through the pixel, and tracePath follows one path of light backwards from the
// camera. The techniques (path tracing, next-event estimation, multiple importance sampling,
// Russian roulette) and what to read about them are listed in docs/techniques.md.
module path;

import brdf;
import camera;
import lights;
import random;
import scene;

// Distance secondary rays start off the surface. Absolute, tuned for scenes of a few hundred units
// (float error at coordinates around 500 is about 6e-5); it should become relative to the scene's
// size.
static const float kSurfaceOffset = 1e-3f;

// A path is cut off after this many bounces. Russian roulette ends paths with probability 1 -
// throughput, which is 0 for a path whose throughput stays at 1 (white diffuse or mirror surfaces):
// one trapped in a closed white box would bounce forever and hang the render. Real paths are far
// shorter (the chance of surviving 1000 bounces with albedo 0.95 is around 1e-22), so this adds no
// visible bias.
static const uint kMaxPathDepth = 1000u;

// Multiple importance sampling: a direction can be found by two strategies, sampling a light and
// sampling the surface's BRDF. Both contributions are added, each weighted so that the weights of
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

// The light arriving at `origin` from `direction` (unit length), estimated with one random path.
public float3 tracePath(SceneView scene, LightsView lights, float3 origin, float3 direction,
						inout Rng rng)
{
	float3 color = float3(0.0f);
	float3 throughput = float3(1.0f);
	// Whether the last bounce was a delta (mirror) bounce. Emission that light sampling could not
	// have found is added in full after such a bounce, and at the camera.
	bool specularReflection = false;
	// The BRDF sampling pdf of the last bounce direction, for the MIS weight of an emitter it hits.
	float previousBrdfPdf = 0.0f;
	const bool hasLights = numberOfLights(lights) > 0u;

	for (uint depth = 0u; depth < kMaxPathDepth; ++depth)
	{
		const SurfaceHit hit = intersectScene(scene, origin, direction);
		if (!hit.found)
		{
			return color;
		}

		// The hit point pushed slightly off the surface, on the side the ray arrived from (the
		// normal faces the ray). Secondary rays start here so float error cannot place their
		// origin behind the surface and make them hit the surface they just left.
		const float3 point = origin + direction * hit.t + hit.normal * kSurfaceOffset;
		const float3 normal = hit.normal;
		const MaterialData material = scene.materials[hit.material];
		const float3 wo = -direction;

		if (!isBlack(hit.emission))
		{
			if (depth == 0u || specularReflection)
			{
				color = color + throughput * hit.emission;
			}
			else
			{
				// A bounce found a light, which light sampling could have found too: weight the two
				// strategies against each other (the light's side of this is below). The normal
				// faces the ray, i.e. `origin`, where light sampling would have started from as
				// well; for a light's emitting side it is the winding normal.
				const float3 hitPoint = origin + direction * hit.t;
				const float lightPdf = lightPdfSolidAngle(lights, origin, hitPoint, hit.normal);
				const float weight = powerHeuristic(previousBrdfPdf, lightPdf);
				color = color + throughput * hit.emission * weight;
			}
		}

		specularReflection = material.type == kMirror;

		// Light sampling
		if (!specularReflection && hasLights)
		{
			const LightSampleData light = sampleLight(scene, lights, point, rng);
			const float3 wi = light.direction;
			// One-sided: a light behind the surface (cos <= 0) must not light it.
			const float cosSurface = dot(wi, normal);
			if (light.pdf > 0.0f && cosSurface > 0.0f && !isBlack(light.emission))
			{
				const float3 f = evalBrdf(material.type, material.color, material.roughness, wi, wo,
										  normal) *
								 cosSurface;
				// A point light cannot be hit by a bounce, so light sampling is its only strategy.
				float weight = 1.0f;
				if (!light.isDelta)
				{
					weight = powerHeuristic(
						light.pdf, pdfBrdf(material.type, material.roughness, wi, wo, normal));
				}
				color = color + throughput * light.emission * f * weight / light.pdf;
			}
		}

		// BRDF sampling. A delta lobe has one possible direction and uses no random numbers.
		float u1 = 0.0f;
		float u2 = 0.0f;
		if (!specularReflection)
		{
			u1 = nextFloat(rng);
			u2 = nextFloat(rng);
		}
		float3 f;
		float pdf;
		bool isDelta;
		sampleBrdf(material.type, material.color, material.roughness, wo, normal, u1, u2, direction,
				   f, pdf, isDelta);
		origin = point;
		previousBrdfPdf = pdf;
		throughput = throughput * f * abs(dot(normal, direction)) / pdf;

		// Russian roulette
		const float p = max(throughput.x, max(throughput.y, throughput.z));
		// A path that carries no light (for example a glossy reflection that went below the
		// surface) ends here; dividing by p = 0 below would give NaN. So does a path whose weight
		// went NaN in some channel, which would otherwise stay in the pixel for good (max skips a
		// NaN, so p does not show it).
		if (!(p > 0.0f) || any(isnan(throughput)))
		{
			return color;
		}
		if (depth > 3u)
		{
			if (nextFloat(rng) > p)
			{
				return color;
			}
			throughput = throughput / p;
		}
	}
	return color;
}

// Adds `samples` samples to pixel (x, y), whose mean over `before` earlier samples is `mean`, and
// returns the new mean. The samples come from `rng`, the pixel's stream for this pass.
public float3 renderPixel(SceneView scene, LightsView lights, CameraData camera, uint x, uint y,
						  uint before, uint samples, float3 mean, inout Rng rng)
{
	for (uint i = 1u; i <= samples; ++i)
	{
		const float jitterX = nextFloat(rng);
		const float jitterY = nextFloat(rng);
		// The jitter spans -0.5 to 0.5 around the centre of the pixel.
		const float3 direction =
			cameraRayDirection(camera, float(x) + jitterX - 0.5f, float(y) + jitterY - 0.5f);
		const float3 c = tracePath(scene, lights, camera.position, direction, rng);
		// The running mean: this is sample number `before + i` of the pixel.
		const uint n = before + i;
		mean = (mean * float(n - 1u) + c) / float(n);
	}
	return mean;
}

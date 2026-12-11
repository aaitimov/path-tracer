// The lights of a scene and how the renderer samples them, written once for CPU and GPU. The
// emitting triangles are one light, sampled uniformly by area; each point light or sun is another. Picking
// one of them and a point on it is next-event estimation (docs/techniques.md).
//
// src/scene.cpp fills the arrays; Triangle and PointLight have these structs' layouts, which
// src/shaders.cpp checks when it compiles.
module lights;

import random;
import scene;

// Occluders closer than this to either end of a shadow ray are ignored. At the target end a point
// lying on a surface (a sample on a ceiling light that is coplanar with other geometry) is not
// shadowed by it; at the start it keeps the surface the ray leaves from from shadowing itself.
static const float kShadowEpsilon = 1e-3f;

// How far a shadow ray towards a sun looks: past anything in a scene.
static const float kFarAway = 1e30f;

// At the target end the margin also grows with the numbers involved, because the rounding error of
// a hit distance does: the target may be on an emitting triangle, which must not block the ray
// aimed at it.
static const float kShadowRelativeEpsilon = 2e-6f;

static const float kInvPi = 0.318309886183790671538f;

__extern_cpp public struct PointLightData
{
	public float3 position;
	public float intensity;
	public float3 color;
	public uint distant; // 1: a sun; position is the direction towards it (src/light.h)
}

__extern_cpp public struct LightsView
{
	// The emitting triangles, as indices into SceneView::triangles, and the running total of their
	// areas: cumulativeArea[i] is the area of triangles 0..i together.
	public StructuredBuffer<uint> areaTriangles;
	public StructuredBuffer<float> cumulativeArea;
	public StructuredBuffer<PointLightData> pointLights;
	public uint areaTriangleCount;
	public uint pointLightCount;
	public float area; // of all emitting triangles together
	// The sky: the light arriving along rays that hit nothing. Black for no sky.
	public float3 skyHorizon; // looking level
	public float3 skyZenith;  // looking straight up
}

// The light arriving from the sky along `direction` (unit length): the horizon's colour at and
// below the horizon, blending linearly with the height of the direction into the zenith's colour
// straight up. Light sampling does not aim at the sky; only rays that leave the scene find it.
public float3 skyRadiance(LightsView lights, float3 direction)
{
	return lerp(lights.skyHorizon, lights.skyZenith, saturate(direction.y));
}

// A direction towards a light, picked from a point.
__extern_cpp public struct LightSampleData
{
	public float3 direction; // unit length, from the point towards the light
	public float3 emission;	 // the light arriving along it; black if blocked or from the back
	public float pdf;		 // per unit solid angle (1 for a point light or a sun), with picking the light
	public bool isDelta;	 // a point light or a sun: a bounce never hits it
}

// The number of lights sampleLight chooses between: each point light or sun, plus one for all the emitting
// triangles together.
public uint numberOfLights(LightsView lights)
{
	return lights.pointLightCount + (lights.areaTriangleCount > 0u ? 1u : 0u);
}

// A point of the triangle, uniformly by area, from two numbers in [0, 1).
public float3 sampleTrianglePoint(TriangleData triangle, float u1, float u2)
{
	const float2 weights = triangleSampleWeights(u1, u2);
	return triangle.a + triangle.e1 * weights.x + triangle.e2 * weights.y;
}

// The weights of the vertices b and c (a's is 1 minus both) of the point sampleTrianglePoint
// picks for (u1, u2).
float2 triangleSampleWeights(float u1, float u2)
{
	if (u1 + u2 >= 1.0f)
	{
		// The pair fell in the other half of the parallelogram: fold it back.
		return float2(1.0f - u1, 1.0f - u2);
	}
	return float2(u1, u2);
}

// The density, per unit solid angle seen from `from`, of picking `point` on the emitting triangles
// (without the choice between lights). `normal` is the surface normal there, on the side facing
// `from`. 0 when seen edge-on.
float areaPdfSolidAngle(LightsView lights, float3 from, float3 point, float3 normal)
{
	// Points are picked uniformly by area (density 1 / area); converting to solid angle at `from`
	// multiplies by distance^2 / cos, with cos the angle between the light's normal and the
	// direction towards `from`.
	const float3 toFrom = from - point;
	const float distanceSquared = dot(toFrom, toFrom);
	const float cosTheta = dot(normal, toFrom) / sqrt(distanceSquared);
	if (!(cosTheta > 0.0f))
	{
		return 0.0f;
	}
	return distanceSquared / (lights.area * cosTheta);
}

// The pdf sampleLight gives the direction from `from` to the point `point` of an emitting surface;
// `normal` is the surface normal there, on the side facing `from`.
public float lightPdfSolidAngle(LightsView lights, float3 from, float3 point, float3 normal)
{
	if (lights.areaTriangleCount == 0u)
	{
		return 0.0f;
	}
	return areaPdfSolidAngle(lights, from, point, normal) / float(numberOfLights(lights));
}

// What share of the light from `point` reaches `from`, per channel: 1 if nothing lies between
// them (apart from surfaces within a small margin of either end), 0 if something opaque does, and
// in between for window panes on the way (shadowTransmittance in shaders/scene.slang).
public float3 pointTransmittance(SceneView scene, float3 from, float3 point)
{
	const float3 toPoint = point - from;
	const float distance = length(toPoint);
	if (distance <= kShadowEpsilon)
	{
		return float3(1.0f);
	}
	const float3 magnitude = abs(point);
	const float size = max(magnitude.x, max(magnitude.y, magnitude.z)) + distance;
	const float maxT = distance - max(kShadowEpsilon, kShadowRelativeEpsilon * size);
	// Hits within epsilon of the start are the surface the ray leaves from.
	return shadowTransmittance(scene, from, toPoint / distance, kShadowEpsilon, maxT);
}

// True if no opaque surface lies between the two points.
public bool isPointVisible(SceneView scene, float3 from, float3 point)
{
	return any(pointTransmittance(scene, from, point) > 0.0f);
}

// The emitting triangle that the number `target` in [0, area) falls on: the first whose running
// total of areas is above it (a binary search).
uint findAreaTriangle(LightsView lights, float target)
{
	uint low = 0u;
	uint high = lights.areaTriangleCount;
	while (low < high)
	{
		const uint middle = (low + high) / 2u;
		if (lights.cumulativeArea[middle] > target)
		{
			high = middle;
		}
		else
		{
			low = middle + 1u;
		}
	}
	return min(low, lights.areaTriangleCount - 1u);
}

// The texture coordinates at a point of triangle `index` with the weights of b and c: interpolated
// from its shading data, read only for an emitting material with an emissive texture. A flat
// triangle's are the weights themselves (TriangleShading::flat).
float2 sampledTexCoord(SceneView scene, uint index, TriangleData triangle, float2 weights)
{
	if (triangle.smooth == 0u || scene.materials[triangle.material].emissiveMap == kNoTexture)
	{
		return weights;
	}
	const TriangleShadingData shading = scene.shading[index];
	return (1.0f - weights.x - weights.y) * float2(shading.uA, shading.vA) +
		   weights.x * shading.uvB + weights.y * shading.uvC;
}

// Picks a light at random and a direction towards it from `from`, and checks that nothing is in
// the way. The scene must have a light (numberOfLights > 0).
public LightSampleData sampleLight(SceneView scene, LightsView lights, float3 from, inout Rng rng)
{
	const uint count = numberOfLights(lights);
	// Index 0 is the emitting triangles, if there are any; the point lights and suns follow.
	// Dimensions: this one, the next for the triangle, and a pair for the point on it
	// (bounceDimension in shaders/path.slang). With one light there is nothing to choose, and its
	// dimension is skipped.
	uint index = 0u;
	if (count > 1u)
	{
		index = nextIndex(rng, count);
	}
	else
	{
		skipDimension(rng);
	}
	LightSampleData sample;
	sample.direction = float3(0.0f);
	sample.emission = float3(0.0f);
	sample.pdf = 0.0f;
	sample.isDelta = false;
	if (lights.areaTriangleCount > 0u)
	{
		if (index == 0u)
		{
			// Pick a point of [0, total area), then the triangle whose slice of the running total
			// contains it, then a point on that triangle.
			const float target = nextFloat(rng) * lights.area;
			const uint triangleIndex = lights.areaTriangles[findAreaTriangle(lights, target)];
			const TriangleData triangle = scene.triangles[triangleIndex];
			const float2 u = nextFloat2(rng);
			const float2 weights = triangleSampleWeights(u.x, u.y);
			const float3 point = triangle.a + triangle.e1 * weights.x + triangle.e2 * weights.y;
			sample.direction = normalize(point - from);
			// The light emits only on the side its normal faces; edge-on samples (cos = 0) are
			// discarded too, since the solid angle pdf divides by cos.
			if (!(dot(triangle.normal, -sample.direction) > 0.0f))
			{
				return sample;
			}
			sample.pdf = areaPdfSolidAngle(lights, from, point, triangle.normal) / float(count);
			sample.emission = emissionAt(scene, triangle.material,
										 sampledTexCoord(scene, triangleIndex, triangle, weights)) *
							  pointTransmittance(scene, from, point);
			return sample;
		}
		--index;
	}

	const PointLightData light = lights.pointLights[index];
	sample.isDelta = true;
	sample.pdf = 1.0f / float(count);
	if (light.distant != 0u)
	{
		// A sun: the same direction and strength everywhere, unless something is in the way.
		sample.direction = light.position;
		const float3 transmittance =
			shadowTransmittance(scene, from, light.position, kShadowEpsilon, kFarAway);
		sample.emission = light.color * light.intensity * transmittance;
		return sample;
	}
	sample.direction = normalize(light.position - from);
	const float3 transmittance = pointTransmittance(scene, from, light.position);
	if (!any(transmittance > 0.0f))
	{
		return sample;
	}
	const float3 toLight = light.position - from;
	const float r2 = dot(toLight, toLight);
	if (r2 < 1e-12f)
	{
		return sample; // the shaded point is at the light: the 1/r^2 falloff would be infinite
	}
	sample.emission = light.color * light.intensity * transmittance * kInvPi / (4.0f * r2);
	return sample;
}

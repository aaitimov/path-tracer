// The lights of a scene and how the renderer samples them, written once for CPU and GPU. The
// emitting triangles are one light, sampled uniformly by area; each point light or sun is another. Picking
// one of them and a point on it is next-event estimation (docs/techniques.md).
//
// src/scene.cpp fills the arrays; Triangle and PointLight have these structs' layouts, which
// src/shaders.cpp checks when it compiles.
module lights;

import bsdf;
import random;
import scene;

// How far a shadow ray towards a sun looks: past anything in a scene.
static const float kFarAway = 1e30f;

// Occluders this close to the target end of a shadow ray, relative to the numbers involved (the
// rounding error of a hit distance grows with them), are ignored: a point lying on a surface (a
// sample on a ceiling light that is coplanar with other geometry, or on the emitting triangle
// itself) is not shadowed by it. The start needs no margin: shadow rays start off the surface
// (offsetFrom in shaders/scene.slang).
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
	// The translucent triangles (Material::isTranslucent), the same way: light sampling also aims
	// at them, for the light they let through (shaders/path.slang).
	public StructuredBuffer<uint> translucentTriangles;
	public StructuredBuffer<float> translucentCumulativeArea;
	public uint translucentTriangleCount;
	public float translucentArea;
	// The sky: the light arriving along rays that hit nothing. Black for no sky.
	public float3 skyHorizon; // looking level
	public float3 skyZenith;  // looking straight up
	// An environment map, which replaces the sky above if it has texels: an equirectangular
	// (latitude-longitude) image, 3 floats (linear RGB) per texel, row by row from the top
	// (straight up) to the bottom (straight down). Its middle column is in the direction -z, and
	// columns to the right of it turn to the right (+x), as seen from inside; `rotation` (radians)
	// turns the map about the vertical axis, to the left. Laid out as Environment in
	// src/environment.h.
	public StructuredBuffer<float> environment;
	public uint environmentWidth;
	public uint environmentHeight;
	public float environmentIntensity;
	public float environmentRotation;
	// The map's brightness as a distribution, for light sampling (EnvironmentDistribution in
	// src/environment.h): running shares per row (environmentHeight of them) and per texel. Not
	// sampled (environmentSampled 0) if the map is empty or all black.
	public StructuredBuffer<float> environmentMarginal;
	public StructuredBuffer<float> environmentConditional;
	public uint environmentSampled;
}

// The environment map's texel in column x (wrapped around) and row y (clamped), scaled by its
// intensity.
float3 environmentTexel(LightsView lights, int x, int y)
{
	const int width = int(lights.environmentWidth);
	const int column = ((x % width) + width) % width;
	const int row = clamp(y, 0, int(lights.environmentHeight) - 1);
	const uint i = 3u * (uint(row) * lights.environmentWidth + uint(column));
	return float3(lights.environment[i], lights.environment[i + 1u], lights.environment[i + 2u]);
}

// Where `direction` (unit length) falls in the environment map, in [0, 1) x [0, 1]: u across (the
// longitude), v down (the angle from straight up).
public float2 environmentUv(LightsView lights, float3 direction)
{
	const float longitude = atan2(direction.x, -direction.z) + lights.environmentRotation;
	const float u = 0.5f + longitude / (2.0f * kPi);
	const float v = acos(clamp(direction.y, -1.0f, 1.0f)) / kPi;
	return float2(u - floor(u), v);
}

// The environment map's light along `direction` (unit length), blending the 4 nearest texels
// (bilinear).
float3 environmentRadiance(LightsView lights, float3 direction)
{
	const float2 uv = environmentUv(lights, direction);
	const float x = uv.x * float(lights.environmentWidth) - 0.5f;
	const float y = uv.y * float(lights.environmentHeight) - 0.5f;
	const float x0 = floor(x);
	const float y0 = floor(y);
	const float fx = x - x0;
	const float fy = y - y0;
	const int ix = int(x0);
	const int iy = int(y0);
	const float3 top =
		lerp(environmentTexel(lights, ix, iy), environmentTexel(lights, ix + 1, iy), fx);
	const float3 bottom =
		lerp(environmentTexel(lights, ix, iy + 1), environmentTexel(lights, ix + 1, iy + 1), fx);
	return lerp(top, bottom, fy) * lights.environmentIntensity;
}

// The light arriving from the sky along `direction` (unit length): the environment map's, if there
// is one, and otherwise the gradient's, the horizon's colour at and below the horizon, blending
// linearly with the height of the direction into the zenith's colour straight up. Light sampling
// aims at an environment map (sampleEnvironment), not at the gradient, which only rays that leave
// the scene find.
public float3 skyRadiance(LightsView lights, float3 direction)
{
	if (lights.environmentWidth > 0u)
	{
		return environmentRadiance(lights, direction);
	}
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

// The number of lights sampleLight chooses between: each point light or sun, plus one for all the
// emitting triangles together, plus one for the environment map.
public uint numberOfLights(LightsView lights)
{
	return lights.pointLightCount + (lights.areaTriangleCount > 0u ? 1u : 0u) +
		   lights.environmentSampled;
}

// The first of `count` running shares from `first` that is above u (in [0, 1); the last share is
// 1, so there is one).
uint firstAbove(StructuredBuffer<float> shares, uint first, uint count, float u)
{
	uint low = 0u;
	uint high = count - 1u;
	while (low < high)
	{
		const uint middle = (low + high) / 2u;
		if (shares[first + middle] > u)
		{
			high = middle;
		}
		else
		{
			low = middle + 1u;
		}
	}
	return low;
}

// The probability of item i of `shares` (a running total): its share minus the one before.
float shareOf(StructuredBuffer<float> shares, uint first, uint i)
{
	return shares[first + i] - (i > 0u ? shares[first + i - 1u] : 0.0f);
}

// The density per unit solid angle of picking a direction with the given angle from straight up,
// in texel (column, row): the texel's probability spread evenly over its area in (u, v), whose
// size on the sphere is 2 pi^2 sin(theta) per unit of (u, v).
float environmentPdfAt(LightsView lights, uint column, uint row, float sinTheta)
{
	if (!(sinTheta > 0.0f))
	{
		return 0.0f;
	}
	const float rowShare = shareOf(lights.environmentMarginal, 0u, row);
	const float columnShare =
		shareOf(lights.environmentConditional, row * lights.environmentWidth, column);
	const float texels = float(lights.environmentWidth) * float(lights.environmentHeight);
	return rowShare * columnShare * texels / (2.0f * kPi * kPi * sinTheta);
}

// The density per unit solid angle with which sampleEnvironment picks `direction` (unit length),
// without the choice between lights; 0 if the map is not sampled.
public float environmentPdf(LightsView lights, float3 direction)
{
	if (lights.environmentSampled == 0u)
	{
		return 0.0f;
	}
	const float2 uv = environmentUv(lights, direction);
	const uint width = lights.environmentWidth;
	const uint height = lights.environmentHeight;
	const uint column = min(uint(uv.x * float(width)), width - 1u);
	const uint row = min(uint(uv.y * float(height)), height - 1u);
	const float sinTheta = sqrt(max(0.0f, 1.0f - direction.y * direction.y));
	return environmentPdfAt(lights, column, row, sinTheta);
}

// A direction towards the environment map, picked in proportion to its brightness from two
// numbers in [0, 1): a row by the first, a column of it by the second, and a point within the
// texel by what is left of each. `pdf` is its density per unit solid angle.
float3 sampleEnvironment(LightsView lights, float u1, float u2, out float pdf)
{
	const uint row = firstAbove(lights.environmentMarginal, 0u, lights.environmentHeight, u1);
	const float rowBefore = row > 0u ? lights.environmentMarginal[row - 1u] : 0.0f;
	const float inRow = (u1 - rowBefore) / (lights.environmentMarginal[row] - rowBefore);
	const uint width = lights.environmentWidth;
	const uint first = row * width;
	const uint column = firstAbove(lights.environmentConditional, first, width, u2);
	const float columnBefore =
		column > 0u ? lights.environmentConditional[first + column - 1u] : 0.0f;
	const float inColumn =
		(u2 - columnBefore) / (lights.environmentConditional[first + column] - columnBefore);
	const float u = (float(column) + saturate(inColumn)) / float(width);
	const float v = (float(row) + saturate(inRow)) / float(lights.environmentHeight);
	// The inverse of environmentUv.
	const float longitude = (u - 0.5f) * 2.0f * kPi - lights.environmentRotation;
	const float theta = v * kPi;
	const float sinTheta = sin(theta);
	pdf = environmentPdfAt(lights, column, row, sinTheta);
	return float3(sinTheta * sin(longitude), cos(theta), -sinTheta * cos(longitude));
}

// A point of the triangle, uniformly by area, from two numbers in [0, 1).
public float3 sampleTrianglePoint(TriangleData triangle, float u1, float u2)
{
	const float2 weights = triangleSampleWeights(u1, u2);
	return triangle.a + triangle.e1 * weights.x + triangle.e2 * weights.y;
}

// The weights of the vertices b and c (a's is 1 minus both) of the point sampleTrianglePoint
// picks for (u1, u2).
public float2 triangleSampleWeights(float u1, float u2)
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
	if (!(distance > 0.0f))
	{
		return float3(1.0f);
	}
	const float3 magnitude = abs(point);
	const float size = max(magnitude.x, max(magnitude.y, magnitude.z)) + distance;
	const float maxT = distance - kShadowRelativeEpsilon * size;
	return shadowTransmittance(scene, from, toPoint / distance, 0.0f, maxT);
}

// True if no opaque surface lies between the two points.
public bool isPointVisible(SceneView scene, float3 from, float3 point)
{
	return any(pointTransmittance(scene, from, point) > 0.0f);
}

// Of `count` triangles with the running total of areas `cumulativeArea`, the one the number
// `target` in [0, total area) falls on: the first whose running total is above it (a binary
// search).
public uint findTriangle(StructuredBuffer<float> cumulativeArea, uint count, float target)
{
	uint low = 0u;
	uint high = count;
	while (low < high)
	{
		const uint middle = (low + high) / 2u;
		if (cumulativeArea[middle] > target)
		{
			high = middle;
		}
		else
		{
			low = middle + 1u;
		}
	}
	return min(low, count - 1u);
}

// The texture coordinates at a point of triangle `index` with the weights of b and c: interpolated
// from its shading data, read only for an emitting material with an emissive texture. A flat
// triangle's are the weights themselves (TriangleShading::flat).
float2 sampledTexCoord(SceneView scene, uint index, TriangleData triangle, float2 weights)
{
	if ((triangle.smooth & 1u) == 0u || scene.materials[triangle.material].emissiveMap == kNoTexture)
	{
		return weights;
	}
	const TriangleShadingData shading = scene.shading[index];
	return (1.0f - weights.x - weights.y) * float2(shading.uA, shading.vA) +
		   weights.x * shading.uvB + weights.y * shading.uvC;
}

// Where a shadow ray in `direction` starts: at `from`, or at `from + shift` for a direction that
// goes the way of `shift` (to the far side of a surface that lets light through; a zero shift is
// never taken).
public float3 shadowOrigin(float3 from, float3 shift, float3 direction)
{
	return dot(direction, shift) > 0.0f ? from + shift : from;
}

// Picks a light at random and a direction towards it from `from`, and checks that nothing is in
// the way, with shadow rays from shadowOrigin(from, shift, direction). The scene must have a light
// (numberOfLights > 0).
public LightSampleData sampleLight(SceneView scene, LightsView lights, float3 from, float3 shift,
								   inout Rng rng)
{
	const uint count = numberOfLights(lights);
	// Index 0 is the emitting triangles, if there are any; the point lights and suns follow, and
	// the environment map is last.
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
			const uint triangleIndex = lights.areaTriangles[findTriangle(
				lights.cumulativeArea, lights.areaTriangleCount, target)];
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
							  pointTransmittance(scene, shadowOrigin(from, shift, sample.direction), point);
			return sample;
		}
		--index;
	}

	if (lights.environmentSampled != 0u && index == lights.pointLightCount)
	{
		// The triangle's dimension goes unused; the pair picks the direction.
		skipDimension(rng);
		const float2 u = nextFloat2(rng);
		float pdf = 0.0f;
		sample.direction = sampleEnvironment(lights, u.x, u.y, pdf);
		if (!(pdf > 0.0f))
		{
			return sample;
		}
		sample.pdf = pdf / float(count);
		sample.emission =
			skyRadiance(lights, sample.direction) *
			shadowTransmittance(scene, shadowOrigin(from, shift, sample.direction), sample.direction,
								0.0f, kFarAway);
		return sample;
	}

	const PointLightData light = lights.pointLights[index];
	sample.isDelta = true;
	sample.pdf = 1.0f / float(count);
	if (light.distant != 0u)
	{
		// A sun: the same direction and strength everywhere, unless something is in the way.
		sample.direction = light.position;
		const float3 transmittance =
			shadowTransmittance(scene, shadowOrigin(from, shift, light.position), light.position,
								0.0f, kFarAway);
		sample.emission = light.color * light.intensity * transmittance;
		return sample;
	}
	sample.direction = normalize(light.position - from);
	const float3 transmittance =
		pointTransmittance(scene, shadowOrigin(from, shift, sample.direction), light.position);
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

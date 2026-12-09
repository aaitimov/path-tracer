// The shader code the CPU renderer runs: the build generates one C++ file from this and everything
// it imports (src/shaders.cpp includes it). The functions the C++ code calls are declared here, not
// in the modules: a Metal kernel that imports a module with such exports crashes the Slang compiler
// (2026.23.1, "Unknown addressspace").
import brdf;
import camera;
import lights;
import path;
import random;

// BRDFs (shaders/brdf.slang).
export __extern_cpp float3 slangCosineWeightedHemisphere(float u1, float u2)
{
	return cosineWeightedHemisphere(u1, u2);
}

export __extern_cpp float3 slangToWorld(float3 s, float3 normal)
{
	return toWorld(s, normal);
}

export __extern_cpp float3 slangEvalBrdf(uint type, float3 color, float roughness, float3 wi,
										 float3 wo, float3 normal)
{
	return evalBrdf(type, color, roughness, wi, wo, normal);
}

export __extern_cpp float slangPdfBrdf(uint type, float roughness, float3 wi, float3 wo,
									   float3 normal)
{
	return pdfBrdf(type, roughness, wi, wo, normal);
}

export __extern_cpp void slangSampleBrdf(uint type, float3 color, float roughness, float3 wo,
										 float3 normal, float u1, float u2, out float3 direction,
										 out float3 f, out float pdf, out bool isDelta)
{
	sampleBrdf(type, color, roughness, wo, normal, u1, u2, direction, f, pdf, isDelta);
}

// Random numbers (shaders/random.slang).

// For C++: the key alone, as four numbers.
export __extern_cpp uint4 slangMakeRng(uint seedLow, uint seedHigh, uint x, uint y, uint sample)
{
	return makeRng(seedLow, seedHigh, x, y, sample).key;
}

export __extern_cpp float slangUnitFloat(uint bits)
{
	return unitFloat(bits);
}

export __extern_cpp float slangNextFloat(inout uint4 key)
{
	Rng rng;
	rng.key = key;
	const float value = nextFloat(rng);
	key = rng.key;
	return value;
}

export __extern_cpp uint slangNextIndex(inout uint4 key, uint count)
{
	Rng rng;
	rng.key = key;
	const uint value = nextIndex(rng, count);
	key = rng.key;
	return value;
}

// Ray queries (shaders/scene.slang). Structs are passed to C++ as pointers.
import scene;

export __extern_cpp SurfaceHit slangHitTriangle(TriangleData triangle, float3 origin,
												float3 direction)
{
	float t;
	return intersectTriangle(triangle, origin, direction, t) ? triangleHit(triangle, direction, t)
															 : noHit();
}

export __extern_cpp SurfaceHit slangHitSphere(SphereData sphere, float3 origin, float3 direction)
{
	float t;
	if (!intersectSphere(sphere, origin, direction, 0.0f, t))
	{
		return noHit();
	}
	return sphereHit(sphere, origin, direction, t);
}

export __extern_cpp bool slangSphereOccludes(SphereData sphere, float3 origin, float3 direction,
											  float tMin, float tMax)
{
	float t;
	return intersectSphere(sphere, origin, direction, tMin, t) && t < tMax;
}

export __extern_cpp SurfaceHit slangIntersectScene(SceneView scene, float3 origin, float3 direction)
{
	return intersectScene(scene, origin, direction);
}

export __extern_cpp bool slangOccluded(SceneView scene, float3 origin, float3 direction, float tMin,
									   float tMax)
{
	return occluded(scene, origin, direction, tMin, tMax);
}

export __extern_cpp bool slangRayEntersBox(float3 boxMin, float3 boxMax, float3 origin,
										   float3 direction, float tMax)
{
	BvhNode node;
	node.boxMin = boxMin;
	node.boxMax = boxMax;
	node.offset = 0u;
	node.count = 0u;
	const float3 invDirection = 1.0f / direction;
	return enters(node, origin, invDirection, tMax, any(isinf(invDirection)));
}

// Lights (shaders/lights.slang).

export __extern_cpp float3 slangSampleTrianglePoint(TriangleData triangle, float u1, float u2)
{
	return sampleTrianglePoint(triangle, u1, u2);
}

// The sample's fields one by one: the generated C++ names of struct members carry numbers that
// can change between compiler versions.
export __extern_cpp void slangSampleLight(SceneView scene, LightsView lights, float3 from,
										  inout uint4 key, out float3 direction,
										  out float3 emission, out float pdf, out bool isDelta)
{
	Rng rng;
	rng.key = key;
	const LightSampleData sample = sampleLight(scene, lights, from, rng);
	key = rng.key;
	direction = sample.direction;
	emission = sample.emission;
	pdf = sample.pdf;
	isDelta = sample.isDelta;
}

export __extern_cpp float slangLightPdf(LightsView lights, float3 from, float3 point, float3 normal)
{
	return lightPdfSolidAngle(lights, from, point, normal);
}

export __extern_cpp bool slangPointVisible(SceneView scene, float3 from, float3 point)
{
	return isPointVisible(scene, from, point);
}

// The path tracer (shaders/camera.slang, shaders/path.slang).
export __extern_cpp float3 slangCameraRay(CameraData camera, float x, float y)
{
	return cameraRayDirection(camera, x, y);
}

export __extern_cpp float3 slangSkyRadiance(LightsView lights, float3 direction)
{
	return skyRadiance(lights, direction);
}

export __extern_cpp float slangPowerHeuristic(float pdf, float otherPdf)
{
	return powerHeuristic(pdf, otherPdf);
}

export __extern_cpp float3 slangTracePath(SceneView scene, LightsView lights, float3 origin,
										  float3 direction, inout uint4 key)
{
	Rng rng;
	rng.key = key;
	const float3 color = tracePath(scene, lights, origin, direction, rng);
	key = rng.key;
	return color;
}

export __extern_cpp float3 slangRenderPixel(SceneView scene, LightsView lights, CameraData camera,
											uint x, uint y, uint before, uint samples, float3 mean,
											uint seedLow, uint seedHigh)
{
	return renderPixel(scene, lights, camera, x, y, before, samples, mean, seedLow, seedHigh);
}

export __extern_cpp void slangPixelFeatures(SceneView scene, CameraData camera, uint x, uint y,
											uint samples, uint seedLow, uint seedHigh,
											out float3 albedo, out float3 normal)
{
	const PixelFeatures features = pixelFeatures(scene, camera, x, y, samples, seedLow, seedHigh);
	albedo = features.albedo;
	normal = features.normal;
}

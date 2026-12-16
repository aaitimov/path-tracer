// The GPU entry point: each thread adds samples to the running means of several pixels, with the
// same path steps and random numbers as renderPixel on the CPU (see renderPass below). The build
// turns it into Metal source, which src/metal_gpu.mm compiles when it starts. The scene arrays are
// bound one by one rather than as SceneView and LightsView parameter blocks, so the host needs no
// argument buffers. Everything is in structured buffers, whose layout is the C++ one (float3 takes
// 12 bytes); in a constant buffer Metal would pad a float3 to 16. Slang numbers the buffers in the
// order they are declared here, and src/metal_gpu.mm binds them in that order.

import bsdf;
import camera;
import lights;
import path;
import random;
import scene;

StructuredBuffer<TriangleData> triangles;
StructuredBuffer<TriangleShadingData> shading;
StructuredBuffer<MaterialData> materials;
StructuredBuffer<TextureData> textures;
StructuredBuffer<uint> texels;
StructuredBuffer<float> srgbToLinear;
StructuredBuffer<BvhNode> nodes;
StructuredBuffer<uint> areaTriangles;
StructuredBuffer<float> cumulativeArea;
StructuredBuffer<uint> translucentTriangles;
StructuredBuffer<float> translucentCumulativeArea;
StructuredBuffer<PointLightData> pointLights;
StructuredBuffer<float> environment;
StructuredBuffer<float> environmentMarginal;
StructuredBuffer<float> environmentConditional;

// The image as 3 floats per pixel, row by row: the running mean, read and written. (C++'s Color
// is 3 floats; src/shaders.cpp checks that.)
RWStructuredBuffer<float> image;

struct Pass
{
	CameraData camera;
	uint seedLow;
	uint seedHigh;
	uint before;  // samples per pixel so far
	uint samples; // to add in this pass
	uint nodeCount;
	uint areaTriangleCount;
	uint pointLightCount;
	float lightArea;
	uint translucentTriangleCount;
	float translucentArea;
	uint firstRow; // of the band of rows this job renders (a pass may be split into several)
	uint rows;	   // in the band
	uint threads;  // started for the band; thread i renders pixels i, i + threads, ...
	float skyHorizon[3];
	float skyZenith[3];
	uint environmentWidth;
	uint environmentHeight;
	float environmentIntensity;
	float environmentRotation;
	uint environmentSampled;
}
// One element, laid out as GpuPass in src/shaders.h.
StructuredBuffer<Pass> passes;

float3 loadPixel(uint i)
{
	return float3(image[3u * i], image[3u * i + 1u], image[3u * i + 2u]);
}

void storePixel(uint i, float3 c)
{
	image[3u * i] = c.x;
	image[3u * i + 1u] = c.y;
	image[3u * i + 2u] = c.z;
}

// Each thread renders every `threads`-th pixel of the band, one bounce per turn of the loop, and
// starts the next path as soon as one ends. The threads of a SIMD group run in step, so if each
// traced one path, all of them would wait for the longest path among them; this way they stay busy
// with new paths instead. Every pixel still gets its own random numbers, in the same order as on
// the CPU (renderPixel in shaders/path.slang), so the result does not depend on the scheduling.
// Two kernels: for a scene with translucent surfaces (Material::isTranslucent), whose paths aim
// light sampling at them too, and for one without, which leaves that code out and so takes fewer
// registers per thread (more threads at once). src/metal_gpu.mm picks one.
[shader("compute")]
[numthreads(64, 1, 1)]
void renderPass(uint3 thread: SV_DispatchThreadID)
{
	render(thread.x, false);
}

[shader("compute")]
[numthreads(64, 1, 1)]
void renderPassTranslucent(uint3 thread: SV_DispatchThreadID)
{
	render(thread.x, true);
}

[ForceInline]
void render(uint threadIndex, bool translucentAiming)
{
	const Pass pass = passes[0];
	const uint width = pass.camera.width;
	const uint end = (pass.firstRow + pass.rows) * width;
	uint pixel = pass.firstRow * width + threadIndex;
	if (pass.samples == 0u || pixel >= end)
	{
		return;
	}
	SceneView scene;
	scene.triangles = triangles;
	scene.shading = shading;
	scene.materials = materials;
	scene.textures = textures;
	scene.texels = texels;
	scene.srgbToLinear = srgbToLinear;
	scene.nodes = nodes;
	scene.nodeCount = pass.nodeCount;
	LightsView lights;
	lights.areaTriangles = areaTriangles;
	lights.cumulativeArea = cumulativeArea;
	lights.pointLights = pointLights;
	lights.areaTriangleCount = pass.areaTriangleCount;
	lights.pointLightCount = pass.pointLightCount;
	lights.area = pass.lightArea;
	lights.translucentTriangles = translucentTriangles;
	lights.translucentCumulativeArea = translucentCumulativeArea;
	lights.translucentTriangleCount = pass.translucentTriangleCount;
	lights.translucentArea = pass.translucentArea;
	lights.skyHorizon = float3(pass.skyHorizon[0], pass.skyHorizon[1], pass.skyHorizon[2]);
	lights.skyZenith = float3(pass.skyZenith[0], pass.skyZenith[1], pass.skyZenith[2]);
	lights.environment = environment;
	lights.environmentWidth = pass.environmentWidth;
	lights.environmentHeight = pass.environmentHeight;
	lights.environmentIntensity = pass.environmentIntensity;
	lights.environmentRotation = pass.environmentRotation;
	lights.environmentMarginal = environmentMarginal;
	lights.environmentConditional = environmentConditional;
	lights.environmentSampled = pass.environmentSampled;

	// Only the pixel's index is kept from one path to the next: its coordinates are worked out
	// again and its mean is read and written in memory for each sample, so that the registers they
	// would take are free during the bounces (fewer registers per thread, more threads at once;
	// docs/techniques.md, "GPU path tracing").
	uint done = 0u; // samples of this pixel finished in this pass
	Rng rng = makeRng(pass.seedLow, pass.seedHigh, pixel % width, pixel / width, pass.before);
	PathState path = startCameraPath(pass.camera, pixel % width, pixel / width, rng);
	while (true)
	{
		if (stepPath(scene, lights, path, rng, pixelSpread(pass.camera), translucentAiming))
		{
			continue;
		}
		++done;
		storePixel(pixel, addSample(loadPixel(pixel), pass.before + done, path.color));
		if (done == pass.samples)
		{
			pixel += pass.threads;
			if (pixel >= end)
			{
				return;
			}
			done = 0u;
		}
		rng = makeRng(pass.seedLow, pass.seedHigh, pixel % width, pixel / width, pass.before + done);
		path = startCameraPath(pass.camera, pixel % width, pixel / width, rng);
	}
}

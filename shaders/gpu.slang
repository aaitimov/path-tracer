// The GPU entry point: each thread adds samples to the running means of several pixels, with the
// same path steps and random numbers as renderPixel on the CPU (see renderPass below). The build
// turns it into Metal source, which src/metal_gpu.mm compiles when it starts. The scene arrays are
// bound one by one rather than as SceneView and LightsView parameter blocks, so the host needs no
// argument buffers. Everything is in structured buffers, whose layout is the C++ one (float3 takes
// 12 bytes); in a constant buffer Metal would pad a float3 to 16. Slang numbers the buffers in the
// order they are declared here, and src/metal_gpu.mm binds them in that order.

import camera;
import lights;
import path;
import random;
import scene;

StructuredBuffer<TriangleData> triangles;
StructuredBuffer<SphereData> spheres;
StructuredBuffer<MaterialData> materials;
StructuredBuffer<BvhNode> nodes;
StructuredBuffer<uint> order;
StructuredBuffer<uint> areaTriangles;
StructuredBuffer<float> cumulativeArea;
StructuredBuffer<PointLightData> pointLights;

// The image as 3 floats per pixel, row by row: the running mean, read and written. (C++'s Color
// is 3 floats; src/shaders.cpp checks that.)
RWStructuredBuffer<float> image;

// Where each pixel's random stream stands, kept between the jobs a pass with many samples per pixel
// is split into, so that a later job goes on with the stream instead of starting it again.
RWStructuredBuffer<uint4> keys;

struct Pass
{
	CameraData camera;
	uint seedLow;
	uint seedHigh;
	uint pass;	  // passes since the last reset, as in Renderer::pixelRng
	uint before;  // samples per pixel so far
	uint samples; // to add in this pass
	uint triangleCount;
	uint nodeCount;
	uint areaTriangleCount;
	uint pointLightCount;
	float lightArea;
	uint firstRow; // of the band of rows this job renders (a pass may be split into several)
	uint rows;	   // in the band
	uint threads;  // started for the band; thread i renders pixels i, i + threads, ...
	uint resume;   // 1 if an earlier job of this pass left the pixels' streams in `keys`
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

// The random numbers of pixel (x, y) in this pass: from the start, or where an earlier job of the
// pass left them.
Rng startStream(Pass pass, uint pixel, uint x, uint y)
{
	if (pass.resume != 0u)
	{
		Rng rng;
		rng.key = keys[pixel];
		return rng;
	}
	return makeRng(pass.seedLow, pass.seedHigh, x, y, pass.pass);
}

// Each thread renders every `threads`-th pixel of the band, one bounce per turn of the loop, and
// starts the next path as soon as one ends. The threads of a SIMD group run in step, so if each
// traced one path, all of them would wait for the longest path among them; this way they stay busy
// with new paths instead. Every pixel still gets its own random numbers, in the same order as on
// the CPU (renderPixel in shaders/path.slang), so the result does not depend on the scheduling.
[shader("compute")]
[numthreads(64, 1, 1)]
void renderPass(uint3 thread: SV_DispatchThreadID)
{
	const Pass pass = passes[0];
	const uint width = pass.camera.width;
	const uint end = (pass.firstRow + pass.rows) * width;
	uint pixel = pass.firstRow * width + thread.x;
	if (pass.samples == 0u || pixel >= end)
	{
		return;
	}
	SceneView scene;
	scene.triangles = triangles;
	scene.spheres = spheres;
	scene.materials = materials;
	scene.nodes = nodes;
	scene.order = order;
	scene.triangleCount = pass.triangleCount;
	scene.nodeCount = pass.nodeCount;
	LightsView lights;
	lights.areaTriangles = areaTriangles;
	lights.cumulativeArea = cumulativeArea;
	lights.pointLights = pointLights;
	lights.areaTriangleCount = pass.areaTriangleCount;
	lights.pointLightCount = pass.pointLightCount;
	lights.area = pass.lightArea;

	uint x = pixel % width;
	uint y = pixel / width;
	float3 mean = loadPixel(pixel);
	Rng rng = startStream(pass, pixel, x, y);
	uint done = 0u; // samples of this pixel finished in this pass
	PathState path = startCameraPath(pass.camera, x, y, rng);
	while (true)
	{
		stepPath(scene, lights, path, rng);
		if (!path.done)
		{
			continue;
		}
		++done;
		mean = addSample(mean, pass.before + done, path.color);
		if (done == pass.samples)
		{
			storePixel(pixel, mean);
			keys[pixel] = rng.key;
			pixel += pass.threads;
			if (pixel >= end)
			{
				return;
			}
			x = pixel % width;
			y = pixel / width;
			mean = loadPixel(pixel);
			rng = startStream(pass, pixel, x, y);
			done = 0u;
		}
		path = startCameraPath(pass.camera, x, y, rng);
	}
}

// The GPU entry point: one thread per pixel, each adding samples to its pixel's running mean, with
// the same renderPixel the CPU runs. The build turns it into Metal source, which src/metal_gpu.mm
// compiles when it starts. The scene arrays are bound one by one rather than as SceneView and
// LightsView parameter blocks, so the host needs no argument buffers. Everything is in structured
// buffers, whose layout is the C++ one (float3 takes 12 bytes); in a constant buffer Metal would
// pad a float3 to 16. Slang numbers the buffers in the order they are declared here, and
// src/metal_gpu.mm binds them in that order.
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
}
// One element, laid out as GpuPass in src/shaders.h.
StructuredBuffer<Pass> passes;

[shader("compute")]
[numthreads(8, 8, 1)]
void renderPass(uint3 thread: SV_DispatchThreadID)
{
	const Pass pass = passes[0];
	const uint2 id = uint2(thread.x, thread.y + pass.firstRow);
	if (id.x >= pass.camera.width || id.y >= pass.camera.height)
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

	const uint i = 3u * (id.y * pass.camera.width + id.x);
	const float3 mean = float3(image[i], image[i + 1u], image[i + 2u]);
	Rng rng = makeRng(pass.seedLow, pass.seedHigh, id.x, id.y, pass.pass);
	const float3 c = renderPixel(scene, lights, pass.camera, id.x, id.y, pass.before, pass.samples,
								 mean, rng);
	image[i] = c.x;
	image[i + 1u] = c.y;
	image[i + 2u] = c.z;
}

// TRIAL: camera rays and the nearest triangle, on the GPU. A copy of Camera::generateRay,
// Bvh::traverse and Triangle::intersect, to be compared with the CPU by scripts/metal_trial.mm.
// Spheres are left out.

static const float kParallelEpsilon = 1e-6f;
static const float kEdgeEpsilon = 1e-5f;

// position + width, right + height, up + tanHalfFov, forward + aspect ratio
StructuredBuffer<float4> camera;
// 4 per triangle: a + material id, e1, e2, normal
StructuredBuffer<float4> triangles;
// 2 per node: min + offset, max + (count | axis << 16)
StructuredBuffer<float4> nodes;
StructuredBuffer<uint> order;
// 2 per pixel: (t or -1, material, triangle, boxes visited), normal
RWStructuredBuffer<float4> result;

struct Hit
{
	float t;
	uint triangle;
};

bool intersectTriangle(uint index, float3 origin, float3 direction, out float t)
{
	t = 0;
	const float3 a = triangles[4 * index].xyz;
	const float3 e1 = triangles[4 * index + 1].xyz;
	const float3 e2 = triangles[4 * index + 2].xyz;
	const float3 normal = triangles[4 * index + 3].xyz;
	const float cosine = dot(direction, normal);
	if (abs(cosine) < kParallelEpsilon)
		return false;
	const float planeOffset = dot(a - origin, normal);
	if ((planeOffset > 0) != (cosine > 0) || planeOffset == 0)
		return false;
	const float3 p = cross(direction, e2);
	const float det = dot(e1, p);
	const float3 s = origin - a;
	const float u = dot(s, p) / det;
	if (!(abs(u - 0.5f) <= 0.5f + kEdgeEpsilon))
		return false;
	const float3 q = cross(s, e1);
	const float v = dot(direction, q) / det;
	if (!(min(v, 1 - u - v) >= -kEdgeEpsilon))
		return false;
	t = dot(e2, q) / det;
	return t > 0;
}

bool enters(uint node, float3 origin, float3 invDirection, float tMax)
{
	const float3 t1 = (nodes[2 * node].xyz - origin) * invDirection;
	const float3 t2 = (nodes[2 * node + 1].xyz - origin) * invDirection;
	const float3 low = min(t1, t2);
	const float3 high = max(t1, t2);
	const float tNear = max(max(0, low.x), max(low.y, low.z));
	const float tFar = min(min(tMax, high.x), min(high.y, high.z));
	return tNear <= tFar;
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 pixel: SV_DispatchThreadID)
{
	const float width = camera[0].w;
	const float height = camera[1].w;
	const float xScreen = (2 * (pixel.x + 0.5f) / width - 1) * camera[2].w * camera[3].w;
	const float yScreen = (1 - 2 * (pixel.y + 0.5f) / height) * camera[2].w;
	const float3 origin = camera[0].xyz;
	const float3 direction =
		normalize(camera[1].xyz * xScreen + camera[2].xyz * yScreen - camera[3].xyz);
	const float3 invDirection = 1.0f / direction;

	Hit best;
	best.t = 1.#INF;
	best.triangle = 0xffffffff;
	uint stack[64];
	int top = 0;
	uint current = 0;
	uint visited = 0;
	while (true)
	{
		++visited;
		if (enters(current, origin, invDirection, best.t))
		{
			const uint offset = asuint(nodes[2 * current].w);
			const uint packed = asuint(nodes[2 * current + 1].w);
			const uint count = packed & 0xffff;
			if (count > 0)
			{
				for (uint i = 0; i < count; ++i)
				{
					const uint index = order[offset + i];
					float t;
					if (intersectTriangle(index, origin, direction, t) &&
						(t < best.t || (t == best.t && index < best.triangle)))
					{
						best.t = t;
						best.triangle = index;
					}
				}
			}
			else
			{
				if (invDirection[packed >> 16] < 0)
				{
					stack[top++] = current + 1;
					current = offset;
				}
				else
				{
					stack[top++] = offset;
					++current;
				}
				continue;
			}
		}
		if (top == 0)
			break;
		current = stack[--top];
	}

	const uint out = 2 * (pixel.y * uint(width) + pixel.x);
	if (best.triangle == 0xffffffff)
	{
		result[out] = float4(-1, 0, 0, visited);
		result[out + 1] = float4(0);
		return;
	}
	const float3 normal = triangles[4 * best.triangle + 3].xyz;
	result[out] = float4(best.t, triangles[4 * best.triangle].w, best.triangle, visited);
	result[out + 1] = float4(dot(normal, direction) < 0 ? normal : -normal, 0);
}

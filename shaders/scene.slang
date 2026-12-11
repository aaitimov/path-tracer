// The scene as the renderer sees it: flat arrays of triangles, spheres, materials and a bounding
// volume hierarchy (BVH) over the triangles and spheres, and the ray queries on them. Written once
// for CPU and GPU; src/scene.cpp builds the arrays and calls these through shaders/cpu.slang.
//
// The structs are the memory layout of the arrays. The C++ types that fill them (Triangle, Sphere,
// Material, Bvh::Node) have the same layout, which src/shaders.cpp checks when it compiles. Every
// float3 is followed by a 4-byte member, so the layout is also what a GPU expects.
module scene;

import bsdf; // the material types and MaterialData

// Rays whose direction makes |cos| below this with the triangle normal are treated as parallel to
// its plane. Using the cosine (rather than the raw determinant, which scales with the triangle's
// size) keeps the test scale invariant. Ray directions are always normalised.
static const float kParallelEpsilon = 1e-6f;

// Barycentric coordinates may fall this far outside [0, 1] and still count as a hit. Float error
// can put a ray that passes exactly through an edge or vertex just outside of both triangles
// sharing it; with zero tolerance such rays slip through the crack (about 1 in 100 rays aimed at an
// edge), and a path that ends up inside a closed box never leaves it. The coordinates are relative
// to the triangle, so this is scale invariant. Neighbours overlap by this tiny amount instead of
// leaving a gap.
static const float kEdgeEpsilon = 1e-5f;

static const uint kNoPrimitive = 0xffffffffu;

__extern_cpp public struct TriangleData
{
	public float3 a;	   // a vertex; the others are a + e1 and a + e2
	public uint material;  // index into SceneView::materials
	public float3 e1;
	public uint smooth; // bit 1: the triangle has shading data (SceneView::shading) to interpolate;
						// bit 2: its material has a normal map
	public float3 e2;
	public float pad2;
	public float3 normal;  // unit length, on the side from which a, b, c are counter-clockwise
	public float pad3;
}

// How a triangle is shaded, beside it in its own array (SceneView::shading, same index): a normal
// and texture coordinates (uv) at each vertex, interpolated at the hit. Kept out of TriangleData so
// that the traversal, which tests many triangles, reads no more memory; only the nearest hit reads
// this. A flat triangle has its geometric normal at all three vertices. 64 bytes: float3 members
// are followed by a 4-byte one, as in the other structs.
__extern_cpp public struct TriangleShadingData
{
	public float3 normalA; // at vertex a; unit length, on either side of the triangle
	public float uA;
	public float3 normalB; // at b = a + e1
	public float vA;
	public float3 normalC; // at c = a + e2
	public float pad;
	public float2 uvB;
	public float2 uvC;
}

__extern_cpp public struct SphereData
{
	public float3 center;
	public float radius;
	public uint material;
	public uint pad1;
	public uint pad2;
	public uint pad3;
}

// The nodes are in depth-first order: an inner node is followed by its left child's subtree, then
// its right child's. Its `offset` is the index just past its whole subtree, where the traversal
// goes on if the ray misses it. A leaf has count > 0 primitives, at `offset` in SceneView::order;
// the node after it is the next to visit either way.
__extern_cpp public struct BvhNode
{
	public float3 boxMin;
	public uint offset;
	public float3 boxMax;
	public uint count; // primitives in a leaf; 0 for an inner node
}

// A texture: width x height texels at `offset` in SceneView.texels, row by row from the top left,
// each 8-bit sRGB packed as r | g << 8 | b << 16 | a << 24. Laid out as TextureData in
// src/texture.h.
public struct TextureData
{
	public uint offset;
	public uint width;
	public uint height;
	public uint pad;
}

// MaterialData.texture of a material without one.
public static const uint kNoTexture = 0xffffffffu;

__extern_cpp public struct SceneView
{
	public StructuredBuffer<TriangleData> triangles;
	public StructuredBuffer<TriangleShadingData> shading; // one per triangle
	public StructuredBuffer<SphereData> spheres;
	public StructuredBuffer<MaterialData> materials;
	public StructuredBuffer<TextureData> textures;
	public StructuredBuffer<uint> texels; // of all textures (TextureData.offset)
	// The linear value of each 8-bit sRGB value (256 of them): cheaper than the curve's pow.
	public StructuredBuffer<float> srgbToLinear;
	public StructuredBuffer<BvhNode> nodes;
	// Primitive indices grouped by leaf: i < triangleCount is triangle i, otherwise sphere
	// i - triangleCount.
	public StructuredBuffer<uint> order;
	public uint triangleCount;
	public uint nodeCount;
}

// What a ray hit, with the normals turned to face the ray.
__extern_cpp public struct SurfaceHit
{
	public float t;
	public uint material;
	// The geometric normal: of the surface itself. For offsetting rays off the surface, and for
	// which side of it a direction is on.
	public float3 normal;
	public bool frontFace;	 // the ray arrived on the side the winding normal faces
	public float3 emission; // black unless the surface emits towards the ray
	public bool found;
	// The shading normal: the vertex normals interpolated, for the BSDF. On the same side as
	// `normal`; the two are equal on flat triangles and spheres.
	public float3 shadingNormal;
	public float2 uv; // texture coordinates
}

/* Moller-Trumbore ray/triangle intersection (Moller and Trumbore, "Fast, Minimum Storage
 * Ray/Triangle Intersection", 1997), with the hit distance in t. False for t <= 0. */
public bool intersectTriangle(TriangleData triangle, float3 origin, float3 direction, out float t)
{
	t = 0.0f;
	// Cheapest rejection first: rays (nearly) parallel to the plane never hit.
	const float cosine = dot(direction, triangle.normal);
	if (abs(cosine) < kParallelEpsilon)
	{
		return false;
	}

	// The ray meets the triangle's plane at t = dot(a - origin, normal) / cosine. Reject planes
	// behind the ray by comparing signs, without the division or any of the cross products below.
	const float planeOffset = dot(triangle.a - origin, triangle.normal);
	if ((planeOffset > 0.0f) != (cosine > 0.0f) || planeOffset == 0.0f)
	{
		return false;
	}

	const float3 p = cross(direction, triangle.e2);
	const float det = dot(triangle.e1, p);
	const float3 s = origin - triangle.a;
	const float u = dot(s, p) / det;
	// One comparison per test (|u - 0.5| <= 0.5 + eps is u in [-eps, 1 + eps]); written as <= so
	// NaN is rejected.
	if (!(abs(u - 0.5f) <= 0.5f + kEdgeEpsilon))
	{
		return false;
	}
	const float3 q = cross(s, triangle.e1);
	const float v = dot(direction, q) / det;
	// v and the third barycentric coordinate 1 - u - v must both be >= -eps.
	if (!(min(v, 1.0f - u - v) >= -kEdgeEpsilon))
	{
		return false;
	}
	t = dot(triangle.e2, q) / det;
	return t > 0.0f;
}

/* The first crossing of the sphere's surface at a distance above tMin, in t. False if there is
 * none. Rays that start inside hit the inner surface. `direction` is unit length.
 *
 * The distances solve t^2 + 2bt + c = 0. The textbook form, -b -+ sqrt(b^2 - c), loses digits
 * when the ray starts far away (|b| and sqrt(c) much larger than the radius): b^2 - c is the
 * difference of two large numbers, and so is -b + sqrt(...). The hit point could then land several
 * thousandths inside the sphere, and the next ray, lifted off the surface by less than that, hit
 * the sphere again. Instead (Haines et al., "Precision Improvements for Ray/Sphere Intersection",
 * Ray Tracing Gems, 2019): the discriminant is r^2 - |closest|^2, with `closest` the point of the
 * line nearest the centre, relative to it, which has no large terms; one root is
 * q = -b - sign(b) sqrt(...), a sum of two numbers of the same sign; and the other is c / q, since
 * the product of the roots is c. */
public bool intersectSphere(SphereData sphere, float3 origin, float3 direction, float tMin,
							out float t)
{
	t = 0.0f;
	const float3 oc = origin - sphere.center;
	const float b = dot(oc, direction);
	const float3 closest = oc - direction * b;
	const float radius2 = sphere.radius * sphere.radius;
	const float discriminant = radius2 - dot(closest, closest);
	if (!(discriminant >= 0.0f))
	{
		return false;
	}
	const float root = sqrt(discriminant);
	const float q = b > 0.0f ? -b - root : -b + root;
	if (q == 0.0f)
	{
		// A ray that starts on the surface and grazes it: no hit beyond 0. (c / q would be 0 / 0,
		// or infinite if rounding left c just off 0.)
		return false;
	}
	const float c = dot(oc, oc) - radius2;
	const float other = c / q;
	t = min(q, other);
	if (t > tMin)
	{
		return true;
	}
	t = max(q, other);
	return t > tMin;
}

/* The slab test: does the ray enter the node's box at a distance in [0, tMax]? `parallel` says that
 * some component of invDirection is infinite (the ray is parallel to an axis). Then 0 * infinity =
 * NaN arises for a ray that starts exactly on a face of that slab. Such a ray lies in the slab, so
 * the slab must not limit it: its interval becomes everything. (min and max would not drop the NaN:
 * they skip it and take the other bound.) Other rays skip that masking, which costs about 10%. */
public bool enters(BvhNode node, float3 origin, float3 invDirection, float tMax, bool parallel)
{
	const float3 t1 = (node.boxMin - origin) * invDirection;
	const float3 t2 = (node.boxMax - origin) * invDirection;
	float3 near = min(t1, t2);
	float3 far = max(t1, t2);
	if (parallel)
	{
		const bool3 valid = and(t1 == t1, t2 == t2);
		near = select(valid, near, float3(-1.#INF));
		far = select(valid, far, float3(1.#INF));
	}
	const float tNear = max(max(0.0f, near.x), max(near.y, near.z));
	const float tFar = min(min(tMax, far.x), min(far.y, far.z));
	return tNear <= tFar;
}

bool emits(SceneView scene, uint material)
{
	const float3 emission = scene.materials[material].emission;
	return emission.x != 0.0f || emission.y != 0.0f || emission.z != 0.0f;
}

/* Walks the BVH. With anyHit, stops at the first opaque primitive crossed at a distance in (tMin,
 * tMax) and returns its index (or kNoPrimitive); window panes (Material::thinGlass) it crosses
 * instead multiply `transmittance` by what they let through. Otherwise finds the nearest hit at a
 * distance above 0 and returns its index, with the distance in tMax. Of exactly equally distant
 * hits an emitting one wins (a light lying in a ceiling shows), and otherwise the lowest index,
 * triangles before spheres, whatever order the tree visits them in.
 *
 * Without a stack: the nodes are in depth-first order, so the next node to visit after one is
 * entered, or after a leaf, is simply the next one, and after one is missed it is the node just
 * past its subtree, which the node records. The children are always visited left first, so the
 * nearer one is not always first, which costs some extra boxes; but a stack of nodes still to
 * visit does not fit in a GPU's registers, and spilling it to memory made the GPU about a third
 * slower (on an M1). On the CPU the two are about as fast. See docs/techniques.md. */
uint traverse(SceneView scene, float3 origin, float3 direction, float tMin, inout float tMax,
			  bool anyHit, inout float3 transmittance)
{
	const float3 invDirection = 1.0f / direction;
	const bool parallel = any(isinf(invDirection));
	uint best = kNoPrimitive;
	bool bestEmits = false;
	uint current = 0u;
	while (current < scene.nodeCount)
	{
		const BvhNode node = scene.nodes[current];
		if (!enters(node, origin, invDirection, tMax, parallel))
		{
			// Skip the subtree; a leaf is its own subtree.
			current = node.count > 0u ? current + 1u : node.offset;
			continue;
		}
		for (uint i = 0u; i < node.count; ++i)
		{
			const uint index = scene.order[node.offset + i];
			float t = 0.0f;
			uint material = 0u;
			float3 normal = float3(0.0f); // only for window panes, below
			if (index < scene.triangleCount)
			{
				const TriangleData triangle = scene.triangles[index];
				if (!intersectTriangle(triangle, origin, direction, t))
				{
					continue;
				}
				material = triangle.material;
				normal = triangle.normal;
			}
			else
			{
				const SphereData sphere = scene.spheres[index - scene.triangleCount];
				if (!intersectSphere(sphere, origin, direction, anyHit ? tMin : 0.0f, t))
				{
					continue;
				}
				material = sphere.material;
				normal = (origin + direction * t - sphere.center) / sphere.radius;
			}
			if (anyHit)
			{
				if (!(t > tMin && t < tMax))
				{
					continue;
				}
				const MaterialData data = scene.materials[material];
				if (data.type != kThinGlass)
				{
					return index;
				}
				// A shadow ray goes through a pane, with what it lets through: its colour times
				// the light it does not reflect, as for a bounce straight through it.
				const float cosTheta = abs(dot(normal, direction));
				transmittance *= data.color * (1.0f - thinGlassReflectance(cosTheta, data.ior));
				if (!any(transmittance > 0.0f))
				{
					return index;
				}
				continue;
			}
			if (!(t > 0.0f))
			{
				continue;
			}
			const bool hitEmits = emits(scene, material);
			if (best == kNoPrimitive || t < tMax ||
				(t == tMax && (hitEmits != bestEmits ? hitEmits : index < best)))
			{
				best = index;
				bestEmits = hitEmits;
				tMax = t;
			}
		}
		// Into an inner node's left child, or on from a leaf.
		current += 1u;
	}
	return best;
}

public SurfaceHit noHit()
{
	SurfaceHit hit;
	hit.t = 1.#INF;
	hit.found = false;
	hit.material = 0u;
	hit.normal = float3(0.0f);
	hit.frontFace = true;
	hit.emission = float3(0.0f);
	hit.shadingNormal = float3(0.0f);
	hit.uv = float2(0.0f);
	return hit;
}

/* The hit at distance t on a triangle the ray crosses there. No emission. */
public SurfaceHit triangleHit(TriangleData triangle, float3 direction, float t)
{
	SurfaceHit hit = noHit();
	hit.found = true;
	hit.t = t;
	hit.material = triangle.material;
	// Orient the normal towards the incoming ray so that shading and bounce directions are always
	// on the side the ray arrived from, whatever the triangle's winding.
	hit.frontFace = dot(triangle.normal, direction) < 0.0f;
	hit.normal = hit.frontFace ? triangle.normal : -triangle.normal;
	hit.shadingNormal = hit.normal;
	hit.uv = float2(0.0f);
	return hit;
}

/* Where on the triangle the ray crosses its plane, as the weights (u, v) of the vertices b and c:
 * the point is a + u e1 + v e2, and a's weight is 1 - u - v. The same formulas as
 * intersectTriangle. */
public float2 barycentrics(TriangleData triangle, float3 origin, float3 direction)
{
	const float3 p = cross(direction, triangle.e2);
	const float det = dot(triangle.e1, p);
	const float3 s = origin - triangle.a;
	const float3 q = cross(s, triangle.e1);
	return float2(dot(s, p), dot(direction, q)) / det;
}

/* `hit` (from triangleHit) with the triangle's shading: the vertex normals and texture coordinates
 * interpolated where the ray crosses it. */
public SurfaceHit shadeTriangleHit(SurfaceHit hit, TriangleData triangle,
								   TriangleShadingData shading, float3 origin, float3 direction)
{
	const float2 uv = barycentrics(triangle, origin, direction);
	const float wa = 1.0f - uv.x - uv.y;
	hit.uv = wa * float2(shading.uA, shading.vA) + uv.x * shading.uvB + uv.y * shading.uvC;
	const float3 n = wa * shading.normalA + uv.x * shading.normalB + uv.y * shading.normalC;
	// Turned to face the ray, like the geometric normal: whichever way the file's normals point
	// relative to the winding. If they nearly cancel out or lie almost in the surface, or the ray
	// arrives from behind the interpolated normal (near a smooth mesh's silhouette, where the BSDFs
	// could not handle the view direction: glass would refract from the wrong side), the geometric
	// normal stays.
	const float side = dot(n, hit.normal);
	if (abs(side) > 1e-4f * length(n))
	{
		const float3 shading = normalize(side > 0.0f ? n : -n);
		if (dot(shading, direction) < 0.0f)
		{
			hit.shadingNormal = shading;
		}
	}
	return hit;
}

/* `hit` (from shadeTriangleHit) with its shading normal tilted by a normal map, glTF's kind: in
 * tangent space, red along +u, green along +v (up the image), blue along the normal on the side
 * the vertex normals are on (glTF's convention, whichever way the triangle is wound), each channel
 * mapped from [0, 1] to [-1, 1]; `scale` multiplies red and green.
 * The tangent frame is the triangle's own, from how its texture coordinates run across it (a
 * file's per-vertex tangents are not used), made perpendicular to the shading normal. A triangle
 * whose texture coordinates do not span an area, or a tilt the ray would arrive from behind of,
 * keeps the shading normal. */
public SurfaceHit normalMapped(SceneView scene, SurfaceHit hit, uint normalMap, float scale,
							   TriangleData triangle, TriangleShadingData shading,
							   float3 direction)
{
	const float2 uvA = float2(shading.uA, shading.vA);
	const float2 d1 = shading.uvB - uvA;
	const float2 d2 = shading.uvC - uvA;
	const float det = d1.x * d2.y - d2.x * d1.y;
	// Relative to the edges' lengths, so that tiny texture coordinates (a dense mesh in a large
	// atlas) still count; only a mapping that squashes the triangle to a line does not.
	if (!(abs(det) > 1e-6f * length(d1) * length(d2)))
	{
		return hit;
	}
	// The directions in space along which u and v grow.
	const float3 alongU = (triangle.e1 * d2.y - triangle.e2 * d1.y) / det;
	const float3 alongV = (triangle.e2 * d1.x - triangle.e1 * d2.x) / det;
	// The shading normal on the side of the file's vertex normals, where the map's blue points:
	// the winding side, unless the file's normals point against the winding.
	const bool fileNormalsWithWinding =
		dot(shading.normalA + shading.normalB + shading.normalC, triangle.normal) >= 0.0f;
	const bool flip = hit.frontFace != fileNormalsWithWinding;
	const float3 n = flip ? -hit.shadingNormal : hit.shadingNormal;
	const float3 tangent = alongU - n * dot(n, alongU);
	if (!(dot(tangent, tangent) > 1e-12f * dot(alongU, alongU)))
	{
		return hit;
	}
	const float3 t = normalize(tangent);
	// Mirrored texture coordinates turn v the other way round.
	const float3 b = dot(cross(n, t), alongV) < 0.0f ? -cross(n, t) : cross(n, t);
	float3 m = textureValue(scene, normalMap, hit.uv, false) * 2.0f - 1.0f;
	m.xy *= scale;
	const float3 tilted = t * m.x + b * m.y + n * m.z;
	if (!(dot(tilted, tilted) > 1e-12f))
	{
		return hit;
	}
	const float3 facing = normalize(flip ? -tilted : tilted);
	if (dot(facing, direction) < 0.0f && dot(facing, hit.normal) > 0.0f)
	{
		hit.shadingNormal = facing;
	}
	return hit;
}

/* The hit at distance t on a sphere the ray crosses there. No emission. */
public SurfaceHit sphereHit(SphereData sphere, float3 origin, float3 direction, float t)
{
	SurfaceHit hit = noHit();
	hit.found = true;
	hit.t = t;
	hit.material = sphere.material;
	const float3 normal = (origin + direction * t - sphere.center) / sphere.radius;
	// frontFace: the ray arrives from outside. The normal faces the incoming ray, as for triangles.
	hit.frontFace = dot(normal, direction) < 0.0f;
	hit.normal = hit.frontFace ? normal : -normal;
	hit.shadingNormal = hit.normal;
	// Longitude and latitude: u = 0 at -x, growing towards -z, around the y axis; v = 0 at the
	// bottom (-y), 1 at the top.
	hit.uv = float2(0.5f + atan2(normal.z, normal.x) / (2.0f * kPi),
					acos(clamp(-normal.y, -1.0f, 1.0f)) / kPi);
	return hit;
}

/* The nearest surface the ray hits (at a distance above 0). `direction` is unit length. */
public SurfaceHit intersectScene(SceneView scene, float3 origin, float3 direction)
{
	float t = 1.#INF;
	float3 unused = float3(1.0f);
	const uint index = traverse(scene, origin, direction, 0.0f, t, false, unused);
	if (index == kNoPrimitive)
	{
		return noHit();
	}
	SurfaceHit hit;
	if (index < scene.triangleCount)
	{
		const TriangleData triangle = scene.triangles[index];
		hit = triangleHit(triangle, direction, t);
		// A flat triangle keeps its geometric normal, and its texture coordinates are the
		// barycentric ones (TriangleShading::flat), without reading its shading data: on the GPU
		// that read made a render about 4% slower.
		if (triangle.smooth != 0u)
		{
			const TriangleShadingData shading = scene.shading[index];
			hit = shadeTriangleHit(hit, triangle, shading, origin, direction);
			if ((triangle.smooth & 2u) != 0u)
			{
				const MaterialData material = scene.materials[hit.material];
				hit = normalMapped(scene, hit, material.normalMap, material.normalScale, triangle,
								   shading, direction);
			}
		}
		else
		{
			hit.uv = barycentrics(triangle, origin, direction);
		}
	}
	else
	{
		hit = sphereHit(scene.spheres[index - scene.triangleCount], origin, direction, t);
	}
	// Only the side the winding normal faces emits.
	if (hit.frontFace)
	{
		hit.emission = emissionAt(scene, hit.material, hit.uv);
	}
	return hit;
}

/* Shadow-ray query: what share of the light gets through between the distances tMin and tMax, per
 * channel. Black if an opaque surface is in the way; otherwise 1, times what each window pane on
 * the way lets through. Stops at the first opaque surface instead of looking for the nearest. */
public float3 shadowTransmittance(SceneView scene, float3 origin, float3 direction, float tMin,
								  float tMax)
{
	float limit = tMax;
	float3 transmittance = float3(1.0f);
	if (traverse(scene, origin, direction, tMin, limit, true, transmittance) != kNoPrimitive)
	{
		return float3(0.0f);
	}
	return transmittance;
}

/* True if an opaque surface is crossed at a distance in (tMin, tMax); window panes are not. */
public bool occluded(SceneView scene, float3 origin, float3 direction, float tMin, float tMax)
{
	return !any(shadowTransmittance(scene, origin, direction, tMin, tMax) > 0.0f);
}

// ---- Textures

// The texel in column x and row y (from the top), each wrapped into the image; x and y are within a
// texel of it (textureValue), so the wrapped values are never negative. sRGB colour is decoded to
// linear; otherwise each channel is a plain number in [0, 1].
float3 texel(SceneView scene, TextureData texture, float x, float y, bool srgb)
{
	const float w = float(texture.width);
	const float h = float(texture.height);
	const uint column = min(uint(x - w * floor(x / w)), texture.width - 1u);
	const uint row = min(uint(y - h * floor(y / h)), texture.height - 1u);
	const uint packed = scene.texels[texture.offset + row * texture.width + column];
	const uint3 channels = uint3(packed & 0xffu, (packed >> 8u) & 0xffu, (packed >> 16u) & 0xffu);
	if (srgb)
	{
		return float3(scene.srgbToLinear[channels.x], scene.srgbToLinear[channels.y],
					  scene.srgbToLinear[channels.z]);
	}
	return float3(channels) / 255.0f;
}

// A texture's value at texture coordinates uv: u runs left to right, v bottom to top (glTF's v,
// which runs down, is flipped when loading), and the image repeats outside [0, 1]. Bilinear: the
// four nearest texels, weighted by how near each is (texel centres are at half-integer positions).
float3 textureValue(SceneView scene, uint index, float2 uv, bool srgb)
{
	const TextureData texture = scene.textures[index];
	// Into [0, 1) first, so that scaling by the size cannot overflow, however large uv is (a
	// float that large is a whole number, which wraps to 0). Not a number: the corner.
	float2 wrapped = uv - floor(uv);
	wrapped.x = isfinite(wrapped.x) ? wrapped.x : 0.0f;
	wrapped.y = isfinite(wrapped.y) ? wrapped.y : 0.0f;
	// Distances from the top left of the image, in texels, from texel centres: in [-0.5, size).
	const float x = wrapped.x * float(texture.width) - 0.5f;
	const float y = (1.0f - wrapped.y) * float(texture.height) - 0.5f;
	const float x0 = floor(x);
	const float y0 = floor(y);
	const float fx = x - x0;
	const float fy = y - y0;
	const float3 top = lerp(texel(scene, texture, x0, y0, srgb),
							texel(scene, texture, x0 + 1.0f, y0, srgb), fx);
	const float3 bottom = lerp(texel(scene, texture, x0, y0 + 1.0f, srgb),
							   texel(scene, texture, x0 + 1.0f, y0 + 1.0f, srgb), fx);
	return lerp(top, bottom, fy);
}

// The colour of a texture at texture coordinates uv, as linear colour (its texels are sRGB).
public float3 textureColor(SceneView scene, uint index, float2 uv)
{
	return textureValue(scene, index, uv, true);
}

// A material at texture coordinates uv: the scene's, with its textures applied there.
public MaterialData materialAt(SceneView scene, uint index, float2 uv)
{
	MaterialData material = scene.materials[index];
	if (material.texture != kNoTexture)
	{
		material.color *= textureColor(scene, material.texture, uv);
	}
	if (material.metallicRoughness != kNoTexture)
	{
		// glTF's channels: green is roughness, blue is metalness.
		const float3 value = textureValue(scene, material.metallicRoughness, uv, false);
		material.roughness *= value.y;
		material.metallic *= value.z;
	}
	return material;
}

// What material `index` emits at texture coordinates uv: its emission, times its emissive texture
// there if it has one (read only for an emitting material).
public float3 emissionAt(SceneView scene, uint index, float2 uv)
{
	const float3 emission = scene.materials[index].emission;
	if (all(emission == float3(0.0f)))
	{
		return emission;
	}
	const uint map = scene.materials[index].emissiveMap;
	return map == kNoTexture ? emission : emission * textureColor(scene, map, uv);
}

// The material at a hit.
public MaterialData surfaceMaterial(SceneView scene, SurfaceHit hit)
{
	return materialAt(scene, hit.material, hit.uv);
}

// The scene as the renderer sees it: flat arrays of triangles, materials and a bounding
// volume hierarchy (BVH) over the triangles, and the ray queries on them. Written once
// for CPU and GPU; src/scene.cpp builds the arrays and calls these through shaders/cpu.slang.
//
// The structs are the memory layout of the arrays. The C++ types that fill them (Triangle,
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
						// bit 2: its material has a normal map; bit 3: light sampling aims at it
						// (LightsView::translucentTriangles)
	public float3 e2;
	// How many triangles the scene had before this one (Scene::addMesh): breaks ties between
	// equally distant hits. The scene stores its triangles in the tree's order, not this one.
	public uint id;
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

// The nodes are in depth-first order: an inner node is followed by its first child's subtree, then
// the next child's, and so on (a node has 2 to about 8 children; src/bvh.h). Its `offset` is the index just past its whole subtree, where the traversal
// goes on if the ray misses it. A leaf has count > 0 triangles, at `offset` in SceneView::triangles
// (the scene stores them in the tree's order, so no index array is read on the way). The node
// after a leaf is the next to visit either way.
__extern_cpp public struct BvhNode
{
	public float3 boxMin;
	public uint offset;
	public float3 boxMax;
	public uint count; // primitives in a leaf; 0 for an inner node
}

// A texture: width x height texels at `offset` in SceneView.texels, row by row from the top left,
// each 8 bits per channel packed as r | g << 8 | b << 16 | a << 24; then its other mipmap levels,
// each half the size of the one before (rounded down, at least 1), `levels` in all (mipmapLevels
// in src/texture.h). Laid out as TextureData in src/texture.h.
public struct TextureData
{
	public uint offset;
	public uint width;
	public uint height;
	public uint levels;
}

// MaterialData.texture of a material without one.
public static const uint kNoTexture = 0xffffffffu;

__extern_cpp public struct SceneView
{
	public StructuredBuffer<TriangleData> triangles;
	public StructuredBuffer<TriangleShadingData> shading; // one per triangle
	public StructuredBuffer<MaterialData> materials;
	public StructuredBuffer<TextureData> textures;
	public StructuredBuffer<uint> texels; // of all textures (TextureData.offset)
	// The linear value of each 8-bit sRGB value (256 of them): cheaper than the curve's pow.
	public StructuredBuffer<float> srgbToLinear;
	public StructuredBuffer<BvhNode> nodes;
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
	// `normal`; the two are equal on flat triangles.
	public float3 shadingNormal;
	public float2 uv; // texture coordinates
	// Where the ray hits, from the triangle's vertices and the barycentric coordinates (more
	// precise than origin + t * direction, whose error grows with t), and how far off the surface
	// a ray that leaves it from there starts (kRelativeOffset; offsetFrom); intersectScene only.
	public float3 position;
	public float offset;
	// Whether light sampling aims at this triangle (a translucent surface with a light inside;
	// LightsView::translucentTriangles).
	public bool aimedAt;
	// How wide the ray's footprint is here, in texture coordinates: what texture lookups average
	// over (textureValue). 0 for a ray without a width.
	public float footprint;
}

/* A point just off the surface at `hit`, on the side `n` (unit length) points to: where a ray that
 * leaves the surface there starts, so that it cannot hit the surface again. */
public float3 offsetFrom(SurfaceHit hit, float3 n)
{
	return hit.position + n * hit.offset;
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
 * distance above tMin and returns its index, with the distance in tMax. Of exactly equally distant
 * hits an emitting one wins (a light lying in a ceiling shows), and otherwise the one added to the
 * scene first (the lowest TriangleData.id), whatever order the tree visits them in.
 *
 * Without a stack: the nodes are in depth-first order, so the next node to visit after one is
 * entered, or after a leaf, is simply the next one, and after one is missed it is the node just
 * past its subtree, which the node records. The children are always visited in the same order, so the
 * nearer one is not always first, which costs some extra boxes; but a stack of nodes still to
 * visit does not fit in a GPU's registers, and spilling it to memory made the GPU about a third
 * slower (on an M1). On the CPU the two are about as fast. See docs/techniques.md. */
uint traverse(SceneView scene, float3 origin, float3 direction, float tMin, inout float tMax,
			  bool anyHit, inout float3 transmittance)
{
	const float3 invDirection = 1.0f / direction;
	const bool parallel = any(isinf(invDirection));
	uint best = kNoPrimitive;
	uint bestId = 0u;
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
			const uint index = node.offset + i;
			const TriangleData triangle = scene.triangles[index];
			float t = 0.0f;
			if (!intersectTriangle(triangle, origin, direction, t))
			{
				continue;
			}
			const uint material = triangle.material;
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
				const float cosTheta = abs(dot(triangle.normal, direction));
				transmittance *= data.color * (1.0f - thinGlassReflectance(cosTheta, data.ior));
				if (!any(transmittance > 0.0f))
				{
					return index;
				}
				continue;
			}
			// Behind the nearest hit so far: no need to read its material (about 2% of a render of
			// a big scene).
			if (!(t > tMin) || (best != kNoPrimitive && t > tMax))
			{
				continue;
			}
			const bool hitEmits = emits(scene, material);
			if (best == kNoPrimitive || t < tMax ||
				(hitEmits != bestEmits ? hitEmits : triangle.id < bestId))
			{
				best = index;
				bestId = triangle.id;
				bestEmits = hitEmits;
				tMax = t;
			}
		}
		// Into an inner node's first child, or on from a leaf.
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
	hit.position = float3(0.0f);
	hit.offset = 0.0f;
	hit.aimedAt = false;
	hit.footprint = 0.0f;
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

// How far a ray that leaves a surface starts off it, relative to the largest coordinate of the
// triangle's vertices: about 17 steps between floats of that size, comfortably more than the
// rounding error of a hit's position, so the ray cannot hit the surface it leaves. The position is
// a + u e1 + v e2 from the vertices: in the triangle's plane up to the rounding of those terms,
// however wrong u and v are, so the ray's length does not matter; but a large triangle's points
// carry the error of its far corners everywhere (a 1e4 ground quad: about 1e-3 even near the
// origin), so it is the vertices that count, not the hit point. Relative, so that it works at any
// scale: a fixed distance would be too large for a tiny scene and too small far from the origin.
public static const float kRelativeOffset = 2e-6f;

/* `hit` (from triangleHit) with the triangle's shading: the vertex normals and texture coordinates
 * interpolated where the ray crosses it, at the barycentric coordinates `uv` (barycentrics). */
public SurfaceHit shadeTriangleHit(SurfaceHit hit, TriangleData triangle,
								   TriangleShadingData shading, float2 uv, float3 direction)
{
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
	// The finest level, unfiltered: averaging a normal map's tilts would flatten the surface
	// without making it any rougher (which Toksvig's or LEAN mapping would add back).
	float3 m = textureValue(scene, normalMap, hit.uv, false, 0.0f) * 2.0f - 1.0f;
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

/* The nearest surface the ray hits at a distance above tMin (at least 0). `direction` is unit
 * length.
 *
 * The ray is the axis of a cone (a ray cone, Akenine-Moller et al. 2019) that is `coneWidth` wide
 * at its origin and widens by `coneSpread` per unit of distance: the camera ray of a pixel starts
 * at 0 and widens by the angle a pixel spans. The hit's footprint is that cone's width where it
 * meets the surface, in texture coordinates; texture lookups average over it (textureValue). Both
 * 0: a ray without a width, whose lookups read the texture's finest level. */
public SurfaceHit intersectScene(SceneView scene, float3 origin, float3 direction, float tMin,
								 float coneWidth, float coneSpread)
{
	float t = 1.#INF;
	float3 unused = float3(1.0f);
	const uint index = traverse(scene, origin, direction, tMin, t, false, unused);
	if (index == kNoPrimitive)
	{
		return noHit();
	}
	const TriangleData triangle = scene.triangles[index];
	return surfaceAt(scene, index, barycentrics(triangle, origin, direction), direction, t,
					 coneWidth + coneSpread * t);
}

/* The surface of triangle `index` at the point with barycentric weights `weights` (of b and c;
 * barycentrics), seen along `direction` from `t` away, by a ray cone `width` across there (0: no
 * texture filtering): what intersectScene returns for a hit there. */
public SurfaceHit surfaceAt(SceneView scene, uint index, float2 weights, float3 direction, float t,
							float width)
{
	const TriangleData triangle = scene.triangles[index];
	SurfaceHit hit = triangleHit(triangle, direction, t);
	hit.aimedAt = (triangle.smooth & 4u) != 0u;
	hit.position = triangle.a + weights.x * triangle.e1 + weights.y * triangle.e2;
	const float3 b = abs(triangle.a + triangle.e1);
	const float3 c = abs(triangle.a + triangle.e2);
	const float3 largest = max(abs(triangle.a), max(b, c));
	hit.offset = kRelativeOffset * max(largest.x, max(largest.y, largest.z));
	// Twice the area the triangle covers in texture coordinates: a flat triangle's are its
	// barycentric ones, which cover half the unit square.
	float uvArea = 1.0f;
	// A flat triangle keeps its geometric normal, and its texture coordinates are the barycentric
	// ones (TriangleShading::flat), without reading its shading data: on the GPU that read made a
	// render about 4% slower.
	if ((triangle.smooth & 1u) != 0u)
	{
		const TriangleShadingData shading = scene.shading[index];
		hit = shadeTriangleHit(hit, triangle, shading, weights, direction);
		const float2 d1 = shading.uvB - float2(shading.uA, shading.vA);
		const float2 d2 = shading.uvC - float2(shading.uA, shading.vA);
		uvArea = abs(d1.x * d2.y - d2.x * d1.y);
		if ((triangle.smooth & 2u) != 0u)
		{
			const MaterialData material = scene.materials[hit.material];
			hit = normalMapped(scene, hit, material.normalMap, material.normalScale, triangle,
							   shading, direction);
		}
	}
	else
	{
		hit.uv = weights;
	}
	if (width > 0.0f)
	{
		// The cone's cross-section is a circle `width` across; on the surface it stretches into an
		// ellipse, 1 / cos times as long along the slope. A lookup averages over a square, as wide
		// as the ellipse's geometric mean (width / sqrt(cos)): it keeps the area, blurring along
		// the short axis a little and aliasing along the long one a little, instead of blurring a
		// surface seen at a grazing angle all the way. Texture coordinates per unit of length are
		// the square root of the ratio of the triangle's areas.
		const float cosine = max(abs(dot(direction, triangle.normal)), 1e-4f);
		const float uvPerLength = sqrt(uvArea / length(cross(triangle.e1, triangle.e2)));
		hit.footprint = width * uvPerLength / sqrt(cosine);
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

// ---- Textures

// One mipmap level of a texture: width x height texels at `offset` in SceneView.texels.
struct TextureLevel
{
	uint offset;
	uint width;
	uint height;
}

// Level `level` of a texture (below texture.levels): the levels are stored one after the other,
// each half the size of the one before, rounded down, at least 1.
TextureLevel textureLevel(TextureData texture, uint level)
{
	TextureLevel result;
	result.offset = texture.offset;
	result.width = texture.width;
	result.height = texture.height;
	for (uint i = 0u; i < level; ++i)
	{
		result.offset += result.width * result.height;
		result.width = max(result.width / 2u, 1u);
		result.height = max(result.height / 2u, 1u);
	}
	return result;
}

// The texel in column x and row y (from the top), each wrapped into the level; x and y are within
// a texel of it (bilinear), so the wrapped values are never negative. sRGB colour is decoded to
// linear; otherwise each channel is a plain number in [0, 1].
float3 texel(SceneView scene, TextureLevel level, float x, float y, bool srgb)
{
	const float w = float(level.width);
	const float h = float(level.height);
	const uint column = min(uint(x - w * floor(x / w)), level.width - 1u);
	const uint row = min(uint(y - h * floor(y / h)), level.height - 1u);
	const uint packed = scene.texels[level.offset + row * level.width + column];
	const uint3 channels = uint3(packed & 0xffu, (packed >> 8u) & 0xffu, (packed >> 16u) & 0xffu);
	if (srgb)
	{
		return float3(scene.srgbToLinear[channels.x], scene.srgbToLinear[channels.y],
					  scene.srgbToLinear[channels.z]);
	}
	return float3(channels) / 255.0f;
}

// A level's value at `wrapped` (texture coordinates in [0, 1)): the four nearest texels, weighted
// by how near each is (texel centres are at half-integer positions).
float3 bilinear(SceneView scene, TextureLevel level, float2 wrapped, bool srgb)
{
	// Distances from the top left of the image, in texels, from texel centres: in [-0.5, size).
	const float x = wrapped.x * float(level.width) - 0.5f;
	const float y = (1.0f - wrapped.y) * float(level.height) - 0.5f;
	const float x0 = floor(x);
	const float y0 = floor(y);
	const float fx = x - x0;
	const float fy = y - y0;
	const float3 top =
		lerp(texel(scene, level, x0, y0, srgb), texel(scene, level, x0 + 1.0f, y0, srgb), fx);
	const float3 bottom = lerp(texel(scene, level, x0, y0 + 1.0f, srgb),
							   texel(scene, level, x0 + 1.0f, y0 + 1.0f, srgb), fx);
	return lerp(top, bottom, fy);
}

// A texture's value at texture coordinates uv: u runs left to right, v bottom to top (glTF's v,
// which runs down, is flipped when loading), and the image repeats outside [0, 1].
// Averaged over `footprint` (in texture coordinates, SurfaceHit.footprint): from the mipmap level
// whose texels are that wide and the next finer one, each bilinear, weighted by how near the level
// is (trilinear filtering; Williams 1983). A footprint of at most a texel reads the finest level,
// bilinear.
float3 textureValue(SceneView scene, uint index, float2 uv, bool srgb, float footprint)
{
	const TextureData texture = scene.textures[index];
	// Into [0, 1) first, so that scaling by the size cannot overflow, however large uv is (a
	// float that large is a whole number, which wraps to 0). Not a number: the corner.
	float2 wrapped = uv - floor(uv);
	wrapped.x = isfinite(wrapped.x) ? wrapped.x : 0.0f;
	wrapped.y = isfinite(wrapped.y) ? wrapped.y : 0.0f;
	// The level whose texels are as wide as the footprint (level k's are 2^k of the finest's), for
	// a texture that is not square by the mean of its sides. Not a number: the finest.
	const float level =
		log2(footprint * sqrt(float(texture.width) * float(texture.height)));
	if (!(level > 0.0f) || texture.levels <= 1u)
	{
		return bilinear(scene, textureLevel(texture, 0u), wrapped, srgb);
	}
	const float coarsest = float(texture.levels - 1u);
	if (level >= coarsest)
	{
		return bilinear(scene, textureLevel(texture, texture.levels - 1u), wrapped, srgb);
	}
	const uint finer = uint(level);
	const TextureLevel a = textureLevel(texture, finer);
	TextureLevel b;
	b.offset = a.offset + a.width * a.height;
	b.width = max(a.width / 2u, 1u);
	b.height = max(a.height / 2u, 1u);
	return lerp(bilinear(scene, a, wrapped, srgb), bilinear(scene, b, wrapped, srgb),
				level - float(finer));
}

// The colour of a texture at texture coordinates uv, averaged over `footprint` (textureValue), as
// linear colour (its texels are sRGB).
public float3 textureColor(SceneView scene, uint index, float2 uv, float footprint)
{
	return textureValue(scene, index, uv, true, footprint);
}

// A material at texture coordinates uv: the scene's, with its textures applied there, averaged
// over `footprint` (textureValue).
public MaterialData materialAt(SceneView scene, uint index, float2 uv, float footprint)
{
	MaterialData material = scene.materials[index];
	if (material.texture != kNoTexture)
	{
		material.color *= textureColor(scene, material.texture, uv, footprint);
	}
	if (material.metallicRoughness != kNoTexture)
	{
		// glTF's channels: green is roughness, blue is metalness.
		const float3 value = textureValue(scene, material.metallicRoughness, uv, false, footprint);
		material.roughness *= value.y;
		material.metallic *= value.z;
	}
	return material;
}

// What material `index` emits at texture coordinates uv: its emission, times its emissive texture
// there if it has one (read only for an emitting material). Not averaged over a footprint: light
// sampling, which has none, finds the same emission as a bounce that hits the light, so the two
// strategies of multiple importance sampling estimate the same light.
public float3 emissionAt(SceneView scene, uint index, float2 uv)
{
	const float3 emission = scene.materials[index].emission;
	if (all(emission == float3(0.0f)))
	{
		return emission;
	}
	const uint map = scene.materials[index].emissiveMap;
	return map == kNoTexture ? emission : emission * textureColor(scene, map, uv, 0.0f);
}

// The material at a hit, averaged over its footprint.
public MaterialData surfaceMaterial(SceneView scene, SurfaceHit hit)
{
	return materialAt(scene, hit.material, hit.uv, hit.footprint);
}

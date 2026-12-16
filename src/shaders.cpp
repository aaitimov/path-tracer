// The C++ side of the shaders: converts between the renderer's types and the C++ that the Slang
// compiler generates from shaders/cpu.slang. The code itself is in the shaders. The generated code
// can be included in one file only, so every wrapper is here.
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <type_traits>
#include "bsdf.h"
#include "random.h"
#include "sample.h"
#include "shaders.h"
#include <cmath>

#include "shaders_cpu.inc" // generated from shaders/cpu.slang

namespace
{
using Float3 = Vector<float, 3>; // Slang's float3 in the generated code

// The shader's material type constants are these numbers.
static_assert(static_cast<int>(Material::Type::Standard) == 0);
static_assert(static_cast<int>(Material::Type::Glass) == 1);
static_assert(static_cast<int>(Material::Type::ThinGlass) == 2);

Float3 toSlang(const Vec3f &v)
{
	return {v.x, v.y, v.z};
}

Float3 toSlang(const Color &c)
{
	return {c.r, c.g, c.b};
}

Vec3f toVector(const Float3 &v)
{
	return Vec3f(v.x, v.y, v.z);
}

Color toColor(const Float3 &v)
{
	return Color(v.x, v.y, v.z);
}

using UInt4 = Vector<std::uint32_t, 4>;

// A copy of a C++ object as the shader struct of the same layout (ShaderLayout), for a generated
// function that takes it by pointer. A copy, so that the function cannot change the caller's
// object whatever it does with its parameter; it lives until the end of the call's expression.
template <class Shader> struct ShaderCopy
{
	Shader value;
	operator Shader *()
	{
		return &value;
	} // NOLINT(google-explicit-constructor): passed as is
};

template <class Shader, class Cpp> ShaderCopy<Shader> asShader(const Cpp &item)
{
	// The shader struct is the C++ object's layout, or a prefix of it (Camera).
	static_assert(sizeof(Shader) <= sizeof(Cpp) && std::is_trivially_copyable_v<Cpp>);
	ShaderCopy<Shader> copy{};
	std::memcpy(&copy.value, &item, sizeof(Shader));
	return copy;
}
} // namespace

bool isDelta(const Material &material)
{
	return material.type() == Material::Type::ThinGlass ||
		   (material.type() == Material::Type::Glass &&
			!slangIsRoughGlass(asShader<MaterialData>(material)));
}

BsdfSample sampleBsdf(const Material &material, const Vec3f &wo, const Normal3f &normal, float u1,
					  float u2, float u3, bool frontFace)
{
	Float3 direction;
	Float3 f;
	float pdf = 0.f;
	bool delta = false;
	slangSampleBsdf(asShader<MaterialData>(material), toSlang(wo), toSlang(normal), frontFace, u1,
					u2, u3, &direction, &f, &pdf, &delta);
	return {toVector(direction), toColor(f), pdf, delta};
}

Color evalBsdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal,
			   bool frontFace)
{
	return toColor(slangEvalBsdf(asShader<MaterialData>(material), toSlang(wi), toSlang(wo),
								 toSlang(normal), frontFace));
}

float pdfBsdf(const Material &material, const Vec3f &wi, const Vec3f &wo, const Normal3f &normal,
			  bool frontFace)
{
	return slangPdfBsdf(asShader<MaterialData>(material), toSlang(wi), toSlang(wo), toSlang(normal),
						frontFace);
}

// Declared in sample.h; here because the generated code can be included in one file only.
Vec3f cosineWeightedHemisphereSample(float u1, float u2)
{
	return toVector(slangCosineWeightedHemisphere(u1, u2));
}

Vec3f sampleToWorldCoordinates(const Vec3f &sample, const Normal3f &normal)
{
	return toVector(slangToWorld(toSlang(sample), toSlang(normal)));
}

Rng::Rng(std::uint64_t seed, unsigned x, unsigned y, unsigned sample)
{
	const UInt4 key = slangMakeRng(static_cast<std::uint32_t>(seed),
								   static_cast<std::uint32_t>(seed >> 32), x, y, sample);
	m_key[0] = key.x;
	m_key[1] = key.y;
	m_key[2] = key.z;
	m_key[3] = key.w;
}

float Rng::nextFloat()
{
	UInt4 key{m_key[0], m_key[1], m_key[2], m_key[3]};
	const float value = slangNextFloat(&key);
	m_key[2] = key.z; // only the dimension changes
	return value;
}

float Rng::unitFloat(std::uint32_t bits)
{
	return slangUnitFloat(bits);
}

unsigned Rng::nextIndex(unsigned count)
{
	UInt4 key{m_key[0], m_key[1], m_key[2], m_key[3]};
	const unsigned value = slangNextIndex(&key, count);
	m_key[2] = key.z;
	return value;
}

// The C++ types whose arrays the shaders read have the shaders' layouts (shaders/scene.slang;
// MaterialData in shaders/bsdf.slang): the same size, and the members at the offsets the Slang
// declarations give them. The ray query tests would fail on a mismatch too; these say where it is.
struct ShaderLayout
{
	static_assert(sizeof(Vec3f) == 12 && sizeof(Color) == 12, "float3 is 12 bytes in the shaders");

	static_assert(sizeof(Triangle) == sizeof(TriangleData) && sizeof(Triangle) == 64);
	static_assert(offsetof(Triangle, m_a) == 0 && offsetof(Triangle, m_material) == 12);
	static_assert(offsetof(Triangle, m_e1) == 16 && offsetof(Triangle, m_smooth) == 28);
	static_assert(offsetof(Triangle, m_e2) == 32 && offsetof(Triangle, m_id) == 44);
	static_assert(offsetof(Triangle, m_normal) == 48);

	static_assert(sizeof(TriangleShading) == sizeof(TriangleShadingData) &&
				  sizeof(TriangleShading) == 64);
	static_assert(offsetof(TriangleShading, m_normalA) == 0 &&
				  offsetof(TriangleShading, m_uA) == 12);
	static_assert(offsetof(TriangleShading, m_normalB) == 16 &&
				  offsetof(TriangleShading, m_vA) == 28);
	static_assert(offsetof(TriangleShading, m_normalC) == 32 &&
				  offsetof(TriangleShading, m_uvB) == 48 && offsetof(TriangleShading, m_uvC) == 56);

	static_assert(sizeof(Material) == sizeof(MaterialData) && sizeof(Material) == 80);
	static_assert(offsetof(Material, m_transmissionColor) == 64 &&
				  offsetof(Material, m_transmission) == 76);
	static_assert(offsetof(Material, m_emissiveMap) == 56 && offsetof(Material, m_specular) == 60);
	static_assert(offsetof(Material, m_metallic) == 40 &&
				  offsetof(Material, m_metallicRoughness) == 44 &&
				  offsetof(Material, m_normalMap) == 48 && offsetof(Material, m_normalScale) == 52);
	static_assert(offsetof(Material, m_color) == 0 && offsetof(Material, m_type) == 12);
	static_assert(offsetof(Material, m_emission) == 16 && offsetof(Material, m_roughness) == 28);
	static_assert(offsetof(Material, m_ior) == 32 && offsetof(Material, m_texture) == 36);
	static_assert(kNoTexture == 0xffffffffu, "kNoTexture in shaders/scene.slang");

	static_assert(sizeof(::TextureData) == sizeof(::TextureData_0) && sizeof(::TextureData) == 16);
	static_assert(offsetof(::TextureData, offset) == 0 && offsetof(::TextureData, width) == 4);
	static_assert(offsetof(::TextureData, height) == 8 && offsetof(::TextureData, levels) == 12);

	static_assert(sizeof(PointLight) == sizeof(PointLightData) && sizeof(PointLight) == 32);
	static_assert(offsetof(PointLight, position) == 0 && offsetof(PointLight, intensity) == 12);
	static_assert(offsetof(PointLight, color) == 16 && offsetof(PointLight, distant) == 28);

	// The camera's members up to m_height are CameraData; the field of view follows.
	static_assert(sizeof(CameraData) == 64 && offsetof(Camera, m_fov) == 64);
	static_assert(offsetof(Camera, m_position) == 0 && offsetof(Camera, m_tanHalfFov) == 12);
	static_assert(offsetof(Camera, m_right) == 16 && offsetof(Camera, m_aspectRatio) == 28);
	static_assert(offsetof(Camera, m_up) == 32 && offsetof(Camera, m_width) == 44);
	static_assert(offsetof(Camera, m_forward) == 48 && offsetof(Camera, m_height) == 60);

	static_assert(sizeof(Bvh::Node) == sizeof(BvhNode) && sizeof(Bvh::Node) == 32);
	static_assert(offsetof(Bvh::Node, boxMin) == 0 && offsetof(Bvh::Node, offset) == 12);
	static_assert(offsetof(Bvh::Node, boxMax) == 16 && offsetof(Bvh::Node, count) == 28);

	static_assert(sizeof(GpuPass) == 160 && offsetof(GpuPass, seedLow) == sizeof(CameraData));

	static void copyCamera(const Camera &camera, std::uint32_t (&out)[16])
	{
		static_assert(sizeof out == sizeof(CameraData));
		std::memcpy(out, &camera, sizeof out);
	}

	// The random number stream's key, as the shaders take it.
	static UInt4 keyOf(const Rng &rng)
	{
		return {rng.m_key[0], rng.m_key[1], rng.m_key[2], rng.m_key[3]};
	}

	static void setKey(Rng &rng, const UInt4 &key)
	{
		rng.m_key[0] = key.x;
		rng.m_key[1] = key.y;
		rng.m_key[2] = key.z;
		rng.m_key[3] = key.w;
	}
};

namespace
{
// A shader reads the C++ arrays in place, through pointers to the shader's own structs of the same
// layout (ShaderLayout). The generated functions take non-const pointers but do not write.
template <class Shader, class Cpp> StructuredBuffer<Shader> bufferOf(const std::vector<Cpp> &items)
{
	StructuredBuffer<Shader> buffer;
	buffer.data = reinterpret_cast<Shader *>(const_cast<Cpp *>(items.data()));
	buffer.count = items.size();
	return buffer;
}

SceneView viewOf(const SceneArrays &scene)
{
	SceneView view;
	view.triangles_0 = bufferOf<TriangleData>(scene.triangles);
	view.shading_0 = bufferOf<TriangleShadingData>(scene.shading);
	view.materials_0 = bufferOf<MaterialData>(scene.materials);
	view.textures_0 = bufferOf<TextureData_0>(scene.textures);
	view.texels_0 = bufferOf<std::uint32_t>(scene.texels);
	view.srgbToLinear_0 = bufferOf<float>(srgbToLinearTable());
	view.nodes_0 = bufferOf<BvhNode>(scene.bvh.nodes());
	view.nodeCount_0 = static_cast<std::uint32_t>(scene.bvh.nodes().size());
	return view;
}

float environmentRotationRadians(const Environment &environment)
{
	// Reduced to a turn first, so that a large rotation keeps its precision.
	return std::fmod(environment.rotation, 360.f) * 3.14159265358979323846f / 180.f;
}

LightsView lightsOf(const SceneArrays &scene)
{
	LightsView view;
	view.areaTriangles_0 = bufferOf<std::uint32_t>(scene.areaLights.triangles());
	view.cumulativeArea_0 = bufferOf<float>(scene.areaLights.cumulativeArea());
	view.pointLights_0 = bufferOf<PointLightData>(scene.pointLights);
	view.areaTriangleCount_0 = static_cast<std::uint32_t>(scene.areaLights.triangles().size());
	view.pointLightCount_0 = static_cast<std::uint32_t>(scene.pointLights.size());
	view.area_0 = scene.areaLights.area();
	view.translucentTriangles_0 = bufferOf<std::uint32_t>(scene.translucent.triangles());
	view.translucentCumulativeArea_0 = bufferOf<float>(scene.translucent.cumulativeArea());
	view.translucentTriangleCount_0 =
		static_cast<std::uint32_t>(scene.translucent.triangles().size());
	view.translucentArea_0 = scene.translucent.area();
	view.skyHorizon_0 = toSlang(scene.sky.horizon);
	view.skyZenith_0 = toSlang(scene.sky.zenith);
	view.environment_0 = bufferOf<float>(scene.environment.texels);
	view.environmentWidth_0 = scene.environment.width;
	view.environmentHeight_0 = scene.environment.height;
	view.environmentIntensity_0 = scene.environment.intensity;
	view.environmentRotation_0 = environmentRotationRadians(scene.environment);
	view.environmentMarginal_0 = bufferOf<float>(scene.environmentDistribution.marginal);
	view.environmentConditional_0 = bufferOf<float>(scene.environmentDistribution.conditional);
	view.environmentSampled_0 = scene.environmentDistribution.empty() ? 0u : 1u;
	return view;
}

std::optional<Intersection> toIntersection(const SurfaceHit &hit)
{
	if (!hit.found_0)
	{
		return std::nullopt;
	}
	Intersection intersection(hit.t_0, hit.material_1, toVector(hit.normal_1));
	intersection.frontFace = hit.frontFace_0;
	intersection.emission = toColor(hit.emission_1);
	intersection.shadingNormal = toVector(hit.shadingNormal_0);
	intersection.uv = TexCoord(hit.uv_0.x, hit.uv_0.y);
	intersection.footprint = hit.footprint_0;
	return intersection;
}
} // namespace

std::optional<Intersection> Triangle::intersect(const Ray &ray) const
{
	return toIntersection(slangHitTriangle(asShader<TriangleData>(*this), toSlang(ray.origin),
										   toSlang(ray.direction)));
}

std::optional<Intersection> intersectScene(const SceneArrays &scene, const Ray &ray,
										   float coneWidth, float coneSpread)
{
	SceneView view = viewOf(scene);
	return toIntersection(slangIntersectScene(&view, toSlang(ray.origin), toSlang(ray.direction),
											  coneWidth, coneSpread));
}

Color textureColorInScene(const SceneArrays &scene, TextureId texture, const TexCoord &uv,
						  float footprint)
{
	if (texture >= scene.textures.size())
	{
		throw std::invalid_argument("No such texture");
	}
	SceneView view = viewOf(scene);
	Vector<float, 2> at;
	at.x = uv.x;
	at.y = uv.y;
	const Float3 c = slangTextureColor(&view, texture, at, footprint);
	return {c.x, c.y, c.z};
}

Material materialAtInScene(const SceneArrays &scene, MaterialId material, const TexCoord &uv)
{
	if (material >= scene.materials.size())
	{
		throw std::invalid_argument("No such material");
	}
	SceneView view = viewOf(scene);
	Vector<float, 2> at;
	at.x = uv.x;
	at.y = uv.y;
	const MaterialData data = slangMaterialAt(&view, material, at);
	Material result = scene.materials[material];
	static_assert(std::is_trivially_copyable_v<Material>);
	std::memcpy(static_cast<void *>(&result), &data, sizeof(Material));
	return result;
}

bool rayEntersBox(const Aabb &box, const Ray &ray, float tMax)
{
	return slangRayEntersBox(toSlang(box.min), toSlang(box.max), toSlang(ray.origin),
							 toSlang(ray.direction), tMax);
}

Point3f Triangle::samplePoint(float u1, float u2, Normal3f &normal) const
{
	normal = m_normal;
	return toVector(slangSampleTrianglePoint(asShader<TriangleData>(*this), u1, u2));
}

LightSample sampleLightInScene(const SceneArrays &scene, const Point3f &from, Rng &rng)
{
	SceneView view = viewOf(scene);
	LightsView lights = lightsOf(scene);
	UInt4 key = ShaderLayout::keyOf(rng);
	Float3 direction;
	Float3 emission;
	LightSample result;
	slangSampleLight(&view, &lights, toSlang(from), &key, &direction, &emission, &result.pdf,
					 &result.isDelta);
	ShaderLayout::setKey(rng, key);
	result.ray = Ray::withUnitDirection(from, toVector(direction));
	result.emission = toColor(emission);
	return result;
}

float lightPdfInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point,
					  const Normal3f &normal)
{
	LightsView lights = lightsOf(scene);
	return slangLightPdf(&lights, toSlang(from), toSlang(point), toSlang(normal));
}

float environmentPdfInScene(const SceneArrays &scene, const Vec3f &direction)
{
	LightsView lights = lightsOf(scene);
	return slangEnvironmentPdf(&lights, toSlang(direction));
}

bool pointVisibleInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point)
{
	SceneView view = viewOf(scene);
	return slangPointVisible(&view, toSlang(from), toSlang(point));
}

Ray Camera::generateRay(float x, float y) const
{
	return Ray::withUnitDirection(m_position,
								  toVector(slangCameraRay(asShader<CameraData>(*this), x, y)));
}

float powerHeuristic(float pdf, float otherPdf)
{
	return slangPowerHeuristic(pdf, otherPdf);
}

Color tracePathInScene(const SceneArrays &scene, const Ray &ray, Rng &rng)
{
	SceneView view = viewOf(scene);
	LightsView lights = lightsOf(scene);
	UInt4 key = ShaderLayout::keyOf(rng);
	const Float3 color =
		slangTracePath(&view, &lights, toSlang(ray.origin), toSlang(ray.direction), &key);
	ShaderLayout::setKey(rng, key);
	return toColor(color);
}

Color renderPixelInScene(const SceneArrays &scene, const Camera &camera, unsigned x, unsigned y,
						 unsigned before, unsigned samples, const Color &mean, std::uint64_t seed)
{
	SceneView view = viewOf(scene);
	LightsView lights = lightsOf(scene);
	return toColor(slangRenderPixel(&view, &lights, asShader<CameraData>(camera), x, y, before,
									samples, toSlang(mean), static_cast<std::uint32_t>(seed),
									static_cast<std::uint32_t>(seed >> 32)));
}

void pixelFeaturesInScene(const SceneArrays &scene, const Camera &camera, unsigned x, unsigned y,
						  unsigned samples, std::uint64_t seed, Color &albedo, Color &normal)
{
	SceneView view = viewOf(scene);
	LightsView lights = lightsOf(scene);
	Float3 a{};
	Float3 n{};
	slangPixelFeatures(&view, &lights, asShader<CameraData>(camera), x, y, samples,
					   static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32), &a,
					   &n);
	albedo = toColor(a);
	normal = toColor(n);
}

GpuPass gpuPassOf(const SceneArrays &scene)
{
	GpuPass result{};
	const SceneView view = viewOf(scene);
	const LightsView lights = lightsOf(scene);
	result.nodeCount = view.nodeCount_0;
	result.areaTriangleCount = lights.areaTriangleCount_0;
	result.pointLightCount = lights.pointLightCount_0;
	result.lightArea = lights.area_0;
	result.translucentTriangleCount = lights.translucentTriangleCount_0;
	result.translucentArea = lights.translucentArea_0;
	const Color &horizon = scene.sky.horizon;
	const Color &zenith = scene.sky.zenith;
	result.skyHorizon[0] = horizon.r;
	result.skyHorizon[1] = horizon.g;
	result.skyHorizon[2] = horizon.b;
	result.skyZenith[0] = zenith.r;
	result.skyZenith[1] = zenith.g;
	result.skyZenith[2] = zenith.b;
	result.environmentWidth = scene.environment.width;
	result.environmentHeight = scene.environment.height;
	result.environmentIntensity = scene.environment.intensity;
	result.environmentRotation = environmentRotationRadians(scene.environment);
	result.environmentSampled = scene.environmentDistribution.empty() ? 0u : 1u;
	return result;
}

void setGpuPass(GpuPass &gpuPass, const Camera &camera, std::uint64_t seed, unsigned before,
				unsigned samples)
{
	ShaderLayout::copyCamera(camera, gpuPass.camera);
	gpuPass.seedLow = static_cast<std::uint32_t>(seed);
	gpuPass.seedHigh = static_cast<std::uint32_t>(seed >> 32);
	gpuPass.before = before;
	gpuPass.samples = samples;
}

// How surfaces scatter light (reflect it, or for glass let it through), per material type, written
// once in Slang for CPU and GPU. The C++ entry points are in shaders/cpu.slang (src/shaders.cpp
// wraps them). The interface and its conventions are documented in src/bsdf.h: wo and wi are unit
// vectors away from the surface, and `normal` is the unit normal on the side the ray arrived from.
module bsdf;

// Must match Material::Type in src/material.h (checked in src/shaders.cpp).
public static const uint kDiffuse = 0u;
public static const uint kMirror = 1u;
public static const uint kGlossy = 2u;
public static const uint kPlastic = 3u;
public static const uint kGlass = 4u;
public static const uint kThinGlass = 5u; // a window pane: see Material::thinGlass
public static const uint kStandard = 6u;  // glTF's metallic-roughness: see Material::standard

// A material, as the scene's materials array holds it (Material in src/material.h has the same
// layout). The BSDF functions take it whole, so a new field needs no new parameters.
__extern_cpp public struct MaterialData
{
    public float3 color;
    public uint type;       // kDiffuse, ...
    public float3 emission; // black unless the material emits
    public float roughness; // glossy, plastic and standard
    public float ior;       // glass and thin glass
    public uint texture;    // multiplies color (kNoTexture for none); never on glass
    public float metallic;  // standard: 0 is plastic, 1 glossy, and between them a blend
    public uint metallicRoughness; // standard: a texture whose blue and green multiply metallic
                                   // and roughness (kNoTexture for none)
    public uint normalMap;   // tilts the shading normal (kNoTexture for none): see normalMapped
    public float normalScale; // how far: scales the map's tilt (glTF's normalTexture.scale)
    public uint emissiveMap;  // multiplies emission (kNoTexture for none): sRGB colour
    public uint pad;
}

public static const float kPi = 3.14159265358979323846f;
static const float kBelowOne = 0.99999994f; // the largest float below 1

// ---- Sampling directions

// A direction around +y with density cos / pi (Pharr and Humphreys, "Physically Based Rendering").
public float3 cosineWeightedHemisphere(float u1, float u2)
{
    // u1 is kept just below 1: at 1 the sample would lie exactly in the tangent plane (cos = 0),
    // where the pdf is 0 and the path tracer divides by it. The height is sqrt(1 - u1) directly;
    // computing it as sqrt(1 - r * r) rounded to 0 for the largest floats below 1 as well.
    u1 = min(u1, kBelowOne);
    const float r = sqrt(u1);
    const float theta = u2 * 2.0f * kPi;
    return float3(r * cos(theta), sqrt(1.0f - u1), r * sin(theta));
}

// Rotates a direction given around +y into the frame around `normal`.
public float3 toWorld(float3 s, float3 normal)
{
    float3 zAxis;
    if (abs(normal.x) > abs(normal.y))
        zAxis = float3(normal.z, 0.0f, -normal.x) / sqrt(normal.x * normal.x + normal.z * normal.z);
    else
        zAxis = float3(0.0f, -normal.z, normal.y) / sqrt(normal.y * normal.y + normal.z * normal.z);
    const float3 xAxis = cross(normal, zAxis);
    return xAxis * s.x + normal * s.y + zAxis * s.z;
}

// ---- Diffuse (Lambertian)

float3 evalDiffuse(float3 color, float3 wi, float3 normal)
{
    return dot(wi, normal) > 0.0f ? color / kPi : float3(0.0f);
}

float pdfDiffuse(float3 wi, float3 normal)
{
    return max(dot(wi, normal), 0.0f) / kPi;
}

float3 sampleDiffuseDirection(float3 normal, float u1, float u2)
{
    return normalize(toWorld(cosineWeightedHemisphere(u1, u2), normal));
}

// ---- Glossy: a microfacet BRDF with the GGX distribution (Walter et al. 2007), a metal whose
// reflectance at normal incidence is the colour. See docs/techniques.md. The lobe takes its
// reflectance f0 and its width alpha directly, so that plastic can use it with a white coat.

// The roughness a user gives (perceptual, 0 to 1) is squared to get the width alpha of the
// distribution; a floor keeps a nearly-mirror surface from producing enormous pdfs.
float ggxAlpha(float roughness)
{
    return max(roughness * roughness, 1e-3f);
}

// D: the share of the surface's microfacets that face the direction h (cosH is its cosine with the
// normal). Normalised so that the integral of D * cosH over the hemisphere is 1.
float ggxD(float cosH, float alpha)
{
    const float a2 = alpha * alpha;
    const float d = cosH * cosH * (a2 - 1.0f) + 1.0f;
    return a2 / (kPi * d * d);
}

// Smith's masking term for one direction with cosine `cosV` to the normal: the share of the
// microfacets facing the half vector that are visible from that direction.
float smithG1(float cosV, float alpha)
{
    const float a2 = alpha * alpha;
    return 2.0f * cosV / (cosV + sqrt(a2 + (1.0f - a2) * cosV * cosV));
}

// Exact unpolarised dielectric Fresnel reflectance: light arriving at cosine `cosThetaI` to the
// normal from a medium of index `etaI`, at one of index `etaT`. A negative cosine means it arrives
// from the other side. 1 past the critical angle (total internal reflection).
float fresnelDielectric(float cosThetaI, float etaI, float etaT)
{
    cosThetaI = clamp(cosThetaI, -1.0f, 1.0f);
    if (cosThetaI < 0.0f)
    {
        const float swap = etaI;
        etaI = etaT;
        etaT = swap;
        cosThetaI = -cosThetaI;
    }
    const float sinThetaI = sqrt(max(0.0f, 1.0f - cosThetaI * cosThetaI));
    const float sinThetaT = etaI / etaT * sinThetaI;
    if (sinThetaT >= 1.0f)
        return 1.0f;
    const float cosThetaT = sqrt(max(0.0f, 1.0f - sinThetaT * sinThetaT));
    const float rParallel =
        (etaT * cosThetaI - etaI * cosThetaT) / (etaT * cosThetaI + etaI * cosThetaT);
    const float rPerpendicular =
        (etaI * cosThetaI - etaT * cosThetaT) / (etaI * cosThetaI + etaT * cosThetaT);
    return 0.5f * (rParallel * rParallel + rPerpendicular * rPerpendicular);
}

// The reflectance of a thin pane of index `ior` (Material::thinGlass), light arriving at cosine
// `cosTheta`: both sides together, with the light reflected back and forth between them (PBRT,
// ThinDielectricBxDF). What it does not reflect goes straight through.
public float thinGlassReflectance(float cosTheta, float ior)
{
    const float r = fresnelDielectric(cosTheta, 1.0f, ior);
    const float t = 1.0f - r;
    return r < 1.0f ? r + t * t * r / (1.0f - r * r) : 1.0f;
}

// Fresnel reflectance, Schlick's approximation: `f0` at normal incidence, rising to 1 at grazing.
float3 schlickFresnel(float3 f0, float cosTheta)
{
    const float m = 1.0f - clamp(cosTheta, 0.0f, 1.0f);
    const float m5 = m * m * m * m * m;
    return f0 + (float3(1.0f) - f0) * m5;
}

float3 evalGlossy(float3 f0, float alpha, float3 wi, float3 wo, float3 normal)
{
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    if (!(cosI > 0.0f && cosO > 0.0f))
        return float3(0.0f);
    const float3 h = normalize(wi + wo);
    const float d = ggxD(dot(normal, h), alpha);
    const float g = smithG1(cosI, alpha) * smithG1(cosO, alpha);
    return schlickFresnel(f0, dot(wo, h)) * (d * g / (4.0f * cosI * cosO));
}

// The density with which sampleGlossyDirection picks wi. It picks a half vector h among the
// microfacet normals that are visible from wo (density G1(wo) * max(0, wo . h) * D(h) / cos(wo),
// Heitz 2018) and reflects wo about it; the change of variables from h to wi divides by
// 4 * (wo . h), which leaves G1(wo) * D(h) / (4 * cos(wo)).
float pdfGlossy(float alpha, float3 wi, float3 wo, float3 normal)
{
    const float cosO = dot(wo, normal);
    if (!(dot(wi, normal) > 0.0f && cosO > 0.0f))
        return 0.0f;
    const float3 h = normalize(wi + wo);
    return smithG1(cosO, alpha) * ggxD(dot(normal, h), alpha) / (4.0f * cosO);
}

// Sampling the distribution of visible normals (Heitz, "Sampling the GGX Distribution of Visible
// Normals", JCGT 2018). Compared with sampling all normals by D * cos it never wastes samples on
// facets the viewer cannot see, and the weight f * cos / pdf comes out as F * G1(wi), which is at
// most 1 (no fireflies at grazing angles).
float3 sampleGlossyDirection(float alpha, float3 wo, float3 normal, float u1, float u2)
{
    // A frame (t, b, normal) around the normal (Duff et al. 2017).
    const float sign0 = normal.z >= 0.0f ? 1.0f : -1.0f;
    const float a = -1.0f / (sign0 + normal.z);
    const float c = normal.x * normal.y * a;
    const float3 t = float3(1.0f + sign0 * normal.x * normal.x * a, sign0 * c, -sign0 * normal.x);
    const float3 b = float3(c, sign0 + normal.y * normal.y * a, -normal.y);

    // wo in that frame, stretched so that the surface looks like the one with alpha = 1.
    const float3 v = normalize(float3(alpha * dot(wo, t), alpha * dot(wo, b), dot(wo, normal)));
    // A point on the projected disk of the stretched hemisphere, then lifted onto it.
    const float lengthSq = v.x * v.x + v.y * v.y;
    const float3 t1 =
        lengthSq > 0.0f ? float3(-v.y, v.x, 0.0f) / sqrt(lengthSq) : float3(1.0f, 0.0f, 0.0f);
    const float3 t2 = cross(v, t1);
    const float r = sqrt(u1);
    const float phi = u2 * 2.0f * kPi;
    const float p1 = r * cos(phi);
    float p2 = r * sin(phi);
    const float s = 0.5f * (1.0f + v.z);
    p2 = (1.0f - s) * sqrt(max(0.0f, 1.0f - p1 * p1)) + s * p2;
    const float3 stretched = p1 * t1 + p2 * t2 + sqrt(max(0.0f, 1.0f - p1 * p1 - p2 * p2)) * v;
    // Back to the real surface: unstretch, in the frame, and out to world coordinates.
    const float3 local =
        normalize(float3(alpha * stretched.x, alpha * stretched.y, max(0.0f, stretched.z)));
    const float3 h = normalize(local.x * t + local.y * b + local.z * normal);
    return normalize(2.0f * dot(wo, h) * h - wo);
}

// ---- Plastic: a diffuse base under a clear glossy coat. Not a simulation of the light bending in
// the coat: the BRDF is a sum of a white glossy lobe and a coloured diffuse lobe, and Fresnel
// shares the energy between them. See docs/techniques.md.

// Reflectance at normal incidence of a dielectric with an index of refraction of 1.5, which is
// typical for plastic: ((1.5 - 1) / (1.5 + 1))^2.
static const float kPlasticF0 = 0.04f;

// The share of light the coat reflects when it arrives at an angle with cosine `cosTheta`.
float coatFresnel(float cosTheta)
{
    return schlickFresnel(float3(kPlasticF0), cosTheta).x;
}

// The probability of sampling the glossy lobe rather than the diffuse one. It follows the Fresnel
// share, but is kept away from 0 and 1 so that neither lobe is rarely sampled (which would make
// the weight of its samples large).
float plasticGlossyChoice(float cosO)
{
    return clamp(coatFresnel(cosO), 0.25f, 0.75f);
}

float3 evalPlastic(float3 color, float roughness, float3 wi, float3 wo, float3 normal)
{
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    if (!(cosI > 0.0f && cosO > 0.0f))
        return float3(0.0f);
    const float3 coat = evalGlossy(float3(kPlasticF0), ggxAlpha(roughness), wi, wo, normal);
    // The diffuse lobe gets what the coat does not reflect, on the way in and on the way out. The
    // product is symmetric in wi and wo, so the BRDF stays reciprocal, and it never exceeds the
    // colour divided by pi.
    const float3 base = color / kPi * ((1.0f - coatFresnel(cosO)) * (1.0f - coatFresnel(cosI)));
    return coat + base;
}

float pdfPlastic(float roughness, float3 wi, float3 wo, float3 normal)
{
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    if (!(cosI > 0.0f && cosO > 0.0f))
        return 0.0f;
    const float choice = plasticGlossyChoice(cosO);
    return choice * pdfGlossy(ggxAlpha(roughness), wi, wo, normal) + (1.0f - choice) * cosI / kPi;
}

// Picks a lobe at random and samples a direction from it. The caller (sampleBsdf) evaluates the
// BRDF and the pdf of the sum of both lobes there (evalBsdf, pdfBsdf), so the estimate stays
// unbiased whichever lobe was picked.
float3 samplePlasticDirection(float roughness, float3 wo, float3 normal, float u1, float u2)
{
    const float choice = plasticGlossyChoice(dot(wo, normal));
    if (u1 < choice)
        return sampleGlossyDirection(ggxAlpha(roughness), wo, normal, u1 / choice, u2);
    return sampleDiffuseDirection(normal, (u1 - choice) / (1.0f - choice), u2);
}

// ---- The interface, by material type

public float3 evalBsdf(MaterialData material, float3 wi, float3 wo, float3 normal)
{
    const uint type = material.type;
    const float3 color = material.color;
    const float roughness = material.roughness;
    if (type == kDiffuse)
        return evalDiffuse(color, wi, normal);
    if (type == kGlossy)
        return evalGlossy(color, ggxAlpha(roughness), wi, wo, normal);
    if (type == kPlastic)
        return evalPlastic(color, roughness, wi, wo, normal);
    if (type == kStandard)
    {
        // A blend of the metal and the coated dielectric, as glTF's model defines it.
        const float m = material.metallic;
        return (1.0f - m) * evalPlastic(color, roughness, wi, wo, normal) +
               m * evalGlossy(color, ggxAlpha(roughness), wi, wo, normal);
    }
    return float3(0.0f); // a mirror: a delta lobe
}

public float pdfBsdf(MaterialData material, float3 wi, float3 wo, float3 normal)
{
    const uint type = material.type;
    const float roughness = material.roughness;
    if (type == kDiffuse)
        return pdfDiffuse(wi, normal);
    if (type == kGlossy)
        return pdfGlossy(ggxAlpha(roughness), wi, wo, normal);
    if (type == kPlastic)
        return pdfPlastic(roughness, wi, wo, normal);
    if (type == kStandard)
    {
        // The sampler picks the metal's lobe with probability `metallic`.
        const float m = material.metallic;
        return (1.0f - m) * pdfPlastic(roughness, wi, wo, normal) +
               m * pdfGlossy(ggxAlpha(roughness), wi, wo, normal);
    }
    return 0.0f;
}

public void sampleBsdf(MaterialData material, float3 wo, float3 normal, bool frontFace, float u1,
                       float u2, out float3 direction, out float3 f, out float pdf,
                       out bool isDelta)
{
    const uint type = material.type;
    const float3 color = material.color;
    const float roughness = material.roughness;
    const float ior = material.ior;
    isDelta = false;
    if (type == kMirror)
    {
        // The BSDF of a delta lobe is colour / |cos| so that f * |cos| / pdf is the colour; the
        // cosine is clamped so a grazing hit cannot give an infinite value (its |cos| factor then
        // drives the weight to zero instead of NaN).
        direction = normalize(reflect(-wo, normal));
        f = color / max(abs(dot(direction, normal)), 1e-6f);
        pdf = 1.0f;
        isDelta = true;
        return;
    }
    if (type == kDiffuse)
    {
        direction = sampleDiffuseDirection(normal, u1, u2);
        f = color / kPi;
        pdf = abs(dot(direction, normal)) / kPi;
        return;
    }
    if (type == kGlass)
    {
        // Into the glass from outside, or out of it; the normal faces the side `wo` is on.
        const float n1 = frontFace ? 1.0f : ior;
        const float n2 = frontFace ? ior : 1.0f;
        const float reflectance = fresnelDielectric(dot(wo, normal), n1, n2);
        // Refraction, with the reflectance's probability of reflecting instead. Near the critical
        // angle rounding can make refract() find total internal reflection (a zero vector) where
        // the reflectance is just below 1: reflect then too.
        const float3 refracted = refract(-wo, normal, n1 / n2);
        const bool reflects = u1 < reflectance || dot(refracted, refracted) < 0.5f;
        direction = reflects ? normalize(reflect(-wo, normal)) : normalize(refracted);
        // The weights are the reflectance and 1 - reflectance, the same as the probabilities, so
        // every sample carries the colour: f * |cos| / pdf = colour, as for the mirror.
        f = color / max(abs(dot(direction, normal)), 1e-6f);
        pdf = 1.0f;
        isDelta = true;
        return;
    }
    if (type == kThinGlass)
    {
        const float cosTheta = abs(dot(wo, normal));
        const bool reflects = u1 < thinGlassReflectance(cosTheta, ior);
        direction = reflects ? normalize(reflect(-wo, normal)) : -wo;
        f = color / max(cosTheta, 1e-6f);
        pdf = 1.0f;
        isDelta = true;
        return;
    }

    if (type == kStandard)
    {
        // The metal's lobe with probability `metallic`, otherwise the dielectric's (u1 rescaled
        // to [0, 1) for the one chosen); pdfBsdf below is the density of the two together.
        const float m = material.metallic;
        direction = u1 < m ? sampleGlossyDirection(ggxAlpha(roughness), wo, normal,
                                                   min(u1 / m, kBelowOne), u2)
                           : samplePlasticDirection(roughness, wo, normal,
                                                    min((u1 - m) / (1.0f - m), kBelowOne), u2);
    }
    else
    {
        direction = type == kGlossy
                        ? sampleGlossyDirection(ggxAlpha(roughness), wo, normal, u1, u2)
                        : samplePlasticDirection(roughness, wo, normal, u1, u2);
    }
    pdf = pdfBsdf(material, direction, wo, normal);
    if (!(pdf > 0.0f))
    {
        // A reflection that ends up below the surface carries no light: weight 0 (and a pdf of 1
        // so the path tracer does not divide by 0).
        f = float3(0.0f);
        pdf = 1.0f;
        return;
    }
    f = evalBsdf(material, direction, wo, normal);
}

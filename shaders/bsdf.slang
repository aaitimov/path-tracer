// How surfaces scatter light (reflect it, or for glass let it through), per material type, written
// once in Slang for CPU and GPU. The C++ entry points are in shaders/cpu.slang (src/shaders.cpp
// wraps them). The interface and its conventions are documented in src/bsdf.h: wo and wi are unit
// vectors away from the surface, and `normal` is the unit normal on the side the ray arrived from.
module bsdf;

import ggx_albedo;

// Must match Material::Type in src/material.h (checked in src/shaders.cpp).
public static const uint kStandard = 0u;  // glTF's metallic-roughness: see Material::standard
public static const uint kGlass = 1u;
public static const uint kThinGlass = 2u; // a window pane: see Material::thinGlass

// A material, as the scene's materials array holds it (Material in src/material.h has the same
// layout). The BSDF functions take it whole, so a new field needs no new parameters.
__extern_cpp public struct MaterialData
{
    public float3 color;
    public uint type;       // kStandard, kGlass or kThinGlass
    public float3 emission; // black unless the material emits
    public float roughness; // standard
    public float ior;       // glass and thin glass
    public uint texture;    // multiplies color (kNoTexture for none); never on glass
    public float metallic;  // standard: 0 is a coated dielectric, 1 a metal, between them a blend
    public uint metallicRoughness; // standard: a texture whose blue and green multiply metallic
                                   // and roughness (kNoTexture for none)
    public uint normalMap;   // tilts the shading normal (kNoTexture for none): see normalMapped
    public float normalScale; // how far: scales the map's tilt (glTF's normalTexture.scale)
    public uint emissiveMap;  // multiplies emission (kNoTexture for none): sRGB colour
    public float specular;    // standard: scales the dielectric's coat (KHR_materials_specular)
    public float3 transmissionColor; // standard: the colour of the light diffusely let through
    public float transmission; // standard: the share of the dielectric's diffuse light let through
                               // to the other side instead of reflected
                               // (KHR_materials_diffuse_transmission)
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

// ---- Diffuse (Lambertian): the dielectric's base

float3 sampleDiffuseDirection(float3 normal, float u1, float u2)
{
    return normalize(toWorld(cosineWeightedHemisphere(u1, u2), normal));
}

// ---- GGX: a microfacet BRDF with the GGX distribution (Walter et al. 2007), the metal, whose
// reflectance at normal incidence is the colour. See docs/techniques.md. The lobe takes its
// reflectance f0 and its width alpha directly, so that the dielectric can use it as a white coat.

// The roughness a user gives (perceptual, 0 to 1) is squared to get the width alpha of the
// distribution; a floor keeps a nearly-mirror surface from producing enormous pdfs.
static const float kMinGgxAlpha = 1e-3f;

float ggxAlpha(float roughness)
{
    return max(roughness * roughness, kMinGgxAlpha);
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

float3 evalGgx(float3 f0, float alpha, float3 wi, float3 wo, float3 normal)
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

// The density with which sampleGgxDirection picks wi. It picks a half vector h among the
// microfacet normals that are visible from wo (density G1(wo) * max(0, wo . h) * D(h) / cos(wo),
// Heitz 2018) and reflects wo about it; the change of variables from h to wi divides by
// 4 * (wo . h), which leaves G1(wo) * D(h) / (4 * cos(wo)).
float pdfGgx(float alpha, float3 wi, float3 wo, float3 normal)
{
    const float cosO = dot(wo, normal);
    if (!(dot(wi, normal) > 0.0f && cosO > 0.0f))
        return 0.0f;
    const float3 h = normalize(wi + wo);
    return smithG1(cosO, alpha) * ggxD(dot(normal, h), alpha) / (4.0f * cosO);
}

// ---- Multiple scattering (Kulla and Conty, "Revisiting Physically Based Shading at Imageworks",
// SIGGRAPH 2017). evalGgx is light that bounces once off the microfacets; light that bounces
// between them is lost, up to 69% for a rough metal. The lobe below gives it back: with a Fresnel
// term of 1 the two together reflect all the light at every angle. It is reciprocal:
// (1 - E(wi)) (1 - E(wo)) / (pi (1 - Eavg)), with E the share evalGgx reflects and 1 - Eavg the
// share it loses on average (shaders/ggx_albedo.slang, from scripts/make_ggx_albedo.py), times a
// colour for the Fresnel term over the bounces. The tables are interpolated linearly, between
// roughnesses too, the same way for E and for the loss, so the lobe stays consistent with them.

// Where `roughness` falls between the tables' rows: the row below and the weight of the one above.
void ggxRow(float roughness, out uint row, out float weight)
{
    const float y = clamp(roughness, 0.0f, 1.0f) * float(kGgxAlbedoRoughnesses - 1u);
    row = min(uint(y), kGgxAlbedoRoughnesses - 2u);
    weight = y - float(row);
}

// E(cosTheta) in one row of the table.
float ggxAlbedoInRow(uint row, float cosTheta)
{
    const float x = clamp(cosTheta, 0.0f, 1.0f) * float(kGgxAlbedoCosines - 1u);
    const uint column = min(uint(x), kGgxAlbedoCosines - 2u);
    const uint i = row * kGgxAlbedoCosines + column;
    return lerp(kGgxAlbedo[i], kGgxAlbedo[i + 1u], x - float(column));
}

// E(cosTheta, roughness).
float ggxAlbedo(float cosTheta, float roughness)
{
    uint row;
    float weight;
    ggxRow(roughness, row, weight);
    return lerp(ggxAlbedoInRow(row, cosTheta), ggxAlbedoInRow(row + 1u, cosTheta), weight);
}

// 1 - Eavg in one row: twice the integral of (1 - E) * cos over the hemisphere's cosines.
float ggxLossInRow(uint row)
{
    return 2.0f * kGgxLoss[row * kGgxAlbedoCosines + kGgxAlbedoCosines - 1u];
}

// 1 - Eavg(roughness).
float ggxLoss(float roughness)
{
    uint row;
    float weight;
    ggxRow(roughness, row, weight);
    return lerp(ggxLossInRow(row), ggxLossInRow(row + 1u), weight);
}

// Below this loss the lobe is left out: it would add less than 0.01% (and divide 0 by 0).
static const float kMinGgxLoss = 1e-4f;

// The multiple-scattering lobe of a metal of colour `f0`.
float3 evalGgxMultiple(float3 f0, float roughness, float3 wi, float3 wo, float3 normal)
{
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    const float loss = ggxLoss(roughness);
    if (!(cosI > 0.0f && cosO > 0.0f) || !(loss > kMinGgxLoss))
        return float3(0.0f);
    // The Fresnel term averaged over the hemisphere (Schlick's, exactly: f0 + (1 - f0) / 21), and
    // what it leaves of the light after the bounces between facets (a geometric series): white
    // for a white metal, darker and more saturated than f0 for a coloured one.
    const float3 fresnel = f0 + (float3(1.0f) - f0) / 21.0f;
    const float3 colour = fresnel * fresnel * (1.0f - loss) / (float3(1.0f) - fresnel * loss);
    return colour * ((1.0f - ggxAlbedo(cosI, roughness)) * (1.0f - ggxAlbedo(cosO, roughness)) /
                     (kPi * loss));
}

// The density with which sampleGgxMultiple picks wi: the lobe's shape, (1 - E(wi)) * cos / (pi *
// (1 - Eavg)), so that its samples all weigh the same.
float pdfGgxMultiple(float roughness, float3 wi, float3 normal)
{
    const float cosI = dot(wi, normal);
    const float loss = ggxLoss(roughness);
    if (!(cosI > 0.0f) || !(loss > kMinGgxLoss))
        return 0.0f;
    return (1.0f - ggxAlbedo(cosI, roughness)) * cosI / (kPi * loss);
}

// A direction with density pdfGgxMultiple. The interpolated shape is a blend of two rows' shapes,
// so u3 picks one of the rows, in proportion to its weight times its loss; u1 then picks the
// cosine by inverting that row's running integral L (exactly: between two grid points, where
// 1 - E is linear, L is a cubic in the cosine, solved with Newton's method); u2 picks the angle
// around the normal.
float3 sampleGgxMultiple(float roughness, float3 normal, float u1, float u2, float u3)
{
    uint row;
    float weight;
    ggxRow(roughness, row, weight);
    const float below = (1.0f - weight) * ggxLossInRow(row);
    const float above = weight * ggxLossInRow(row + 1u);
    if (u3 * (below + above) >= below)
        row += 1u;
    const uint first = row * kGgxAlbedoCosines;
    const float target = u1 * kGgxLoss[first + kGgxAlbedoCosines - 1u];
    // The last grid point whose L is at most the target (a binary search; L only grows).
    uint low = 0u;
    uint high = kGgxAlbedoCosines - 1u;
    while (high - low > 1u)
    {
        const uint middle = (low + high) / 2u;
        if (kGgxLoss[first + middle] <= target)
            low = middle;
        else
            high = middle;
    }
    // On [a, a + step], 1 - E = l0 + slope * (c - a), so L(c) - L(a) = the integral of
    // (l0 + slope * (s - a)) * s from a to c.
    const float step = 1.0f / float(kGgxAlbedoCosines - 1u);
    const float a = float(low) * step;
    const float l0 = 1.0f - kGgxAlbedo[first + low];
    const float slope = (kGgxAlbedo[first + low] - kGgxAlbedo[first + low + 1u]) / step;
    const float rest = target - kGgxLoss[first + low];
    const float segment = kGgxLoss[first + low + 1u] - kGgxLoss[first + low];
    float c = a + step * (segment > 0.0f ? clamp(rest / segment, 0.0f, 1.0f) : 0.5f);
    for (uint i = 0u; i < 6u; ++i)
    {
        const float k = l0 - slope * a;
        const float value = k * (c * c - a * a) / 2.0f + slope * (c * c * c - a * a * a) / 3.0f;
        const float density = (k + slope * c) * c;
        if (density > 0.0f)
            c = clamp(c - (value - rest) / density, a, a + step);
    }
    c = max(c, 1e-6f); // not in the tangent plane, where the pdf is 0
    const float sine = sqrt(max(0.0f, 1.0f - c * c));
    const float phi = u2 * 2.0f * kPi;
    return toWorld(float3(sine * cos(phi), c, sine * sin(phi)), normal);
}

// The probability that a metal samples the multiple-scattering lobe rather than evalGgx's. Each
// lobe's samples weigh at most (its share of the light) / (its probability), so this follows the
// share of the multiple-scattering lobe, 1 - E(wo), but stops at 1/2: then no sample weighs more
// than 2, even at grazing angles, where a smooth metal's E is small.
float ggxMultipleChoice(float cosO, float roughness)
{
    if (!(cosO > 0.0f) || !(ggxLoss(roughness) > kMinGgxLoss))
        return 0.0f;
    return clamp(1.0f - ggxAlbedo(cosO, roughness), 0.0f, 0.5f);
}

// The metal: the GGX lobe and the multiple-scattering one.
float3 evalMetal(float3 f0, float roughness, float3 wi, float3 wo, float3 normal)
{
    return evalGgx(f0, ggxAlpha(roughness), wi, wo, normal) +
           evalGgxMultiple(f0, roughness, wi, wo, normal);
}

float pdfMetal(float roughness, float3 wi, float3 wo, float3 normal)
{
    const float choice = ggxMultipleChoice(dot(wo, normal), roughness);
    return (1.0f - choice) * pdfGgx(ggxAlpha(roughness), wi, wo, normal) +
           choice * pdfGgxMultiple(roughness, wi, normal);
}

// Sampling the distribution of visible normals (Heitz, "Sampling the GGX Distribution of Visible
// Normals", JCGT 2018): sampleGgxNormal picks the microfacet normal. Compared with sampling all normals by D * cos it never wastes samples on
// facets the viewer cannot see, and the weight f * cos / pdf comes out as F * G1(wi), which is at
// most 1 (no fireflies at grazing angles).
float3 sampleGgxNormal(float alpha, float3 wo, float3 normal, float u1, float u2)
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
    return normalize(local.x * t + local.y * b + local.z * normal);
}

// A reflection direction: wo reflected about a visible microfacet normal from sampleGgxNormal.
float3 sampleGgxDirection(float alpha, float3 wo, float3 normal, float u1, float u2)
{
    const float3 h = sampleGgxNormal(alpha, wo, normal, u1, u2);
    return normalize(2.0f * dot(wo, h) * h - wo);
}

// ---- The dielectric: a diffuse base under a clear coat (plastic, paint, wood, stone). Not a
// simulation of the light bending in the coat: the BRDF is a sum of a white GGX lobe and a
// coloured diffuse lobe, and Fresnel shares the energy between them. See docs/techniques.md.
// `specular` (glTF's KHR_materials_specular factor, in [0, 1]) scales the coat's Fresnel term; at 0
// there is no coat, and the surface is purely diffuse (Lambertian).
// `transmission` (glTF's KHR_materials_diffuse_transmission factor, in [0, 1]) is the share of the
// diffuse light that goes through to the other side instead (a lampshade, paper, a leaf): a
// Lambertian lobe on the far side, of colour `transmissionColor`. The surface is thin: the light
// leaves from the same point on the other side.

// Reflectance at normal incidence of a dielectric with an index of refraction of 1.5, which is
// typical: ((1.5 - 1) / (1.5 + 1))^2.
static const float kDielectricF0 = 0.04f;

// The share of the light arriving at cosine `cosTheta` that the coat reflects: its lobe's albedo E
// (the GGX lobe with Schlick's Fresnel, kCoatAlbedo), times `specular`.
float coatAlbedo(float cosTheta, float roughness, float specular)
{
    uint row;
    float weight;
    ggxRow(roughness, row, weight);
    const float x = clamp(cosTheta, 0.0f, 1.0f) * float(kGgxAlbedoCosines - 1u);
    const uint column = min(uint(x), kGgxAlbedoCosines - 2u);
    const uint i = row * kGgxAlbedoCosines + column;
    const float t = x - float(column);
    const float below = lerp(kCoatAlbedo[i], kCoatAlbedo[i + 1u], t);
    const uint j = i + kGgxAlbedoCosines;
    const float above = lerp(kCoatAlbedo[j], kCoatAlbedo[j + 1u], t);
    return specular * lerp(below, above, weight);
}

// What the coat leaves to the diffuse lobes between directions with cosines cosI and cosO: the
// light it does not reflect on the way in, times what it does not reflect on the way out, divided
// by the mean of the former over the hemisphere (Kulla and Conty 2017). Symmetric, so the BRDF
// stays reciprocal; and the base's lobe then reflects, of a white base, exactly the light the coat
// does not, so a white coated surface keeps all the light (also the light a rough coat's single
// bounce loses).
float coatThrough(float cosI, float cosO, float roughness, float specular)
{
    if (!(specular > 0.0f))
        return 1.0f;
    uint row;
    float weight;
    ggxRow(roughness, row, weight);
    const float average = specular * lerp(kCoatAverage[row], kCoatAverage[row + 1u], weight);
    return (1.0f - coatAlbedo(cosI, roughness, specular)) *
           (1.0f - coatAlbedo(cosO, roughness, specular)) / (1.0f - average);
}

// The probability of sampling the coat rather than the base. It follows the Fresnel share, but is
// kept away from 0 and 1 so that neither lobe is rarely sampled (which would make the weight of
// its samples large); scaled by `specular`, so that without a coat it is 0.
float coatChoice(float cosO, float specular)
{
    return specular * clamp(schlickFresnel(float3(kDielectricF0), cosO).x, 0.25f, 0.75f);
}

float3 evalDielectric(MaterialData material, float3 wi, float3 wo, float3 normal)
{
    const float3 color = material.color;
    const float roughness = material.roughness;
    const float specular = material.specular;
    const float transmission = material.transmission;
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    if (!(cosO > 0.0f))
        return float3(0.0f);
    if (cosI < 0.0f)
    {
        // Through to the other side: what the coat lets in on this side and out on the other.
        if (!(transmission > 0.0f))
            return float3(0.0f);
        return transmission * material.transmissionColor / kPi *
               coatThrough(-cosI, cosO, roughness, specular);
    }
    if (!(cosI > 0.0f))
        return float3(0.0f);
    if (!(specular > 0.0f))
        return (1.0f - transmission) * color / kPi; // no coat: Lambertian
    // The diffuse lobe gets what the coat does not reflect, on the way in and on the way out.
    const float3 base =
        (1.0f - transmission) * color / kPi * coatThrough(cosI, cosO, roughness, specular);
    return specular * evalGgx(float3(kDielectricF0), ggxAlpha(roughness), wi, wo, normal) + base;
}

float pdfDielectric(MaterialData material, float3 wi, float3 wo, float3 normal)
{
    const float specular = material.specular;
    const float transmission = material.transmission;
    const float cosI = dot(wi, normal);
    const float cosO = dot(wo, normal);
    if (!(cosO > 0.0f))
        return 0.0f;
    const float choice = specular > 0.0f ? coatChoice(cosO, specular) : 0.0f;
    // The diffuse light goes through with probability `transmission`.
    if (cosI < 0.0f)
        return (1.0f - choice) * transmission * -cosI / kPi;
    if (!(cosI > 0.0f))
        return 0.0f;
    const float diffuse = (1.0f - choice) * (1.0f - transmission) * cosI / kPi;
    if (!(choice > 0.0f))
        return diffuse; // no coat: only the diffuse lobes
    return choice * pdfGgx(ggxAlpha(material.roughness), wi, wo, normal) + diffuse;
}

// Picks a lobe at random and samples a direction from it. The caller (sampleBsdf) evaluates the
// BRDF and the pdf of the sum of both lobes there (evalBsdf, pdfBsdf), so the estimate stays
// unbiased whichever lobe was picked.
// `through` tells whether the lobe picked goes to the other side (diffuse transmission).
float3 sampleDielectricDirection(MaterialData material, float3 wo, float3 normal, float u1, float u2,
                                 out bool through)
{
    through = false;
    const float specular = material.specular;
    const float choice = specular > 0.0f ? coatChoice(dot(wo, normal), specular) : 0.0f;
    if (u1 < choice)
        return sampleGgxDirection(ggxAlpha(material.roughness), wo, normal, u1 / choice, u2);
    // A diffuse lobe: through to the other side with probability `transmission`, else reflected.
    const float v = min((u1 - choice) / (1.0f - choice), kBelowOne);
    const float transmission = material.transmission;
    through = v < transmission;
    if (through)
        return sampleDiffuseDirection(-normal, min(v / transmission, kBelowOne), u2);
    return sampleDiffuseDirection(normal, min((v - transmission) / (1.0f - transmission), kBelowOne),
                                  u2);
}

// ---- Rough glass: a GGX microsurface that reflects or refracts at each microfacet (Walter et al.,
// "Microfacet Models for Refraction through Rough Surfaces", 2007; PBRT's DielectricBxDF). Glass
// whose roughness is at ggxAlpha's floor or below is smooth glass, sampled as delta lobes instead.
// As for smooth glass, radiance is not scaled by the squared ratio of the indices when it crosses
// the surface: entering and leaving cancel, and no light sits inside glass here.

public bool isRoughGlass(MaterialData material)
{
    return material.type == kGlass && material.roughness * material.roughness > kMinGgxAlpha;
}

// The indices of refraction on the side of wo (n1) and on the other side (n2).
float2 glassIndices(MaterialData material, bool frontFace)
{
    return frontFace ? float2(1.0f, material.ior) : float2(material.ior, 1.0f);
}

// The density with which sampleGgxNormal picks the microfacet normal h, seen from wo.
float pdfVisibleNormal(float alpha, float3 h, float3 wo, float3 normal)
{
    const float cosO = dot(wo, normal);
    return smithG1(cosO, alpha) * max(0.0f, dot(wo, h)) * ggxD(dot(normal, h), alpha) / cosO;
}

// The microfacet normal that takes wo to wi (reflecting, or refracting into the index ratio
// `eta` = n2 / n1), on the normal's side; zero if there is none.
float3 roughGlassNormal(float3 wi, float3 wo, float3 normal, float eta)
{
    float3 h = wi * eta + wo;
    if (!(dot(h, h) > 0.0f))
        return float3(0.0f);
    h = normalize(h);
    return dot(h, normal) < 0.0f ? -h : h;
}

// One row of kGlassAlbedo, at cosTheta: `row` counts rows of kGlassAlbedoCosines from the start.
float glassAlbedoInRow(uint row, float cosTheta)
{
    const float x = clamp(cosTheta, 0.0f, 1.0f) * float(kGlassAlbedoCosines - 1u);
    const uint column = min(uint(x), kGlassAlbedoCosines - 2u);
    const uint i = row * kGlassAlbedoCosines + column;
    return lerp(kGlassAlbedo[i], kGlassAlbedo[i + 1u], x - float(column));
}

// The share of the light leaving at cosine `cosO` that rough glass's single-bounce lobes reflect
// and let through together (kGlassAlbedo, interpolated in the roughness and the index too), from
// outside the glass or from inside it.
float glassAlbedo(float cosO, float roughness, float ior, bool inside)
{
    const float z = (clamp(ior, kGlassAlbedoMinIor, kGlassAlbedoMaxIor) - kGlassAlbedoMinIor) /
                    (kGlassAlbedoMaxIor - kGlassAlbedoMinIor) * float(kGlassAlbedoIors - 1u);
    const uint k = min(uint(z), kGlassAlbedoIors - 2u);
    const float y = clamp(roughness, 0.0f, 1.0f) * float(kGlassAlbedoRoughnesses - 1u);
    const uint r = min(uint(y), kGlassAlbedoRoughnesses - 2u);
    const uint row = ((inside ? kGlassAlbedoIors : 0u) + k) * kGlassAlbedoRoughnesses + r;
    const uint next = row + kGlassAlbedoRoughnesses; // the next index
    const float wy = y - float(r);
    const float atK = lerp(glassAlbedoInRow(row, cosO), glassAlbedoInRow(row + 1u, cosO), wy);
    const float atNext =
        lerp(glassAlbedoInRow(next, cosO), glassAlbedoInRow(next + 1u, cosO), wy);
    return lerp(atK, atNext, z - float(k));
}

// Rough glass's lobes are scaled by 1 / glassAlbedo, so that they give back the light lost between
// microfacets (Turquin 2019); by at most this much, so that at grazing angles, where little gets
// past the facets' masking, sample weights stay small (a little light is still lost there).
static const float kMaxGlassScale = 4.0f;

// evalBsdf and pdfBsdf for rough glass together: f, and the density with which sampleRoughGlass
// picks wi. f is the single-bounce lobes scaled by 1 / E(wo) (glassAlbedo), so that with colour 1
// they keep all the light that arrives along wo; not exactly reciprocal (the scale depends on wo
// only), which a path tracer that only follows paths from the camera does not mind.
void evalRoughGlass(MaterialData material, float3 wi, float3 wo, float3 normal, bool frontFace,
                    out float3 f, out float pdf)
{
    f = float3(0.0f);
    pdf = 0.0f;
    const float cosO = dot(wo, normal);
    const float cosI = dot(wi, normal);
    if (!(cosO > 0.0f) || cosI == 0.0f)
        return;
    const float2 n = glassIndices(material, frontFace);
    const bool reflects = cosI > 0.0f;
    const float eta = reflects ? 1.0f : n.y / n.x;
    const float3 h = roughGlassNormal(wi, wo, normal, eta);
    // Microfacets seen from behind by either direction take part in neither.
    if (!(dot(h, wo) > 0.0f) || !(dot(h, wi) * cosI > 0.0f))
        return;
    const float alpha = ggxAlpha(material.roughness);
    const float reflectance = fresnelDielectric(dot(wo, h), n.x, n.y);
    const float3 color =
        material.color *
        min(1.0f / glassAlbedo(cosO, material.roughness, material.ior, !frontFace), kMaxGlassScale);
    const float d = ggxD(dot(normal, h), alpha);
    const float g = smithG1(cosO, alpha) * smithG1(abs(cosI), alpha);
    const float visible = pdfVisibleNormal(alpha, h, wo, normal);
    if (reflects)
    {
        f = color * (reflectance * d * g / (4.0f * cosI * cosO));
        pdf = reflectance * visible / (4.0f * dot(wo, h));
        return;
    }
    // Refraction: the change of variables from h to wi (Walter et al., equation 17).
    const float denominator = dot(wi, h) + dot(wo, h) / eta;
    const float transmittance = 1.0f - reflectance;
    f = color * (transmittance * d * g *
                          abs(dot(wi, h) * dot(wo, h) / (cosI * cosO * denominator * denominator)));
    pdf = transmittance * visible * abs(dot(wi, h)) / (denominator * denominator);
}

// Picks a visible microfacet normal with u1 and u2, then reflects about it with the probability of
// its Fresnel reflectance, chosen by u3, and otherwise refracts through it.
void sampleRoughGlass(MaterialData material, float3 wo, float3 normal, bool frontFace, float u1,
                      float u2, float u3, out float3 direction, out float3 f, out float pdf)
{
    const float2 n = glassIndices(material, frontFace);
    const float3 h = sampleGgxNormal(ggxAlpha(material.roughness), wo, normal, u1, u2);
    const float reflectance = fresnelDielectric(dot(wo, h), n.x, n.y);
    const float3 refracted = refract(-wo, h, n.x / n.y);
    const bool reflects = u3 < reflectance || dot(refracted, refracted) < 0.5f;
    direction = reflects ? normalize(reflect(-wo, h)) : normalize(refracted);
    // A reflection off a steep microfacet can point below the surface, and a refraction above it.
    // Neither carries light (evalRoughGlass would take them for the other lobe, which they are not
    // samples of).
    const bool above = dot(direction, normal) > 0.0f;
    if (above == reflects)
        evalRoughGlass(material, direction, wo, normal, frontFace, f, pdf);
    else
        pdf = 0.0f;
    if (!(pdf > 0.0f))
    {
        f = float3(0.0f);
        pdf = 1.0f;
    }
}

// ---- The interface, by material type

// A metal so smooth that it reflects like a mirror: metallic 1, and a roughness whose lobe is the
// narrowest there is (ggxAlpha's floor, reached at roughness 0.0316 and below). The path tracer
// samples only point lights and suns at it, and the denoiser's features look through it
// (stepPath and pixelFeatures in path.slang).
public bool isMirrorLike(MaterialData material)
{
    return material.type == kStandard && material.metallic >= 1.0f &&
           material.roughness * material.roughness <= kMinGgxAlpha;
}

// The standard material: a blend of the metal and the coated dielectric by `metallic`, as glTF's
// model defines it. A lobe with no weight is not evaluated (a matt wall pays for no coat or metal).
// `frontFace` (the ray arrived from the side the surface faces) tells rough glass which side is
// inside; the other materials ignore it.
public float3 evalBsdf(MaterialData material, float3 wi, float3 wo, float3 normal, bool frontFace)
{
    if (isRoughGlass(material))
    {
        float3 f;
        float pdf;
        evalRoughGlass(material, wi, wo, normal, frontFace, f, pdf);
        return f;
    }
    if (material.type != kStandard)
        return float3(0.0f); // smooth glass and thin glass: delta lobes only
    const float m = material.metallic;
    float3 result = float3(0.0f);
    if (m < 1.0f)
        result = (1.0f - m) * evalDielectric(material, wi, wo, normal);
    if (m > 0.0f)
        result += m * evalMetal(material.color, material.roughness, wi, wo, normal);
    return result;
}

public float pdfBsdf(MaterialData material, float3 wi, float3 wo, float3 normal, bool frontFace)
{
    if (isRoughGlass(material))
    {
        float3 f;
        float pdf;
        evalRoughGlass(material, wi, wo, normal, frontFace, f, pdf);
        return pdf;
    }
    if (material.type != kStandard)
        return 0.0f;
    // The sampler picks the metal's lobe with probability `metallic`.
    const float m = material.metallic;
    float result = 0.0f;
    if (m < 1.0f)
        result = (1.0f - m) * pdfDielectric(material, wi, wo, normal);
    if (m > 0.0f)
        result += m * pdfMetal(material.roughness, wi, wo, normal);
    return result;
}

// u1 and u2 pick a direction; u3 is a third number: rough glass chooses with it between reflecting
// and refracting once the microfacet is picked (smooth glass chooses with u1), and a metal's
// multiple-scattering lobe picks a row of its table.
public void sampleBsdf(MaterialData material, float3 wo, float3 normal, bool frontFace, float u1,
                       float u2, float u3, out float3 direction, out float3 f, out float pdf,
                       out bool isDelta)
{
    const uint type = material.type;
    const float3 color = material.color;
    const float roughness = material.roughness;
    const float ior = material.ior;
    isDelta = false;
    if (isRoughGlass(material))
    {
        sampleRoughGlass(material, wo, normal, frontFace, u1, u2, u3, direction, f, pdf);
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
        // every sample carries the colour: f * |cos| / pdf = colour. (A delta lobe's BSDF is
        // colour / |cos|; the cosine is clamped so a grazing hit cannot give an infinite value.)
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

    // The standard material. A matt one (no metal, no coat, nothing let through) is Lambertian: its sample, BSDF and
    // pdf directly, as they are cheap (pdfBsdf and evalBsdf below give the same).
    const float m = material.metallic;
    if (!(m > 0.0f) && !(material.specular > 0.0f) && !(material.transmission > 0.0f))
    {
        direction = sampleDiffuseDirection(normal, u1, u2);
        const float cosI = dot(direction, normal);
        if (!(cosI > 0.0f && dot(wo, normal) > 0.0f))
        {
            f = float3(0.0f);
            pdf = 1.0f;
            return;
        }
        f = color / kPi;
        pdf = cosI / kPi;
        return;
    }
    // Otherwise the metal's lobe with probability `metallic`, else the dielectric's (u1 rescaled
    // to [0, 1) for the one chosen); pdfBsdf below is the density of the two together.
    bool through = false;
    if (u1 < m)
    {
        // The metal: its multiple-scattering lobe with probability `choice` (which picks one of
        // two rows of its table with u3),
        // else the GGX lobe, u rescaled again for the one chosen.
        const float u = min(u1 / m, kBelowOne);
        const float choice = ggxMultipleChoice(dot(wo, normal), roughness);
        direction = u < choice
                        ? sampleGgxMultiple(roughness, normal, min(u / choice, kBelowOne), u2, u3)
                        : sampleGgxDirection(ggxAlpha(roughness), wo, normal,
                                             min((u - choice) / (1.0f - choice), kBelowOne), u2);
    }
    else
    {
        direction = sampleDielectricDirection(material, wo, normal,
                                              min((u1 - m) / (1.0f - m), kBelowOne), u2, through);
    }
    pdf = pdfBsdf(material, direction, wo, normal, frontFace);
    if (!(pdf > 0.0f) || (dot(direction, normal) < 0.0f) != through)
    {
        // A reflection that ends up below the surface carries no light: weight 0 (and a pdf of 1
        // so the path tracer does not divide by 0). So does one below a surface that lets light
        // through: pdfBsdf there is the density of the transmission alone, which the reflection's
        // stray samples would add to.
        f = float3(0.0f);
        pdf = 1.0f;
        return;
    }
    f = evalBsdf(material, direction, wo, normal, frontFace);
}

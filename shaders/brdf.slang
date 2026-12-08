// TRIAL: the diffuse and glossy BRDFs of src/brdf.cpp, written once in Slang for CPU and GPU.
// Conventions as in src/brdf.h: wo and wi are unit vectors away from the surface, `normal` faces
// the ray.

static const float kPi = 3.14159265358979323846f;
static const float kBelowOne = 0.99999994f; // the largest float below 1

float3 cosineWeightedHemisphereSample(float u1, float u2)
{
    u1 = min(u1, kBelowOne);
    const float r = sqrt(u1);
    const float theta = u2 * 2.0f * kPi;
    return float3(r * cos(theta), sqrt(1.0f - u1), r * sin(theta));
}

float3 sampleToWorldCoordinates(float3 s, float3 normal)
{
    float3 zAxis;
    if (abs(normal.x) > abs(normal.y))
        zAxis = float3(normal.z, 0.0f, -normal.x) / sqrt(normal.x * normal.x + normal.z * normal.z);
    else
        zAxis = float3(0.0f, -normal.z, normal.y) / sqrt(normal.y * normal.y + normal.z * normal.z);
    const float3 xAxis = cross(normal, zAxis);
    return xAxis * s.x + normal * s.y + zAxis * s.z;
}

float ggxAlpha(float roughness)
{
    return max(roughness * roughness, 1e-3f);
}

float ggxD(float cosH, float alpha)
{
    const float a2 = alpha * alpha;
    const float d = cosH * cosH * (a2 - 1.0f) + 1.0f;
    return a2 / (kPi * d * d);
}

float smithG1(float cosV, float alpha)
{
    const float a2 = alpha * alpha;
    return 2.0f * cosV / (cosV + sqrt(a2 + (1.0f - a2) * cosV * cosV));
}

float3 schlickFresnel(float3 f0, float cosTheta)
{
    const float m = 1.0f - clamp(cosTheta, 0.0f, 1.0f);
    const float m5 = m * m * m * m * m;
    return f0 + (float3(1.0f) - f0) * m5;
}

export __extern_cpp float3 slangEvalDiffuse(float3 color, float3 wi, float3 normal)
{
    return dot(wi, normal) > 0.0f ? color / kPi : float3(0.0f);
}

export __extern_cpp float slangPdfDiffuse(float3 wi, float3 normal)
{
    return max(dot(wi, normal), 0.0f) / kPi;
}

export __extern_cpp float3 slangSampleDiffuse(float3 normal, float u1, float u2)
{
    return normalize(sampleToWorldCoordinates(cosineWeightedHemisphereSample(u1, u2), normal));
}

export __extern_cpp float3 slangEvalGlossy(float3 f0, float alpha, float3 wi, float3 wo, float3 normal)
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

export __extern_cpp float slangPdfGlossy(float alpha, float3 wi, float3 wo, float3 normal)
{
    const float cosO = dot(wo, normal);
    if (!(dot(wi, normal) > 0.0f && cosO > 0.0f))
        return 0.0f;
    const float3 h = normalize(wi + wo);
    return smithG1(cosO, alpha) * ggxD(dot(normal, h), alpha) / (4.0f * cosO);
}

// The bounce direction: a visible-normal sample (Heitz 2018), reflected.
export __extern_cpp float3 slangSampleGlossy(float alpha, float3 wo, float3 normal, float u1, float u2)
{
    // A frame (t, b, normal) around the normal (Duff et al. 2017).
    const float s0 = normal.z >= 0.0f ? 1.0f : -1.0f;
    const float a = -1.0f / (s0 + normal.z);
    const float c = normal.x * normal.y * a;
    const float3 t = float3(1.0f + s0 * normal.x * normal.x * a, s0 * c, -s0 * normal.x);
    const float3 b = float3(c, s0 + normal.y * normal.y * a, -normal.y);

    const float3 v = normalize(float3(alpha * dot(wo, t), alpha * dot(wo, b), dot(wo, normal)));
    const float lengthSq = v.x * v.x + v.y * v.y;
    const float3 t1 = lengthSq > 0.0f ? float3(-v.y, v.x, 0.0f) / sqrt(lengthSq) : float3(1.0f, 0.0f, 0.0f);
    const float3 t2 = cross(v, t1);
    const float r = sqrt(u1);
    const float phi = u2 * 2.0f * kPi;
    const float p1 = r * cos(phi);
    float p2 = r * sin(phi);
    const float s = 0.5f * (1.0f + v.z);
    p2 = (1.0f - s) * sqrt(max(0.0f, 1.0f - p1 * p1)) + s * p2;
    const float3 stretched = p1 * t1 + p2 * t2 + sqrt(max(0.0f, 1.0f - p1 * p1 - p2 * p2)) * v;
    const float3 local = normalize(float3(alpha * stretched.x, alpha * stretched.y, max(0.0f, stretched.z)));
    const float3 h = normalize(local.x * t + local.y * b + local.z * normal);
    return normalize(2.0f * dot(wo, h) * h - wo);
}

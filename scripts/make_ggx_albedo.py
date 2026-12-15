#!/usr/bin/env python3
"""Generates shaders/ggx_albedo.slang: how much light the GGX lobe reflects, for the energy
compensation of rough metals (Kulla and Conty, "Revisiting Physically Based Shading at
Imageworks", SIGGRAPH 2017; docs/techniques.md).

Usage: scripts/make_ggx_albedo.py shaders/ggx_albedo.slang

The GGX lobe in shaders/bsdf.slang (evalGgx) models light that bounces once off the microfacets, so
it reflects less than all the light even with a Fresnel term of 1: E(cos, roughness) is the share
it reflects for light leaving at cosine `cos` to the normal. This script computes E with the same
formulas as the shader (ggxAlpha, smithG1, and sampling the visible normals, sampleGgxNormal),
whose weight f * cos / pdf is G1(wi), on a grid of ROUGHNESSES x COSINES from 0 to 1
(the shader interpolates linearly between them).

For the multiple-scattering lobe, whose shape is (1 - E(cos)) * cos, it also writes per roughness
the running integral L(c) = integral of (1 - E(cos)) * cos over cos in [0, c], computed exactly for
the interpolated E. The shader samples the lobe by inverting it, and 2 * L(1) = 1 - Eavg is the
share of the light the GGX lobe loses, averaged over the hemisphere by the cosine. Computed from the
same interpolated E, the two lobes add up to 1 (with a Fresnel term of 1) as closely as the
interpolation in roughness allows.

The coat of the dielectric (a white GGX lobe with Schlick's Fresnel, f0 = 0.04) gets its E and the
mean Eavg over the hemisphere, so that its diffuse base gets the light the coat does not reflect
(Kulla and Conty's energy-conserving layering). Rough glass gets E (reflected and refracted
together) per index of refraction and side, by which the shader divides its lobes (albedo scaling;
Turquin, "Practical multiple scattering compensation for microfacet models", 2019). Plain Python,
no packages; it takes a few minutes.
"""

import math
import sys

# Grid points: roughnesses at i / (ROUGHNESSES - 1), cosines at j / (COSINES - 1). E bends more
# along the roughness, and the shader's compensation is off by the interpolation's error there.
ROUGHNESSES = 64
COSINES = 32
MIN_COS = 1e-4  # the cosine used for the grid point at 0, where wo lies in the surface
STRATA = 96  # STRATA^2 stratified samples per grid point
MIN_ALPHA = 1e-3  # kMinGgxAlpha in shaders/bsdf.slang
COAT_F0 = 0.04  # kDielectricF0 in shaders/bsdf.slang
# Rough glass: roughnesses and cosines as above but fewer (the scaling is an approximation anyway,
# and the table has a dimension more), and indices of refraction from MIN_IOR to MAX_IOR (most
# glasses, water and diamond; the shader clamps others), for light arriving from outside (into the
# glass) and from inside.
GLASS_ROUGHNESSES = 16
GLASS_COSINES = 16
GLASS_IORS = 8
MIN_IOR = 1.1
MAX_IOR = 2.5
STRATA_GLASS = 32


def smith_g1(cos_v, alpha):
    a2 = alpha * alpha
    return 2.0 * cos_v / (cos_v + math.sqrt(a2 + (1.0 - a2) * cos_v * cos_v))


def visible_normals(cos_o, alpha, strata):
    """wo = (sin, 0, cos) and the microfacet normals h that sampleGgxNormal picks from it (normal =
    +z) for strata x strata stratified (u1, u2), in a fixed order."""
    sin_o = math.sqrt(max(0.0, 1.0 - cos_o * cos_o))
    wo = (sin_o, 0.0, cos_o)
    # wo stretched so that the surface looks like the one with alpha = 1.
    vx, vy, vz = alpha * wo[0], alpha * wo[1], wo[2]
    n = math.sqrt(vx * vx + vy * vy + vz * vz)
    vx, vy, vz = vx / n, vy / n, vz / n
    length_sq = vx * vx + vy * vy
    t1 = (-vy / math.sqrt(length_sq), vx / math.sqrt(length_sq), 0.0) if length_sq > 0 else (1.0, 0.0, 0.0)
    t2 = (vy * t1[2] - vz * t1[1], vz * t1[0] - vx * t1[2], vx * t1[1] - vy * t1[0])
    s = 0.5 * (1.0 + vz)
    normals = []
    for i in range(strata):
        u1 = (i + 0.5) / strata
        r = math.sqrt(u1)
        for j in range(strata):
            phi = (j + 0.5) / strata * 2.0 * math.pi
            p1 = r * math.cos(phi)
            p2 = r * math.sin(phi)
            p2 = (1.0 - s) * math.sqrt(max(0.0, 1.0 - p1 * p1)) + s * p2
            p3 = math.sqrt(max(0.0, 1.0 - p1 * p1 - p2 * p2))
            hx = p1 * t1[0] + p2 * t2[0] + p3 * vx
            hy = p1 * t1[1] + p2 * t2[1] + p3 * vy
            hz = p1 * t1[2] + p2 * t2[2] + p3 * vz
            hx, hy, hz = alpha * hx, alpha * hy, max(0.0, hz)
            hn = math.sqrt(hx * hx + hy * hy + hz * hz)
            normals.append((hx / hn, hy / hn, hz / hn))
    return wo, normals


def schlick(f0, cos_theta):
    m = 1.0 - min(max(cos_theta, 0.0), 1.0)
    return f0 + (1.0 - f0) * m ** 5


def albedos(cos_o, alpha):
    """E for the metal (a Fresnel term of 1) and for the coat (Schlick's with COAT_F0): the means of
    F * G1(wi) over visible normals sampled from wo (sampleGgxNormal, normal = +z)."""
    wo, normals = visible_normals(cos_o, alpha, STRATA)
    total = 0.0
    coat = 0.0
    for hx, hy, hz in normals:
        d = wo[0] * hx + wo[2] * hz
        cos_i = 2.0 * d * hz - wo[2]  # wi = 2 (wo . h) h - wo; its z is its cosine
        if cos_i > 0.0:
            g = smith_g1(cos_i, alpha)
            total += g
            coat += schlick(COAT_F0, d) * g
    n = STRATA * STRATA
    return total / n, coat / n


def fresnel_dielectric(cos_i, eta_i, eta_t):
    """fresnelDielectric in shaders/bsdf.slang, for cos_i >= 0."""
    sin_i = math.sqrt(max(0.0, 1.0 - cos_i * cos_i))
    sin_t = eta_i / eta_t * sin_i
    if sin_t >= 1.0:
        return 1.0
    cos_t = math.sqrt(max(0.0, 1.0 - sin_t * sin_t))
    r_par = (eta_t * cos_i - eta_i * cos_t) / (eta_t * cos_i + eta_i * cos_t)
    r_perp = (eta_i * cos_i - eta_t * cos_t) / (eta_i * cos_i + eta_t * cos_t)
    return 0.5 * (r_par * r_par + r_perp * r_perp)


def glass_albedo(cos_o, alpha, n1, n2):
    """E of rough glass (evalRoughGlass, colour 1), from the side of index n1 into n2: what it
    reflects and lets through together. sampleRoughGlass picks a visible normal, reflects with the
    probability F and otherwise refracts, and either way its weight f * |cos| / pdf is G1(wi), when
    wi is on the side its lobe goes to (0 otherwise)."""
    wo, normals = visible_normals(cos_o, alpha, STRATA_GLASS)
    total = 0.0
    ratio = n1 / n2
    for hx, hy, hz in normals:
        d = wo[0] * hx + wo[2] * hz  # wo . h
        f = fresnel_dielectric(d, n1, n2)
        if f > 0.0:
            cos_r = 2.0 * d * hz - wo[2]
            if cos_r > 0.0:
                total += f * smith_g1(cos_r, alpha)
        if f < 1.0:
            # refract(-wo, h, ratio): t = ratio * -wo + (ratio * d - cos_t) * h, with cos_t from
            # Snell's law; its z is its cosine to the normal.
            k = 1.0 - ratio * ratio * (1.0 - d * d)
            cos_t = math.sqrt(max(0.0, k))
            tz = -ratio * wo[2] + (ratio * d - cos_t) * hz
            if tz < 0.0:
                total += (1.0 - f) * smith_g1(-tz, alpha)
    return total / (STRATA_GLASS * STRATA_GLASS)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    # A check of the sampling: with alpha = 1, D is constant and E(1) is 1 - ln 2 exactly.
    assert abs(albedos(1.0, 1.0)[0] - (1.0 - math.log(2.0))) < 1e-4
    step = 1.0 / (COSINES - 1)
    table = []
    coat = []
    for i in range(ROUGHNESSES):
        roughness = i / (ROUGHNESSES - 1)
        alpha = max(roughness * roughness, MIN_ALPHA)
        rows = [albedos(max(j * step, MIN_COS), alpha) for j in range(COSINES)]
        table.append([e for e, _ in rows])
        coat.append([c for _, c in rows])
    # The running integral of (1 - E) * cos, with E linear between the grid points: on
    # [a, a + step], from l0 = 1 - E(a) to l1, it is step * (l0 * (a / 2 + step / 6) + l1 * (a / 2 + step / 3)).
    running = []
    for row in table:
        total = 0.0
        integral = [0.0]
        for j in range(COSINES - 1):
            a = j * step
            total += step * ((1 - row[j]) * (a / 2 + step / 6) + (1 - row[j + 1]) * (a / 2 + step / 3))
            integral.append(total)
        running.append(integral)
    # The coat's Eavg: twice the integral of E * cos, the same way.
    coat_average = []
    for row in coat:
        total = 0.0
        for j in range(COSINES - 1):
            a = j * step
            total += step * (row[j] * (a / 2 + step / 6) + row[j + 1] * (a / 2 + step / 3))
        coat_average.append(2.0 * total)

    # Rough glass. Smooth glass loses nothing, from either side.
    assert abs(glass_albedo(0.7, MIN_ALPHA, 1.0, 1.5) - 1.0) < 1e-3
    assert abs(glass_albedo(0.7, MIN_ALPHA, 1.5, 1.0) - 1.0) < 1e-3
    glass_step = 1.0 / (GLASS_COSINES - 1)
    glass = []
    for inside in (False, True):
        for k in range(GLASS_IORS):
            ior = MIN_IOR + k * (MAX_IOR - MIN_IOR) / (GLASS_IORS - 1)
            n1, n2 = (ior, 1.0) if inside else (1.0, ior)
            for i in range(GLASS_ROUGHNESSES):
                roughness = i / (GLASS_ROUGHNESSES - 1)
                alpha = max(roughness * roughness, MIN_ALPHA)
                glass.append([glass_albedo(max(j * glass_step, MIN_COS), alpha, n1, n2)
                              for j in range(GLASS_COSINES)])

    def floats(values):  # 9 significant digits: every float32 exactly
        return ", ".join(f"{v:.8e}f" for v in values)

    lines = [
        "// Generated by scripts/make_ggx_albedo.py: do not edit. How much light the GGX lobes in",
        "// shaders/bsdf.slang reflect, for the energy compensation of rough metals, the dielectric's coat and",
        "// rough glass (see the script and docs/techniques.md).",
        "module ggx_albedo;",
        "",
        f"public static const uint kGgxAlbedoRoughnesses = {ROUGHNESSES}u;",
        f"public static const uint kGgxAlbedoCosines = {COSINES}u;",
        "",
        "// The metal's E(cos, roughness), with a Fresnel term of 1: row i is roughness",
        "// i / (roughnesses - 1), column j is cos j / (cosines - 1).",
        f"public static const float kGgxAlbedo[{ROUGHNESSES * COSINES}] = {{",
    ]
    lines += [f"    {floats(row)}," for row in table]
    lines += [
        "};",
        "",
        "// L(cos, roughness): the integral of (1 - E) * cos from 0 to cos, laid out as kGgxAlbedo.",
        f"public static const float kGgxLoss[{ROUGHNESSES * COSINES}] = {{",
    ]
    lines += [f"    {floats(row)}," for row in running]
    lines += [
        "};",
        "",
        "// The coat's E (Schlick's Fresnel with f0 = 0.04, kDielectricF0), laid out as kGgxAlbedo.",
        f"public static const float kCoatAlbedo[{ROUGHNESSES * COSINES}] = {{",
    ]
    lines += [f"    {floats(row)}," for row in coat]
    lines += [
        "};",
        "",
        "// The coat's Eavg per roughness: twice the integral of its E * cos.",
        f"public static const float kCoatAverage[{ROUGHNESSES}] = {{",
        f"    {floats(coat_average)},",
        "};",
        "",
        f"public static const uint kGlassAlbedoRoughnesses = {GLASS_ROUGHNESSES}u;",
        f"public static const uint kGlassAlbedoCosines = {GLASS_COSINES}u;",
        f"public static const uint kGlassAlbedoIors = {GLASS_IORS}u;",
        f"public static const float kGlassAlbedoMinIor = {MIN_IOR:.1f}f;",
        f"public static const float kGlassAlbedoMaxIor = {MAX_IOR:.1f}f;",
        "",
        "// E of rough glass (reflected and let through together, colour 1) for light leaving towards",
        "// the side it arrived from: first from outside (into the glass), then from inside; in each,",
        "// IOR k at min + k (max - min) / (iors - 1), and in each of those a table laid out as",
        "// kGgxAlbedo (with kGlassAlbedoRoughnesses rows of kGlassAlbedoCosines).",
        f"public static const float kGlassAlbedo[{len(glass) * GLASS_COSINES}] = {{",
    ]
    lines += [f"    {floats(row)}," for row in glass]
    lines += ["};", ""]
    with open(sys.argv[1], "w") as out:
        out.write("\n".join(lines))


if __name__ == "__main__":
    main()

# Techniques and further reading

What the renderer does, where in the code, and what to read about it. Items marked *planned* are
not in the code yet; this page is updated as they land. For a walkthrough of one pixel and of how
the code came to run on the GPU, see [how-it-works.md](how-it-works.md).

**If you read one thing:** *Physically Based Rendering: From Theory to Implementation* (Pharr,
Jakob, Humphreys), 4th edition, free online at <https://pbr-book.org>. It covers almost everything
below, with code. "PBRT" in the lists means this book.

## The big picture

- **Path tracing.** Each pixel is estimated by shooting random paths from the camera and averaging
  the light they find. It is a Monte Carlo solution of the rendering equation. More samples per
  pixel means less noise. `stepPath` (one bounce) and `renderPixel` in `shaders/path.slang`.
  Read: Kajiya, "The Rendering Equation" (SIGGRAPH 1986); PBRT chapters on the light transport
  equation and path tracing; Veach's PhD thesis (1997), chapters 1 to 3 for the Monte Carlo basics.
- **Next-event estimation (NEE), also "direct light sampling".** At every bounce a point on a light
  is picked and a shadow ray checks that it is visible, instead of hoping a random bounce hits the
  light. `stepPath` ("Light sampling"), and `sampleLight` in `shaders/lights.slang`.
  Read: PBRT, the chapter on direct lighting (light sampling); Veach's thesis, chapter 9.
- **Light sampling aimed at a lampshade.** A translucent surface with a light inside (a fabric
  shade around a bulb; `Material::isTranslucent`) glows with the light it lets through, and in the
  night room most of the light comes from it; but it is no light, so only bounces that happen to
  hit its small area found that light: the noise. So at every bounce, besides a light, light
  sampling also picks a point on such a surface by area, checks it is visible, and samples a light
  from there: a path of two segments, room to shade to bulb, built from both ends (`aimAtTranslucent`
  and `directLight` in `shaders/path.slang`). A bounce that finds the shade and samples a light
  there makes the same path, so the light sampled at the shade is weighted against the aimed
  strategy with MIS, using the bounce's pdf and the area pdf turned into a solid angle; the result
  stays unbiased, and covers only the light reaching the shade straight from a light (the rest
  still comes from bounces). In the night room this cut the variance at equal time to about a
  third (noise 0.59 to 0.35 of the mean, 256x256), and the mean converges sooner, since the light
  no longer comes in rare bright samples. It costs two shadow rays per bounce, so it is on only for
  a translucent material whose bounding box holds a light (a lampshade in daylight would pay for
  nothing), and the GPU gets a second kernel for such scenes (below). Read: Veach's thesis,
  chapter 9 (MIS), and the idea is that of "virtual" or "secondary" light sources sampled with
  next-event estimation; ReSTIR (Bitterli et al. 2020) is the general way to find such lights.
- **Russian roulette.** Long paths are ended at random, and the survivors are scaled up to
  compensate, so the result stays unbiased without tracing endless paths. `stepPath`
  ("Russian roulette"). Read: Arvo and Kirk, "Particle Transport and Image Synthesis" (SIGGRAPH
  1990); PBRT, the section on Russian roulette.
- **Directional light (a sun).** A light infinitely far away: its rays are parallel, so it lights
  every surface from the same direction with the same irradiance E, and a surface at angle theta to
  it gets E cos theta. Like a point light it has no surface, so only light sampling finds it: one
  shadow ray towards it, with no end. `sampleLight` in `shaders/lights.slang`;
  `scenes/sunlit-room.gltf`. The real sun is a small disc (half a degree), which softens shadows a
  little; this one is a point. Read: PBRT, the section on distant lights.
- **Sky and environment map.** The light from every direction that hits nothing: a gradient from a
  horizon colour to a zenith colour, or an environment map, a photograph of real surroundings in
  high dynamic range (an "HDRI"), stored as an equirectangular (latitude-longitude) image and read
  with bilinear filtering (`skyRadiance` in `shaders/lights.slang`). The environment map is a light:
  light sampling picks directions in proportion to its brightness (`sampleEnvironment`), and a
  bounce that leaves the scene is weighted against it with MIS, so a small bright spot (the sun in
  a photo, a studio's softbox) is found at once. The distribution is piecewise constant over the
  texels: a row by its share of the map, then a column of it, from running totals searched by
  bisection (`EnvironmentDistribution` in `src/environment.h`). Each texel weighs as its
  luminance times the sine of its angle from straight up (rows near the poles cover less of the
  sphere), and the brightest of the 3 x 3 texels around it, because bilinear filtering spreads a
  texel's light into its neighbours' area; without that, bounces landing next to the sun were
  fireflies. On the outdoor spheres scene this cut the error at 64 samples per pixel from 61 to
  7.7 (on 0-255). The gradient sky is not sampled: bounces that leave the scene find it, which
  is fine for a soft sky but noisy indoors, where the sky is a small window. Read: PBRT, the
  sections on infinite area lights and on sampling 2D functions; Reinhard et al., "High Dynamic
  Range Imaging" for the format; Ward's Radiance HDR (RGBE) format.
- **Multiple importance sampling (MIS).** A light can be found two ways: by sampling a point on it
  (next-event estimation) or by a bounce that happens to hit it. Each way is good where the other
  is bad (a small light is found reliably by sampling it, a glossy surface sends its bounces in
  the useful directions). Both contributions are added, each multiplied by a weight so that the
  weights for the same direction sum to 1; the weight here is the power heuristic with exponent
  2. `powerHeuristic` in `shaders/path.slang`; the two sides are in `stepPath` ("Light
  sampling" and the emission found by a bounce), and `lightPdfSolidAngle` in
  `shaders/lights.slang` gives the probability light sampling assigns to a direction. For the
  diffuse materials of the current scenes it changes the average image by nothing and the
  noise by very little; it matters for glossy surfaces. A point light cannot be hit by a bounce,
  so it is not weighted. Read: Veach and Guibas, "Optimally Combining Sampling Techniques for
  Monte Carlo Rendering" (SIGGRAPH 1995); Veach's thesis, chapter 9; PBRT, the MIS section.

## Materials

- **Lambertian diffuse.** Light scatters equally in all directions; BRDF = colour / pi. Sampled
  with a cosine-weighted hemisphere distribution, which matches the cosine in the rendering
  equation so those two cancel. `cosineWeightedHemisphere` in `shaders/bsdf.slang`.
  Read: PBRT, the chapters on reflection models and on sampling (Malley's method for cosine
  sampling).
- **No perfect mirrors.** A perfect mirror would be a *delta* BRDF: only the mirror direction
  carries light, so it cannot be sampled from a light and has no pdf in the usual sense. Real
  surfaces are never perfectly smooth, so a metal of roughness 0 is a GGX lobe of the smallest
  width (alpha 0.001) instead. Light sampling is skipped at such a mirror-smooth metal, as a light
  sample almost never lands in its lobe; the bounce finds lights alone, at full weight. Glass and
  thin glass stay delta lobes. Read: PBRT, the section on specular reflection.
- **Microfacet BRDF with GGX.** A rough surface is modelled as many tiny mirror facets. Three
  pieces: the facet normal distribution **D** (GGX, also called Trowbridge-Reitz), the shadowing
  and masking term **G** (Smith), and the **Fresnel** term **F** (Schlick's approximation) for how
  reflectance changes with angle. Roughness controls the blur (the width alpha of D is roughness
  squared). The metal of the `standard` material is this lobe: `color` is F at normal incidence. Directions are
  sampled from the distribution of *visible* normals, so the weight of a sample is F * G1(wi),
  never above 1 (no fireflies at grazing angles). `shaders/bsdf.slang`. Read: Walter, Marschner, Li, Torrance, "Microfacet Models for Refraction through
  Rough Surfaces" (EGSR 2007), the GGX paper; Heitz, "Understanding the Masking-Shadowing Function
  in Microfacet-Based BRDFs" (JCGT 2014); Schlick, "An Inexpensive BRDF Model for Physically-based
  Rendering" (1994); Heitz, "Sampling the GGX Distribution of Visible Normals" (JCGT 2018); PBRT,
  the section on microfacet models.
- **Multiple scattering (energy compensation): rough metals.** The GGX lobe models light that
  bounces once off a facet; light that bounces between facets before leaving is lost, so a rough
  metal came out too dark: at roughness 1 and normal incidence a white metal reflected only
  1 - ln 2 = 31% of the light. A second lobe gives it back (Kulla and Conty): with E(cos) the share
  the GGX lobe reflects for light leaving at that cosine, and Eavg its cosine-weighted average,
  the lobe is (1 - E(wi)) (1 - E(wo)) / (pi (1 - Eavg)), times a colour for the Fresnel term over
  the bounces (Favg^2 Eavg / (1 - Favg (1 - Eavg)), with Favg Schlick's Fresnel averaged over the
  hemisphere, f0 + (1 - f0) / 21), so a coloured rough metal also gets more saturated. With a
  Fresnel term of 1 the two lobes reflect all the light, at every angle (tests check it to 0.5%),
  and the lobe is reciprocal. E and the running integral of (1 - E) * cos come from tables of 64
  roughnesses by 32 cosines (`shaders/ggx_albedo.slang`, generated by `scripts/make_ggx_albedo.py`
  with the shader's own formulas), interpolated linearly. The lobe is sampled exactly by its
  shape, (1 - E(wi)) * cos, by inverting that integral, and chosen at most half of the time, so
  that no sample weighs more than 2. It is skipped where the GGX lobe loses less than 0.01%
  (smooth metal), whose images are unchanged. The coat and rough glass are compensated too (below).
  Read: Kulla and Conty, "Revisiting Physically Based Shading at Imageworks" (SIGGRAPH course
  2017); Turquin, "Practical multiple scattering compensation for microfacet models" (2019), a
  simpler variant that scales the GGX lobe instead.
- **Glass (a smooth dielectric).** The `glass` material: at a surface between air and glass,
  some light reflects and the rest refracts. How much reflects is given by the Fresnel equations
  for a dielectric (`fresnelDielectric` in `shaders/bsdf.slang`, exact, for unpolarised light), and
  the refracted direction by Snell's law. Going from glass into air past the critical angle (about
  42 degrees for an IOR of 1.5), nothing can leave and all the light reflects (total internal
  reflection). The sampler picks reflection with the Fresnel probability F and refraction
  otherwise; since the weights are F and 1 - F, every sample carries the full colour. Whether the
  ray enters or leaves the glass comes from the hit (`frontFace`), and a refracted ray starts on
  the far side of the surface. Light sampling is skipped at glass (it is a delta material), and
  shadow rays are blocked by it, so caustics, light focused through glass, are found only by
  bounces that happen to hit the light: they are noisy. Read: PBRT, the sections on specular
  reflection and transmission and on the dielectric BSDF.
- **Rough glass.** Glass with a roughness above ggxAlpha's floor (about 0.03) is frosted: a GGX
  microsurface whose every facet is smooth glass (Walter et al., "Microfacet Models for Refraction
  through Rough Surfaces", EGSR 2007; PBRT's DielectricBxDF). The sampler picks a visible
  microfacet normal, as for a rough metal, then reflects about it with the Fresnel probability or
  refracts through it, chosen by a third random number (dimension 7 of the bounce). A reflection
  off a steep facet can point below the surface, and a refraction above it: such samples carry no
  light. The refraction's pdf needs the change of variables from the facet normal to the refracted
  direction (Walter's equation 17), and the BSDF and pdf need to know which side is inside, so
  `evalBsdf` and `pdfBsdf` take `frontFace`. Unlike smooth glass it is not a delta material, so
  lights are sampled for it, with MIS as usual, in the directions out of the glass: for the
  reflection where the ray arrives from outside, and for the refraction where it arrives from
  inside (the shadow ray then starts just outside the surface). That second case is what makes a
  frosted object glow with the light behind it; on the outdoor spheres it lowers the error at 64
  samples per pixel by 16%. A light found by a bounce into the glass counts in full.
  The lobes model one bounce off a facet, which loses the light that scatters between facets:
  white glass of roughness 1, seen from inside, kept less than half of it. Both lobes are scaled
  by 1 / E(wo), with E what they reflect and let through together for light leaving along wo
  (albedo scaling; Turquin 2019), so white glass keeps all the light (tests check 2%, at indices
  1.33 to 2.4, from both sides). E comes from a table of 16 roughnesses by 16 cosines by 8
  indices from 1.1 to 2.5 (others are clamped), for each side (`glassAlbedo`; from
  `scripts/make_ggx_albedo.py`). Simpler than Kulla and Conty's lobe for glass, which would need
  its own sampler and split the lost light between reflection and refraction; the price is that
  the BSDF is not exactly reciprocal (the scale depends on wo only), which a path tracer that
  follows paths from the camera does not mind. The scale is capped at 4, so at extreme grazing
  angles a little light is still lost rather than weighting samples heavily.
  Radiance is not scaled by the squared ratio of the indices when crossing, as for smooth glass.
  `scenes/outdoor-spheres.gltf` has a frosted sphere (roughness 0.35).
- **Thin glass (a window pane).** The `thin-glass` material stands for both sides of a pane at
  once: the bending cancels out, so the light goes straight through, and the light reflected back
  and forth inside adds up to a reflectance of R + T^2 R / (1 - R^2) for one side's R and T = 1 - R
  (PBRT, ThinDielectricBxDF). Shadow rays pass through panes (`traverse` in
  `shaders/scene.slang`), which is how the sun lights the sunlit room: the sun is a point
  infinitely far away, so no bounce can ever hit it, and a pane that blocks shadow rays would cut
  it off completely. A shadow ray is dimmed by what each pane lets through, its colour times
  1 - its reflectance at that angle: on average, what a bounce straight through it gets. As light
  sampling sees through panes, a bounce that passes straight through one keeps the path's MIS
  state (where light sampling started, and the pdf of the bounce before), so the two strategies
  are still weighted as if the pane were not there.
- **A coated diffuse (the dielectric).** The dielectric of the `standard` material: a coloured
  diffuse base under a clear glossy coat (a billiard ball, a toy, paint). glTF's specular weight
  (`KHR_materials_specular`) scales the coat's Fresnel term, so at 0 the surface is purely
  Lambertian (scatters light equally in all directions; matt paint, chalk). It does not simulate the light bending into the coat,
  scattering off the base and coming out again. The usual shortcut is used instead: the BRDF is
  the sum of a white glossy lobe (GGX, with a Fresnel reflectance of 4% at normal incidence, an
  index of refraction of 1.5) and a coloured diffuse lobe. The diffuse lobe gets what the coat
  does not reflect (Kulla and Conty's energy-conserving layering): (1 - E(wi)) (1 - E(wo)) /
  (1 - Eavg), with E the share the coat's lobe reflects for light leaving at that angle (its
  albedo, which for a rough coat is less than Fresnel's F, as facets hide each other) and Eavg its
  cosine-weighted mean (`coatThrough`; tables from `scripts/make_ggx_albedo.py`). It is symmetric,
  so the BRDF is reciprocal, and a white coated surface reflects all the light (tests check it to
  0.5%): what the coat does not reflect, the base does, including the light a rough coat's single
  bounce loses. Dividing by 1 - Eavg also stands in for light the coat reflects back down onto
  the base, which a simple product of the two lobes would lose (about 9% of a white base's light
  with a 4% coat). The sampler picks one lobe at random (the glossy one with the Fresnel share,
  kept between 25% and 75%) and the pdf is the mix of both. The approximation ignores the colour
  change from the coat's refraction and treats a coloured base like a white one. `shaders/bsdf.slang`. Read: Burley, "Physically Based Shading at
  Disney" (SIGGRAPH course 2012); PBRT, the Fresnel section and the layered BSDF section;
  Weidlich and Wilkie, "Arbitrarily Layered Micro-Facet Surfaces" (GRAPHITE 2007) for the
  physically based version.
- **Diffuse transmission (a translucent sheet).** glTF's `KHR_materials_diffuse_transmission`: the
  dielectric's diffuse lobe is split into a reflected share and a transmitted one, a Lambertian
  lobe on the other side of the surface in its own colour, also scaled by what the coat lets
  through. The surface is thin (the light leaves where it entered). The sampler picks the
  transmission with its share. A reflection sample that strays below the surface still carries
  nothing, since the pdf there is the transmission's alone. Light sampling looks at both sides: a
  light on the far side is tested with a shadow ray that starts on that side. A lampshade made of
  it glows, but it does not make the room much less noisy: shadow rays cannot pass through it
  (the light is scattered, not let straight through), so most of the room is still lit by light
  that has to be found by a bounce landing on the small, bright shade. `shaders/bsdf.slang`,
  `shaders/path.slang`. Read: the Khronos extension's specification.
- **glTF's metallic-roughness material (`standard`).** What glTF files, and most real-time and
  film tools in some form, describe surfaces with: a base colour, a metalness and a roughness,
  each of which a texture can vary across the surface. glTF defines it as a mix, by metalness, of
  a metal (the base colour tints a GGX reflection) and a dielectric (the base colour is a diffuse
  layer under a clear GGX coat), the two BRDFs above. The sampler
  picks the metal's lobe with probability equal to the metalness, so the pdf is the same mix.
  `shaders/bsdf.slang`; the textures are applied per hit by `materialAt` in
  `shaders/scene.slang`. Read: the glTF 2.0 specification, appendix B (BRDF implementation);
  Burley, "Physically Based Shading at Disney" (SIGGRAPH course 2012), where the metalness
  parameter comes from.
- **Normal maps.** A texture whose colour is a direction: how far the surface's normal tilts at
  each point, in the tangent frame (red along the texture's u, green along v, blue along the
  normal). It adds the look of bumps, scratches and seams without extra triangles; the
  silhouette stays flat. Here the tangent frame is worked out per triangle from how its texture
  coordinates run across it, and made perpendicular to the interpolated normal; glTF's reference
  uses per-vertex tangents from MikkTSpace, which are smooth across triangles. The tilted
  normal is only used for shading, and kept only if the ray does not arrive from behind it.
  `normalMapped` in `shaders/scene.slang`. Read: PBRT, the section on normal and bump mapping;
  Mikkelsen, "Simulation of Wrinkled Surfaces Revisited" (2008) for MikkTSpace; Khronos's
  NormalTangentTest and NormalTangentMirrorTest sample models to check the conventions.
- **Why not Phong.** The renderer's very first materials were Phong-style (a diffuse plus specular
  blend). The plain Phong model is not physically based: it is not energy conserving and
  not reciprocal in general (modified variants fix some of this). Microfacet models are built on
  physical reasoning and avoid these problems. Read: PBRT, the chapter on reflection models.
- **BRDF and BSDF.** A BRDF (bidirectional reflectance distribution function) says how much light
  a surface reflects from each incoming direction into each outgoing one. The standard material only
  reflects, so its is a BRDF. Glass also lets light through, which a BTDF (transmittance)
  describes; the two together are the BSDF (scattering). The code's interface is
  the general one: `sampleBsdf`, `evalBsdf` and `pdfBsdf` in `shaders/bsdf.slang`.

## Not yet: more materials

- **Exact multiple scattering.** The energy compensation above (metals, the coat, rough glass)
  gives back the right amount of light, in an approximate direction. Heitz, Hanika, d'Eon,
  Dachsbacher, "Multiple-Scattering Microfacet BSDFs with the Smith Model" (SIGGRAPH 2016) follow
  the light's random walk over the microsurface: exact, but slower and noisier. Not planned.
- **Subsurface scattering (skin, snow, wax, marble; #135).** Light enters the material, scatters inside
  and leaves somewhere else. Two routes: a BSSRDF that approximates it (Jensen et al., "A
  Practical Model for Subsurface Light Transport", SIGGRAPH 2001; Christensen and Burley,
  "Approximate Reflectance Profiles for Efficient Subsurface Scattering", Pixar 2015), or
  simulating the random walk inside the volume, which is exact but needs volume rendering. Read:
  PBRT, the chapters on volume scattering and on the BSSRDF; Novak, Georgiev, Hanika, Jarosz,
  "Monte Carlo Methods for Volumetric Light Transport Simulation" (Eurographics STAR 2018).
- **A full artist-friendly model.** Burley's "principled" BSDF bundles diffuse, metal, coat,
  sheen and transmission behind a few sliders. A useful picture of where all of the above ends up.

## Noise and speed

- **GPU path tracing.** Both programs render on the GPU with Metal: the same Slang code as the CPU,
  one path step at a time (`stepPath` in `shaders/path.slang`; the kernel is `shaders/gpu.slang`).
  Two things made it fast. The BVH traversal needs no stack (below), because a stack of nodes
  still to visit did not fit in the GPU's registers and spilling it to memory cost a third of the
  time. And each GPU thread renders several pixels, starting a new path as soon as one ends ("path
  regeneration"): the 32 threads of a SIMD group run in step, so otherwise all of them wait for the
  longest path among them. On an M1, a 512x512 pass of the Cornell box takes 22 ms on the GPU
  against 48 ms on all 8 CPU cores. A third thing is registers: the whole renderer is one kernel, so
  the registers its busiest point needs decide how many threads the GPU keeps running at once, for
  every scene. The path's state (`PathState`) and what the kernel loop keeps between paths count
  most, since they stay live through all of a bounce: a few floats less took the kernel from 384
  to 448 threads per group (the pipeline's `maxTotalThreadsPerThreadgroup` shows it), 7-9% faster
  on every scene (#150). So the path keeps no point of its own for MIS across window panes (it
  moves `tMin` past a pane instead of the origin), `stepPath` returns whether the path goes on
  rather than storing it, and the kernel adds each sample to the pixel's mean in memory rather
  than holding the mean. Light sampling aimed at lampshades (above) needs more registers (384
  threads per group), so it is a second kernel, `renderPassTranslucent`, chosen only for a scene
  that has such a surface; the plain `renderPass` leaves the code out and keeps 448. Read: Aila and Laine, "Understanding the Efficiency of Ray
  Traversal on GPUs" (HPG 2009), which also describes regeneration; Laine, Karras, Aila,
  "Megakernels Considered Harmful: Wavefront Path Tracing on GPUs" (HPG 2013), a possible next
  step (not planned; #110).
- **Other light transport algorithms** (not in the code, and not planned). Bidirectional path
  tracing (Lafortune and Willems, 1993; Veach's thesis, chapter 10) and photon mapping (Jensen,
  "Realistic Image Synthesis Using Photon Mapping", 2001) handle paths that plain path tracing finds
  only by luck, such as light focused through glass. They sit alongside MLT below.

## Geometry and speed

- **Moller-Trumbore ray/triangle intersection.** `intersectTriangle` in `shaders/scene.slang`.
  Read: Moller and Trumbore, "Fast, Minimum Storage Ray/Triangle Intersection" (JGT 1997).
- **Ray offsets that scale.** A ray that leaves a surface starts a little off it, or float error
  could put its origin behind the surface, which it would then hit again (dark specks, "shadow
  acne"). The hit point is computed from the triangle's vertices and the barycentric coordinates,
  not as origin + t * direction (whose error grows with t), and pushed along the normal by 2e-6
  times the triangle's largest coordinate: some 17 steps between floats of that size, so a scene
  works the same at any scale and anywhere (`offsetFrom` in
  `shaders/scene.slang`; a fixed distance is too large for a tiny scene and too small far from the
  origin). Shadow rays then need no margin at their start, only one at the light's end, which
  grows with the numbers the same way. The price: a ray starts inside the slightly padded BVH box
  of the surface it leaves, so it visits a node or two more (about 5% in the sunlit room). Read:
  Wachter and Binder, "A Fast and Robust Method for Avoiding Self-Intersection" (Ray Tracing Gems,
  2019, chapter 6), which offsets each coordinate by a number of float steps instead.
- **Smooth shading (vertex normals).** A curved surface made of flat triangles looks faceted. Each
  vertex can carry a normal of the surface it approximates (and texture coordinates); a hit
  interpolates them with its barycentric coordinates (Phong, "Illumination for Computer Generated
  Pictures", 1975), and the BSDF sees that *shading* normal while ray offsets and the sides of the
  surface go by the triangle's own *geometric* normal (`shadeTriangleHit` in `shaders/scene.slang`;
  the data is in `TriangleShadingData`, beside the triangles, so the traversal reads no more
  memory). The two normals can disagree about which side a direction is on:
  - Near a smooth mesh's silhouette the eye can be behind the shading normal but in front of the
    surface; the BSDFs cannot handle that (glass would refract from the wrong side), so such a hit
    keeps the geometric normal.
  - A light behind the surface but in front of the shading normal must not light it.
  - A bounce into the surface (or a refraction out of it) would leak light through, so such a path
    ends (`stepPath`). That loses some light: a white floor under a uniform sky, which should
    reflect all of it, reflects 98% with normals leaning 15 degrees from the face, 93% at 30 and 75%
    at 60 (pinned in `render_test.cpp`). PBRT does the same; meshes from modelling tools rarely lean
    more than a few degrees. Fixing it properly takes a microfacet model of the bent normal
    (Schussler et al., "Microfacet-based Normal Mapping for Robust Monte Carlo Path Tracing",
    SIGGRAPH Asia 2017).

  Read: PBRT, the sections on shading normals; Veach's thesis, section 5.3, on what they do to
  energy and reciprocity.
- **Image textures.** A material's colour can come from an image, read at each hit's texture
  coordinates (`textureColor` in `shaders/scene.slang`). The texels of all of a scene's textures
  are one flat array, like the triangles, so the CPU and the GPU read them the same way (not
  through the GPU's texture hardware, which the CPU does not have). Each texel is 8-bit sRGB, as
  image files store it, decoded to linear colour through a 256-entry table (cheaper than the
  curve's `pow`), and the four texels around the point are blended (bilinear filtering).

  Read: PBRT, the chapter on textures (texture coordinates, filtering, and why sRGB has to be
  decoded); the sRGB curve is IEC 61966-2-1.
- **Texture filtering (mipmaps and ray cones).** A texture seen from far away has many texels in
  one pixel; reading one point of it per sample is noise that only many samples average out (a
  distant lawn shimmers). Instead each lookup averages the texels the ray's footprint covers.
  - *Mipmaps* (Williams 1983): each texture is stored with copies of itself at half the size, a
    quarter, and so on down to 1 x 1 (`mipmapLevels` in `src/texture.cpp`, a third more memory).
    Each texel of a level is the mean of the 2 x 2 (or 3) below it, averaged in linear light and
    stored as sRGB again: averaging the 8-bit sRGB values would darken a texture of contrasting
    texels as it recedes. A lookup reads the two levels whose texels are nearest the footprint's
    width, bilinear in each, and blends them (trilinear filtering; `textureValue` in
    `shaders/scene.slang`).
  - *Ray cones* (Akenine-Moller et al. 2019): the footprint comes from a cone around each ray. A
    camera ray's cone starts at a point and widens by the angle a pixel spans (`pixelSpread`); where
    it hits, its width, divided by how long a unit of texture coordinates is on that triangle,
    is the footprint in texture coordinates (`intersectScene`). A surface seen at an angle
    stretches the cone's circle into an ellipse; a mipmap lookup is square, so it takes the
    ellipse's geometric mean (width / sqrt(cos)), between blurring a slanted surface completely and
    not filtering along the slope at all. The cone keeps widening by the same angle after a bounce,
    as if every surface were a flat mirror: narrower than the cone after a rough bounce, so it
    filters less than it could, never more. This is one float per path (`PathState.coneWidth`),
    where ray differentials (PBRT's way) would need four vectors.
  - Filtering is a little bias: what a pixel converges to is the texture blurred over the
    footprint, not the point samples' average, which also blurs by the pixel filter. The two differ
    only in detail smaller than a pixel. Not filtered: normal maps (averaging tilts flattens a bumpy
    surface without making it rougher; Toksvig's and LEAN mapping fix that), and emissive textures
    (light sampling, which has no cone, must see the same emission as a bounce that hits the
    light, for multiple importance sampling).

  Read: Williams, "Pyramidal Parametrics" (SIGGRAPH 1983); Akenine-Moller et al., "Texture Level
  of Detail Strategies for Real-Time Ray Tracing" (Ray Tracing Gems, 2019, chapter 20); PBRT, the
  sections on ray differentials and on mipmaps.
- **Bounding volume hierarchy (BVH).** One tree over all the triangles of a scene
  (`Scene` in `src/scene.cpp`). Primitives are grouped in a tree of bounding boxes so that a ray
  skips whole groups it misses. It turned the 6320-triangle teapot from 6 minutes to 3 seconds.
  Built in `src/bvh.cpp`, walked in `shaders/scene.slang`. Read: PBRT, the chapter on primitives
  and intersection acceleration.
- **Stackless traversal.** The nodes are stored in depth-first order and each inner node records
  where its subtree ends, so the walk needs no stack: after a node is entered, or after a leaf, it
  goes on to the next node, and after a node is missed it jumps past that node's subtree. The
  children are visited in a fixed order rather than nearer first, which costs a few more boxes; on
  the CPU the two are as fast, on the GPU stackless is a third faster. Read: Smits, "Efficiency
  Issues for Ray Tracing" (JGT 1998), on skip pointers.
- **Collapsing the tree.** The SAH builds a binary tree; afterwards, every inner node whose box has
  more than half its parent's surface area is removed and its children handed to the parent, so
  nodes have 2 to about 8 children. A ray that enters the parent nearly always enters such a node
  too, so its box test was mostly wasted. The stackless walk works unchanged, since it never
  assumed two children. On an M1 the GPU renders 10 to 18% faster, the CPU 3 to 11%, and images are
  byte-identical (the triangles are visited in the same order). Wide BVHs usually test a node's
  children together with SIMD; this keeps one box per step, which suits a GPU thread. Read: Wald,
  Benthin and Boulos, "Getting Rid of Packets" (2008), and Ylitie, Karras and Laine, "Efficient
  Incoherent Ray Traversal on GPUs Through Compressed Wide BVHs" (2017), for wide BVHs.
- **Surface area heuristic (SAH), binned.** How the tree is split: choose the split with the
  lowest expected ray cost, estimated from the surface areas of the two halves. Binning
  (16 bins) keeps the build fast. Read: MacDonald and Booth, "Heuristics for Ray Tracing Using
  Space Subdivision" (1990); Wald, "On Fast Construction of SAH-based Bounding Volume
  Hierarchies" (2007).
- **Utah teapot.** Martin Newell, 1975: 32 bicubic Bezier patches, tessellated by a script now
  only in the git history (`scripts/make_teapot.py` at tag `v3.0.0`). Read: the Wikipedia article
  "Utah teapot".

## Other

- **Quasi-Monte Carlo sampling.** The random numbers of a pixel's samples are not independent but
  spread evenly: sample n of a pixel takes point n of a Sobol sequence, so the first 2^k samples
  put one value in each of 2^k equal intervals of every dimension, and the 2D draws (the point in
  the pixel, the point on a light, the BSDF direction) one in each of 2^k equal boxes of the square.
  Each kind of draw has a fixed dimension (`bounceDimension` in `shaders/path.slang`). Dimensions
  come in pairs, each pair its own 2D Sobol sequence with its own random order of the samples
  ("padding"), and every pair is Owen-scrambled with seeds from the pixel, so that pixels and pairs
  are independent and the result stays unbiased. On the Cornell scenes it lowers the error at 64
  samples per pixel by 6 to 26%, which would take 1.1 to 1.8 times as many independent samples; it
  costs 4 to 20% in speed. `shaders/random.slang`. Read: PBRT, the chapter on sampling and
  reconstruction (stratification, Sobol, scrambling); Burley, "Practical Hash-based Owen
  Scrambling" (JCGT 2020), which this follows; Vegdahl, "Building a Better LK Hash" (2021), the
  scrambling hash; Owen, "Randomly Permuted (t,m,s)-Nets and (t,s)-Sequences" (1995).
- **Denoising.** Removes the noise left in an image of few samples per pixel. Intel Open Image
  Denoise (OIDN), a convolutional neural network (a U-Net) trained on pairs of noisy and converged
  renders, with two noise-free helper images: the albedo and the normal of the surface each pixel
  sees (`pixelFeatures` in `shaders/path.slang`; mirrors are followed to the surface they show).
  They let it tell noise from real edges and texture. `src/denoiser.cpp`; `--denoise`, and the
  `D` key in the viewer. At 4 samples per pixel it lowers the error by about 3 times. Read:
  Chaitanya et al., "Interactive Reconstruction of Monte Carlo Image Sequences using a Recurrent
  Denoising Autoencoder" (SIGGRAPH 2017), the kind of network OIDN uses; Bako et al.,
  "Kernel-Predicting Convolutional Networks for Denoising Monte Carlo Renderings" (SIGGRAPH 2017);
  Zwicker et al., "Recent Advances in Adaptive Sampling and Reconstruction for Monte Carlo
  Rendering" (Eurographics STAR 2015), a survey of the methods before neural networks; Dammertz
  et al., "Edge-Avoiding A-Trous Wavelet Transform for Fast Global Illumination Filtering" (HPG
  2010), a simple filter of that kind, small enough to write yourself; the OIDN documentation
  (<https://www.openimagedenoise.org>) on how to make the helper images.
- **Counter-based random numbers.** A sample's random numbers are a function of the pixel, the
  sample's number, the seed and the dimension, with pcg4d (a hash) making the scrambling seeds.
  There is no generator state to keep per thread, so an image does not depend on thread scheduling
  or on how its samples are split into passes, and a GPU draws the same numbers as the CPU.
  `shaders/random.slang`. Read: Jarzynski and Olano, "Hash Functions for GPU Rendering" (JCGT
  2020); Salmon et al., "Parallel Random Numbers: As Easy as 1, 2, 3" (SC 2011) for the
  counter-based idea.
- **Exposure, tone mapping and gamma.** Pixel values are linear light, from 0 up; real light
  (the sun in an environment map) can be thousands of times brighter than a display's white. On
  the way to the PNG or the window each channel is scaled by 2^exposure (`--exposure`, in stops),
  then tone mapped (`--tone-map`): `clip`, the default, cuts it off at 1, so that the image is
  exact below 1 and brighter light is white; `filmic` rolls bright light off smoothly towards white
  as film does, with Narkowicz's fit of the ACES curve (reaching white at about 7.2), which keeps
  detail in sunlit surfaces and highlights. Then gamma 2.2 (an approximation of the sRGB curve).
  It is applied per channel, so very bright colours lose saturation towards white; curves that
  keep the hue (AgX, the full ACES transform) work on the colour as a whole. Rendering is not
  affected: the image, the denoiser's input and the tests stay linear. `displayValue` in
  `src/image.cpp`. Read: Reinhard et al., "Photographic Tone Reproduction for Digital Images"
  (SIGGRAPH 2002); Narkowicz, "ACES Filmic Tone Mapping Curve" (2016, blog post); for an
  overview of exposure, tone mapping and colour spaces, Akenine-Möller et al., *Real-Time
  Rendering* (4th edition, 2018), chapter 8, "Light and Color".
- **Metropolis light transport (MLT).** The project started as an MLT demo; it is not in the code
  any more. Read: Veach and Guibas, "Metropolis Light Transport" (SIGGRAPH 1997). A simpler variant
  that many implementations use mutates the random numbers that drive the path instead of the path
  itself ("primary sample space" MLT): Kelemen, Szirmay-Kalos, Antal, Csonka, "A Simple and Robust
  Mutation Strategy for the Metropolis Light Transport Algorithm" (Eurographics 2002).

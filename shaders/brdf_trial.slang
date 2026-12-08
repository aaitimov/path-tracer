// TRIAL: a compute kernel that evaluates the functions of brdf.slang for many inputs, so that GPU
// results can be compared with CPU results. Per case, 4 float4 in and 4 float4 out.
#include "brdf.slang"

StructuredBuffer<float4> inputs;
RWStructuredBuffer<float4> outputs;

[shader("compute")]
[numthreads(64, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    const uint i = id.x * 4;
    const float3 wo = inputs[i].xyz;
    const float u1 = inputs[i].w;
    const float3 normal = inputs[i + 1].xyz;
    const float u2 = inputs[i + 1].w;
    const float3 wi = inputs[i + 2].xyz;
    const float alpha = inputs[i + 2].w;
    const float3 color = inputs[i + 3].xyz;

    outputs[i] = float4(slangEvalDiffuse(color, wi, normal), slangPdfDiffuse(wi, normal));
    outputs[i + 1] = float4(slangSampleDiffuse(normal, u1, u2), 0.0f);
    outputs[i + 2] = float4(slangEvalGlossy(color, alpha, wi, wo, normal), slangPdfGlossy(alpha, wi, wo, normal));
    outputs[i + 3] = float4(slangSampleGlossy(alpha, wo, normal, u1, u2), 0.0f);
}

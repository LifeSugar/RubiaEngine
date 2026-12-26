// Retain the runtime material layout, texture decoding and cutout threshold.
// Add a distant key, soft fill and rim for inspecting models of arbitrary scale.
#define main runtimeLighting
#include "triangle.frag.hlsl"
#undef main

float4 main(PSInput input) : SV_Target
{
    const float4 surface = runtimeLighting(input);
    const float3 n = SampleWorldNormal(input);
    const float3 eye = cameraBuffer.cameras[drawPushConstants.cameraIndex].worldPosition.xyz;
    const float3 view = normalize(eye - input.worldPosition);
    const float3 albedo = baseColorTexture.Sample(baseColorSampler, input.texCoord).rgb *
                          materialData.baseColorFactor.rgb * input.color.rgb;
    const float2 mr = metallicRoughnessTexture.Sample(metallicRoughnessSampler, input.texCoord).gb;
    const float roughness = saturate(mr.x * materialData.roughnessFactor);
    const float metal = saturate(mr.y * materialData.metallicFactor);
    const float ao = occlusionTexture.Sample(occlusionSampler, input.texCoord).r;

    const float3 key = normalize(float3(-0.42, 0.76, 0.52));
    const float3 fill = normalize(float3(0.68, 0.28, 0.71));
    const float3 rim = normalize(float3(0.60, 0.48, -0.64));
    const float3 diffuse = float3(1.05, 1.01, 0.94) * saturate(dot(n, key)) +
                           float3(0.14, 0.19, 0.28) * saturate(dot(n, fill));
    const float fresnel = pow(1.0 - saturate(dot(n, view)), 3.0);
    const float3 edges = float3(0.66, 0.81, 1.0) * saturate(dot(n, rim)) * (0.35 + fresnel);
    const float3 specular = lerp(float3(0.12,0.12,0.12), albedo, metal) *
        pow(saturate(dot(n, normalize(key + view))), lerp(120.0, 10.0, roughness));
    const float3 emissive = emissiveTexture.Sample(emissiveSampler, input.texCoord).rgb *
                            materialData.emissiveFactor;
    const float3 studio = albedo * diffuse * (1.0 - 0.65 * metal) + edges + specular;
    return float4(0.48 * surface.rgb + 0.52 * emissive + studio * ao, surface.a);
}

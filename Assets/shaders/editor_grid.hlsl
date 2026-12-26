// The editor supplies the camera ray basis in the object's world matrix.
// Draw behind scene geometry without writing depth or changing the scene.
#include "RenderData.hlsli"

struct Parameters { float4 background; };
[[vk::binding(0, 1)]] ConstantBuffer<Parameters> materialData;

struct Output
{
    float4 position : SV_Position;
    [[vk::location(0)]] float3 ray : TEXCOORD0;
    [[vk::location(1)]] float4 eye : TEXCOORD1;
    [[vk::location(2)]] float2 uv : TEXCOORD2;
    [[vk::location(3)]] float4 selection : TEXCOORD3;
    [[vk::location(4)]] float2 screen : TEXCOORD4;
};

Output VSMain([[vk::location(0)]] float3 position : POSITION)
{
    const ObjectGpuData grid = objectData[drawPushConstants.objectIndex];
    Output result;
    result.position = float4(position.xy, 1, 1);
    result.ray = mul(grid.world, float4(position.x, -position.y, 1, 0)).xyz;
    result.eye = float4(cameraBuffer.cameras[drawPushConstants.cameraIndex].worldPosition.xyz,
                        grid.world[3][3]);
    result.uv = position.xy;
    result.selection = mul(grid.normalMatrix, float4(1, 0, 0, 0));
    const float2 viewport = mul(grid.normalMatrix, float4(0, 1, 0, 0)).xy;
    result.screen = (result.uv * 0.5 + 0.5) * viewport;
    return result;
}

float lineCoverage(float2 point, float2 pixel)
{
    float2 d = abs(frac(point - 0.5) - 0.5) / pixel;
    return saturate(1.0 - min(d.x, d.y));
}

float4 PSMain(Output input) : SV_Target
{
    float3 color = materialData.background.rgb *
        (1.05 - input.uv.y * 0.3 - 0.14 * dot(input.uv, input.uv));
    float t = -input.eye.y / (abs(input.ray.y) < 0.00001 ? 0.00001 : input.ray.y);
    float2 p = (input.eye.xz + t * input.ray.xz) / max(input.eye.w, 1e-6);
    float2 pixel = max(fwidth(p), 1e-6);
    float minor = lineCoverage(p, pixel);
    float major = lineCoverage(p * 0.1, pixel * 0.1);
    float fade = (1.0 - smoothstep(8.0, 56.0, length(input.ray * t) / max(input.eye.w, 1e-6)));
    float2 axes = saturate(1.25 - abs(p) / pixel);
    float3 grid = (0.019 * minor + 0.032 * major) * float3(0.76, 0.84, 1.0);
    grid += axes.y * float3(0.15, 0.018, 0.024) + axes.x * float3(0.014, 0.057, 0.18);
    if (input.eye.w > 0 && t > 0)
        color += grid * fade;
    // Render four corners in logical pixels, independently of grid visibility.
    if (input.selection.z > input.selection.x)
    {
        float2 d = min(input.screen - input.selection.xy, input.selection.zw - input.screen);
        float mark = saturate(1.2 - abs(min(d.x, d.y))) * saturate(10.0 - max(d.x, d.y));
        color = lerp(color, float3(0.92, 0.19, 0.31), mark);
    }
    return float4(color, 1);
}

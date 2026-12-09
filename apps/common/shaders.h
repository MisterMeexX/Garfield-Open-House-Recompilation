#pragma once

// HLSL des Renderers. kSceneShader zeichnet Welt, Figuren, Schatten und die Anzeige;
// kPostShader macht aus dem Szenenbild das Bild auf dem Schirm.

namespace garfield::platform {

inline constexpr char kSceneShader[] = R"(
cbuffer Constants : register(b0) {
    row_major float4x4 viewProjection;
    row_major float4x4 model;
    row_major float4x4 lightViewProjection;
    float3 tint; float cutHeight;
    float3 clipMin; uint mode;
    float3 clipMax; float alphaCutoff;
    float shadowStrength; float shadowTexel; float2 padding;
};
Texture2D surface : register(t0);
Texture2D<float> shadowMap : register(t1);
SamplerState surfaceSampler : register(s0);
SamplerComparisonState shadowSampler : register(s1);
struct Input { float3 position : POSITION; float4 color : COLOR; float2 uv : TEXCOORD; };
struct Pixel { float4 position : SV_Position; float4 color : COLOR; float3 world : WORLD; float2 uv : TEXCOORD; };

Pixel vertexMain(Input input) {
    Pixel output;
    float4 world = mul(float4(input.position, 1.0), model);
    output.position = mul(world, viewProjection);
    output.color = input.color;
    output.world = world.xyz;
    output.uv = input.uv;
    return output;
}

// Anteil des Lichts, das ankommt: 25 gefilterte Vergleiche ergeben weiche Ränder.
float lit(float3 world) {
    float4 light = mul(float4(world, 1.0), lightViewProjection);
    float2 uv = light.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || light.z > 1.0) return 1.0;
    float sum = 0.0;
    for (int y = -2; y <= 2; ++y)
        for (int x = -2; x <= 2; ++x)
            sum += shadowMap.SampleCmpLevelZero(shadowSampler, uv + float2(x, y) * shadowTexel * 1.3, light.z - 0.0012);
    // Zum Rand der Schattenkarte hin ausblenden.
    float edge = saturate((max(abs(light.x), abs(light.y)) - 0.8) * 5.0);
    return lerp(sum / 25.0, 1.0, edge);
}

float4 pixelMain(Pixel input) : SV_Target {
    clip(cutHeight - input.world.y);
    clip(input.world - clipMin);
    clip(clipMax - input.world);
    if (mode == 2) return float4(input.color.rgb, 1.0);
    // Auch ohne Texturfarben bestimmt das Textur-Alpha die Form (Blätter, Zäune).
    float4 texel = surface.Sample(surfaceSampler, input.uv);
    float alpha = texel.a * input.color.a;
    clip(alpha - alphaCutoff);
    // Flächennormale aus den Bildschirm-Ableitungen.
    float3 normal = normalize(cross(ddx(input.world), ddy(input.world)));
    // Schlagschatten nur auf eher waagrechten Flächen (Boden, Tische): Wände und Türen sind schon
    // gebacken beleuchtet und würden sich sonst selbst verdunkeln.
    float shade = 1.0;
    float level = smoothstep(0.35, 0.75, abs(normal.y));
    if (shadowStrength > 0.0) shade = 1.0 - shadowStrength * level * (1.0 - lit(input.world));
    float light = 0.45 + 0.55 * abs(dot(normal, normalize(float3(0.35, 0.85, 0.4))));
    // Alpha wirkt nur im Durchgang für durchscheinende Flächen (sonst ist kein Blending aktiv).
    if (mode == 3) return float4(texel.rgb * input.color.rgb * shade, alpha);
    if (mode == 1) return float4(input.color.rgb * shade, alpha);
    return float4(tint * light * shade, alpha);
}

// Nur für die Schattenkarte: Ausschnitte (Blätter) werfen keinen vollen Schatten.
void shadowMain(Pixel input) {
    clip(surface.Sample(surfaceSampler, input.uv).a * input.color.a - 0.5);
}
)";

inline constexpr char kPostShader[] = R"(
cbuffer Post : register(b0) {
    float2 sceneSize; float2 outputSize;
    float nearPlane; float farPlane; float2 tanHalfFov;
};
Texture2D colorImage : register(t0);
Texture2D occlusionImage : register(t1);
Texture2DMS<float, 4> depthImage : register(t2);
SamplerState pointSampler : register(s0);
SamplerState linearSampler : register(s1);
struct Pixel { float4 position : SV_Position; float2 uv : TEXCOORD; };

// Ein Dreieck, das den ganzen Schirm deckt.
Pixel vertexMain(uint id : SV_VertexID) {
    Pixel output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return output;
}

float4 copyMain(Pixel input) : SV_Target {
    return float4(colorImage.Sample(linearSampler, input.uv).rgb, 1.0);
}

// Lage im Kameraraum (x rechts, y oben, z nach vorn) aus der umgekehrten Tiefe.
float3 viewPosition(float2 uv) {
    int2 pixel = clamp(int2(uv * sceneSize), int2(0, 0), int2(sceneSize) - 1);
    float depth = depthImage.Load(pixel, 0);
    float z = nearPlane * farPlane / (nearPlane + depth * (farPlane - nearPlane));
    float2 ndc = uv * float2(2.0, -2.0) + float2(-1.0, 1.0);
    return float3(ndc * tanHalfFov * z, z);
}

float occlusionMain(Pixel input) : SV_Target {
    const float radius = 320.0;  // Einheiten der Welt
    float2 texel = 1.0 / sceneSize;
    float3 center = viewPosition(input.uv);
    if (center.z > farPlane * 0.5) return 1.0;
    // Normale aus dem jeweils näheren Nachbarn, damit Kanten nicht verschmieren.
    float3 right = viewPosition(input.uv + float2(texel.x, 0.0)) - center;
    float3 left = center - viewPosition(input.uv - float2(texel.x, 0.0));
    float3 down = viewPosition(input.uv + float2(0.0, texel.y)) - center;
    float3 up = center - viewPosition(input.uv - float2(0.0, texel.y));
    float3 dx = abs(right.z) < abs(left.z) ? right : left;
    float3 dy = abs(down.z) < abs(up.z) ? down : up;
    float3 normal = normalize(cross(dx, dy));
    if (dot(normal, center) > 0.0) normal = -normal;  // zur Kamera
    float screenRadius = min(radius / (center.z * tanHalfFov.y) * 0.5, 0.15);  // in v
    uint2 cell = uint2(input.position.xy) % 4;
    float turn = (cell.x * 4 + cell.y) * (6.2831853 / 16.0);
    float sum = 0.0;
    const int samples = 16;
    for (int i = 0; i < samples; ++i) {
        float reach = (i + 0.7) / samples;
        float angle = turn + i * 2.3999632;
        float2 offset = float2(cos(angle) * outputSize.y / outputSize.x, sin(angle)) * reach * screenRadius;
        float3 delta = viewPosition(input.uv + offset) - center;
        float distance = length(delta) + 1e-3;
        float facing = max(dot(normal, delta) / distance - 0.12, 0.0);
        sum += facing * saturate(1.0 - distance / (radius * 1.5));
    }
    return saturate(1.0 - sum * 2.6 / samples);
}

float4 compositeMain(Pixel input) : SV_Target {
    float2 texel = 2.0 / sceneSize;  // die Verdeckung ist halb so groß
    float occlusion = 0.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            occlusion += occlusionImage.Sample(linearSampler, input.uv + (float2(x, y) - 1.5) * texel).r;
    float3 color = colorImage.Sample(linearSampler, input.uv).rgb;
    return float4(color * (occlusion / 16.0), 1.0);
}

// PS2-Anmutung: 448 Zeilen, waagrecht weich, 16-Bit-Dithering, sanfte Zeilenstruktur.
float4 retroMain(Pixel input) : SV_Target {
    float2 texel = 1.0 / sceneSize;
    float3 color = colorImage.Sample(linearSampler, input.uv).rgb * 0.44;
    color += colorImage.Sample(linearSampler, input.uv + float2(texel.x, 0.0)).rgb * 0.2;
    color += colorImage.Sample(linearSampler, input.uv - float2(texel.x, 0.0)).rgb * 0.2;
    color += colorImage.Sample(linearSampler, input.uv + float2(0.0, texel.y * 0.5)).rgb * 0.08;
    color += colorImage.Sample(linearSampler, input.uv - float2(0.0, texel.y * 0.5)).rgb * 0.08;
    const float bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    uint2 cell = uint2(input.uv * sceneSize) % 4;
    float threshold = (bayer[cell.y * 4 + cell.x] + 0.5) / 16.0 - 0.5;
    color = floor(saturate(color) * 31.0 + 0.5 + threshold * 0.8) / 31.0;
    float scanline = 0.92 + 0.08 * cos((input.uv.y * sceneSize.y - 0.5) * 6.2831853);
    return float4(saturate(color * scanline * 1.04), 1.0);
}
)";

}  // namespace garfield::platform

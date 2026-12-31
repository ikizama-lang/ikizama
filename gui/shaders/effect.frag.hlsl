// U05: the effects of the layers (docs/rendering.md, "Layers"), on premultiplied pixels: a target reduced to half its
// size (one bilinear sample at the corner of four pixels: their mean), and one direction of a separable Gaussian blur
// (its weights from the standard deviation, three of them on each side).

Texture2D<float4> source : register(t0, space2);
SamplerState sourceSampler : register(s0, space2);

cbuffer Effect : register(b0, space3)
{
    // xy: the uv of the source at the bottom right corner of the destination; zw: the size of a pixel of the source in
    // uv.
    float4 mapping;
    // x: 0 reduce, 1 blur along x, 2 blur along y; y: the standard deviation of the blur, in pixels.
    float4 parameters;
};

struct Input
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

float4 main(Input input) : SV_Target0
{
    const float2 uv = input.uv * mapping.xy;
    const uint mode = (uint)parameters.x;
    if (mode == 0) {
        return source.SampleLevel(sourceSampler, uv, 0.0);
    }
    const float sigma = max(parameters.y, 0.01);
    const int radius = min((int)ceil(3.0 * sigma), 32);
    const float2 step = mode == 1 ? float2(mapping.z, 0.0) : float2(0.0, mapping.w);
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    float total = 0.0;
    [loop]
    for (int k = -radius; k <= radius; ++k) {
        const float weight = exp(-(float)(k * k) / (2.0 * sigma * sigma));
        sum += source.SampleLevel(sourceSampler, uv + step * (float)k, 0.0) * weight;
        total += weight;
    }
    return sum / total;
}

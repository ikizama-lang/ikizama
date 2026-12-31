// U05: the vertex shader of the effects of the layers (docs/rendering.md, "Layers"): one triangle that covers the
// viewport (the pixels of the destination), made from the vertex index (no vertex buffer); uv (0, 0) is its top left
// corner, (1, 1) its bottom right one.

struct Output
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Output main(uint id : SV_VertexID)
{
    // (-1, -1), (3, -1), (-1, 3) in clip space (y up).
    const float2 position = float2((id == 1) ? 3.0 : -1.0, (id == 2) ? 3.0 : -1.0);
    Output output;
    output.position = float4(position, 0.0, 1.0);
    output.uv = float2(position.x * 0.5 + 0.5, 0.5 - position.y * 0.5);
    return output;
}

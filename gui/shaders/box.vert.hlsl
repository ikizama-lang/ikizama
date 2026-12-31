// U03: the vertex shader of the boxes (docs/rendering.md). One instance per box, shadow or clip shape, drawn as a quad
// of four vertices (a triangle strip, the corner from SV_VertexID) that covers the shape and its antialiasing (and the
// blur of a shadow). Positions in the local units of the box, mapped to pixels by its affine transform and to clip
// space by the size of the target. U04: a glyph is a quad of the glyph atlas, without margin; its texture coordinates
// are in radii. U05: an image is a box (its margin antialiases its rounded corners) whose texture coordinates are in
// edges.

cbuffer Uniforms : register(b0, space1)
{
    // xy: 2 / width, -2 / height of the target in pixels; zw: -1, 1.
    float4 viewport;
};

struct Input
{
    uint vertex : SV_VertexID;
    // x, y, width, height.
    float4 rect : TEXCOORD0;
    // The linear part of the transform: pixel = (a x + c y + tx, b x + d y + ty).
    float4 linearPart : TEXCOORD1;
    // xy: the translation of the transform.
    float4 translation : TEXCOORD2;
    // Top left, top right, bottom right, bottom left.
    float4 radii : TEXCOORD3;
    // A box: the widths of the border, top, right, bottom, left. A shadow: blur sigma, spread, offset x, offset y. An
    // image: its texture coordinates, u0, v0, u1, v1.
    float4 edges : TEXCOORD4;
    // Premultiplied: the fill of a box, the color of a shadow.
    float4 fill : TEXCOORD5;
    // Premultiplied: the color of the border.
    float4 border : TEXCOORD6;
    // The geometry of the gradient (box.frag.hlsl).
    float4 gradient : TEXCOORD7;
    // x: kind | fill << 4 | color space << 8 | the flags of an image; y: first stop; z: stops.
    uint4 info : TEXCOORD8;
};

struct Output
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    nointerpolation float4 rect : TEXCOORD1;
    nointerpolation float4 radii : TEXCOORD2;
    nointerpolation float4 edges : TEXCOORD3;
    nointerpolation float4 fill : TEXCOORD4;
    nointerpolation float4 border : TEXCOORD5;
    nointerpolation float4 gradient : TEXCOORD6;
    nointerpolation uint4 info : TEXCOORD7;
    // Pixels per local unit.
    nointerpolation float scale : TEXCOORD8;
};

static const uint KindOuterShadow = 1;
static const uint KindGlyph = 4;

Output main(Input input)
{
    const float scale = max(sqrt(abs(input.linearPart.x * input.linearPart.w - input.linearPart.y * input.linearPart.z)),
                            1e-6);
    const uint kind = input.info.x & 15;
    // One pixel of margin for the antialiasing (none for a glyph: its raster has its own).
    const float margin = kind == KindGlyph ? 0.0 : 1.0 / scale;
    float2 lower = input.rect.xy - margin;
    float2 upper = input.rect.xy + input.rect.zw + margin;
    if (kind == KindOuterShadow) {
        const float extent = max(input.edges.y, 0.0) + 3.0 * input.edges.x;
        lower = min(lower, lower + input.edges.zw - extent);
        upper = max(upper, upper + input.edges.zw + extent);
    }
    const float2 corner = float2(input.vertex & 1, (input.vertex >> 1) & 1);
    const float2 local = lerp(lower, upper, corner);
    const float2 pixel = float2(input.linearPart.x * local.x + input.linearPart.z * local.y,
                                input.linearPart.y * local.x + input.linearPart.w * local.y) +
                         input.translation.xy;

    Output output;
    output.position = float4(pixel * viewport.xy + viewport.zw, 0.0, 1.0);
    // A glyph: its texture coordinates instead of its position.
    output.local = kind == KindGlyph ? lerp(input.radii.xy, input.radii.zw, corner) : local;
    output.rect = input.rect;
    output.radii = input.radii;
    output.edges = input.edges;
    output.fill = input.fill;
    output.border = input.border;
    output.gradient = input.gradient;
    output.info = input.info;
    output.scale = scale;
    return output;
}

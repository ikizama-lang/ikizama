// U03: the fragment shader of the boxes (docs/rendering.md): rounded rectangles with a border, a solid or gradient
// fill, outer and inner shadows and the shapes of the clips, evaluated with signed distance functions in the local
// units of the box and antialiased analytically (the distance in pixels gives the coverage). Colors premultiplied, in
// sRGB; the gradients interpolate in the color space of the gradient and are dithered. U04: the glyphs, sampled from
// a page of the glyph atlas. U05: the images, rounded boxes that sample a texture (a page of the atlas, a texture of
// their own, a layer): their pixels multiplied by a color, painted with a color or a gradient (a monochrome icon, a
// path), or through a color matrix (a layer).

struct Stop
{
    // Premultiplied, in the color space of the gradient.
    float4 color;
    // x: the offset, 0–1.
    float4 offset;
};

// SDL_GPU: the sampled textures first, then the storage buffers.
Texture2D<float4> atlas : register(t0, space2);
SamplerState atlasSampler : register(s0, space2);
StructuredBuffer<Stop> stops : register(t1, space2);

struct Input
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
    nointerpolation float scale : TEXCOORD8;
};

static const uint KindBox = 0;
static const uint KindOuterShadow = 1;
static const uint KindInnerShadow = 2;
static const uint KindClip = 3;
static const uint KindGlyph = 4;
static const uint KindImage = 5;

static const uint FillSolid = 0;
static const uint FillLinear = 1;
static const uint FillRadial = 2;
static const uint FillColorMatrix = 4;

static const uint FlagColorize = 1u << 12;
static const uint FlagTile = 1u << 13;

static const uint SpaceSrgb = 0;
static const uint SpaceLinear = 1;

static const float Pi = 3.14159265358979;

// The signed distance from p (relative to the center) to a rectangle of the half size with the radii (top left, top
// right, bottom right, bottom left; y down); negative inside.
float roundedBoxDistance(float2 p, float2 halfSize, float4 radii)
{
    const float2 side = p.x > 0.0 ? radii.yz : radii.xw;
    const float radius = p.y > 0.0 ? side.y : side.x;
    const float2 q = abs(p) - halfSize + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

// The radius of the corner of the quadrant of p (relative to the center).
float cornerRadius(float2 p, float4 radii)
{
    const float2 side = p.x > 0.0 ? radii.yz : radii.xw;
    return p.y > 0.0 ? side.y : side.x;
}

float coverage(float distance, float scale)
{
    return saturate(0.5 - distance * scale);
}

// The shadow of a rounded rectangle blurred by a Gaussian (after Evan Wallace, "Fast rounded rectangle shadows"): exact
// along x through the error function, integrated along y with four samples.
float gaussian(float x, float sigma)
{
    return exp(-(x * x) / (2.0 * sigma * sigma)) / (sqrt(2.0 * Pi) * sigma);
}

float2 erf2(float2 x)
{
    const float2 s = sign(x);
    const float2 a = abs(x);
    x = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a;
    x *= x;
    return s - s / (x * x);
}

float shadowX(float x, float y, float sigma, float corner, float2 halfSize)
{
    const float delta = min(halfSize.y - corner - abs(y), 0.0);
    const float curved = halfSize.x - corner + sqrt(max(0.0, corner * corner - delta * delta));
    const float2 integral = 0.5 + 0.5 * erf2((x + float2(-curved, curved)) * (sqrt(0.5) / sigma));
    return integral.y - integral.x;
}

float blurredBox(float2 lower, float2 upper, float4 radii, float2 position, float sigma)
{
    upper = max(upper, lower);
    const float2 center = (lower + upper) * 0.5;
    const float2 halfSize = (upper - lower) * 0.5;
    const float2 p = position - center;
    const float corner = min(cornerRadius(p, radii), min(halfSize.x, halfSize.y));
    const float low = p.y - halfSize.y;
    const float high = p.y + halfSize.y;
    const float start = clamp(-3.0 * sigma, low, high);
    const float end = clamp(3.0 * sigma, low, high);
    const float step = (end - start) / 4.0;
    float y = start + step * 0.5;
    float value = 0.0;
    for (int i = 0; i < 4; ++i) {
        value += shadowX(p.x, p.y - y, sigma, corner, halfSize) * gaussian(y, sigma) * step;
        y += step;
    }
    return value;
}

float3 srgbFromLinear(float3 c)
{
    c = saturate(c);
    return select(c <= 0.0031308, c * 12.92, 1.055 * pow(c, 1.0 / 2.4) - 0.055);
}

float3 linearFromOklab(float3 lab)
{
    const float l = lab.x + 0.3963377774 * lab.y + 0.2158037573 * lab.z;
    const float m = lab.x - 0.1055613458 * lab.y - 0.0638541728 * lab.z;
    const float s = lab.x - 0.0894841775 * lab.y - 1.2914855480 * lab.z;
    const float3 lms = float3(l * l * l, m * m * m, s * s * s);
    return float3(4.0767416621 * lms.x - 3.3077115913 * lms.y + 0.2309699292 * lms.z,
                  -1.2684380046 * lms.x + 2.6097574011 * lms.y - 0.3413193965 * lms.z,
                  -0.0041960863 * lms.x - 0.7034186147 * lms.y + 1.7076147010 * lms.z);
}

// A premultiplied color of the space as premultiplied sRGB.
float4 srgbFromSpace(float4 color, uint space)
{
    if (color.a <= 0.0) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float3 straight = color.rgb / color.a;
    if (space == SpaceLinear) {
        straight = srgbFromLinear(straight);
    }
    else if (space != SpaceSrgb) {
        straight = srgbFromLinear(linearFromOklab(straight));
    }
    return float4(saturate(straight) * color.a, color.a);
}

// Interleaved gradient noise (Jimenez), -0.5–0.5: dithers the gradients against banding.
float dither(float2 pixel)
{
    return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))) - 0.5;
}

float4 paint(Input input)
{
    const uint fill = (input.info.x >> 4) & 15;
    if (fill == FillSolid) {
        return input.fill;
    }
    const float4 g = input.gradient;
    float t;
    if (fill == FillLinear) {
        const float2 direction = g.zw - g.xy;
        t = dot(input.local - g.xy, direction) / max(dot(direction, direction), 1e-12);
    }
    else if (fill == FillRadial) {
        t = length((input.local - g.xy) / max(g.zw, 1e-6));
    }
    else {
        // Conic: clockwise from the top, starting at the angle g.z (radians).
        const float2 d = input.local - g.xy;
        t = frac((atan2(d.x, -d.y) - g.z) / (2.0 * Pi));
    }
    t = saturate(t);
    const uint first = input.info.y;
    const uint count = input.info.z;
    // The last segment that starts before t. Every pixel goes through all of them: with a loop left as soon as the segment
    // is found, the software renderer of Direct3D gives a wrong color to the pixels whose neighbour leaves it before.
    float4 color = stops[first].color;
    for (uint i = 1; i < count; ++i) {
        const Stop a = stops[first + i - 1];
        const Stop b = stops[first + i];
        const float span = b.offset.x - a.offset.x;
        const float position = span > 0.0 ? saturate((t - a.offset.x) / span) : 1.0;
        color = t > a.offset.x ? lerp(a.color, b.color, position) : color;
    }
    float4 result = srgbFromSpace(color, (input.info.x >> 8) & 15);
    result.rgb = saturate(result.rgb + dither(input.position.xy) / 255.0 * result.a);
    return result;
}

// The coverage of a glyph for the color of its text. The blending is in sRGB, where a coverage reads darker than it
// is: dark text looks right, light text on a dark background thin. The coverage of light text is raised (a gamma that
// goes with the luminance of the color, as the text renderers of the browsers do).
float glyphCoverage(float coverage, float4 color)
{
    const float3 straight = color.a > 0.0 ? color.rgb / color.a : float3(0.0, 0.0, 0.0);
    const float luminance = dot(straight, float3(0.2126, 0.7152, 0.0722));
    return pow(saturate(coverage), lerp(1.0, 0.7, luminance));
}

// U05: the texture coordinates of an image at the point: across its rectangle, or repeated from an origin.
float2 imageCoordinates(Input input)
{
    if ((input.info.x & FlagTile) != 0) {
        return (input.local - input.gradient.xy) / max(input.gradient.zw, 1e-6);
    }
    const float2 t = (input.local - input.rect.xy) / max(input.rect.zw, 1e-6);
    return lerp(input.edges.xy, input.edges.zw, t);
}

// U05: a premultiplied color through the color matrix of the stops from first (the straight color, as CSS's filters).
float4 colorMatrix(float4 color, uint first)
{
    const float3 straight = color.a > 0.0 ? color.rgb / color.a : float3(0.0, 0.0, 0.0);
    const float4 c = float4(straight, color.a);
    const float4 result = saturate(float4(dot(stops[first].color, c), dot(stops[first].offset, c),
                                          dot(stops[first + 1].color, c), dot(stops[first + 1].offset, c)) +
                                   stops[first + 2].color);
    return float4(result.rgb * result.a, result.a);
}

float4 main(Input input) : SV_Target0
{
    const uint kind = input.info.x & 15;
    // The derivatives of the texture coordinates of an image, while every pixel of the quad runs this code.
    const float2 uv = imageCoordinates(input);
    const float2 uvX = ddx(uv);
    const float2 uvY = ddy(uv);
    if (kind == KindImage) {
        float2 coordinates = uv;
        if ((input.info.x & FlagTile) == 0) {
            // Clamped half a pixel inside its rectangle of the texture: a part of an atlas page never reads its
            // neighbours.
            uint width;
            uint height;
            atlas.GetDimensions(width, height);
            const float2 halfTexel = 0.5 / float2(max(width, 1u), max(height, 1u));
            const float2 low = min(input.edges.xy, input.edges.zw) + halfTexel;
            const float2 high = max(input.edges.xy, input.edges.zw) - halfTexel;
            coordinates = clamp(uv, min(low, high), max(low, high));
        }
        float4 texel = atlas.SampleGrad(atlasSampler, coordinates, uvX, uvY);
        float4 color;
        if ((input.info.x & FlagColorize) != 0) {
            color = paint(input) * texel.a;
        }
        else {
            if (((input.info.x >> 4) & 15) == FillColorMatrix) {
                texel = colorMatrix(texel, input.info.y);
            }
            color = texel * input.fill;
        }
        const float2 halfSize = input.rect.zw * 0.5;
        const float2 center = input.rect.xy + halfSize;
        return color * coverage(roundedBoxDistance(input.local - center, halfSize, input.radii), input.scale);
    }
    if (kind == KindGlyph) {
        const float4 texel = atlas.SampleLevel(atlasSampler, input.local, 0.0);
        if (input.info.y != 0) {
            // A color glyph: its own colors, the alpha of the text.
            return texel * input.fill.a;
        }
        return input.fill * glyphCoverage(texel.a, input.fill);
    }
    const float2 halfSize = input.rect.zw * 0.5;
    const float2 center = input.rect.xy + halfSize;
    const float outer = coverage(roundedBoxDistance(input.local - center, halfSize, input.radii), input.scale);

    if (kind == KindBox) {
        const float4 widths = input.edges;
        float inner = outer;
        if (any(widths > 0.0)) {
            const float2 lower = input.rect.xy + widths.wx;
            const float2 upper = input.rect.xy + input.rect.zw - widths.yz;
            inner = 0.0;
            if (all(upper > lower)) {
                const float4 innerRadii =
                    max(input.radii - float4(max(widths.w, widths.x), max(widths.x, widths.y),
                                             max(widths.y, widths.z), max(widths.z, widths.w)),
                        0.0);
                const float2 innerHalf = (upper - lower) * 0.5;
                inner = coverage(roundedBoxDistance(input.local - lower - innerHalf, innerHalf, innerRadii),
                                 input.scale);
            }
        }
        return paint(input) * inner + input.border * (outer - inner);
    }
    if (kind == KindClip) {
        // Only the stencil is written: the pixels whose center is inside the shape.
        if (outer < 0.5) {
            discard;
        }
        return float4(0.0, 0.0, 0.0, 0.0);
    }

    // The shadows: edges = blur sigma, spread, offset.
    const float sigma = max(input.edges.x, 0.5 / input.scale);
    const float spread = input.edges.y;
    const float2 offset = input.edges.zw;
    if (kind == KindOuterShadow) {
        const float4 radii = max(input.radii + spread * float4(input.radii > 0.0), 0.0);
        const float shadow = blurredBox(input.rect.xy + offset - spread, input.rect.xy + input.rect.zw + offset + spread,
                                        radii, input.local, sigma);
        // Not under the box.
        return input.fill * saturate(shadow) * (1.0 - outer);
    }
    // Inner: the box minus its blurred hole.
    const float4 radii = max(input.radii - spread, 0.0);
    const float hole = blurredBox(input.rect.xy + offset + spread, input.rect.xy + input.rect.zw + offset - spread,
                                  radii, input.local, sigma);
    return input.fill * saturate(1.0 - hole) * outer;
}

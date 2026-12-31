#pragma once

// U03: the geometry of the renderer, in logical units (the pixels of a display at scale 1, WindowGeometry) or in the
// local units of a transform.
#include <algorithm>
#include <cmath>

namespace ikizama::gui {

struct Point
{
    float x = 0;
    float y = 0;

    friend bool operator==(const Point&, const Point&) = default;
};

struct Size
{
    float width = 0;
    float height = 0;

    friend bool operator==(const Size&, const Size&) = default;
};

struct Rect
{
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;

    friend bool operator==(const Rect&, const Rect&) = default;

    [[nodiscard]] float right() const
    {
        return x + width;
    }
    [[nodiscard]] float bottom() const
    {
        return y + height;
    }
    [[nodiscard]] bool empty() const
    {
        return !(width > 0) || !(height > 0);
    }
    [[nodiscard]] bool contains(Point point) const
    {
        return point.x >= x && point.x < right() && point.y >= y && point.y < bottom();
    }
    // U07: the common part (empty when they do not meet).
    [[nodiscard]] Rect intersected(const Rect& other) const
    {
        const float left = std::max(x, other.x);
        const float top = std::max(y, other.y);
        const float right = std::min(this->right(), other.right());
        const float bottom = std::min(this->bottom(), other.bottom());
        return {left, top, std::max(0.0f, right - left), std::max(0.0f, bottom - top)};
    }
};

// The radii of the corners of a rounded rectangle (circular corners).
struct CornerRadii
{
    float topLeft = 0;
    float topRight = 0;
    float bottomRight = 0;
    float bottomLeft = 0;

    friend bool operator==(const CornerRadii&, const CornerRadii&) = default;

    [[nodiscard]] static constexpr CornerRadii all(float radius)
    {
        return {radius, radius, radius, radius};
    }
    [[nodiscard]] bool isZero() const
    {
        return !(topLeft > 0) && !(topRight > 0) && !(bottomRight > 0) && !(bottomLeft > 0);
    }
};

// The widths of the sides of a border.
struct BorderWidths
{
    float top = 0;
    float right = 0;
    float bottom = 0;
    float left = 0;

    friend bool operator==(const BorderWidths&, const BorderWidths&) = default;

    [[nodiscard]] static constexpr BorderWidths all(float width)
    {
        return {width, width, width, width};
    }
    [[nodiscard]] bool isZero() const
    {
        return !(top > 0) && !(right > 0) && !(bottom > 0) && !(left > 0);
    }
};

// U09: the point is inside the rectangle with its rounded corners (the hit test of a Rectangle).
[[nodiscard]] inline bool roundedRectContains(const Rect& rect, const CornerRadii& radii, Point point)
{
    if (!rect.contains(point)) {
        return false;
    }

    // The corner the point is nearest to, and whether it is outside the circle of that corner.
    const bool left = point.x < rect.x + rect.width / 2;
    const bool top = point.y < rect.y + rect.height / 2;
    const float radius =
        std::min({top ? (left ? radii.topLeft : radii.topRight) : (left ? radii.bottomLeft : radii.bottomRight),
                  rect.width / 2,
                  rect.height / 2});
    if (!(radius > 0)) {
        return true;
    }

    const float centerX = left ? rect.x + radius : rect.right() - radius;
    const float centerY = top ? rect.y + radius : rect.bottom() - radius;
    const float dx = left ? std::min(0.0f, point.x - centerX) : std::max(0.0f, point.x - centerX);
    const float dy = top ? std::min(0.0f, point.y - centerY) : std::max(0.0f, point.y - centerY);
    return dx * dx + dy * dy <= radius * radius;
}

// A 2D affine transform: (x, y) → (a x + c y + tx, b x + d y + ty).
struct Transform
{
    float a = 1;
    float b = 0;
    float c = 0;
    float d = 1;
    float tx = 0;
    float ty = 0;

    friend bool operator==(const Transform&, const Transform&) = default;

    [[nodiscard]] static constexpr Transform translation(float x, float y)
    {
        return {1, 0, 0, 1, x, y};
    }
    [[nodiscard]] static constexpr Transform scaling(float sx, float sy)
    {
        return {sx, 0, 0, sy, 0, 0};
    }
    // Clockwise on the screen (y goes down), in radians.
    [[nodiscard]] static Transform rotation(float radians)
    {
        const float cosine = std::cos(radians);
        const float sine = std::sin(radians);
        return {cosine, sine, -sine, cosine, 0, 0};
    }
    // The transform that applies other first, then this one.
    [[nodiscard]] constexpr Transform operator*(const Transform& other) const
    {
        return {a * other.a + c * other.b,
                b * other.a + d * other.b,
                a * other.c + c * other.d,
                b * other.c + d * other.d,
                a * other.tx + c * other.ty + tx,
                b * other.tx + d * other.ty + ty};
    }
    [[nodiscard]] constexpr Point apply(Point point) const
    {
        return {a * point.x + c * point.y + tx, b * point.x + d * point.y + ty};
    }
    // U07: the transform that undoes this one; a transform that flattens the plane (a scale of 0) has none: the
    // identity.
    [[nodiscard]] Transform inverted() const
    {
        const float determinant = a * d - b * c;

        if (determinant == 0 || !std::isfinite(determinant)) {
            return {};
        }

        const float inverse = 1 / determinant;
        return {d * inverse,
                -b * inverse,
                -c * inverse,
                a * inverse,
                (c * ty - d * tx) * inverse,
                (b * tx - a * ty) * inverse};
    }
    [[nodiscard]] bool isIdentity() const
    {
        return *this == Transform{};
    }
    // Only a scale and a translation: rectangles stay rectangles aligned to the pixels.
    [[nodiscard]] constexpr bool axisAligned() const
    {
        return b == 0 && c == 0;
    }
    // The bounding box of the rectangle once transformed.
    [[nodiscard]] Rect bounds(const Rect& rect) const
    {
        const Point corners[] = {apply({rect.x, rect.y}),
                                 apply({rect.right(), rect.y}),
                                 apply({rect.x, rect.bottom()}),
                                 apply({rect.right(), rect.bottom()})};
        float left = corners[0].x;
        float top = corners[0].y;
        float right = left;
        float bottom = top;

        for (const Point& corner : corners) {
            left = std::min(left, corner.x);
            top = std::min(top, corner.y);
            right = std::max(right, corner.x);
            bottom = std::max(bottom, corner.y);
        }

        return {left, top, right - left, bottom - top};
    }
};

} // namespace ikizama::gui

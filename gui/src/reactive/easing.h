#pragma once

// U15: the curves of the animations (docs/animations.md). A curve maps the fraction of the time elapsed, t in [0, 1],
// to the fraction of the change done; every curve gives 0 at 0 and 1 at 1 (the back and elastic ones overshoot in
// between). A curve has a name, the one the scripts write: `linear`, `in-quad`, `out-cubic`, `in-out-sine`, ..., the
// keywords of CSS (`ease`, `ease-in`, `ease-out`, `ease-in-out`) and `cubic-bezier(x1, y1, x2, y2)`.
//
// A spring (Spring) is not a curve: it moves a value towards a target with a velocity, and is said by its duration (how
// long it takes, about) and its bounce, as Apple's springs are: bounce 0 does not overshoot, 0.3 bounces a little, a
// negative one is slower than critical.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

// The named curves (easings.net); In starts slowly, Out ends slowly, InOut does both.
enum class Ease : std::uint8_t {
    Linear,
    QuadIn,
    QuadOut,
    QuadInOut,
    CubicIn,
    CubicOut,
    CubicInOut,
    QuartIn,
    QuartOut,
    QuartInOut,
    SineIn,
    SineOut,
    SineInOut,
    ExpoIn,
    ExpoOut,
    ExpoInOut,
    BackIn,
    BackOut,
    BackInOut,
    ElasticOut,
    BounceOut,
};

// The curve at t (clamped to [0, 1]).
[[nodiscard]] float ease(Ease curve, float t);

// A CSS cubic-bezier(x1, y1, x2, y2) timing function: x is the time, y the progress, the end points are (0, 0) and
// (1, 1). x1 and x2 are clamped to [0, 1], so x is monotonic.
class CubicBezier
{
public:
    CubicBezier(float x1, float y1, float x2, float y2);

    [[nodiscard]] float operator()(float t) const;

    [[nodiscard]] float x1() const
    {
        return m_x1;
    }
    [[nodiscard]] float y1() const
    {
        return m_y1;
    }
    [[nodiscard]] float x2() const
    {
        return m_x2;
    }
    [[nodiscard]] float y2() const
    {
        return m_y2;
    }

    bool operator==(const CubicBezier& other) const
    {
        return m_x1 == other.m_x1 && m_y1 == other.m_y1 && m_x2 == other.m_x2 && m_y2 == other.m_y2;
    }

private:
    [[nodiscard]] double sampleX(double s) const;
    [[nodiscard]] double sampleY(double s) const;
    [[nodiscard]] double slopeX(double s) const;

    float m_x1, m_y1, m_x2, m_y2;
    // The polynomial coefficients: x(s) = ((ax s + bx) s + cx) s.
    double m_ax, m_bx, m_cx;
    double m_ay, m_by, m_cy;
};

// A curve: a named one or a cubic Bézier.
class Easing
{
public:
    Easing(Ease curve = Ease::Linear) : m_curve(curve), m_bezier(0, 0, 1, 1), m_isBezier(false)
    {
    }
    Easing(const CubicBezier& bezier) : m_curve(Ease::Linear), m_bezier(bezier), m_isBezier(true)
    {
    }

    [[nodiscard]] float operator()(float t) const
    {
        return m_isBezier ? m_bezier(t) : ease(m_curve, t);
    }
    [[nodiscard]] bool isBezier() const
    {
        return m_isBezier;
    }
    [[nodiscard]] Ease curve() const
    {
        return m_curve;
    }
    [[nodiscard]] const CubicBezier& bezier() const
    {
        return m_bezier;
    }

    bool operator==(const Easing& other) const
    {
        return m_isBezier == other.m_isBezier && (m_isBezier ? m_bezier == other.m_bezier : m_curve == other.m_curve);
    }

private:
    Ease m_curve;
    CubicBezier m_bezier;
    bool m_isBezier;
};

// The curve of a name (`out-cubic`, `ease-in-out`, `cubic-bezier(0.2, 0, 0, 1)`); nullopt for another text.
[[nodiscard]] std::optional<Easing> parseEasing(std::string_view name);
// The names of the curves, in the order of Ease, then the keywords of CSS (for the messages and the completion).
[[nodiscard]] const std::vector<std::string_view>& easingNames();
// The name of a curve, as parseEasing() reads it.
[[nodiscard]] std::string easingName(const Easing& easing);

// A spring: how long it takes to get there, about (seconds: the period of the spring without damping), and how much it
// bounces (0: none, critically damped; up to 1, exclusive; below 0, overdamped).
struct Spring
{
    double duration = 0.4;
    double bounce = 0;

    friend bool operator==(const Spring&, const Spring&) = default;
};

// The state of a spring: how far from the target (displacement, target minus value is not it: value minus target) and
// how fast it moves, at a time after a state.
struct SpringState
{
    double displacement = 0;
    double velocity = 0;
};
[[nodiscard]] SpringState springAt(const Spring& spring, SpringState start, double seconds);
// The state is still: close enough to the target, slowly enough, for a change of the size given (the distance at the
// start, or 1).
[[nodiscard]] bool springSettled(const SpringState& state, double scale);

} // namespace ikizama::gui

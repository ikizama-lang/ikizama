#include "reactive/easing.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <ios>
#include <locale>
#include <numbers>
#include <sstream>

namespace ikizama::gui {

namespace {

constexpr float Pi = std::numbers::pi_v<float>;
// The overshoot of the Back curves (about 10%).
constexpr float BackOvershoot = 1.70158f;

float bounceOut(float t)
{
    constexpr float n = 7.5625f;
    constexpr float d = 2.75f;

    if (t < 1 / d) {
        return n * t * t;
    }

    if (t < 2 / d) {
        t -= 1.5f / d;
        return n * t * t + 0.75f;
    }

    if (t < 2.5f / d) {
        t -= 2.25f / d;
        return n * t * t + 0.9375f;
    }

    t -= 2.625f / d;
    return n * t * t + 0.984375f;
}

// The InOut of a curve: its In on the first half, mirrored on the second.
template <typename In>
float inOut(float t, In in)
{
    return t < 0.5f ? in(2 * t) / 2 : 1 - in(2 - 2 * t) / 2;
}

} // namespace

float ease(Ease curve, float t)
{
    t = std::clamp(t, 0.0f, 1.0f);

    // The exact end points, whatever the rounding of the formulas.
    if (t == 0 || t == 1) {
        return t;
    }

    const auto power = [](int n) {
        return [n](float x) {
            return std::pow(x, static_cast<float>(n));
        };
    };
    const auto sineIn = [](float x) {
        return 1 - std::cos(x * Pi / 2);
    };
    const auto expoIn = [](float x) {
        return std::pow(2.0f, 10 * x - 10);
    };
    const auto backIn = [](float x) {
        return x * x * ((BackOvershoot + 1) * x - BackOvershoot);
    };

    switch (curve) {
        case Ease::Linear:
            return t;
        case Ease::QuadIn:
            return t * t;
        case Ease::QuadOut:
            return 1 - (1 - t) * (1 - t);
        case Ease::QuadInOut:
            return inOut(t, power(2));
        case Ease::CubicIn:
            return t * t * t;
        case Ease::CubicOut:
            return 1 - std::pow(1 - t, 3.0f);
        case Ease::CubicInOut:
            return inOut(t, power(3));
        case Ease::QuartIn:
            return std::pow(t, 4.0f);
        case Ease::QuartOut:
            return 1 - std::pow(1 - t, 4.0f);
        case Ease::QuartInOut:
            return inOut(t, power(4));
        case Ease::SineIn:
            return sineIn(t);
        case Ease::SineOut:
            return std::sin(t * Pi / 2);
        case Ease::SineInOut:
            return (1 - std::cos(t * Pi)) / 2;
        case Ease::ExpoIn:
            return expoIn(t);
        case Ease::ExpoOut:
            return 1 - expoIn(1 - t);
        case Ease::ExpoInOut:
            return inOut(t, expoIn);
        case Ease::BackIn:
            return backIn(t);
        case Ease::BackOut:
            return 1 - backIn(1 - t);
        case Ease::BackInOut:
            return inOut(t, backIn);
        case Ease::ElasticOut:
            return std::pow(2.0f, -10 * t) * std::sin((t * 10 - 0.75f) * (2 * Pi / 3)) + 1;
        case Ease::BounceOut:
            return bounceOut(t);
    }

    return t;
}

CubicBezier::CubicBezier(float x1, float y1, float x2, float y2)
    : m_x1(std::clamp(x1, 0.0f, 1.0f))
    , m_y1(y1)
    , m_x2(std::clamp(x2, 0.0f, 1.0f))
    , m_y2(y2)
{
    const double px1 = std::clamp(x1, 0.0f, 1.0f);
    const double px2 = std::clamp(x2, 0.0f, 1.0f);
    m_cx = 3 * px1;
    m_bx = 3 * (px2 - px1) - m_cx;
    m_ax = 1 - m_cx - m_bx;
    m_cy = 3 * static_cast<double>(y1);
    m_by = 3 * (static_cast<double>(y2) - y1) - m_cy;
    m_ay = 1 - m_cy - m_by;
}

double CubicBezier::sampleX(double s) const
{
    return ((m_ax * s + m_bx) * s + m_cx) * s;
}

double CubicBezier::sampleY(double s) const
{
    return ((m_ay * s + m_by) * s + m_cy) * s;
}

double CubicBezier::slopeX(double s) const
{
    return (3 * m_ax * s + 2 * m_bx) * s + m_cx;
}

float CubicBezier::operator()(float t) const
{
    const double x = std::clamp(static_cast<double>(t), 0.0, 1.0);

    if (x == 0 || x == 1) {
        return static_cast<float>(x);
    }

    constexpr double Epsilon = 1e-7;
    // The parameter s with x(s) = x: Newton's method, then bisection if it does not converge (flat slopes).
    double s = x;

    for (int i = 0; i < 8; ++i) {
        const double error = sampleX(s) - x;

        if (std::abs(error) < Epsilon) {
            return static_cast<float>(sampleY(s));
        }

        const double slope = slopeX(s);

        if (std::abs(slope) < 1e-6) {
            break;
        }

        s -= error / slope;
    }

    double low = 0;
    double high = 1;
    s = x;

    while (high - low > Epsilon) {
        const double value = sampleX(s);

        if (std::abs(value - x) < Epsilon) {
            break;
        }

        (value < x ? low : high) = s;
        s = (low + high) / 2;
    }

    return static_cast<float>(sampleY(s));
}

namespace {

// The names of Ease, in its order.
constexpr std::array<std::string_view, 21> CurveNames{
    "linear",   "in-quad",     "out-quad",     "in-out-quad", "in-cubic",    "out-cubic",   "in-out-cubic",
    "in-quart", "out-quart",   "in-out-quart", "in-sine",     "out-sine",    "in-out-sine", "in-expo",
    "out-expo", "in-out-expo", "in-back",      "out-back",    "in-out-back", "out-elastic", "out-bounce",
};

struct Keyword
{
    std::string_view name;
    float x1, y1, x2, y2;
};

// CSS's keywords.
constexpr std::array<Keyword, 4> Keywords{{
    {"ease", 0.25f, 0.1f, 0.25f, 1.0f},
    {"ease-in", 0.42f, 0.0f, 1.0f, 1.0f},
    {"ease-out", 0.0f, 0.0f, 0.58f, 1.0f},
    {"ease-in-out", 0.42f, 0.0f, 0.58f, 1.0f},
}};

std::string_view trimmed(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
        text.remove_prefix(1);
    }

    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
        text.remove_suffix(1);
    }

    return text;
}

std::optional<float> number(std::string_view text)
{
    text = trimmed(text);

    // Whatever the locale of the application (std::from_chars of the reals is missing in Apple libc++).
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    float value = 0;
    in >> std::noskipws >> value;

    if (in.fail() || in.peek() != std::istringstream::traits_type::eof() || !std::isfinite(value)) {
        return std::nullopt;
    }

    return value;
}

std::string shortest(float value)
{
    std::array<char, 32> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    return error == std::errc() ? std::string(buffer.data(), end) : std::string("0");
}

} // namespace

std::optional<Easing> parseEasing(std::string_view name)
{
    name = trimmed(name);

    for (std::size_t index = 0; index < CurveNames.size(); ++index) {
        if (CurveNames[index] == name) {
            return Easing(Ease(index));
        }
    }

    for (const Keyword& keyword : Keywords) {
        if (keyword.name == name) {
            return Easing(CubicBezier(keyword.x1, keyword.y1, keyword.x2, keyword.y2));
        }
    }

    constexpr std::string_view Bezier = "cubic-bezier(";

    if (!name.starts_with(Bezier) || !name.ends_with(")")) {
        return std::nullopt;
    }

    std::string_view arguments = name.substr(Bezier.size(), name.size() - Bezier.size() - 1);
    std::array<float, 4> values{};

    for (std::size_t index = 0; index < values.size(); ++index) {
        const auto comma = arguments.find(',');

        if ((comma == std::string_view::npos) != (index == values.size() - 1)) {
            return std::nullopt;
        }

        const auto value = number(arguments.substr(0, comma));

        if (!value) {
            return std::nullopt;
        }

        values[index] = *value;
        arguments = comma == std::string_view::npos ? std::string_view() : arguments.substr(comma + 1);
    }

    // As CSS: the times are in [0, 1].
    if (values[0] < 0 || values[0] > 1 || values[2] < 0 || values[2] > 1) {
        return std::nullopt;
    }

    return Easing(CubicBezier(values[0], values[1], values[2], values[3]));
}

const std::vector<std::string_view>& easingNames()
{
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> all(CurveNames.begin(), CurveNames.end());

        for (const Keyword& keyword : Keywords) {
            all.push_back(keyword.name);
        }

        return all;
    }();
    return names;
}

std::string easingName(const Easing& easing)
{
    if (!easing.isBezier()) {
        return std::string(CurveNames[std::size_t(easing.curve())]);
    }

    const CubicBezier& bezier = easing.bezier();

    for (const Keyword& keyword : Keywords) {
        if (bezier == CubicBezier(keyword.x1, keyword.y1, keyword.x2, keyword.y2)) {
            return std::string(keyword.name);
        }
    }

    return "cubic-bezier(" + shortest(bezier.x1()) + ", " + shortest(bezier.y1()) + ", " + shortest(bezier.x2()) +
           ", " + shortest(bezier.y2()) + ")";
}

// The spring: m x'' + c x' + k x = 0 with m = 1, its natural angular frequency w0 = 2 pi / duration and its damping
// ratio z = 1 - bounce (1 / (1 + bounce) below 0, as Apple's): the closed form of each regime, exact at any time (the
// frames may come at any pace).
SpringState springAt(const Spring& spring, SpringState start, double seconds)
{
    const double duration = std::max(spring.duration, 1e-3);
    const double bounce = std::clamp(spring.bounce, -0.99, 0.99);
    const double w0 = 2 * std::numbers::pi / duration;
    const double z = bounce >= 0 ? 1 - bounce : 1 / (1 + bounce);
    const double x0 = start.displacement;
    const double v0 = start.velocity;
    const double t = std::max(seconds, 0.0);

    if (std::abs(z - 1) < 1e-6) {
        // Critical.
        const double decay = std::exp(-w0 * t);
        const double b = v0 + w0 * x0;
        return {decay * (x0 + b * t), decay * (b - w0 * (x0 + b * t))};
    }

    if (z < 1) {
        // Under damped: it oscillates.
        const double wd = w0 * std::sqrt(1 - z * z);
        const double decay = std::exp(-z * w0 * t);
        const double b = (v0 + z * w0 * x0) / wd;
        const double cosine = std::cos(wd * t);
        const double sine = std::sin(wd * t);
        const double x = decay * (x0 * cosine + b * sine);
        const double v = decay * ((b * wd - z * w0 * x0) * cosine - (x0 * wd + z * w0 * b) * sine);
        return {x, v};
    }

    // Over damped.
    const double root = std::sqrt(z * z - 1);
    const double r1 = -w0 * (z - root);
    const double r2 = -w0 * (z + root);
    const double c1 = (v0 - r2 * x0) / (r1 - r2);
    const double c2 = x0 - c1;
    const double e1 = std::exp(r1 * t);
    const double e2 = std::exp(r2 * t);
    return {c1 * e1 + c2 * e2, c1 * r1 * e1 + c2 * r2 * e2};
}

bool springSettled(const SpringState& state, double scale)
{
    const double size = std::max(std::abs(scale), 1e-9);
    return std::abs(state.displacement) <= 1e-3 * size && std::abs(state.velocity) <= 1e-2 * size;
}

} // namespace ikizama::gui

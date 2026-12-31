#include "items/layoutsolver.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ikizama::gui {

void normalize(LayoutSegment& segment)
{
    const auto valid = [](float value, float otherwise) {
        return std::isnan(value) ? otherwise : std::max(0.0f, value);
    };
    segment.minimum = valid(segment.minimum, 0);
    segment.maximum = std::max(valid(segment.maximum, Unlimited), segment.minimum);
    segment.preferred = std::clamp(valid(segment.preferred, 0), segment.minimum, segment.maximum);

    if (!segment.fill) {
        segment.maximum = segment.preferred;
    }

    if (!(segment.stretch > 0) || !std::isfinite(segment.stretch)) {
        segment.stretch = 0;
    }
}

LayoutSegment sumSegments(std::span<const LayoutSegment> segments, float spacing)
{
    LayoutSegment sum;
    sum.maximum = 0;

    for (const LayoutSegment& segment : segments) {
        sum.minimum += segment.minimum;
        sum.preferred += segment.preferred;
        sum.maximum += segment.maximum;
        sum.fill = sum.fill || segment.fill;
    }

    if (segments.size() > 1) {
        const float gaps = spacing * float(segments.size() - 1);
        sum.minimum += gaps;
        sum.preferred += gaps;
        sum.maximum += gaps;
    }

    return sum;
}

void distribute(std::span<const LayoutSegment> segments, float length, std::span<float> sizes)
{
    // In double: a segment shrunk or grown to the whole length is that length, not a float rounding off it.
    double minimums = 0;
    double preferred = 0;

    for (const LayoutSegment& segment : segments) {
        minimums += segment.minimum;
        preferred += segment.preferred;
    }

    if (!(length > minimums)) {
        for (std::size_t index = 0; index < segments.size(); ++index) {
            sizes[index] = segments[index].minimum;
        }

        return;
    }

    if (length < preferred) {
        // The segments that fill give up their space first, then the others; in each group, the same fraction of the
        // way from the preferred size to the minimum.
        double fillPreferred = 0;
        double fillMinimums = 0;

        for (const LayoutSegment& segment : segments) {
            if (segment.fill) {
                fillPreferred += segment.preferred;
                fillMinimums += segment.minimum;
            }
        }

        const double missing = preferred - length;
        const double fromFill = std::min(missing, fillPreferred - fillMinimums);
        const double fillFraction = fillPreferred > fillMinimums ? fromFill / (fillPreferred - fillMinimums) : 0;
        const double othersRoom = (preferred - fillPreferred) - (minimums - fillMinimums);
        const double othersFraction = othersRoom > 0 ? (missing - fromFill) / othersRoom : 0;

        for (std::size_t index = 0; index < segments.size(); ++index) {
            const LayoutSegment& segment = segments[index];
            const double fraction = segment.fill ? fillFraction : othersFraction;
            sizes[index] = float(segment.preferred - double(segment.preferred - segment.minimum) * fraction);
        }

        return;
    }

    for (std::size_t index = 0; index < segments.size(); ++index) {
        sizes[index] = segments[index].preferred;
    }

    // What is left goes to the segments that fill, by their stretch; one that reaches its maximum leaves the rest to
    // the others. Each pass fixes at least one segment or gives everything away.
    double left = length - preferred;
    const auto weight = [](const LayoutSegment& segment) {
        return segment.stretch > 0 ? segment.stretch : 1.0f;
    };
    std::vector<bool> growing(segments.size());
    std::size_t count = 0;

    for (std::size_t index = 0; index < segments.size(); ++index) {
        growing[index] = segments[index].fill && segments[index].maximum > segments[index].preferred;
        count += growing[index] ? 1 : 0;
    }

    while (count > 0 && left > 0) {
        double weights = 0;

        for (std::size_t index = 0; index < segments.size(); ++index) {
            if (growing[index]) {
                weights += weight(segments[index]);
            }
        }

        // The segments that would pass their maximum with their share take only their maximum.
        bool capped = false;

        for (std::size_t index = 0; index < segments.size(); ++index) {
            if (!growing[index]) {
                continue;
            }

            const double share = left * weight(segments[index]) / weights;

            if (sizes[index] + share >= segments[index].maximum) {
                left -= double(segments[index].maximum - sizes[index]);
                sizes[index] = segments[index].maximum;
                growing[index] = false;
                --count;
                capped = true;
            }
        }

        if (capped) {
            continue;
        }

        for (std::size_t index = 0; index < segments.size(); ++index) {
            if (growing[index]) {
                sizes[index] = float(sizes[index] + left * weight(segments[index]) / weights);
            }
        }

        left = 0;
    }
}

} // namespace ikizama::gui

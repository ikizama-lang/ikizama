#include "items/flickable.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "items/treedump.h"

#include <algorithm>
#include <cmath>

namespace ikizama::gui {

namespace {

// The decay of a flick: the velocity falls by e every FlickDecaySeconds (iOS's normal deceleration is about 0.5 s).
constexpr double FlickDecaySeconds = 0.4;
// Below this velocity (logical units per second) a release is not a flick, and a flick stops.
constexpr float MinimumFlickVelocity = 60;
constexpr float StopVelocity = 4;
// The springs (critically damped): back to an edge, an animated scroll, a step of the wheel.
constexpr float EdgeStiffness = 13;
constexpr float ScrollStiffness = 16;
constexpr float WheelStiffness = 26;
// U21: the room around an item scrolled into view.
constexpr float RevealMargin = 10;
// A sample older than this at the release does not count for its velocity; a pointer still for longer is no flick.
constexpr double VelocityWindow = 0.1;
constexpr double StillSeconds = 0.06;

// How far content pulled past its edge by `overshoot` shows, in a view of the length (the elastic edge of iOS).
float rubberBand(float overshoot, float length)
{
    if (!(length > 0)) {
        return 0;
    }

    const float sign = overshoot < 0 ? -1.0f : 1.0f;
    const float distance = std::abs(overshoot);
    return sign * (1 - 1 / (distance * 0.55f / length + 1)) * length;
}

struct Evaluated
{
    double position;
    float velocity;
    bool done;
};

} // namespace

// The content item: tells its Flickable when its children change (the size of the content follows them).
class FlickableContent : public Item
{
public:
    explicit FlickableContent(Flickable& owner) : m_owner(&owner)
    {
    }
    void detach()
    {
        m_owner = nullptr;
    }
    [[nodiscard]] bool isSilent() const override
    {
        return children().empty() && m_owner != nullptr && m_owner->drawsContent();
    }

protected:
    void childChanged(Item& child, ChildChange change) override
    {
        Item::childChanged(child, change);

        if (m_owner != nullptr) {
            m_owner->contentChildChanged(child, change);
        }
    }

private:
    Flickable* m_owner;
};

namespace {

Evaluated evaluate(const auto& motion, double seconds)
{
    const double t = std::max(0.0, seconds - motion.start);

    if (motion.kind == std::decay_t<decltype(motion)>::Kind::Flick) {
        const double decay = std::exp(-t / FlickDecaySeconds);
        const auto velocity = float(motion.velocity * decay);
        const double position = motion.from + motion.velocity * FlickDecaySeconds * (1 - decay);
        return {position, velocity, std::abs(velocity) < StopVelocity};
    }

    // x(t) = target + (d0 + (v0 + w d0) t) e^(-w t), its derivative (v0 - w (v0 + w d0) t) e^(-w t).
    const double w = motion.stiffness;
    const double d0 = motion.from - motion.target;
    const double c = motion.velocity + w * d0;
    const double decay = std::exp(-w * t);
    const double position = motion.target + (d0 + c * t) * decay;
    const auto velocity = float((motion.velocity - w * c * t) * decay);
    const bool done = std::abs(position - motion.target) < 0.25 && std::abs(velocity) < 10;
    return {done ? motion.target : position, done ? 0.0f : velocity, done};
}

} // namespace

Flickable::Flickable() : m_content(std::make_shared<FlickableContent>(*this))
{
    setAcceptedButtons(buttons::Left);
    setAcceptsWheel(true);
    setFiltersChildPointerEvents(true);
    setClip(true);
    appendChild(m_content);
}

Flickable::~Flickable()
{
    m_content->detach();
}

Item& Flickable::contentItem()
{
    return *m_content;
}

std::shared_ptr<Item> Flickable::contentItemPointer() const
{
    return m_content;
}

float Flickable::contentWidth() const
{
    return float(m_axes[0].size);
}

float Flickable::contentHeight() const
{
    return float(m_axes[1].size);
}

void Flickable::setContentWidth(float width)
{
    propertyWritten(FlickableProperties::contentWidth);
    m_axes[0].explicitSize = std::max(0.0f, width);
    requestArrange();
}

void Flickable::setContentHeight(float height)
{
    propertyWritten(FlickableProperties::contentHeight);
    m_axes[1].explicitSize = std::max(0.0f, height);
    requestArrange();
}

void Flickable::resetContentWidth()
{
    m_axes[0].explicitSize = -1;
    requestArrange();
}

void Flickable::resetContentHeight()
{
    m_axes[1].explicitSize = -1;
    requestArrange();
}

void Flickable::setDirection(FlickDirection direction)
{
    if (assignProperty(FlickableProperties::direction, m_direction, direction)) {
        requestArrange();
    }
}

void Flickable::setBoundsBehavior(BoundsBehavior behavior)
{
    assignProperty(FlickableProperties::boundsBehavior, m_boundsBehavior, behavior);
}

void Flickable::setMaximumFlickVelocity(float velocity)
{
    assignProperty(FlickableProperties::maximumFlickVelocity, m_maximumFlickVelocity, velocity);
}

void Flickable::setWheelStep(float step)
{
    assignProperty(FlickableProperties::wheelStep, m_wheelStep, step);
}

void Flickable::setScrollPadding(float padding)
{
    assignProperty(FlickableProperties::scrollPadding, m_scrollPadding, padding);
}

void Flickable::reportState()
{
    // U14: the state remembered even while nothing observes the view (a binding made later compares with it).
    const auto report = [this](auto& reported, auto value, const PropertyKey& key) {
        if (reported != value) {
            reported = value;
            propertyChanged(key);
        }
    };
    report(m_reported.contentX, contentX(), FlickableProperties::contentX);
    report(m_reported.contentY, contentY(), FlickableProperties::contentY);
    report(m_reported.contentWidth, contentWidth(), FlickableProperties::contentWidth);
    report(m_reported.contentHeight, contentHeight(), FlickableProperties::contentHeight);
    report(m_reported.dragging, m_dragging, FlickableProperties::dragging);
    report(m_reported.flicking, isFlicking(), FlickableProperties::flicking);
    report(m_reported.moving, isMoving(), FlickableProperties::moving);
}

void Flickable::setInteractive(bool interactive)
{
    assignProperty(FlickableProperties::interactive, m_interactive, interactive);

    if (!interactive && m_pressed) {
        cancelPointer();
    }
}

bool Flickable::allowedAxis(int axis) const
{
    switch (m_direction) {
        case FlickDirection::Auto:
        case FlickDirection::Both:
            return true;
        case FlickDirection::Horizontal:
            return axis == 0;
        case FlickDirection::Vertical:
            return axis == 1;
    }

    return true;
}

double Flickable::maximum(int axis) const
{
    const float view = axis == 0 ? width() : height();
    return std::max(0.0, m_axes[std::size_t(axis)].size - double(view));
}

float Flickable::maximumContentX() const
{
    return float(maximum(0));
}

float Flickable::maximumContentY() const
{
    return float(maximum(1));
}

bool Flickable::scrolls(int axis) const
{
    if (!allowedAxis(axis)) {
        return false;
    }

    // Auto: only where there is more content than view; the explicit directions scroll (and bounce) anyway.
    return m_direction != FlickDirection::Auto || maximum(axis) > 0;
}

bool Flickable::scrollsHorizontally() const
{
    return scrolls(0);
}

bool Flickable::scrollsVertically() const
{
    return scrolls(1);
}

bool Flickable::isFlicking() const
{
    return m_axes[0].motion.kind != Motion::Kind::None || m_axes[1].motion.kind != Motion::Kind::None;
}

Point Flickable::velocity() const
{
    return {m_axes[0].velocity, m_axes[1].velocity};
}

void Flickable::contentChildChanged(Item& /*child*/, ChildChange /*change*/)
{
    if (m_axes[0].explicitSize < 0 || m_axes[1].explicitSize < 0) {
        requestArrange();
    }
}

void Flickable::geometryChanged()
{
    requestArrange();
}

void Flickable::arrange()
{
    // The size of the content.
    float extentX = 0;
    float extentY = 0;

    for (const auto& child : m_content->children()) {
        if (child->isVisible()) {
            extentX = std::max(extentX, child->x() + child->width());
            extentY = std::max(extentY, child->y() + child->height());
        }
    }

    const float extents[] = {extentX, extentY};
    const float views[] = {width(), height()};
    bool resized = false;

    for (int axis = 0; axis < 2; ++axis) {
        Axis& state = m_axes[std::size_t(axis)];
        double size = state.explicitSize;

        if (size < 0) {
            // Along an axis it does not scroll, the content is as large as the view.
            size = allowedAxis(axis) ? extents[axis] : views[axis];
        }

        if (size != state.size) {
            state.size = size;
            resized = true;
        }
    }

    m_content->setSize({contentWidth(), contentHeight()});

    // U21b: mirrored, the view stays where it was from the right end (and starts there).
    if (const double shift = maximum(0) - m_arrangedMaximumX; shift != 0 && fromRight()) {
        shiftContent(0, shift);
    }

    m_arrangedMaximumX = maximum(0);

    // Content that shrank, or a view that grew: back inside the bounds (unless a motion or a drag is on it).
    if (!m_dragging) {
        for (int axis = 0; axis < 2; ++axis) {
            Axis& state = m_axes[std::size_t(axis)];

            if (state.motion.kind == Motion::Kind::None) {
                const double clamped = std::clamp(state.position, 0.0, maximum(axis));

                if (clamped != state.position) {
                    setAxisPosition(axis, clamped);
                }
            }
        }
    }

    placeContent();
    Item::arrange();
    reportState();

    if (resized) {
        contentResized.emit();
    }
}

void Flickable::placeContent()
{
    m_content->setPosition({float(-m_axes[0].position), float(m_origin - m_axes[1].position)});
}

void Flickable::setContentOrigin(double y)
{
    m_origin = y;
    placeContent();
}

void Flickable::setAxisPosition(int axis, double position)
{
    Axis& state = m_axes[std::size_t(axis)];

    if (state.position == position) {
        return;
    }

    state.position = position;
    placeContent();
    contentPositionChanged();
    reportState();
    contentMoved.emit();
}

void Flickable::setContentExtent(Size size)
{
    setContentExtent(double(size.width), double(size.height));
}

void Flickable::setContentExtent(double width, double height)
{
    const double sizes[] = {width, height};
    bool resized = false;

    for (int axis = 0; axis < 2; ++axis) {
        Axis& state = m_axes[std::size_t(axis)];
        state.explicitSize = sizes[axis];
        resized = resized || state.size != sizes[axis];
        state.size = sizes[axis];
    }

    if (resized) {
        m_content->setSize({contentWidth(), contentHeight()});
        requestArrange();
        reportState();
        contentResized.emit();
    }
}

void Flickable::moveTo(double y)
{
    stopMotions();
    setAxisPosition(1, std::clamp(y, 0.0, maximum(1)));
    movingMaybeChanged();
}

void Flickable::scrollToY(double y)
{
    const double target = std::clamp(y, 0.0, maximum(1));

    if (reducedMotion()) {
        moveTo(target);
        return;
    }

    Axis& state = m_axes[1];

    if (target != state.position) {
        startMotion(1, {Motion::Kind::Spring, m_lastTime, state.position, state.velocity, target, ScrollStiffness});
    }
}

bool Flickable::retargetScroll(double y)
{
    Axis& state = m_axes[1];

    if (state.motion.kind != Motion::Kind::Spring) {
        return false;
    }

    const double target = std::clamp(y, 0.0, maximum(1));

    if (target != state.motion.target) {
        // From where it is, with the velocity it has.
        state.motion = {
            Motion::Kind::Spring, m_lastTime, state.position, state.velocity, target, state.motion.stiffness};
    }

    return true;
}

void Flickable::shiftContent(int axis, double distance)
{
    Axis& state = m_axes[std::size_t(axis)];
    state.motion.from += distance;
    state.motion.target += distance;
    m_startContent[std::size_t(axis)] += distance;
    setAxisPosition(axis, state.position + distance);
}

void Flickable::setContentPosition(Point position)
{
    stopMotions();
    setAxisPosition(0, std::clamp(double(position.x), 0.0, maximum(0)));
    setAxisPosition(1, std::clamp(double(position.y), 0.0, maximum(1)));
    movingMaybeChanged();
}

void Flickable::scrollTo(Point position)
{
    const double targets[] = {std::clamp(double(position.x), 0.0, maximum(0)),
                              std::clamp(double(position.y), 0.0, maximum(1))};
    if (reducedMotion()) {
        stopMotions();

        for (int axis = 0; axis < 2; ++axis) {
            setAxisPosition(axis, targets[axis]);
        }

        movingMaybeChanged();
        return;
    }

    for (int axis = 0; axis < 2; ++axis) {
        Axis& state = m_axes[std::size_t(axis)];

        if (targets[axis] != state.position) {
            startMotion(
                axis,
                {Motion::Kind::Spring, m_lastTime, state.position, state.velocity, targets[axis], ScrollStiffness});
        }
    }
}

void Flickable::scrollBy(Point distance)
{
    scrollTo({float(destination(0) + distance.x), float(destination(1) + distance.y)});
}

double Flickable::destination(int axis) const
{
    const Axis& state = m_axes[std::size_t(axis)];
    return state.motion.kind == Motion::Kind::Spring ? state.motion.target : state.position;
}

bool Flickable::reducedMotion() const
{
    return scene() != nullptr && scene()->host().reducedMotion();
}

bool Flickable::fromRight() const
{
    return isMirrored() && !drawsContent();
}

void Flickable::mirroredChanged()
{
    if (drawsContent()) {
        return;
    }

    // What was seen from one end is seen from the other.
    stopMotions();
    setAxisPosition(0, std::clamp(maximum(0) - m_axes[0].position, 0.0, maximum(0)));
    movingMaybeChanged();
    requestArrange();
}

void Flickable::flick(Point velocity)
{
    const float velocities[] = {velocity.x, velocity.y};

    for (int axis = 0; axis < 2; ++axis) {
        if (!scrolls(axis) || std::abs(velocities[axis]) < MinimumFlickVelocity) {
            continue;
        }

        const float limited = std::clamp(velocities[axis], -m_maximumFlickVelocity, m_maximumFlickVelocity);
        startMotion(axis, {Motion::Kind::Flick, m_lastTime, m_axes[std::size_t(axis)].position, limited, 0, 0});
    }
}

void Flickable::stop()
{
    stopMotions();

    for (int axis = 0; axis < 2; ++axis) {
        setAxisPosition(axis, std::clamp(m_axes[std::size_t(axis)].position, 0.0, maximum(axis)));
    }

    movingMaybeChanged();
}

void Flickable::startMotion(int axis, Motion motion)
{
    Axis& state = m_axes[std::size_t(axis)];
    state.motion = motion;
    state.velocity = motion.velocity;
    requestAnimation();
    movingMaybeChanged();
}

void Flickable::stopMotions()
{
    for (Axis& state : m_axes) {
        state.motion = {};
        state.velocity = 0;
    }
}

void Flickable::movingMaybeChanged()
{
    reportState();
    const bool moving = isMoving();

    if (moving != m_wasMoving) {
        m_wasMoving = moving;
        movingChanged.emit();
    }
}

void Flickable::animate(double seconds)
{
    m_lastTime = seconds;
    bool running = false;
    const bool overshoots = m_boundsBehavior == BoundsBehavior::OvershootBounds ||
                            m_boundsBehavior == BoundsBehavior::DragAndOvershootBounds;
    for (int axis = 0; axis < 2; ++axis) {
        Axis& state = m_axes[std::size_t(axis)];

        if (state.motion.kind == Motion::Kind::None) {
            continue;
        }

        const Evaluated now = evaluate(state.motion, seconds);
        const double maximum = this->maximum(axis);
        double position = now.position;
        bool done = now.done;

        if (state.motion.kind == Motion::Kind::Flick) {
            const bool outside = position < 0 || position > maximum;

            if (done && outside) {
                done = false;
            }

            if (outside) {
                const double edge = position < 0 ? 0.0 : maximum;

                if (overshoots) {
                    // Past the edge: a spring brings it back, starting with the velocity it has (the overshoot).
                    state.motion = {Motion::Kind::Spring, seconds, position, now.velocity, edge, EdgeStiffness};
                }
                else {
                    position = edge;
                    done = true;
                }
            }
        }

        state.velocity = done ? 0 : now.velocity;
        setAxisPosition(axis, position);

        if (done) {
            state.motion = {};
        }
        else {
            running = true;
        }
    }

    if (running) {
        requestAnimation();
    }

    movingMaybeChanged();
}

void Flickable::revealDescendant(const Item& descendant, const Rect& rect)
{
    if (&descendant == m_content.get() || !m_content->isAncestorOf(descendant)) {
        return;
    }

    // Its rectangle in the content, with the room for the ring of its focus.
    const Point start = descendant.mapToItem(m_content.get(), {rect.x, rect.y});
    const Point end = descendant.mapToItem(m_content.get(), {rect.right(), rect.bottom()});
    const float margin = RevealMargin + m_scrollPadding;
    const double from[] = {std::min(start.x, end.x) - margin, m_origin + std::min(start.y, end.y) - margin};
    const double to[] = {std::max(start.x, end.x) + margin, m_origin + std::max(start.y, end.y) + margin};
    const float views[] = {width(), height()};
    double target[2] = {};
    bool moves = false;

    for (int axis = 0; axis < 2; ++axis) {
        target[axis] = destination(axis);

        if (!scrolls(axis)) {
            continue;
        }

        // The end first: of something larger than the view the start is seen.
        double position = std::max(target[axis], to[axis] - views[axis]);
        position = std::clamp(std::min(position, from[axis]), 0.0, maximum(axis));
        moves = moves || position != target[axis];
        target[axis] = position;
    }

    if (moves) {
        scrollTo({float(target[0]), float(target[1])});
    }
}

// The pointer.

void Flickable::beginPress(Point position, double time)
{
    m_pressed = true;
    m_dragging = false;
    m_caughtMotion = isFlicking();
    // A press stops the motion where it is (it may be past an edge: the drag goes on from there).
    stopMotions();
    m_pressPosition = position;
    m_startContent = {m_axes[0].position, m_axes[1].position};
    m_samples[0] = {time, position};
    m_sampleCount = 1;
    m_lastTime = std::max(m_lastTime, time);
    movingMaybeChanged();
}

bool Flickable::movePointer(Point position, double time)
{
    if (!m_pressed) {
        return false;
    }

    m_lastTime = std::max(m_lastTime, time);
    bool started = false;

    if (!m_dragging) {
        const float dx = scrolls(0) ? position.x - m_pressPosition.x : 0;
        const float dy = scrolls(1) ? position.y - m_pressPosition.y : 0;

        if (std::max(std::abs(dx), std::abs(dy)) < DragThreshold) {
            return false;
        }

        // From where the threshold was crossed: no jump.
        m_dragging = true;
        started = true;
        m_pressPosition = position;
        m_startContent = {m_axes[0].position, m_axes[1].position};
        movingMaybeChanged();
    }

    const bool overDrag = m_boundsBehavior == BoundsBehavior::DragOverBounds ||
                          m_boundsBehavior == BoundsBehavior::DragAndOvershootBounds;
    const float pointer[] = {position.x - m_pressPosition.x, position.y - m_pressPosition.y};
    const float views[] = {width(), height()};

    for (int axis = 0; axis < 2; ++axis) {
        if (!scrolls(axis)) {
            continue;
        }

        const double raw = m_startContent[std::size_t(axis)] - pointer[axis];
        const double maximum = this->maximum(axis);
        double shown = raw;

        if (raw < 0) {
            shown = overDrag ? rubberBand(float(raw), views[axis]) : 0;
        }
        else if (raw > maximum) {
            shown = overDrag ? maximum + rubberBand(float(raw - maximum), views[axis]) : maximum;
        }

        setAxisPosition(axis, shown);
    }

    // The samples for the velocity at the release.
    if (m_sampleCount == m_samples.size()) {
        std::move(m_samples.begin() + 1, m_samples.end(), m_samples.begin());
        --m_sampleCount;
    }

    m_samples[m_sampleCount++] = {time, position};
    return started;
}

void Flickable::releasePointer(double time)
{
    if (!m_pressed) {
        return;
    }

    m_pressed = false;
    m_lastTime = std::max(m_lastTime, time);
    const bool dragged = m_dragging;
    m_dragging = false;
    Point velocity;

    if (dragged && m_sampleCount >= 2) {
        const Sample& last = m_samples[m_sampleCount - 1];
        std::size_t first = m_sampleCount - 1;

        while (first > 0 && last.time - m_samples[first - 1].time <= VelocityWindow) {
            --first;
        }

        const double span = last.time - m_samples[first].time;

        if (span > 0 && time - last.time <= StillSeconds) {
            // The content moves against the pointer.
            velocity = {float(-(last.position.x - m_samples[first].position.x) / span),
                        float(-(last.position.y - m_samples[first].position.y) / span)};
        }
    }

    const float velocities[] = {velocity.x, velocity.y};

    for (int axis = 0; axis < 2; ++axis) {
        const Axis& state = m_axes[std::size_t(axis)];
        const double maximum = this->maximum(axis);

        if (state.position < 0 || state.position > maximum) {
            const double edge = state.position < 0 ? 0.0 : maximum;
            startMotion(axis, {Motion::Kind::Spring, m_lastTime, state.position, 0, edge, EdgeStiffness});
        }
        else if (scrolls(axis) && std::abs(velocities[axis]) >= MinimumFlickVelocity) {
            const float limited = std::clamp(velocities[axis], -m_maximumFlickVelocity, m_maximumFlickVelocity);
            startMotion(axis, {Motion::Kind::Flick, m_lastTime, state.position, limited, 0, 0});
        }
    }

    movingMaybeChanged();
}

void Flickable::cancelPointer()
{
    const bool dragged = m_dragging;
    m_pressed = false;
    m_dragging = false;

    if (dragged) {
        // Back inside the bounds.
        for (int axis = 0; axis < 2; ++axis) {
            const Axis& state = m_axes[std::size_t(axis)];
            const double maximum = this->maximum(axis);

            if (state.position < 0 || state.position > maximum) {
                startMotion(axis,
                            {Motion::Kind::Spring,
                             m_lastTime,
                             state.position,
                             0,
                             state.position < 0 ? 0.0 : maximum,
                             EdgeStiffness});
            }
        }
    }

    movingMaybeChanged();
}

void Flickable::pointerPressed(PointerEvent& event)
{
    if (!m_interactive) {
        event.ignore();
        return;
    }

    beginPress(event.position, event.time);
}

void Flickable::pointerMoved(PointerEvent& event)
{
    movePointer(event.position, event.time);
}

void Flickable::pointerReleased(PointerEvent& event)
{
    const bool click = m_pressed && !m_dragging && !m_caughtMotion;
    releasePointer(event.time);

    if (click) {
        contentClicked(event);
    }
}

void Flickable::pointerCancelled()
{
    cancelPointer();
}

bool Flickable::filterChildPointerEvent(Item& /*target*/, PointerInput::Kind kind, PointerEvent& event)
{
    if (!m_interactive || (event.button != buttons::Left && kind == PointerInput::Kind::Press)) {
        return false;
    }

    switch (kind) {
        case PointerInput::Kind::Press:
            beginPress(event.position, event.time);
            // A press that stops a motion is the Flickable's: the item under it gets no click.
            return m_caughtMotion;
        case PointerInput::Kind::Move:
            return movePointer(event.position, event.time);
        case PointerInput::Kind::Release:
            // The item under it takes its click; the press of the Flickable ends.
            m_pressed = false;
            m_dragging = false;
            reportState();
            return false;
        case PointerInput::Kind::Leave:
        case PointerInput::Kind::Cancel:
            break;
    }

    return false;
}

void Flickable::wheel(WheelEvent& event)
{
    // A step up scrolls towards the start; Shift (or a Flickable that only scrolls across) turns it sideways, towards
    // the left when the content starts at the right.
    Point delta = event.delta;

    if (delta.x == 0 && ((event.modifiers & modifiers::Shift) != 0 || (!scrolls(1) && scrolls(0)))) {
        delta = {fromRight() ? delta.y : -delta.y, 0};
    }

    // Animated steps, unless the user asks for less motion.
    const bool atOnce = event.precise || reducedMotion();
    const float moves[] = {delta.x * m_wheelStep, -delta.y * m_wheelStep};
    bool used = false;

    for (int axis = 0; axis < 2; ++axis) {
        if (moves[axis] == 0 || !scrolls(axis)) {
            continue;
        }

        Axis& state = m_axes[std::size_t(axis)];
        const double maximum = this->maximum(axis);
        // From where an animated step is going.
        const bool stepping = state.motion.kind == Motion::Kind::Spring && state.motion.stiffness == WheelStiffness;
        const double from = stepping ? state.motion.target : state.position;
        const double target = std::clamp(from + moves[axis], 0.0, maximum);

        if (target == from) {
            // At the edge already: the wheel goes on to what is under this one.
            continue;
        }

        used = true;
        m_lastTime = std::max(m_lastTime, event.time);

        if (atOnce) {
            state.motion = {};
            state.velocity = 0;
            setAxisPosition(axis, target);
        }
        else {
            startMotion(axis,
                        {Motion::Kind::Spring, m_lastTime, state.position, state.velocity, target, WheelStiffness});
        }
    }

    if (!used) {
        event.ignore();
    }

    movingMaybeChanged();
}

void Flickable::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (m_dragging) {
        description.states.emplace_back("dragging");
    }
    else if (isFlicking()) {
        description.states.emplace_back("flicking");
    }

    auto& properties = description.properties;
    properties.emplace_back("contentX", formatNumber(contentX()));
    properties.emplace_back("contentY", formatNumber(contentY()));
    properties.emplace_back("contentWidth", formatNumber(contentWidth()));
    properties.emplace_back("contentHeight", formatNumber(contentHeight()));
}

// The scroll bar.

namespace {

constexpr float ScrollBarThickness = 10;
constexpr float MinimumThumb = 24;

} // namespace

ScrollBar::ScrollBar(Orientation orientation) : m_orientation(orientation)
{
    setAcceptedButtons(buttons::Left);
    setAcceptsHover(true);
    applyOrientation();
    setVisible(false);
}

void Flickable::takeScrollBar(const std::shared_ptr<ScrollBar>& bar)
{
    const bool vertical = bar->orientation() == Orientation::Vertical;
    Anchors anchors = bar->anchors();
    (vertical ? anchors.top : anchors.left) = AnchorLine::ofParent(vertical ? AnchorEdge::Top : AnchorEdge::Left);
    anchors.right = AnchorLine::ofParent(AnchorEdge::Right);
    anchors.bottom = AnchorLine::ofParent(AnchorEdge::Bottom);
    bar->setAnchors(std::move(anchors));
    bar->setZ(1);
    appendChild(bar);
    bar->setFlickable(std::static_pointer_cast<Flickable>(shared_from_this()));
}

void ScrollBar::setOrientation(Orientation orientation)
{
    if (!assignProperty(ScrollBarProperties::orientation, m_orientation, orientation)) {
        return;
    }

    applyOrientation();
    update();
}

void ScrollBar::setColor(const Color& color)
{
    if (assignProperty(ScrollBarProperties::color, m_color, color)) {
        update();
    }
}

void ScrollBar::applyOrientation()
{
    if (m_orientation == Orientation::Vertical) {
        setImplicitSize(ScrollBarThickness, 0);
    }
    else {
        setImplicitSize(0, ScrollBarThickness);
    }
}

ScrollBar::~ScrollBar()
{
    disconnect();
}

void ScrollBar::disconnect()
{
    if (const auto flickable = m_flickable.lock(); flickable != nullptr) {
        flickable->contentMoved.disconnect(m_moved);
        flickable->contentResized.disconnect(m_resized);
    }

    m_moved = 0;
    m_resized = 0;
}

void ScrollBar::setFlickable(const std::shared_ptr<Flickable>& flickable)
{
    propertyWritten(ScrollBarProperties::flickable);
    const bool changed = m_flickable.lock() != flickable;
    disconnect();
    m_flickable = flickable;

    if (changed) {
        propertyChanged(ScrollBarProperties::flickable);
    }

    if (flickable != nullptr) {
        m_moved = flickable->contentMoved.connect([this] { flickableChanged(); });
        m_resized = flickable->contentResized.connect([this] { flickableChanged(); });
    }

    flickableChanged();
}

void ScrollBar::flickableChanged()
{
    const auto flickable = m_flickable.lock();
    const bool vertical = m_orientation == Orientation::Vertical;
    const bool scrolls =
        flickable != nullptr && (vertical ? flickable->maximumContentY() > 0 : flickable->maximumContentX() > 0);
    setVisible(scrolls);
    update();
}

Rect ScrollBar::thumbRect() const
{
    const auto flickable = m_flickable.lock();

    if (flickable == nullptr) {
        return {};
    }

    const bool vertical = m_orientation == Orientation::Vertical;
    const float length = vertical ? height() : width();
    const float content = vertical ? flickable->contentHeight() : flickable->contentWidth();
    const float view = vertical ? flickable->height() : flickable->width();
    const float position = vertical ? flickable->contentY() : flickable->contentX();
    const float maximum = vertical ? flickable->maximumContentY() : flickable->maximumContentX();

    if (!(content > 0) || !(maximum > 0)) {
        return {};
    }

    // Past an edge the thumb shrinks (by the overshoot), as on macOS.
    const float overshoot = position < 0 ? -position : (position > maximum ? position - maximum : 0);
    float thumb = std::max(MinimumThumb, length * view / content);
    thumb = std::max(MinimumThumb / 2, thumb - overshoot * thumb / std::max(1.0f, view));
    const float travel = std::max(0.0f, length - thumb);
    const float start = std::clamp(position / maximum, 0.0f, 1.0f) * travel;
    return vertical ? Rect{0, start, width(), thumb} : Rect{start, 0, thumb, height()};
}

void ScrollBar::paint(RenderList& list) const
{
    const Rect thumb = thumbRect();

    if (thumb.empty()) {
        return;
    }

    const bool active = m_dragging || isHovered();
    const bool vertical = m_orientation == Orientation::Vertical;

    if (active) {
        Box track;
        track.rect = boundingRect();
        track.radii = CornerRadii::all((vertical ? width() : height()) / 2);
        track.fill = m_color.withAlpha(m_color.alpha * 0.06f);
        list.drawBox(track);
    }

    // Thin at rest, the whole thickness when it is used.
    const float inset = active ? 1.0f : 2.5f;
    Rect rect = thumb;

    if (vertical) {
        rect.x += inset;
        rect.width -= 2 * inset;
    }
    else {
        rect.y += inset;
        rect.height -= 2 * inset;
    }

    Box box;
    box.rect = rect;
    box.radii = CornerRadii::all((vertical ? rect.width : rect.height) / 2);
    box.fill = m_color.withAlpha(m_color.alpha * (active ? 0.55f : 0.35f));
    box.snap = false;
    list.drawBox(box);
}

void ScrollBar::pointerPressed(PointerEvent& event)
{
    const auto flickable = m_flickable.lock();
    const Rect thumb = thumbRect();

    if (flickable == nullptr || thumb.empty()) {
        event.ignore();
        return;
    }

    const bool vertical = m_orientation == Orientation::Vertical;
    const float along = vertical ? event.position.y : event.position.x;
    const float start = vertical ? thumb.y : thumb.x;
    const float length = vertical ? thumb.height : thumb.width;

    if (along >= start && along < start + length) {
        setDragging(true);
        // A Flickable around the bar does not take the drag of its thumb.
        setKeepsGrab(true);
        m_grabOffset = along - start;
        flickable->stop();
        update();
        return;
    }

    // A page towards the press.
    const float view = vertical ? flickable->height() : flickable->width();
    const float page = (along < start ? -1.0f : 1.0f) * view * 0.9f;
    const Point target = vertical ? Point{flickable->contentX(), flickable->contentY() + page}
                                  : Point{flickable->contentX() + page, flickable->contentY()};
    flickable->scrollTo(target);
}

void ScrollBar::pointerMoved(PointerEvent& event)
{
    const auto flickable = m_flickable.lock();

    if (!m_dragging || flickable == nullptr) {
        return;
    }

    const Rect thumb = thumbRect();
    const bool vertical = m_orientation == Orientation::Vertical;
    const float length = vertical ? height() : width();
    const float travel = std::max(1.0f, length - (vertical ? thumb.height : thumb.width));
    const float along = (vertical ? event.position.y : event.position.x) - m_grabOffset;
    const float fraction = std::clamp(along / travel, 0.0f, 1.0f);

    if (vertical) {
        flickable->setContentPosition({flickable->contentX(), fraction * flickable->maximumContentY()});
    }
    else {
        flickable->setContentPosition({fraction * flickable->maximumContentX(), flickable->contentY()});
    }
}

void ScrollBar::pointerReleased(PointerEvent& /*event*/)
{
    setDragging(false);
    setKeepsGrab(false);
    update();
}

void ScrollBar::pointerCancelled()
{
    setDragging(false);
    setKeepsGrab(false);
    update();
}

void ScrollBar::setDragging(bool dragging)
{
    if (m_dragging != dragging) {
        m_dragging = dragging;
        propertyChanged(ScrollBarProperties::dragging);
    }
}

void ScrollBar::hoverChanged()
{
    update();
}

void ScrollBar::describe(ItemDescription& description) const
{
    Item::describe(description);

    if (m_dragging) {
        description.states.emplace_back("pressed");
    }

    description.properties.emplace_back("orientation",
                                        m_orientation == Orientation::Vertical ? "vertical" : "horizontal");
}

} // namespace ikizama::gui

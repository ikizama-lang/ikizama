#pragma once

#include "items/itemview.h"
#include "items/scene.h"
#include "items/scenehost.h"
#include "render/imageloading.h"

#include <numbers>
#include <optional>

namespace ikizama::gui {

// U23b: before what a row of a tree holds: it points at it while the row is closed, down while it is open.
class RowArrow final : public Item
{
public:
    explicit RowArrow(ViewRow& row) : m_row(row)
    {
        setAcceptedButtons(buttons::Left);
        setAcceptsHover(true);
    }
    [[nodiscard]] std::string_view typeName() const override
    {
        return "RowArrow";
    }
    void repaint()
    {
        update();
    }
    void setExpanded(bool expanded, bool animated)
    {
        if (expanded == m_expanded) {
            return;
        }

        m_expanded = expanded;
        const float target = expanded ? 1.0f : 0.0f;
        const ItemView* view = m_row.view();

        if (!animated || view == nullptr || view->changeMotion().seconds <= 0 || !isShown() ||
            scene()->host().reducedMotion()) {
            m_start.reset();
            m_turn = target;
        }
        else {
            m_from = m_turn;
            m_start = scene()->time();
            requestAnimation();
        }

        update();
    }

protected:
    void pointerPressed(PointerEvent& /*event*/) override
    {
        m_pressed = true;
    }
    void pointerReleased(PointerEvent& event) override
    {
        if (std::exchange(m_pressed, false) && contains(event.position) && m_row.index() != NoIndex) {
            if (auto* view = dynamic_cast<ListView*>(m_row.view()); view != nullptr) {
                const auto keep = view->shared_from_this();
                view->toggleRow(m_row.index());
            }
        }
    }
    void pointerCancelled() override
    {
        m_pressed = false;
    }
    void hoverChanged() override
    {
        update();
    }
    void animate(double seconds) override
    {
        const ItemView* view = m_row.view();

        if (!m_start || view == nullptr) {
            return;
        }

        const double elapsed = seconds - *m_start;
        const float target = m_expanded ? 1.0f : 0.0f;

        if (elapsed >= view->changeMotion().seconds) {
            m_start.reset();
            m_turn = target;
        }
        else {
            const float progress = view->changeMotion().easing(float(elapsed / view->changeMotion().seconds));
            m_turn = m_from + (target - m_from) * progress;
            requestAnimation();
        }

        update();
    }
    void paint(RenderList& list) const override
    {
        static const ImageResult icon = loadIcon("chevron-right");
        const auto* view = dynamic_cast<const ListView*>(m_row.view());

        if (view == nullptr || icon.content == nullptr) {
            return;
        }

        constexpr float Size = 16;
        // Right to left it points to the left: the same turns, seen in a mirror.
        const float angle = m_turn * std::numbers::pi_v<float> / 2;
        const Transform mirror = isMirrored() ? Transform::scaling(-1, 1) : Transform{};
        list.pushTransform(Transform::translation(width() / 2, height() / 2) * mirror * Transform::rotation(angle));
        ImageDraw draw;
        draw.rect = {-Size / 2, -Size / 2, Size, Size};
        draw.colorize = true;
        draw.color = view->arrowColor();

        if (isHovered()) {
            // Clearer under the pointer.
            draw.color.alpha = std::min(1.0f, draw.color.alpha * 1.5f);
        }

        list.drawImage(icon.content, draw);
        list.popTransform();
    }

private:
    // Its parent.
    ViewRow& m_row;
    bool m_expanded = false;
    bool m_pressed = false;
    // How far it is turned (0 closed, 1 open), and where the turn being animated started.
    float m_turn = 0;
    float m_from = 0;
    std::optional<double> m_start;
};

} // namespace ikizama::gui

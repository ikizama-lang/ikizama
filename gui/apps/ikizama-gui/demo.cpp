#include "demo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace ikizama::gui {

namespace {

// A color of the hue (turns, 0–1) at a fixed saturation and value.
Color hue(double turns, float high = 0.85f, float low = 0.35f)
{
    const double h = (turns - std::floor(turns)) * 6;
    const double fraction = h - std::floor(h);
    const float rising = float(low + (high - low) * fraction);
    const float falling = float(high - (high - low) * fraction);

    switch (int(h)) {
        case 0:
            return {high, rising, low, 1};
        case 1:
            return {falling, high, low, 1};
        case 2:
            return {low, high, rising, 1};
        case 3:
            return {low, falling, high, 1};
        case 4:
            return {rising, low, high, 1};
        default:
            return {high, low, falling, 1};
    }
}

DemoLogic::Cards build(Scene& scene)
{
    DemoLogic::Cards cards;
    const Color white{1, 1, 1, 1};
    const Color ink{0.13f, 0.14f, 0.18f, 1};
    const CornerRadii radii = CornerRadii::all(14);

    // A card with a shadow, a border and a gradient header clipped by its rounded corners.
    cards.first = std::make_shared<Rectangle>();
    cards.first->setName("text");
    cards.first->setRadii(radii);
    cards.first->setBorder(1, {0, 0, 0, 0.15f});
    cards.first->setShadows({{{0, 0, 0, 0.35f}, {0, 6}, 18, 0, false}});
    cards.first->setClip(true);
    cards.header = std::make_shared<Rectangle>();
    cards.header->setHeight(60);
    cards.first->appendChild(cards.header);
    cards.title = std::make_shared<Text>();
    cards.title->setText("Ikizama GUI");
    cards.title->setColor(white);
    cards.title->setFontSize(20);
    cards.title->setFontWeight(650);
    cards.title->setMaxLines(1);
    cards.title->setElide(TextElide::End);
    cards.title->setPosition({16, 16});
    cards.first->appendChild(cards.title);
    cards.body = std::make_shared<Text>();
    cards.body->setColor(ink);
    cards.body->setFontSize(15);
    cards.body->setWrap(TextWrap::Word);
    cards.body->setElide(TextElide::End);
    cards.body->setPosition({16, 76});
    cards.first->appendChild(cards.body);
    scene.root().appendChild(cards.first);

    // A radial and a conic gradient, an inner shadow.
    cards.second = std::make_shared<Rectangle>();
    cards.second->setName("gradients");
    cards.second->setRadii(radii);
    cards.second->setShadows({{{0, 0, 0, 0.3f}, {0, 4}, 12, 0, false}});
    cards.dial = std::make_shared<Rectangle>();
    cards.dial->setBorder(3, white);
    cards.second->appendChild(cards.dial);
    scene.root().appendChild(cards.second);

    // A card that turns (with --animate) and clips its content to its rounded shape.
    cards.turned = std::make_shared<Rectangle>();
    cards.turned->setName("turning");
    cards.turned->setRadii(radii);
    cards.turned->setColor({0.12f, 0.13f, 0.16f, 1});
    cards.turned->setShadows({{{0, 0, 0, 0.35f}, {0, 6}, 16, 0, false}});
    cards.turned->setClip(true);

    for (int stripe = 0; stripe < 13; ++stripe) {
        auto rectangle = std::make_shared<Rectangle>();
        rectangle->setRotation(45);
        cards.turned->appendChild(rectangle);
        cards.stripes.push_back(std::move(rectangle));
    }

    cards.caption = std::make_shared<Text>();
    cards.caption->setText("Turning text stays sharp enough");
    cards.caption->setColor(white);
    cards.caption->setFontSize(16);
    cards.caption->setFontWeight(600);
    cards.caption->setWrap(TextWrap::Word);
    cards.caption->setAlignment(TextAlignment::Center);
    cards.caption->setVerticalAlignment(VerticalAlignment::Center);
    cards.turned->appendChild(cards.caption);
    scene.root().appendChild(cards.turned);
    return cards;
}

// The places of the cards for the size of the window (by hand until the layouts of U08), their colors for the hue.
void place(DemoLogic::Cards& cards, Size size, double turns, double seconds)
{
    const float margin = 24;
    const float cardWidth = std::max(80.0f, (size.width - 4 * margin) / 3);
    const float cardHeight = std::max(80.0f, size.height - 2 * margin);
    const Color accent = hue(turns, 0.9f, 0.3f);

    cards.first->setPosition({margin, margin});
    cards.first->setSize({cardWidth, cardHeight});
    cards.header->setWidth(cardWidth);
    cards.header->setGradient(Gradient::linear({0, 0}, {cardWidth, 60}),
                              {GradientStop{0, accent}, GradientStop{1, hue(turns + 0.15, 0.9f, 0.3f)}});
    cards.title->setWidth(cardWidth - 32);
    cards.body->setSpans({
        {"Text ", {}, {}, {}, false, false, {}},
        {"shaped", 700.0f, {}, accent, false, false, {}},
        {" by HarfBuzz, ", {}, {}, {}, false, false, {}},
        {"wrapped", {}, true, {}, false, false, {}},
        {" by ICU, in every script: العربية، עברית، 日本語, emoji 😀.", {}, {}, {}, false, false, {}},
    });
    cards.body->setWidth(cardWidth - 32);
    cards.body->setMaxLines(std::max(1, int((cardHeight - 90) / 20)));

    cards.second->setPosition({2 * margin + cardWidth, margin});
    cards.second->setSize({cardWidth, cardHeight});
    cards.second->setGradient(Gradient::radial({cardWidth / 2, cardHeight / 3}, cardWidth / 2, cardWidth / 2),
                              {GradientStop{0, {1, 1, 1, 1}}, GradientStop{1, accent}});
    const float diameter = std::min(cardWidth, cardHeight) * 0.4f;
    cards.dial->setPosition({(cardWidth - diameter) / 2, cardHeight - diameter - 20});
    cards.dial->setSize({diameter, diameter});
    cards.dial->setRadius(diameter / 2);
    cards.dial->setGradient(Gradient::conic({diameter / 2, diameter / 2}, 0),
                            {GradientStop{0, {1, 0.2f, 0.2f, 1}},
                             GradientStop{0.33f, {0.2f, 0.9f, 0.3f, 1}},
                             GradientStop{0.66f, {0.2f, 0.4f, 1, 1}},
                             GradientStop{1, {1, 0.2f, 0.2f, 1}}});
    cards.dial->setShadows({{{0, 0, 0, 0.5f}, {2, 3}, 8, 0, true}});

    const float turnedWidth = cardWidth - 20;
    const float turnedHeight = cardHeight / 2;
    cards.turned->setPosition({3 * margin + 2 * cardWidth + 10, margin + cardHeight / 4});
    cards.turned->setSize({turnedWidth, turnedHeight});
    cards.turned->setBorder(2, accent);
    cards.turned->setRotation(float(std::fmod(seconds * 0.125, 2 * std::numbers::pi) * 180 / std::numbers::pi));

    for (std::size_t index = 0; index < cards.stripes.size(); ++index) {
        Rectangle& stripe = *cards.stripes[index];
        stripe.setColor(accent.withAlpha(0.35f));
        stripe.setSize({10, cardHeight * 2});
        stripe.setPosition({turnedWidth / 2 + (float(index) - 6) * 24 - 5, turnedHeight / 2 - cardHeight});
    }

    cards.caption->setPosition({12, 0});
    cards.caption->setSize({turnedWidth - 24, turnedHeight});
}

} // namespace

void DemoLogic::frame(VmThread& thread, const FrameTime& time)
{
    // One turn of the hues every 8 seconds, each window a step apart.
    const double turns = m_animate ? time.seconds / 8 : 0;
    std::erase_if(m_cards, [&](const auto& entry) { return thread.scene(entry.first) == nullptr; });

    for (const WindowState& window : thread.windows()) {
        const double windowTurns = turns + double(window.id - 1) / 7;
        thread.setBackground(window.id, hue(windowTurns, 0.97f, 0.9f));
        auto found = m_cards.find(window.id);

        if (found == m_cards.end()) {
            found = m_cards.emplace(window.id, build(*window.scene)).first;
        }

        place(found->second, window.scene->size(), windowTurns, m_animate ? time.seconds : 0);
    }

    if (m_animate) {
        thread.requestFrame();
    }
}

} // namespace ikizama::gui

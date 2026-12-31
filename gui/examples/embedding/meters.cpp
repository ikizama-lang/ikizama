#include "meters.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <string>
#include <utility>

namespace example {

namespace gui = ikizama::gui;
using ikizama::core::common::Constant;
using ikizama::core::common::NativeContext;
using ikizama::core::common::Type;
using ikizama::core::common::VariableType;

namespace {

// The dial goes clockwise from the bottom left (135°) to the bottom right (405°).
constexpr double StartAngle = 135;
constexpr double Sweep = 270;

double radians(double degrees)
{
    return degrees * std::numbers::pi / 180;
}

// The stroke of an arc of the dial, from its start to the fraction of its sweep.
std::shared_ptr<const gui::ImageContent> arc(float width, float height, float thickness, double fraction)
{
    const double radius = std::max(1.0, double(std::min(width, height)) / 2 - double(thickness) / 2);
    const double cx = width / 2.0;
    const double cy = height / 2.0;
    const double end = StartAngle + Sweep * std::clamp(fraction, 0.0, 1.0);
    const auto point = [&](double angle) {
        return std::to_string(cx + radius * std::cos(radians(angle))) + " " +
               std::to_string(cy + radius * std::sin(radians(angle)));
    };
    const std::string data = "M " + point(StartAngle) + " A " + std::to_string(radius) + " " + std::to_string(radius) +
                             " 0 " + (end - StartAngle > 180 ? "1" : "0") + " 1 " + point(end);
    std::string error;
    auto geometry = gui::PathGeometry::parse(data, error);

    if (!geometry) {
        return nullptr;
    }

    gui::StrokeStyle stroke;
    stroke.width = thickness;
    stroke.cap = gui::CapStyle::Round;
    return std::make_shared<gui::PathShape>(std::move(geometry), stroke);
}

void drawArc(gui::RenderList& list, const std::shared_ptr<const gui::ImageContent>& shape, const gui::Color& color)
{
    if (!shape || shape->bounds().empty()) {
        return;
    }

    gui::ImageDraw draw;
    draw.rect = shape->bounds();
    draw.colorize = true;
    draw.color = color;
    list.drawImage(shape, draw);
}

// Paints the bars of a spectrum into its texture: the pixels made on the CPU, uploaded by a copy pass of the frame.
class SpectrumPainter final : public gui::GpuPainter
{
public:
    explicit SpectrumPainter(std::shared_ptr<SpectrumState> state) : m_state(std::move(state))
    {
    }

    void paint(const gui::GpuTarget& target) override
    {
        double phase = 0;
        gui::Color color;
        {
            const std::lock_guard lock(m_state->mutex);
            phase = m_state->phase;
            color = m_state->color;
        }
        const auto size = std::uint32_t(target.width) * std::uint32_t(target.height) * 4;

        if (m_transfer == nullptr || m_capacity < size) {
            release(target.device);
            SDL_GPUTransferBufferCreateInfo info{};
            info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            info.size = size;
            m_transfer = SDL_CreateGPUTransferBuffer(target.device, &info);
            m_capacity = m_transfer != nullptr ? size : 0;

            if (m_transfer == nullptr) {
                return;
            }
        }

        // Cycled: the pixels of a frame still drawn by the GPU are not overwritten.
        auto* pixels = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(target.device, m_transfer, true));

        if (pixels == nullptr) {
            return;
        }

        std::memset(pixels, 0, size);
        constexpr int Bands = 24;
        const int gap = std::max(1, int(std::lround(2 * target.scale)));
        const int band = std::max(1, target.width / Bands);

        for (int index = 0; index < Bands; ++index) {
            const double level = 0.55 + 0.4 * std::sin(phase + index * 0.55) * std::cos(phase * 0.37 + index * 0.21);
            const int top = target.height - int(std::lround(level * target.height));

            // Lighter at the top of each bar, premultiplied.
            for (int y = std::max(0, top); y < target.height; ++y) {
                const float light = 0.65f + 0.35f * float(target.height - y) / float(target.height);
                const std::uint8_t channel[4] = {std::uint8_t(std::lround(color.red * light * 255)),
                                                 std::uint8_t(std::lround(color.green * light * 255)),
                                                 std::uint8_t(std::lround(color.blue * light * 255)),
                                                 255};
                for (int x = index * band; x < (index + 1) * band - gap && x < target.width; ++x) {
                    std::memcpy(pixels + (std::size_t(y) * std::size_t(target.width) + std::size_t(x)) * 4, channel, 4);
                }
            }
        }

        SDL_UnmapGPUTransferBuffer(target.device, m_transfer);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(target.commands);
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = m_transfer;
        source.pixels_per_row = Uint32(target.width);
        source.rows_per_layer = Uint32(target.height);
        SDL_GPUTextureRegion destination{};
        destination.texture = target.texture;
        destination.w = Uint32(target.width);
        destination.h = Uint32(target.height);
        destination.d = 1;
        SDL_UploadToGPUTexture(copy, &source, &destination, false);
        SDL_EndGPUCopyPass(copy);
    }

    void release(SDL_GPUDevice* device) override
    {
        if (m_transfer != nullptr) {
            SDL_ReleaseGPUTransferBuffer(device, m_transfer);
            m_transfer = nullptr;
            m_capacity = 0;
        }
    }

private:
    std::shared_ptr<SpectrumState> m_state;
    SDL_GPUTransferBuffer* m_transfer = nullptr;
    std::uint32_t m_capacity = 0;
};

} // namespace

// Gauge.

Gauge::Gauge()
{
    setAcceptedButtons(gui::buttons::Left);
}

void Gauge::setValue(double value)
{
    if (assignProperty(valueKey, m_value, std::clamp(value, 0.0, 1.0))) {
        update();
    }
}

void Gauge::setColor(const gui::Color& color)
{
    if (assignProperty(colorKey, m_color, color)) {
        update();
    }
}

void Gauge::setThickness(float thickness)
{
    if (assignProperty(thicknessKey, m_thickness, std::max(thickness, 1.0f))) {
        update();
    }
}

void Gauge::describe(gui::ItemDescription& description) const
{
    Item::describe(description);
    description.properties.emplace_back("value", std::to_string(int(std::lround(m_value * 100))) + "%");
}

void Gauge::paint(gui::RenderList& list) const
{
    const float width = this->width();
    const float height = this->height();

    if (m_arcs.value != m_value || m_arcs.width != width || m_arcs.height != height ||
        m_arcs.thickness != m_thickness) {
        if (m_arcs.width != width || m_arcs.height != height || m_arcs.thickness != m_thickness) {
            m_arcs.track = arc(width, height, m_thickness, 1);
        }

        m_arcs.fill = m_value > 0 ? arc(width, height, m_thickness, m_value) : nullptr;
        m_arcs = {m_value, width, height, m_thickness, m_arcs.track, m_arcs.fill};
    }

    drawArc(list, m_arcs.track, gui::Color{0.5f, 0.5f, 0.55f, 0.25f});
    drawArc(list, m_arcs.fill, m_color);
}

void Gauge::pointerPressed(gui::PointerEvent& event)
{
    pick(event.position);
}

void Gauge::pointerMoved(gui::PointerEvent& event)
{
    pick(event.position);
}

void Gauge::pick(gui::Point position)
{
    const double degrees = std::atan2(position.y - height() / 2.0, position.x - width() / 2.0) * 180 / std::numbers::pi;
    // From the start of the dial, clockwise; in the gap at the bottom, the nearer end.
    double along = std::fmod(degrees - StartAngle + 720, 360);

    if (along > Sweep) {
        along = along > Sweep + (360 - Sweep) / 2 ? 0 : Sweep;
    }

    const double value = along / Sweep;

    // A value of the user keeps the binding that the program gave (only propertyChanged(), as the inputs of the
    // controls): the handler of the signal writes what it reads.
    if (value != m_value) {
        m_value = value;
        propertyChanged(valueKey);
        update();
    }

    picked.emit(m_value);
}

// Spectrum.

Spectrum::Spectrum(std::shared_ptr<SpectrumState> state)
    : GpuItem(std::make_shared<SpectrumPainter>(state))
    , m_state(std::move(state))
{
}

void Spectrum::setPhase(double phase)
{
    if (assignProperty(phaseKey, m_phase, phase)) {
        share();
    }
}

void Spectrum::setColor(const gui::Color& color)
{
    if (assignProperty(colorKey, m_color, color)) {
        share();
    }
}

void Spectrum::share()
{
    {
        const std::lock_guard lock(m_state->mutex);
        m_state->phase = m_phase;
        m_state->color = m_color;
    }
    requestRender();
}

// Readings.

ikizama::embed::Value Readings::element(ikizama::embed::Vm& vm, std::size_t index)
{
    return vm.newInstance(m_class, std::make_shared<Reading>(m_readings[index]));
}

void Readings::add(Reading reading)
{
    m_readings.insert(m_readings.begin(), std::move(reading));
    inserted(0, 1);
}

// The module.

std::shared_ptr<Readings> addMeters(gui::Natives& natives)
{
    auto& module = natives.module("meters");
    const Type real(VariableType::Real);

    gui::ItemType<Gauge> gauge(natives, module, "Gauge");
    gauge
        .real(
            "value",
            &Gauge::valueKey,
            [](const Gauge& g) { return g.value(); },
            [](Gauge& g, double v) { g.setValue(v); },
            {"Value", ikizama::core::common::Variant(ikireal64_t{0}), 0.0, 1.0, 0.01},
            "How far the dial is, from 0 to 1.")
        .color(
            "color",
            &Gauge::colorKey,
            [](const Gauge& g) { return g.color(); },
            [](Gauge& g, const gui::Color& c) { g.setColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of the arc of the value.")
        .real(
            "thickness",
            &Gauge::thicknessKey,
            [](const Gauge& g) { return g.thickness(); },
            [](Gauge& g, float v) { g.setThickness(v); },
            {"Appearance", ikizama::core::common::Variant(ikireal64_t{12}), 1.0, 40.0, 1.0},
            "The width of the arcs.")
        .signal("onPicked", &Gauge::picked, "The user picked a value on the dial (a press or a drag).")
        .document("A dial, drawn in C++ by the application.")
        .addConstructor("A dial at 0.");

    gui::ItemType<Spectrum> spectrum(natives, module, "Spectrum");
    spectrum
        .real(
            "phase",
            &Spectrum::phaseKey,
            [](const Spectrum& s) { return s.phase(); },
            [](Spectrum& s, double v) { s.setPhase(v); },
            {"Value", ikizama::core::common::Variant(ikireal64_t{0}), std::nullopt, std::nullopt, 0.1},
            "Where the bars are in their motion (a period is 2π).")
        .color(
            "color",
            &Spectrum::colorKey,
            [](const Spectrum& s) { return s.color(); },
            [](Spectrum& s, const gui::Color& c) { s.setColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of the bars.")
        .document("Bars drawn by the application with SDL_GPU.")
        .addConstructor("A spectrum.");

    // meters::Reading: a value, whose properties are read-only.
    auto& reading = module.addClass("Reading");
    reading.immutable();
    reading
        .property(
            "name",
            Type(VariableType::String),
            [](NativeContext& context, auto args) {
                return context.makeString(
                    ikizama::core::common::RawString(ikizama::embed::hostData<Reading>(args[0])->name));
            },
            {},
            "The sensor.")
        .property(
            "value",
            real,
            [](NativeContext& context, auto args) {
                return ikizama::embed::Value(ikizama::embed::hostData<Reading>(args[0])->value).toConstant(context);
            },
            {},
            "What it measured.");
    reading.document({}, "A reading of a sensor.");

    auto readings = std::make_shared<Readings>(natives.ui(), reading);
    module.add("readings",
               Type::function({}, gui::HostModel::modelType(natives.ui(), reading.type())),
               [readings](NativeContext& context, auto) { return readings->value(context); });
    module.document("readings", "The readings of the sensors, the newest first.");
    return readings;
}

} // namespace example

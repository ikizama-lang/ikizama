#pragma once

// The native module `meters` of the example (gui/docs/embedding.md): items written in C++ for the interface of the
// application, which is written in Ikizama (dashboard.ikui).
// - meters::Gauge: a dial drawn with paths, whose value the user picks with the mouse (a signal, `onPicked`).
// - meters::Spectrum: bars drawn by the application with SDL_GPU, into a texture uploaded by a copy pass (a real
//   application would bind its own pipeline there).
// - meters::readings(): a model of the application, ui::Model<meters::Reading>, for the views of the interface.
#include <ikizama/gui.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace example {

class Gauge : public ikizama::gui::Item
{
public:
    static constexpr ikizama::gui::PropertyKey valueKey{"value"};
    static constexpr ikizama::gui::PropertyKey colorKey{"color"};
    static constexpr ikizama::gui::PropertyKey thicknessKey{"thickness"};

    Gauge();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Gauge";
    }

    [[nodiscard]] double value() const
    {
        return m_value;
    }
    // From 0 to 1. A write of the program (it breaks a binding of the property).
    void setValue(double value);
    [[nodiscard]] const ikizama::gui::Color& color() const
    {
        return m_color;
    }
    void setColor(const ikizama::gui::Color& color);
    [[nodiscard]] float thickness() const
    {
        return m_thickness;
    }
    void setThickness(float thickness);

    void describe(ikizama::gui::ItemDescription& description) const override;

    // The user picked a value (pressed or dragged on the dial).
    ikizama::gui::Signal<double> picked;

protected:
    void paint(ikizama::gui::RenderList& list) const override;
    void pointerPressed(ikizama::gui::PointerEvent& event) override;
    void pointerMoved(ikizama::gui::PointerEvent& event) override;

private:
    void pick(ikizama::gui::Point position);

    double m_value = 0;
    ikizama::gui::Color m_color = ikizama::gui::Color::rgb(0x2563eb);
    float m_thickness = 12;
    // The arcs drawn, made again when the value or the size changes.
    struct Arcs
    {
        double value = -1;
        float width = 0;
        float height = 0;
        float thickness = 0;
        std::shared_ptr<const ikizama::gui::ImageContent> track;
        std::shared_ptr<const ikizama::gui::ImageContent> fill;
    };
    mutable Arcs m_arcs;
};

// What the bars of a spectrum show: written by the item on the VM thread, read by the painter on the render thread.
struct SpectrumState
{
    std::mutex mutex;
    double phase = 0;
    ikizama::gui::Color color = ikizama::gui::Color::rgb(0x16a34a);
};

class Spectrum : public ikizama::gui::GpuItem
{
public:
    static constexpr ikizama::gui::PropertyKey phaseKey{"phase"};
    static constexpr ikizama::gui::PropertyKey colorKey{"color"};

    Spectrum() : Spectrum(std::make_shared<SpectrumState>())
    {
    }

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Spectrum";
    }

    [[nodiscard]] double phase() const
    {
        return m_phase;
    }
    // Where the bars are in their motion (a period is 2π).
    void setPhase(double phase);
    [[nodiscard]] const ikizama::gui::Color& color() const
    {
        return m_color;
    }
    void setColor(const ikizama::gui::Color& color);

private:
    explicit Spectrum(std::shared_ptr<SpectrumState> state);
    // The painter draws the new state at the next frame.
    void share();

    std::shared_ptr<SpectrumState> m_state;
    // The values of the VM thread, given to the painter by share().
    double m_phase = 0;
    ikizama::gui::Color m_color = ikizama::gui::Color::rgb(0x16a34a);
};

// A reading of a sensor: a value of the scripts (meters::Reading, immutable).
struct Reading
{
    std::string name;
    double value = 0;
};

// The readings of the application, the newest first.
class Readings : public ikizama::gui::HostModel
{
public:
    Readings(ikizama::gui::UiModule& ui, const ikizama::core::common::NativeClass& readingClass)
        : HostModel(ui)
        , m_class(readingClass)
    {
    }

    [[nodiscard]] std::size_t count() const override
    {
        return m_readings.size();
    }
    [[nodiscard]] ikizama::embed::Value element(ikizama::embed::Vm& vm, std::size_t index) override;

    // On the VM thread (App::post()).
    void add(Reading reading);

private:
    const ikizama::core::common::NativeClass& m_class;
    std::vector<Reading> m_readings;
};

// Adds the module `meters` to the natives of the application; the model of its readings.
std::shared_ptr<Readings> addMeters(ikizama::gui::Natives& natives);

} // namespace example

#pragma once

// U30: the native modules of an application of the GUI, in one registry: the standard library, the module ui and the
// modules of the application (an application in C++ adds its own, ikizama/gui.h). The VM of the application and the
// tools use the registry; it must outlive the VM (an application holds it with a shared_ptr, as ScriptLogic does).
#include "module/uimodule.h"

#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/embed.h>

#include <string>

namespace ikizama::gui {

class Natives
{
public:
    Natives() : m_ui(withStandardLibrary(m_registry))
    {
    }

    Natives(const Natives&) = delete;
    Natives& operator=(const Natives&) = delete;

    [[nodiscard]] core::common::NativeRegistry& registry()
    {
        return m_registry;
    }
    [[nodiscard]] const core::common::NativeRegistry& registry() const
    {
        return m_registry;
    }
    [[nodiscard]] UiModule& ui()
    {
        return m_ui;
    }
    // A module of the application (made at the first call with its name).
    core::common::NativeModule& module(const std::string& name)
    {
        return m_registry.module(core::common::RawString(name));
    }

private:
    // The registry is filled before the module adds `ui` to it.
    static core::common::NativeRegistry& withStandardLibrary(core::common::NativeRegistry& registry)
    {
        core::stdlib::addStandardLibrary(registry);
        return registry;
    }

    core::common::NativeRegistry m_registry;
    UiModule m_ui;
};

} // namespace ikizama::gui

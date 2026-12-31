#pragma once

// U12: the names of the keys without a character, as the scripts (`ui::Key::Return`) and the tests of the applications
// (`ui::test::pressKey("Ctrl+Return")`) write them. F1–F12 are keys::F1 + n - 1.
#include "items/input.h"

#include <array>
#include <string_view>

namespace ikizama::gui {

struct NamedKey
{
    const char* name;
    Key key;
};

inline constexpr std::array NamedKeys{NamedKey{"Backspace", keys::Backspace},
                                      NamedKey{"Tab", keys::Tab},
                                      NamedKey{"Return", keys::Return},
                                      NamedKey{"Escape", keys::Escape},
                                      NamedKey{"Space", keys::Space},
                                      NamedKey{"Delete", keys::Delete},
                                      NamedKey{"Insert", keys::Insert},
                                      NamedKey{"Right", keys::Right},
                                      NamedKey{"Left", keys::Left},
                                      NamedKey{"Down", keys::Down},
                                      NamedKey{"Up", keys::Up},
                                      NamedKey{"Home", keys::Home},
                                      NamedKey{"End", keys::End},
                                      NamedKey{"PageUp", keys::PageUp},
                                      NamedKey{"PageDown", keys::PageDown},
                                      NamedKey{"KeypadEnter", keys::KeypadEnter},
                                      NamedKey{"Menu", keys::Menu}};

} // namespace ikizama::gui

#pragma once

// U11: whether the messages of the runner reach a person: its errors go to a window of the system when they would be lost
// (`ikizama-gui --error-window auto`).
namespace ikizama::gui::platform {

// Windows: stderr is redirected (to a file or a pipe), or the process shares its console with another one (started from
// a command prompt; a console made for this process alone, as a double click makes, closes with it). Elsewhere: stderr or
// stdin is a terminal (started from a file manager or a desktop launcher, neither is).
[[nodiscard]] bool hasTerminal();

} // namespace ikizama::gui::platform

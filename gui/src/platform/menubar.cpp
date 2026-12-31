#include "platform/menubar.h"

#include <utility>

#if defined(__APPLE__)
#include "items/shortcut.h"

#include <SDL3/SDL.h>

#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#endif

namespace ikizama::gui::platform {

#if defined(__APPLE__)

namespace {

// AppKit through the runtime of Objective-C (as platform/motion.cpp), without a file of Objective-C++.
template <typename Result = id, typename... Arguments>
Result send(id receiver, const char* selector, Arguments... arguments)
{
    using Function = Result (*)(id, SEL, Arguments...);
    return reinterpret_cast<Function>(objc_msgSend)(receiver, sel_registerName(selector), arguments...);
}

id classNamed(const char* name)
{
    return reinterpret_cast<id>(objc_getClass(name));
}

id text(const std::string& value)
{
    return send(classNamed("NSString"), "stringWithUTF8String:", value.c_str());
}

id character(unsigned short value)
{
    return send(
        classNamed("NSString"), "stringWithCharacters:length:", static_cast<const unsigned short*>(&value), 1UL);
}

// The menus of the bar that are ours (not the menu of the application, nor the Window menu of SDL).
constexpr long OurTag = 0x494B4D;
// NSEventModifierFlags.
constexpr unsigned long ShiftFlag = 1UL << 17;
constexpr unsigned long ControlFlag = 1UL << 18;
constexpr unsigned long OptionFlag = 1UL << 19;
constexpr unsigned long CommandFlag = 1UL << 20;

struct Installed
{
    std::vector<SystemMenuEntry> menus;
    std::function<void(std::uint64_t)> chosen;
};

struct State
{
    std::map<SDL_Window*, Installed> windows;
    SDL_Window* shown = nullptr;
    id target = nullptr;
};

// The main thread's only.
State& state()
{
    static State shared;
    return shared;
}

void chosenItem(id /*self*/, SEL /*command*/, id sender)
{
    const auto tag = send<long>(sender, "tag");
    State& current = state();
    const auto found = current.windows.find(current.shown);

    if (found != current.windows.end() && found->second.chosen) {
        // The program may change the menus meanwhile.
        const auto chosen = found->second.chosen;
        chosen(std::uint64_t(tag));
    }
}

// The menus never run their shortcuts: the keys go on to the window (InputRouter), where the actions are.
BOOL noKeyEquivalent(id /*self*/, SEL /*command*/, id /*menu*/, id /*event*/, id* /*target*/, SEL* /*action*/)
{
    return NO;
}

id target()
{
    State& current = state();
    if (current.target == nullptr) {
        Class klass = objc_getClass("IkizamaMenuTarget");
        if (klass == nullptr) {
            klass = objc_allocateClassPair(objc_getClass("NSObject"), "IkizamaMenuTarget", 0);
            class_addMethod(klass, sel_registerName("chosen:"), reinterpret_cast<IMP>(chosenItem), "v@:@");
#if defined(__aarch64__) || defined(__arm64__)
            const char* types = "B@:@@^@^:";
#else
            const char* types = "c@:@@^@^:";
#endif
            class_addMethod(klass,
                            sel_registerName("menuHasKeyEquivalent:forEvent:target:action:"),
                            reinterpret_cast<IMP>(noKeyEquivalent),
                            types);
            if (Protocol* delegate = objc_getProtocol("NSMenuDelegate"); delegate != nullptr) {
                class_addProtocol(klass, delegate);
            }

            objc_registerClassPair(klass);
        }
        current.target = send(send(reinterpret_cast<id>(klass), "alloc"), "init");
    }
    return current.target;
}

// The key of a shortcut as AppKit writes it: the character, or one of the function keys of NSEvent.
id keyEquivalent(const KeyChord& chord)
{
    switch (chord.key) {
        case keys::Unknown:
            return text("");
        case keys::Backspace:
            return character(0x08);
        case keys::Tab:
            return character(0x09);
        case keys::Return:
            return character(0x0D);
        case keys::KeypadEnter:
            return character(0x03);
        case keys::Escape:
            return character(0x1B);
        case keys::Delete:
            return character(0xF728);
        case keys::Up:
            return character(0xF700);
        case keys::Down:
            return character(0xF701);
        case keys::Left:
            return character(0xF702);
        case keys::Right:
            return character(0xF703);
        case keys::Home:
            return character(0xF729);
        case keys::End:
            return character(0xF72B);
        case keys::PageUp:
            return character(0xF72C);
        case keys::PageDown:
            return character(0xF72D);
        default:
            break;
    }

    if (chord.key >= keys::F1 && chord.key < keys::F1 + 12) {
        return character(static_cast<unsigned short>(0xF704 + (chord.key - keys::F1)));
    }

    std::string name = keyName(chord.key);
    // The letters in lower case: Shift is in the mask.
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return c < 0x80 ? char(std::tolower(c)) : char(c);
    });
    return text(name == "space" ? " " : name);
}

unsigned long modifierMask(Modifiers held)
{
    unsigned long mask = 0;
    mask |= (held & modifiers::Shift) != 0 ? ShiftFlag : 0;
    mask |= (held & modifiers::Control) != 0 ? ControlFlag : 0;
    mask |= (held & modifiers::Alt) != 0 ? OptionFlag : 0;
    mask |= (held & modifiers::Super) != 0 ? CommandFlag : 0;
    return mask;
}

// A menu (retained) with its items.
id makeMenu(const SystemMenuEntry& entry)
{
    id menu = send(send(classNamed("NSMenu"), "alloc"), "initWithTitle:", text(entry.text));
    send<void>(menu, "setAutoenablesItems:", BOOL(NO));
    send<void>(menu, "setDelegate:", target());

    for (const SystemMenuEntry& line : entry.entries) {
        if (line.kind == SystemMenuEntry::Kind::Separator) {
            send<void>(menu, "addItem:", send(classNamed("NSMenuItem"), "separatorItem"));
            continue;
        }

        const bool chosen = line.kind == SystemMenuEntry::Kind::Entry;
        id item = send(send(classNamed("NSMenuItem"), "alloc"),
                       "initWithTitle:action:keyEquivalent:",
                       text(line.text),
                       chosen ? sel_registerName("chosen:") : static_cast<SEL>(nullptr),
                       chosen ? keyEquivalent(line.shortcut) : text(""));
        if (chosen) {
            send<void>(item, "setTarget:", target());
            send<void>(item, "setTag:", long(line.id));
            send<void>(item, "setKeyEquivalentModifierMask:", modifierMask(line.shortcut.modifiers));
        }

        send<void>(item, "setEnabled:", BOOL(line.enabled ? YES : NO));

        if (line.checkable) {
            send<void>(item, "setState:", long(line.checked ? 1 : 0));
        }

        if (!chosen) {
            id submenu = makeMenu(line);
            send<void>(item, "setSubmenu:", submenu);
            send<void>(submenu, "release");
        }

        send<void>(menu, "addItem:", item);
        send<void>(item, "release");
    }

    return menu;
}

// The menus of the bar: those given after the menu of the application (none: only it).
void install(const std::vector<SystemMenuEntry>* menus)
{
    id pool = send(send(classNamed("NSAutoreleasePool"), "alloc"), "init");
    id application = send(classNamed("NSApplication"), "sharedApplication");
    id bar = send(application, "mainMenu");

    if (bar == nullptr) {
        bar = send(send(classNamed("NSMenu"), "alloc"), "initWithTitle:", text(""));
        send<void>(application, "setMainMenu:", bar);
        send<void>(bar, "release");
    }

    for (long index = send<long>(bar, "numberOfItems") - 1; index >= 0; --index) {
        if (send<long>(send(bar, "itemAtIndex:", index), "tag") == OurTag) {
            send<void>(bar, "removeItemAtIndex:", index);
        }
    }

    if (menus != nullptr) {
        long at = std::min(1L, send<long>(bar, "numberOfItems"));

        for (const SystemMenuEntry& menu : *menus) {
            id item = send(send(classNamed("NSMenuItem"), "alloc"),
                           "initWithTitle:action:keyEquivalent:",
                           text(menu.text),
                           static_cast<SEL>(nullptr),
                           text(""));
            send<void>(item, "setTag:", OurTag);
            id submenu = makeMenu(menu);
            send<void>(item, "setSubmenu:", submenu);
            send<void>(submenu, "release");
            send<void>(item, "setEnabled:", BOOL(menu.enabled ? YES : NO));
            send<void>(bar, "insertItem:atIndex:", item, at++);
            send<void>(item, "release");
        }
    }

    send<void>(pool, "drain");
}

} // namespace

bool hasSystemMenuBar()
{
    return true;
}

void setMenuBar(SDL_Window* window,
                const std::vector<SystemMenuEntry>& menus,
                std::function<void(std::uint64_t)> chosen)
{
    State& current = state();

    if (menus.empty()) {
        removeMenuBar(window);
        return;
    }

    current.windows[window] = Installed{menus, std::move(chosen)};

    if (current.shown == nullptr || current.shown == window || SDL_GetKeyboardFocus() == window) {
        current.shown = window;
        install(&current.windows[window].menus);
    }
}

void removeMenuBar(SDL_Window* window)
{
    State& current = state();
    current.windows.erase(window);

    if (current.shown == window) {
        current.shown = nullptr;
        install(nullptr);
    }
}

void showMenuBarOf(SDL_Window* window)
{
    State& current = state();

    // A window without menus (a dialog, a popup) leaves those of the window before.
    if (const auto found = current.windows.find(window); found != current.windows.end() && current.shown != window) {
        current.shown = window;
        install(&found->second.menus);
    }
}

#else

bool hasSystemMenuBar()
{
    return false;
}

void setMenuBar(SDL_Window* /*window*/,
                const std::vector<SystemMenuEntry>& /*menus*/,
                std::function<void(std::uint64_t)> /*chosen*/)
{
}

void removeMenuBar(SDL_Window* /*window*/)
{
}

void showMenuBarOf(SDL_Window* /*window*/)
{
}

#endif

} // namespace ikizama::gui::platform

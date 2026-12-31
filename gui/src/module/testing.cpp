// U12: `ui::test`, what the tests of the applications use (docs/testing.md): a class with only static functions, like
// ui::Key, so that `import ui;` is enough. They work only in the tests run by `ikizama-gui test`, which gives the module the
// test that runs (UiModule::setTesting()).
#include "items/item.h"
#include "items/scene.h"
#include "items/treedump.h"
#include "module/classes.h"
#include "testing/layoutcheck.h"
#include "testing/testsession.h"
#include "window/vmthread.h"

#include <ikizama/core/common/snapshots.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui::module {

namespace {

using apptest::AppDriver;
using apptest::DriveError;
using apptest::Found;
using apptest::PointerOptions;
using apptest::TestSession;

constexpr std::int64_t DefaultMilliseconds = 5000;

[[noreturn]] void raise(const DriveError& error)
{
    switch (error.kind()) {
        case DriveError::Kind::Failure:
            throw NativeError("U0006", error.what());
        case DriveError::Kind::Usage:
            throw NativeError("U0007", error.what());
        case DriveError::Kind::Application:
            throw NativeError(error.code().empty() ? "U0008" : error.code(), error.what());
        case DriveError::Kind::Stopped:
            break;
    }

    throw NativeError("U0008", error.what());
}

double secondsOf(const Constant& c)
{
    const auto milliseconds = asInt(c);

    if (milliseconds < 0) {
        invalidArgument("a time is 0 or more milliseconds, not " + std::to_string(milliseconds));
    }

    return double(milliseconds) / 1000.0;
}

// The item a function works on: an item, or the one a selector finds.
Found targetOf(AppDriver& driver, const Constant& c)
{
    if (Item* item = UiModule::itemOf(c); item != nullptr) {
        return driver.found(*item);
    }

    return driver.find(asString(c));
}

// The options of the functions of the mouse, from the arguments `button`, `modifiers`, `at`.
PointerOptions pointerOptions(const Constant* button, const Constant& modifierKeys, const Constant& at)
{
    PointerOptions options;

    if (button != nullptr && !isNone(*button)) {
        options.button = MouseButtons(asInt(*button));

        if (options.button == buttons::None) {
            invalidArgument("a click needs a button");
        }
    }

    const auto& names = asString(modifierKeys);
    const auto parsed = apptest::parseModifiers(names);

    if (!parsed) {
        invalidArgument("the modifiers are `Ctrl`, `Shift`, `Alt` and `Meta` joined by `+`, not \"" + names + "\"");
    }

    options.modifiers = *parsed;

    if (!isNone(at)) {
        options.at = valueOf<PointValue>(at).point;
    }

    return options;
}

const std::string& snapshotName(const Constant& c)
{
    const auto& name = asString(c);

    if (!core::common::isValidSnapshotName(name)) {
        invalidArgument("\"" + name +
                        "\" is not a valid name of a snapshot: letters, digits, `_`, `-` and `.` (not first), at most "
                        "100 bytes");
    }

    return name;
}

// The tree as a snapshot of text, as `test::snapshot` compares a value.
void compareTree(TestSession& session, const std::string& name, const std::string& tree)
{
    auto* snapshots = session.snapshots();

    if (snapshots == nullptr) {
        throw NativeError("E0528", "there is nowhere to keep the snapshot `" + name + "`");
    }

    const auto comparison = snapshots->compare(name, tree);
    using Kind = core::common::Snapshots::Comparison::Kind;

    switch (comparison.kind) {
        case Kind::Matched:
        case Kind::Written:
            return;
        case Kind::Missing: {
            std::string text;

            for (std::size_t start = 0; start < tree.size();) {
                const std::size_t end = std::min(tree.find('\n', start), tree.size());
                text += "\n  + " + tree.substr(start, end - start);
                start = end + 1;
            }

            throw NativeError("U0006",
                              "the snapshot `" + name + "` is new (" + comparison.where +
                                  "): check the tree, then write it with `" + snapshots->updateCommand() + "`" + text);
        }
        case Kind::Different: {
            const std::string difference = core::common::lineDifference(comparison.saved, tree);
            std::string text;

            for (std::size_t start = 0; start < difference.size();) {
                const std::size_t end = std::min(difference.find('\n', start), difference.size());
                text += "\n  " + difference.substr(start, end - start);
                start = end + 1;
            }

            throw NativeError("U0006",
                              "the tree differs from the snapshot " + comparison.where + " (- saved, + now)" + text);
        }
        case Kind::Repeated:
            throw NativeError(
                "E0528", "the snapshot `" + name + "` is compared twice in this run: give each snapshot its own name");
    }
}

// Declares the functions: each is given the test that runs; its errors become runtime errors of the script.
class TestClass
{
public:
    using Body = std::function<Constant(NativeContext&, TestSession&, Args)>;

    TestClass(NativeClass& klass, UiModule& module) : m_class(klass), m_module(module)
    {
    }

    TestClass& add(const char* name,
                   std::vector<Type> parameters,
                   const Type& result,
                   std::vector<NativeParameter> names,
                   const char* documentation,
                   Body body)
    {
        m_class.staticFunction(
            name,
            fn(std::move(parameters), result),
            [&module = m_module, name = std::string(name), body = std::move(body)](NativeContext& context, Args args) {
                TestSession* session = module.testing();

                if (session == nullptr) {
                    throw NativeError("U0003",
                                      "ui::test::" + name +
                                          "() works only in the tests of an application (`#[test]` functions run by "
                                          "`ikizama-gui test`)");
                }

                try {
                    return body(context, *session, args);
                } catch (const DriveError& error) {
                    raise(error);
                }
            },
            std::move(names));
        m_class.document(name, documentation);
        return *this;
    }

private:
    NativeClass& m_class;
    UiModule& m_module;
};

Constant stringList(NativeContext& context, const std::vector<std::string>& texts)
{
    std::vector<Constant> items;
    items.reserve(texts.size());

    for (const std::string& text : texts) {
        items.push_back(context.makeString(text));
    }

    return context.makeList(std::move(items));
}

} // namespace

void addTesting(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("test");
    klass.document(
        {},
        "The tests of the applications: finds the items of the windows, uses them as a person does and "
        "compares what they show. Only in the `#[test]` functions run by `ikizama-gui test`. A `target` is an "
        "item, or a selector that matches exactly one (`button \"Save\"`, `#total`, `#card >> Text`).");
    TestClass test(klass, module);

    const Type item = classes.item->type();
    const Type target = Type::unionOf({STRING, item});
    const Type optionalTarget = Type::unionOf({STRING, item, NONE});
    const Type button = optional(classes.mouseButton->type());
    const Type point = optional(classes.point->type());
    const Variant noText{RawString()};
    const Variant limit{ikiint64_t(DefaultMilliseconds)};
    const Variant nothing;

    // Items.
    test.add("find",
             {STRING},
             item,
             {"selector"},
             "The item that the selector matches; none or several fail the test, with the candidates.",
             [&module](NativeContext& context, TestSession& session, Args args) {
                 return module.instanceOf(context, session.driver().find(asString(args[0])).item);
             })
        .add("findAll",
             {STRING},
             Type::list(item),
             {"selector"},
             "The items that the selector matches, in the order of the tree; empty when there is none.",
             [&module](NativeContext& context, TestSession& session, Args args) {
                 const auto found = session.driver().findAll(asString(args[0]));
                 std::vector<Constant> items;
                 items.reserve(found.size());

                 for (const Found& match : found) {
                     items.push_back(module.instanceOf(context, match.item));
                 }

                 return context.makeList(std::move(items));
             })
        .add("exists",
             {STRING},
             BOOL,
             {"selector"},
             "Whether the selector matches an item (a hidden one only with `:hidden`).",
             [](NativeContext&, TestSession& session, Args args) {
                 return boolean(!session.driver().findAll(asString(args[0])).empty());
             })
        .add("text",
             {target},
             STRING,
             {"target"},
             "The text of the item, or those of the items inside it separated by spaces (the caption of a button).",
             [](NativeContext& context, TestSession& session, Args args) {
                 return context.makeString(apptest::textOf(*targetOf(session.driver(), args[0]).item));
             })
        .add(
            "states",
            {target},
            Type::list(STRING),
            {"target"},
            "The states of the item, as the textual tree writes them: `visible`, `hidden` or `offscreen`; `enabled` or "
            "`disabled`; `focused`, `hovered`, `pressed`, `elided`, ...",
            [](NativeContext& context, TestSession& session, Args args) {
                return stringList(context, apptest::statesOf(*targetOf(session.driver(), args[0]).item));
            })
        .add("has",
             {target, STRING},
             BOOL,
             {"target", "state"},
             "Whether the item is in the state (one of `states()`).",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto states = apptest::statesOf(*targetOf(session.driver(), args[0]).item);
                 return boolean(std::find(states.begin(), states.end(), asString(args[1])) != states.end());
             })
        .add("tree",
             {optionalTarget},
             STRING,
             {{"target", nothing}},
             "The textual tree of the windows, or of the item: to print it while a test is written.",
             [](NativeContext& context, TestSession& session, Args args) {
                 return context.makeString(isNone(args[0]) ? session.driver().tree()
                                                           : dumpTree(*targetOf(session.driver(), args[0]).item));
             })
        .add("accessibilityTree",
             {optionalTarget},
             STRING,
             {{"target", nothing}},
             "The accessibility tree of the windows, or of the item (docs/accessibility.md): what a screen reader is "
             "told, a node per line with its role, its name and its states.",
             [](NativeContext& context, TestSession& session, Args args) {
                 auto& driver = session.driver();
                 return context.makeString(isNone(args[0])
                                               ? driver.accessibilityTree()
                                               : driver.accessibilityTree(targetOf(driver, args[0]).item.get()));
             })
        .add("checkLayout",
             {optionalTarget, STRING},
             NONE,
             {{"target", nothing}, {"ignore", noText}},
             "Checks the layout of the windows, or of the item and what is inside it, and fails with the problems "
             "found: a text cut or elided, items that take the mouse overlapping, covered, out of the window, smaller "
             "than 24x24 or out of the chain of Tab, an item without a size that shows something (docs/testing.md, "
             "\"Checking the layout\"). `ignore` leaves kinds out: `\"elided, tab\"`.",
             [](NativeContext&, TestSession& session, Args args) {
                 AppDriver& driver = session.driver();
                 apptest::LayoutCheckOptions options;
                 std::string error;
                 options.ignore = apptest::parseProblemKinds(asString(args[1]), error);

                 if (!error.empty()) {
                     invalidArgument(error);
                 }

                 std::optional<Found> within;

                 if (!isNone(args[0])) {
                     within = targetOf(driver, args[0]);
                     options.within = within->item.get();
                 }

                 driver.updateLayout();
                 const auto problems = apptest::checkLayout(driver.windows(), options);

                 if (problems.empty()) {
                     return none();
                 }

                 std::string message = "the layout has " + std::to_string(problems.size()) +
                                       (problems.size() == 1 ? " problem:" : " problems:");
                 for (const apptest::LayoutProblem& problem : problems) {
                     message += "\n  " + apptest::formatProblem(problem);
                 }

                 message +=
                     "\n(`ignore:` leaves kinds out, as in `checkLayout(ignore: \"" + problems.front().kind + "\")`)";
                 throw NativeError("U0006", message);
             });

    // The mouse.
    const auto mouse = [&](const char* name,
                           const char* documentation,
                           void (AppDriver::*action)(const Found&, const PointerOptions&)) {
        test.add(name,
                 {target, button, STRING, point},
                 NONE,
                 {"target", {"button", nothing}, {"modifiers", noText}, {"at", nothing}},
                 documentation,
                 [action](NativeContext&, TestSession& session, Args args) {
                     AppDriver& driver = session.driver();
                     const PointerOptions options = pointerOptions(&args[1], args[2], args[3]);
                     (driver.*action)(targetOf(driver, args[0]), options);
                     return none();
                 });
    };
    mouse(
        "click",
        "Moves the mouse to the item, presses and releases the button (the left one): in the center of what is visible "
        "of the item, or `at` a point of it. It fails when the item is hidden, disabled, out of the window or covered "
        "by another one. `modifiers` are keys held, as in `\"Ctrl+Shift\"`.",
        &AppDriver::click);
    mouse("doubleClick", "A double click, as `click()`.", &AppDriver::doubleClick);
    mouse("press",
          "Moves the mouse to the item and presses the button, held until `release()`: to look at the item while it is "
          "pressed.",
          &AppDriver::press);
    test.add("release",
             {},
             NONE,
             {},
             "Releases the button that `press()` holds, where the mouse is.",
             [](NativeContext&, TestSession& session, Args) {
                 session.driver().release();
                 return none();
             })
        .add("hover",
             {target, point, STRING},
             NONE,
             {"target", {"at", nothing}, {"modifiers", noText}},
             "Moves the mouse over the item (while a button is held: drags there); U26: with the `modifiers` held, as "
             "in `\"Ctrl\"` (a drag that copies), until the next move.",
             [](NativeContext&, TestSession& session, Args args) {
                 const PointerOptions options = pointerOptions(nullptr, args[2], args[1]);
                 session.driver().move(targetOf(session.driver(), args[0]), options);
                 return none();
             })
        .add(
            "drag",
            {target, REAL, REAL, point},
            NONE,
            {"target", "dx", "dy", {"at", nothing}},
            "Drags the item with the left button: the mouse moves by the distance (right and down), and the item follows "
            "from where the drag starts, 9 units away. The mouse stops before the release: a `ui::Flickable` scrolls but "
            "does not go on.",
            [](NativeContext&, TestSession& session, Args args) {
                PointerOptions options;

                if (!isNone(args[3])) {
                    options.at = valueOf<PointValue>(args[3]).point;
                }

                const Point distance{asFinite(args[1], "the distance"), asFinite(args[2], "the distance")};
                session.driver().drag(targetOf(session.driver(), args[0]), distance, options);
                return none();
            })
        .add("dragTo",
             {target, target},
             NONE,
             {"target", "to"},
             "Drags the item with the left button from its center to the center of the item `to`.",
             [](NativeContext&, TestSession& session, Args args) {
                 AppDriver& driver = session.driver();
                 driver.drag(targetOf(driver, args[0]), targetOf(driver, args[1]));
                 return none();
             })
        .add("drop",
             {target, classes.mimeData->type(), point},
             classes.dropAction->type(),
             {"target", "data", {"at", nothing}},
             "Drags data of another application (`ui::MimeData(files: [\"notes.txt\"])`, a text) from the top of the "
             "window onto the item (at the point `at`, in its units, else its center) and releases it there; the "
             "action done by what took it (`ui::DropAction::None`: refused).",
             [&classes](NativeContext& context, TestSession& session, Args args) {
                 PointerOptions options;

                 if (!isNone(args[2])) {
                     options.at = valueOf<PointValue>(args[2]).point;
                 }

                 AppDriver& driver = session.driver();
                 const DropAction action = driver.drop(targetOf(driver, args[0]), mimeDataOf(args[1]), options);
                 return context.makeEnum(*classes.dropAction, ikiint64_t(action));
             })
        .add("scroll",
             {target, REAL, REAL},
             NONE,
             {"target", "dx", "dy"},
             "Turns the wheel over the item: its content scrolls by the distance, towards the right and the bottom.",
             [](NativeContext&, TestSession& session, Args args) {
                 const Point distance{asFinite(args[1], "the distance"), asFinite(args[2], "the distance")};
                 session.driver().scroll(targetOf(session.driver(), args[0]), distance);
                 return none();
             });

    // The keyboard.
    test.add("focus",
             {target},
             NONE,
             {"target"},
             "Gives the keyboard focus to the item.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().focus(targetOf(session.driver(), args[0]));
                 return none();
             })
        .add(
            "act",
            {target, STRING, STRING},
            NONE,
            {"target", "action", {"value", noText}},
            "What a screen reader asks of the node of the item (docs/accessibility.md), done as it does it: `\"click\"`, "
            "`\"focus\"`, `\"increment\"`, `\"decrement\"`, `\"expand\"`, `\"collapse\"`, `\"set-value\"` with the "
            "value, `\"replace-selection\"`, `\"scroll-into-view\"`, `\"show-context-menu\"`.",
            [](NativeContext&, TestSession& session, Args args) {
                const auto& name = asString(args[1]);
                const auto action = actionNamed(name);

                if (!action) {
                    throw NativeError("U0007", "`" + name + "` is not an action of a screen reader");
                }

                session.driver().act(targetOf(session.driver(), args[0]), *action, asString(args[2]));
                return none();
            })
        .add("pressKey",
             {STRING},
             NONE,
             {"key"},
             "Presses and releases a key, for the item with the focus: a character or the name of a constant of "
             "`ui::Key`, after the modifiers: `\"a\"`, `\"Return\"`, `\"Ctrl+Shift+S\"`, `\"Shift+Tab\"`.",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto& text = asString(args[0]);
                 const auto chord = apptest::parseKeyChord(text);

                 if (!chord) {
                     invalidArgument("\"" + text +
                                     "\" is not a key: a character or a name of `ui::Key` (`Return`, `F5`), after "
                                     "`Ctrl+`, `Shift+`, `Alt+`, `Meta+`");
                 }

                 session.driver().pressKey(*chord);
                 return none();
             })
        .add("typeText",
             {STRING},
             NONE,
             {"text"},
             "Types the text at the keyboard, into the item with the focus.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().typeText(asString(args[0]));
                 return none();
             })
        .add(
            "compose",
            {STRING},
            NONE,
            {"text"},
            "Shows the text that an input method composes (a Japanese reading, not converted yet) in the item with the "
            "focus; `typeText()` gives its result, an empty text takes it away.",
            [](NativeContext&, TestSession& session, Args args) {
                session.driver().compose(asString(args[0]));
                return none();
            })
        .add("clipboard",
             {},
             STRING,
             {},
             "The text of the clipboard: the one of the tests, in memory, empty when a test starts.",
             [](NativeContext& context, TestSession& session, Args) {
                 return context.makeString(session.driver().clipboardText());
             })
        .add("setClipboard",
             {STRING},
             NONE,
             {"text"},
             "Puts a text in the clipboard of the tests, for `pressKey(\"Ctrl+V\")`.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().setClipboardText(asString(args[0]));
                 return none();
             });

    // Time.
    test.add("settle",
             {INT},
             NONE,
             {{"timeout", limit}},
             "Lets the application run until nothing is left to do: the changes drawn, the animations ended, the "
             "functions of `ui::after()` called. The timers of `ui::every()` are not waited for. It fails after "
             "`timeout` milliseconds (virtual), saying what goes on.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().settle(secondsOf(args[0]));
                 return none();
             })
        .add("advance",
             {INT},
             NONE,
             {"milliseconds"},
             "Lets the time pass (virtual: at once), frame by frame, with the animations and the timers in it.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().advance(secondsOf(args[0]));
                 return none();
             })
        .add(
            "waitFor",
            {STRING, STRING, INT},
            NONE,
            {"selector", {"state", Variant(RawString("visible"))}, {"timeout", limit}},
            "Lets the time pass until the selector matches exactly one item, in the state (one of `states()`), or with "
            "`\"gone\"` until it matches none.",
            [](NativeContext&, TestSession& session, Args args) {
                session.driver().waitFor(asString(args[0]), asString(args[1]), secondsOf(args[2]));
                return none();
            })
        .add("waitUntil",
             {fn({}, BOOL), INT},
             NONE,
             {"condition", {"timeout", limit}},
             "Lets the time pass until the function returns true (called after each frame).",
             [&module](NativeContext&, TestSession& session, Args args) {
                 const auto condition = embed::Value::fromConstant(*module.vm(), args[0], fn({}, BOOL));
                 session.driver().waitUntil(
                     [&] {
                         auto result = module.vm()->invoke(condition, {});

                         if (!result.ok()) {
                             throw NativeError(result.error().code, result.error().message);
                         }

                         return result.value().asBool();
                     },
                     secondsOf(args[1]),
                     [] { return std::string("the condition of `ui::test::waitUntil()` never became true"); });
                 return none();
             });

    // U24: the dialogs of the system, the windows.
    test.add(
            "answerDialog",
            {Type::list(STRING)},
            NONE,
            {"answers"},
            "What the user chooses in the dialog of the system that is open (`ui::FileDialog`, `ui::MessageDialog`), or in "
            "the next one: the paths of the files, or the text of the button; `[]`: closed without choosing. In a test "
            "these dialogs are not shown.",
            [](NativeContext&, TestSession& session, Args args) {
                std::vector<std::string> answers;

                for (const Constant& answer : asList(args[0])) {
                    answers.emplace_back(asString(answer));
                }

                session.driver().answerDialog(std::move(answers));
                return none();
            })
        .add("dialogs",
             {},
             Type::list(STRING),
             {},
             "The dialogs of the system that wait for an answer, as `open file \"Open\" (Images: png jpg)` or `message "
             "\"Error\" \"The disk is full\" [Retry, Cancel]`.",
             [](NativeContext& context, TestSession& session, Args) {
                 return stringList(context, session.driver().dialogs());
             })
        .add("closeWindow",
             {STRING},
             NONE,
             {{"title", noText}},
             "Asks to close the window with the title (the first one by default), as its button does.",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto& title = asString(args[0]);

                 for (const auto& window : session.driver().windows()) {
                     if (!window.popup && (title.empty() || window.title == title)) {
                         session.driver().closeWindow(window.id);
                         return none();
                     }
                 }

                 throw DriveError(DriveError::Kind::Failure, "no window is titled \"" + title + "\"");
             });

    // U27: the desktop outside the windows: in a test the tray and the notifications are not shown.
    test.add("tray",
             {},
             Type::list(STRING),
             {},
             "The tray icons of the application and their menus, a line each: `tray \"Timer\" (timer.png)`, then its "
             "entries indented by their depth, as `  [x] Sound`, `  ---`, `  More >`, `  (disabled) Stop`.",
             [](NativeContext& context, TestSession& session, Args) {
                 return stringList(context, session.driver().tray());
             })
        .add(
            "chooseInTray",
            {STRING, STRING},
            NONE,
            {"entry", {"toolTip", noText}},
            "What the user chooses in the menu of a tray icon (the one with the tool tip; by default the only one): an "
            "entry by its text, or by its path (`\"More > Settings\"`).",
            [](NativeContext&, TestSession& session, Args args) {
                session.driver().chooseInTray(std::string(asString(args[0])), std::string(asString(args[1])));
                return none();
            })
        .add("notifications",
             {},
             Type::list(STRING),
             {},
             "The notifications shown and not answered yet, as `\"Done\" \"The export finished\" [Open, Later]`.",
             [](NativeContext& context, TestSession& session, Args) {
                 return stringList(context, session.driver().notifications());
             })
        .add("clickNotification",
             {STRING, STRING},
             NONE,
             {"title", {"action", noText}},
             "The user clicks the notification with the title (the oldest of them), or one of its buttons.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().answerNotification(
                     std::string(asString(args[0])), std::string(asString(args[1])), false);
                 return none();
             })
        .add("dismissNotification",
             {STRING},
             NONE,
             {"title"},
             "The user dismisses the notification with the title (or it expires): `onClosed`.",
             [](NativeContext&, TestSession& session, Args args) {
                 session.driver().answerNotification(std::string(asString(args[0])), {}, true);
                 return none();
             })
        .add("badge",
             {},
             INT,
             {},
             "The number on the icon of the application (`ui::setBadge()`), 0 for none.",
             [](NativeContext&, TestSession& session, Args) { return integer(session.driver().badge()); });

    // What the application shows and does.
    test.add("snapshotTree",
             {STRING, optionalTarget},
             NONE,
             {"name", {"target", nothing}},
             "Compares the textual tree of the windows, or of the item, with the one saved next to the test "
             "(`<file>.snapshots/<name>.txt`); `ikizama-gui test --bless` writes it.",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto& name = snapshotName(args[0]);
                 std::string tree = isNone(args[1])
                                        ? session.driver().tree(false)
                                        : dumpTree(*targetOf(session.driver(), args[1]).item, {.references = false});
                 if (!tree.empty() && tree.back() == '\n') {
                     tree.pop_back();
                 }

                 compareTree(session, name, tree);
                 return none();
             })
        .add("snapshotAccessibility",
             {STRING, optionalTarget},
             NONE,
             {"name", {"target", nothing}},
             "Compares the accessibility tree of the windows, or of the item, with the one saved next to the test "
             "(`<file>.snapshots/<name>.txt`): what a screen reader is told stays as it was.",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto& name = snapshotName(args[0]);
                 auto& driver = session.driver();
                 const AccessibleTreeOptions options{.references = false};
                 std::string tree = isNone(args[1])
                                        ? driver.accessibilityTree(nullptr, options)
                                        : driver.accessibilityTree(targetOf(driver, args[1]).item.get(), options);

                 if (!tree.empty() && tree.back() == '\n') {
                     tree.pop_back();
                 }

                 compareTree(session, name, tree);
                 return none();
             })
        .add("snapshot",
             {STRING, optionalTarget, BOOL},
             NONE,
             {"name", {"target", nothing}, {"wait", Variant(ikibool_t{true})}},
             "Compares the pixels of the first window, or of the item, with the image saved next to the test "
             "(`<file>.snapshots/<name>.png`), with a tolerance for the drivers; `ikizama-gui test --bless` writes it. "
             "Without a GPU device nothing is compared. U15: the animations that end are let finish first (the image "
             "of their end); `wait: false` takes the image of now, the animations where they are (an image at a "
             "fixed time).",
             [](NativeContext&, TestSession& session, Args args) {
                 const auto& name = snapshotName(args[0]);

                 if (asBool(args[2])) {
                     session.driver().finishAnimations();
                 }

                 std::optional<Found> found;

                 if (!isNone(args[1])) {
                     found = targetOf(session.driver(), args[1]);
                 }

                 session.compareImage(name, found);
                 return none();
             })
        .add("resize",
             {REAL, REAL},
             NONE,
             {"width", "height"},
             "Gives the first window a new size (logical units), as the user does.",
             [](NativeContext&, TestSession& session, Args args) {
                 const float width = asFinite(args[0], "the width");
                 const float height = asFinite(args[1], "the height");

                 if (width < 1 || height < 1) {
                     invalidArgument("a window is at least 1x1");
                 }

                 const auto windows = session.driver().windows();

                 if (windows.empty()) {
                     throw DriveError(DriveError::Kind::Failure, "no window is open");
                 }

                 session.driver().resize(windows.front().id, width, height);
                 return none();
             })
        .add(
            "quitCode",
            {},
            optional(INT),
            {},
            "The exit code of the application if it has quit: the one given to `ui::quit()`, 0 when its last window was "
            "closed; none while it runs. In a test an application that quits goes on.",
            [](NativeContext&, TestSession& session, Args) {
                const auto code = session.driver().quitCode();
                return code ? integer(*code) : none();
            });
}

} // namespace ikizama::gui::module

// U22: ui::TextEdit, the text edited by the user (items/textedit.h, docs/textedit.md). Its positions are in characters
// (code points), as the strings of the scripts count them.
#include "items/textedit.h"
#include "items/treedump.h"

#include "module/itemclass.h"
#include "text/textmask.h"

#include <ikizama/core/common/containerobjects.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace ikizama::gui::module {

namespace {

std::int64_t characterOf(const TextEdit& edit, std::size_t position)
{
    return std::int64_t(edit.document().characterOf(position));
}

std::size_t positionOf(const TextEdit& edit, std::int64_t character)
{
    return edit.document().positionOfCharacter(std::size_t(std::max<std::int64_t>(character, 0)));
}

// A method without arguments and without a result.
void addAction(NativeClass& klass, const char* name, void (TextEdit::*action)(), const char* documentation)
{
    klass.method(name, fn({}, NONE), [action](NativeContext&, Args args) {
        (itemData<TextEdit>(args[0]).*action)();
        return none();
    });
    klass.document(name, documentation);
}

// U29: the values of the styles.
struct SpanStyleValue
{
    TextMarkStyle style;
};

struct SyntaxValue
{
    std::shared_ptr<const TextEdit::Syntax> syntax;
};

std::vector<std::string> stringsOf(const Constant& value)
{
    std::vector<std::string> strings;

    if (!isNone(value)) {
        for (const Constant& item : asList(value)) {
            strings.emplace_back(asString(item));
        }
    }

    return strings;
}

Constant makeSpanStyle(NativeContext& context, const UiModule::Classes& classes, const TextMarkStyle& style)
{
    return context.makeInstance(*classes.spanStyle, std::make_shared<SpanStyleValue>(SpanStyleValue{style}));
}

const TextMarkStyle& spanStyleOf(const Constant& value)
{
    return valueOf<SpanStyleValue>(value).style;
}

Constant optionalColor(NativeContext& context, const UiModule::Classes& classes, const std::optional<Color>& color)
{
    return color ? makeColor(context, classes, *color) : none();
}

std::string describe(const TextMarkStyle& style)
{
    std::string text;
    const auto add = [&](const std::string& part) {
        text += (text.empty() ? "" : ", ") + part;
    };

    if (style.color) {
        add("color: " + formatColor(*style.color));
    }

    if (style.background) {
        add("background: " + formatColor(*style.background));
    }

    if (style.weight) {
        add("weight: " + std::to_string(std::lround(*style.weight)));
    }

    if (style.italic) {
        add(std::string("italic: ") + (*style.italic ? "true" : "false"));
    }

    if (style.underline) {
        add("underline: true");
    }

    if (style.strikethrough) {
        add("strikethrough: true");
    }

    return "SpanStyle(" + text + ")";
}

void addStyles(NativeModule& ui, UiModule::Classes& classes)
{
    const Type color = optional(classes.color->type());
    auto& span = ui.addClass("SpanStyle");
    classes.spanStyle = &span;
    span.constructor({color, color, optional(INT), optional(BOOL), BOOL, BOOL},
                     [&classes](NativeContext& context, Args args) {
                         TextMarkStyle style;

                         if (!isNone(args[0])) {
                             style.color = colorOf(args[0]);
                         }

                         if (!isNone(args[1])) {
                             style.background = colorOf(args[1]);
                         }

                         if (!isNone(args[2])) {
                             const auto weight = asInt(args[2]);

                             if (weight < 1 || weight > 1000) {
                                 invalidArgument("a weight is from 1 to 1000, not " + std::to_string(weight));
                             }

                             style.weight = float(weight);
                         }

                         if (!isNone(args[3])) {
                             style.italic = asBool(args[3]);
                         }

                         style.underline = asBool(args[4]);
                         style.strikethrough = asBool(args[5]);
                         return makeSpanStyle(context, classes, style);
                     },
                     {NativeParameter("color", Variant()),
                      NativeParameter("background", Variant()),
                      NativeParameter("weight", Variant()),
                      NativeParameter("italic", Variant()),
                      NativeParameter("underline", Variant(ikibool_t{false})),
                      NativeParameter("strikethrough", Variant(ikibool_t{false}))})
        .property(
            "color",
            color,
            [&classes](NativeContext& context, Args args) {
                return optionalColor(context, classes, spanStyleOf(args[0]).color);
            },
            {},
            "The color of the text; none: the one of the text around it.")
        .property(
            "background",
            color,
            [&classes](NativeContext& context, Args args) {
                return optionalColor(context, classes, spanStyleOf(args[0]).background);
            },
            {},
            "Drawn behind the piece, under the selection; none: nothing.")
        .property(
            "weight",
            optional(INT),
            [](NativeContext&, Args args) {
                const auto& weight = spanStyleOf(args[0]).weight;
                return weight ? integer(std::lround(*weight)) : none();
            },
            {},
            "The weight of the font (400 normal, 700 bold); none: the one of the text.")
        .property(
            "italic",
            optional(BOOL),
            [](NativeContext&, Args args) {
                const auto& italic = spanStyleOf(args[0]).italic;
                return italic ? boolean(*italic) : none();
            },
            {},
            "")
        .property(
            "underline",
            BOOL,
            [](NativeContext&, Args args) { return boolean(spanStyleOf(args[0]).underline); },
            {},
            "")
        .property(
            "strikethrough",
            BOOL,
            [](NativeContext&, Args args) { return boolean(spanStyleOf(args[0]).strikethrough); },
            {},
            "")
        .method("equals",
                fn({span.type()}, BOOL),
                [](NativeContext&, Args args) { return boolean(spanStyleOf(args[0]) == spanStyleOf(args[1])); })
        .method("toString", fn({}, STRING), [](NativeContext& context, Args args) {
            return context.makeString(RawString(describe(spanStyleOf(args[0]))));
        });
    span.implements(TypeConstraint::Equatable).implements(TypeConstraint::Printable);
    span.immutable();
    span.document(
        {},
        "How a piece of a text being edited looks (`ui::TextEdit.mark()`, the colors of a `ui::Syntax`): what "
        "it leaves out is the style of the text. A value.");
    span.document("init", "");

    classes.syntaxKind = &ui.addEnum(
        "SyntaxKind", {"Keyword", "Type", "Constant", "Number", "String", "Comment", "Function", "Attribute"});
    ui.document("SyntaxKind", "What a piece of the code is, for its color (`ui::Syntax`).");

    auto& syntax = ui.addClass("Syntax");
    classes.syntax = &syntax;
    const Type strings = optional(Type::list(STRING));
    const Type styles = optional(Type::list(Type::tuple({classes.syntaxKind->type(), span.type()})));
    syntax.constructor(
        {strings,
         strings,
         strings,
         STRING,
         optional(Type::tuple({STRING, STRING})),
         BOOL,
         strings,
         strings,
         strings,
         BOOL,
         BOOL,
         BOOL,
         STRING,
         styles},
        [&classes](NativeContext& context, Args args) {
            SyntaxRules rules;
            rules.keywords = stringsOf(args[0]);
            rules.types = stringsOf(args[1]);
            rules.constants = stringsOf(args[2]);
            rules.lineComment = asString(args[3]);

            if (!isNone(args[4])) {
                const auto& parts = static_cast<const core::common::TupleObject*>(args[4].p.data.as.ikiObject)->items();
                rules.blockCommentStart = asString(parts[0]);
                rules.blockCommentEnd = asString(parts[1]);

                if (rules.blockCommentStart.empty() || rules.blockCommentEnd.empty()) {
                    invalidArgument("a comment of more lines has a start and an end");
                }
            }

            rules.nestedComments = asBool(args[5]);
            rules.strings = isNone(args[6]) ? std::vector<std::string>{"\""} : stringsOf(args[6]);
            rules.multilineStrings = stringsOf(args[7]);
            rules.stringPrefixes = stringsOf(args[8]);
            rules.numbers = asBool(args[9]);
            rules.capitalizedTypes = asBool(args[10]);
            rules.functions = asBool(args[11]);
            rules.attributeStart = asString(args[12]);

            for (const auto* delimiters : {&rules.strings, &rules.multilineStrings, &rules.stringPrefixes}) {
                for (const std::string& delimiter : *delimiters) {
                    if (delimiter.empty()) {
                        invalidArgument("a delimiter of the strings is not empty");
                    }
                }
            }

            auto value = std::make_shared<TextEdit::Syntax>(std::move(rules));

            if (!isNone(args[13])) {
                for (const Constant& pair : asList(args[13])) {
                    const auto& parts =
                        static_cast<const core::common::TupleObject*>(pair.p.data.as.ikiObject)->items();
                    value->styles[std::size_t(asInt(parts[0]))] = spanStyleOf(parts[1]);
                }
            }

            return context.makeInstance(*classes.syntax, std::make_shared<SyntaxValue>(SyntaxValue{std::move(value)}));
        },
        {NativeParameter("keywords", Variant()),
         NativeParameter("types", Variant()),
         NativeParameter("constants", Variant()),
         NativeParameter("lineComment", Variant(RawString())),
         NativeParameter("blockComment", Variant()),
         NativeParameter("nestedComments", Variant(ikibool_t{false})),
         NativeParameter("strings", Variant()),
         NativeParameter("multilineStrings", Variant()),
         NativeParameter("stringPrefixes", Variant()),
         NativeParameter("numbers", Variant(ikibool_t{true})),
         NativeParameter("capitalizedTypes", Variant(ikibool_t{false})),
         NativeParameter("functions", Variant(ikibool_t{false})),
         NativeParameter("attributeStart", Variant(RawString())),
         NativeParameter("styles", Variant())});
    syntax.immutable();
    syntax.document({},
                    "The colors of the syntax of a language in a `ui::TextEdit` (its `syntax`): its words, comments, "
                    "strings and numbers, found a line at a time (a comment or a string of more lines goes on to the "
                    "next), and the style of each kind. A value.");
    syntax.document("init",
                    "The words of each kind (compared as written); the comment to the end of a line (`\"//\"`) and the "
                    "one of more lines (`(\"/*\", \"*/\")`, `nestedComments` when one opens inside another); the "
                    "delimiters of the strings (`[\"\\\"\"]` by default; `\\` escapes a character), of those of more "
                    "lines (`[\"\\\"\\\"\\\"\"]`) and what may be written just before them (`[\"r\", \"$\"]`); "
                    "`numbers`, the names that start with a capital letter as types, the names before `(` as "
                    "functions, the start of an attribute up to its `]` (`\"#[\"`); the style of each kind.");
}

} // namespace

void addTextEdit(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& flickable)
{
    addStyles(ui, classes);
    auto& klass = ui.addClass("TextEdit");
    classes.textEdit = &klass;
    classes.itemClasses["TextEdit"] = &klass;
    klass.base(flickable.native());
    ItemClass edit(ui, module, classes, klass, &flickable);
    edit.text<TextEdit>(
        "text",
        &TextEditProperties::text,
        [](const TextEdit& e) { return e.text(); },
        [](TextEdit& e, const std::string& v) { e.setText(v); },
        {"Text", Variant(RawString()), std::nullopt, std::nullopt, std::nullopt, "multiline"},
        "The text, changed by the user too (without what an input method is composing). Writing it forgets the history of "
        "the changes; the same text changes nothing.");
    addTextStyle<TextEdit>(edit, classes, TextWrap::Word);
    addTextSpacing<TextEdit>(edit);
    edit.flag<TextEdit>(
            "multiline",
            &TextEditProperties::multiline,
            [](const TextEdit& e) { return e.isMultiline(); },
            [](TextEdit& e, bool v) { e.setMultiline(v); },
            {"Text", Variant(ikibool_t{true})},
            "Return starts a new line; otherwise the text is one line that scrolls sideways, and Return is `onAccepted`.")
        .flag<TextEdit>(
            "readOnly",
            &TextEditProperties::readOnly,
            [](const TextEdit& e) { return e.isReadOnly(); },
            [](TextEdit& e, bool v) { e.setReadOnly(v); },
            {"Input", Variant(ikibool_t{false})},
            "The user selects and copies its text, and cannot change it.")
        .flag<TextEdit>(
            "password",
            &TextEditProperties::password,
            [](const TextEdit& e) { return e.isPassword(); },
            [](TextEdit& e, bool v) { e.setPassword(v); },
            {"Input", Variant(ikibool_t{false})},
            "A dot for each character, which cannot be copied.")
        .whole<TextEdit>(
            "maximumLength",
            &TextEditProperties::maximumLength,
            [](const TextEdit& e) { return e.maximumLength(); },
            [](TextEdit& e, std::int64_t v) { e.setMaximumLength(std::size_t(std::max<std::int64_t>(v, 0))); },
            {"Input", Variant(ikiint64_t{0}), 0.0},
            "The most characters the user can write (0: no limit).")
        .text<TextEdit>(
            "mask",
            &TextEditProperties::mask,
            [](const TextEdit& e) { return e.mask(); },
            [](TextEdit& e, std::string v) { e.setMask(std::move(v)); },
            {"Input", Variant(RawString())},
            "The shape of what the user writes on one line, as `##/##/####`: `#` is a digit, `A` a letter, `N` one or the "
            "other, `*` any character, after a `\\` the sign itself; the other signs are written by themselves. Empty: "
            "any text.")
        .flag<TextEdit>(
            "maskFilled",
            &TextEditProperties::text,
            [](const TextEdit& e) { return e.mask().empty() || maskComplete(e.mask(), e.text()); },
            nullptr,
            {},
            "Every place of the mask has its character (true without a mask).")
        .choice<TextEdit, TextInputPurpose>(
            "purpose",
            &TextEditProperties::purpose,
            *classes.textPurpose,
            [](const TextEdit& e) { return e.purpose(); },
            [](TextEdit& e, TextInputPurpose v) { e.setPurpose(v); },
            {"Input", Variant(ikiint64_t(TextInputPurpose::Text))},
            "What is written in it.")
        .flag<TextEdit>(
            "tabInserts",
            &TextEditProperties::tabInserts,
            [](const TextEdit& e) { return e.tabInserts(); },
            [](TextEdit& e, bool v) { e.setTabInserts(v); },
            {"Input", Variant(ikibool_t{false})},
            "Tab writes a tab instead of moving the focus (an editor of code); Shift+Tab still moves it.")
        .text<TextEdit>(
            "placeholder",
            &TextEditProperties::placeholder,
            [](const TextEdit& e) { return e.placeholder(); },
            [](TextEdit& e, std::string v) { e.setPlaceholder(std::move(v)); },
            {"Text", Variant(RawString())},
            "Shown while the text is empty: what is written there.")
        .color<TextEdit>(
            "placeholderColor",
            &TextEditProperties::placeholderColor,
            classes,
            [](const TextEdit& e) { return e.placeholderColor(); },
            [](TextEdit& e, const Color& c) { e.setPlaceholderColor(c); },
            {"Text", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "")
        .color<TextEdit>(
            "selectionColor",
            &TextEditProperties::selectionColor,
            classes,
            [](const TextEdit& e) { return e.selectionColor(); },
            [](TextEdit& e, const Color& c) { e.setSelectionColor(c); },
            {"Appearance", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "Behind the selected text.")
        .property<TextEdit>(
            "cursorColor",
            &TextEditProperties::cursorColor,
            optional(classes.color->type()),
            [&classes](NativeContext& context, TextEdit& e) {
                return e.cursorColor() ? makeColor(context, classes, *e.cursorColor()) : none();
            },
            [](NativeContext&, TextEdit& e, const Constant& value) {
                e.setCursorColor(isNone(value) ? std::nullopt : std::optional<Color>(colorOf(value)));
            },
            {"Appearance", Variant(), std::nullopt, std::nullopt, std::nullopt, "color"},
            "none: the color of the text.")
        .real<TextEdit>(
            "cursorWidth",
            &TextEditProperties::cursorWidth,
            [](const TextEdit& e) { return e.cursorWidth(); },
            [](TextEdit& e, float v) { e.setCursorWidth(v); },
            {"Appearance", Variant(ikireal64_t{1}), 0.0, 8.0, 0.5},
            "")
        .whole<TextEdit>(
            "cursorPosition",
            &TextEditProperties::cursorPosition,
            [](const TextEdit& e) { return characterOf(e, e.cursorPosition()); },
            [](TextEdit& e, std::int64_t v) { e.setCursorPosition(positionOf(e, v)); },
            {},
            "The characters before the cursor; writing it selects nothing.")
        .whole<TextEdit>(
            "selectionStart",
            &TextEditProperties::selection,
            [](const TextEdit& e) { return characterOf(e, e.selectionStart()); },
            nullptr,
            {},
            "The first character selected; the same as `selectionEnd` when nothing is (`select()`).")
        .whole<TextEdit>(
            "selectionEnd",
            &TextEditProperties::selection,
            [](const TextEdit& e) { return characterOf(e, e.selectionEnd()); },
            nullptr,
            {},
            "After the last character selected.")
        .text<TextEdit>(
            "selectedText",
            &TextEditProperties::selection,
            [](const TextEdit& e) { return e.selectedText(); },
            nullptr,
            {},
            "Empty for a password.")
        .whole<TextEdit>(
            "length",
            &TextEditProperties::text,
            [](const TextEdit& e) { return e.document().characters(); },
            nullptr,
            {},
            "The characters of the text.")
        .whole<TextEdit>(
            "lineCount",
            &TextEditProperties::text,
            [](const TextEdit& e) { return e.document().paragraphCount(); },
            nullptr,
            {},
            "The lines of the text, between its line feeds (one that wraps is one line).")
        .whole<TextEdit>(
            "cursorLine",
            &TextEditProperties::cursorPosition,
            [](const TextEdit& e) { return e.document().placeOf(e.cursorPosition()).paragraph; },
            nullptr,
            {},
            "The line of the cursor, from 0.")
        .whole<TextEdit>(
            "cursorColumn",
            &TextEditProperties::cursorPosition,
            [](const TextEdit& e) {
                const auto place = e.document().placeOf(e.cursorPosition());
                return characterOf(e, e.cursorPosition()) -
                       characterOf(e, e.document().positionOf({place.paragraph, 0}));
            },
            nullptr,
            {},
            "The characters before the cursor in its line.")
        .flag<TextEdit>(
            "canUndo",
            &TextEditProperties::canUndo,
            [](const TextEdit& e) { return e.canUndo(); },
            nullptr,
            {},
            "There is a change to undo.")
        .flag<TextEdit>(
            "canRedo",
            &TextEditProperties::canRedo,
            [](const TextEdit& e) { return e.canRedo(); },
            nullptr,
            {},
            "There is an undone change to make again.")
        .flag<TextEdit>(
            "composing",
            &TextEditProperties::composing,
            [](const TextEdit& e) { return e.isComposing(); },
            nullptr,
            {},
            "An input method is composing a text at the cursor (shown, not in `text` yet).")
        .property<TextEdit>(
            "syntax",
            &TextEditProperties::syntax,
            optional(classes.syntax->type()),
            [&classes](NativeContext& context, TextEdit& e) {
                return e.syntax() != nullptr
                           ? context.makeInstance(*classes.syntax,
                                                  std::make_shared<SyntaxValue>(SyntaxValue{e.syntax()}))
                           : none();
            },
            [](NativeContext&, TextEdit& e, const Constant& value) {
                e.setSyntax(isNone(value) ? nullptr : valueOf<SyntaxValue>(value).syntax);
            },
            {"Appearance", Variant()},
            "The colors of the syntax of the text, under its marks; none: one color.");

    klass
        .method("select",
                fn({INT, INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& e = itemData<TextEdit>(args[0]);
                    e.select(positionOf(e, asInt(args[1])), positionOf(e, asInt(args[2])));
                    return none();
                },
                {"start", "end"})
        .method("insertText",
                fn({STRING}, NONE),
                [](NativeContext&, Args args) {
                    itemData<TextEdit>(args[0]).insert(asString(args[1]));
                    return none();
                },
                {"text"})
        .method("removeText",
                fn({INT, INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& e = itemData<TextEdit>(args[0]);
                    e.remove(positionOf(e, asInt(args[1])), positionOf(e, asInt(args[2])));
                    return none();
                },
                {"start", "end"})
        .method("positionAt",
                fn({REAL, REAL}, INT),
                [](NativeContext&, Args args) {
                    const auto& e = itemData<TextEdit>(args[0]);
                    settle(e);
                    return integer(characterOf(e, e.positionAt({asFinite(args[1], "x"), asFinite(args[2], "y")})));
                },
                {"x", "y"})
        .method("rectAt",
                fn({INT}, classes.rect->type()),
                [&classes](NativeContext& context, Args args) {
                    const auto& e = itemData<TextEdit>(args[0]);
                    settle(e);
                    return makeRect(context, classes, e.rectOf(positionOf(e, asInt(args[1]))));
                },
                {"position"});
    // U29.
    klass
        .method("mark",
                fn({INT, INT, classes.spanStyle->type()}, NONE),
                [](NativeContext&, Args args) {
                    auto& e = itemData<TextEdit>(args[0]);
                    e.mark(positionOf(e, asInt(args[1])), positionOf(e, asInt(args[2])), spanStyleOf(args[3]));
                    return none();
                },
                {"start", "end", "style"})
        .method("unmark",
                fn({INT, INT}, NONE),
                [](NativeContext&, Args args) {
                    auto& e = itemData<TextEdit>(args[0]);
                    const auto end = asInt(args[2]);
                    e.unmark(positionOf(e, asInt(args[1])), end < 0 ? std::size_t(-1) : positionOf(e, end));
                    return none();
                },
                {NativeParameter("start", Variant(ikiint64_t{0})), NativeParameter("end", Variant(ikiint64_t{-1}))})
        .method("find",
                fn({STRING, INT, BOOL, BOOL}, INT),
                [](NativeContext&, Args args) {
                    const auto& e = itemData<TextEdit>(args[0]);
                    const std::size_t found =
                        e.find(asString(args[1]), positionOf(e, asInt(args[2])), asBool(args[3]), asBool(args[4]));
                    return integer(found == std::string::npos ? -1 : characterOf(e, found));
                },
                {NativeParameter("text"),
                 NativeParameter("from", Variant(ikiint64_t{0})),
                 NativeParameter("backwards", Variant(ikibool_t{false})),
                 NativeParameter("matchCase", Variant(ikibool_t{false}))});
    klass.document("mark",
                   "Gives the characters from `start` to `end` the style, over the marks there before: they move with "
                   "the text, a character deleted loses its marks, one written among them has none.");
    klass.document("unmark", "Removes the marks of the characters from `start` to `end` (-1: to the end).");
    klass.document(
        "find",
        "Where the text is next, from `from` on (or before it, `backwards`), going on from the other end: the "
        "characters before it, -1 when it is nowhere. Without `matchCase` the letters are compared without "
        "their case.");
    klass.document("select", "Selects the characters from `start` to `end`, where the cursor goes.");
    klass.document(
        "insertText",
        "Writes the text in the place of the selection, as the user pasting it: it is undone with `undo()`.");
    klass.document("removeText", "Deletes the characters from `start` to `end`, as the user does.");
    klass.document("positionAt", "The characters before the point of the item (`select()`, `cursorPosition`).");
    klass.document("rectAt", "Where the cursor is drawn at the position, in the units of the item.");
    addAction(klass, "selectAll", &TextEdit::selectAll, "Selects the whole text.");
    addAction(klass, "undo", &TextEdit::undo, "Undoes the last change of the user.");
    addAction(klass, "redo", &TextEdit::redo, "Makes the last change undone again.");
    addAction(klass, "copy", &TextEdit::copy, "Copies the selected text to the clipboard (not of a password).");
    addAction(klass, "cut", &TextEdit::cut, "Copies the selected text to the clipboard and deletes it.");
    addAction(klass, "paste", &TextEdit::paste, "Writes the text of the clipboard in the place of the selection.");

    const auto noArguments = [](UiModule&) {
        return std::vector<embed::Value>{};
    };
    addHandler(klass,
               module,
               "onEdited",
               &TextEdit::edited,
               fn({}, NONE),
               noArguments,
               "The user changed the text: typed, deleted, pasted, undone (not a change of the program).");
    addHandler(klass,
               module,
               "onAccepted",
               &TextEdit::accepted,
               fn({}, NONE),
               noArguments,
               "Return on one line (on more lines, Ctrl+Return).");
    klass.document(
        {},
        "A text that the user writes, on more lines or on one: the cursor, the selection, the clipboard, the "
        "history of the changes, the input methods. It is a `ui::Flickable` on its text (a `ui::ScrollBar` "
        "follows it) and draws nothing around it: `controls::TextField` and `controls::TextArea` do.");
    addConstructor<TextEdit>(module, classes, edit, "A text to edit.");
}

} // namespace ikizama::gui::module

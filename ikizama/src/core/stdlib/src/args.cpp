// The `args` module of the standard library (T44b): docs/stdlib.md. The options of the command line of a program,
// declared on an `args::Parser` (flags, options with an int, real or string value, positional arguments) and read by
// `parse(os::args())` into an `args::Arguments`: an invalid command line is the `error` E0523 with the message to
// print, `--help` (`-h`) asks for the help generated from the declarations; `parseOrExit` prints them and ends the
// program. T82: the commands (`git commit -m x`), each with an `args::Parser` of its own that reads the rest of the line. A
// wrong declaration or a name that was not declared is a runtime error (E0505).

#include "support.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

enum class Kind {
    Flag,
    Int,
    Real,
    String,
    // T82: one of some texts; an option that can be given again.
    Choice,
    List,
    // Positional arguments: one, or the rest.
    Positional,
    Rest
};

struct Declaration
{
    Kind kind = Kind::Flag;
    std::string name;
    // Options: the short name (one character), or empty.
    std::string shortName;
    std::string help;
    // Positional arguments.
    bool required = true;
    // Kind::Choice.
    std::vector<std::string> choices;

    [[nodiscard]] bool isOption() const
    {
        return kind != Kind::Positional && kind != Kind::Rest;
    }

    [[nodiscard]] std::string kindName() const
    {
        switch (kind) {
            case Kind::Flag:
                return "a flag";
            case Kind::Int:
                return "an int option";
            case Kind::Real:
                return "a real option";
            case Kind::String:
                return "a string option";
            case Kind::Choice:
                return "a choice option";
            case Kind::List:
                return "a list option";
            case Kind::Positional:
                return "a positional argument";
            case Kind::Rest:
                return "the rest of the arguments";
        }

        return {};
    }
};

struct ParserData;

// T82: a command of a program, with the parser of what follows its name.
struct Command
{
    std::string name;
    std::string help;
    std::shared_ptr<ParserData> parser;
};

struct ParserData
{
    // Of a command: with the names before it (`git commit`).
    std::string program;
    std::string description;
    std::vector<Declaration> declarations;
    std::vector<Command> commands;

    [[nodiscard]] const Declaration* find(const std::string& name) const
    {
        for (const auto& declaration : declarations) {
            if (declaration.name == name) {
                return &declaration;
            }
        }

        return nullptr;
    }

    [[nodiscard]] const Declaration* findShort(const std::string& shortName) const
    {
        for (const auto& declaration : declarations) {
            if (declaration.isOption() && declaration.shortName == shortName) {
                return &declaration;
            }
        }

        return nullptr;
    }

    [[nodiscard]] const Command* findCommand(const std::string& name) const
    {
        for (const auto& command : commands) {
            if (command.name == name) {
                return &command;
            }
        }

        return nullptr;
    }
};

// The declarations made until now, also the ones of the commands: later ones do not change the arguments read.
std::shared_ptr<ParserData> snapshotOf(const ParserData& data)
{
    auto copy = std::make_shared<ParserData>(data);

    for (auto& command : copy->commands) {
        command.parser = snapshotOf(*command.parser);
    }

    return copy;
}

using Value = std::variant<bool, ikiint64_t, ikireal64_t, std::string, std::vector<std::string>>;

struct ArgumentsData
{
    std::shared_ptr<const ParserData> parser;
    std::map<std::string, Value> values;
    // Also when the command has it.
    bool help = false;
    // The command of the line and its arguments.
    std::string command;
    std::shared_ptr<ArgumentsData> commandArguments;
};

ParserData& parser(const Constant& instance)
{
    return *hostData<ParserData>(instance);
}

bool isNameCharacter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

[[noreturn]] void invalidDeclaration(const char* method, const std::string& reason)
{
    invalidArgument(std::string("args::Parser.") + method + ": " + reason);
}

void checkName(const std::string& name, const char* method)
{
    if (name.empty() || name[0] == '-' || !std::all_of(name.begin(), name.end(), isNameCharacter)) {
        invalidDeclaration(method,
                           "the name \"" + name + "\" is not made of letters, digits, `-` and `_` (without `-` first)");
    }
}

void declare(ParserData& data, Declaration declaration, const char* method)
{
    const auto fail = [&](const std::string& reason) {
        invalidDeclaration(method, reason);
    };
    const auto& name = declaration.name;
    checkName(name, method);

    if (declaration.shortName.size() > 1 ||
        (!declaration.shortName.empty() &&
         (declaration.shortName[0] == '-' || !isNameCharacter(declaration.shortName[0])))) {
        fail("the short name \"" + declaration.shortName + "\" is not one letter or digit");
    }

    if (name == "help" || declaration.shortName == "h") {
        fail("`--help` and `-h` print the help");
    }

    if (data.find(name)) {
        fail("`" + name + "` is declared twice");
    }

    if (!declaration.shortName.empty() && data.findShort(declaration.shortName)) {
        fail("the short name `-" + declaration.shortName + "` is declared twice");
    }

    if (!declaration.isOption()) {
        if (!data.commands.empty()) {
            fail("`" + name + "` is a positional argument of a parser with commands: declare it on a command");
        }

        for (const auto& other : data.declarations) {
            if (other.kind == Kind::Rest) {
                fail("`" + name + "` comes after `" + other.name + "`, which takes the rest of the arguments");
            }

            if (other.kind == Kind::Positional && !other.required && declaration.kind == Kind::Positional &&
                declaration.required) {
                fail("the required argument `" + name + "` comes after the optional argument `" + other.name + "`");
            }
        }
    }

    data.declarations.push_back(std::move(declaration));
}

// The parser of a new command.
std::shared_ptr<ParserData> declareCommand(ParserData& data, const std::string& name, const std::string& help)
{
    constexpr const char* METHOD = "command";
    checkName(name, METHOD);

    if (data.findCommand(name)) {
        invalidDeclaration(METHOD, "the command `" + name + "` is declared twice");
    }

    for (const auto& declaration : data.declarations) {
        if (!declaration.isOption()) {
            invalidDeclaration(METHOD,
                               "a parser with the positional argument `" + declaration.name + "` has no commands");
        }
    }

    auto parser = std::make_shared<ParserData>();
    parser->program = data.program + " " + name;
    parser->description = help;
    data.commands.push_back({name, help, parser});
    return parser;
}

// "fast, slow" with the separator and the quotes given.
std::string joined(const std::vector<std::string>& texts, const char* separator, const char* quotes)
{
    std::string result;

    for (const auto& text : texts) {
        result += (result.empty() ? "" : separator) + (quotes + text + quotes);
    }

    return result;
}

std::string valueName(const Declaration& declaration)
{
    switch (declaration.kind) {
        case Kind::Int:
            return " <int>";
        case Kind::Real:
            return " <real>";
        case Kind::String:
            return " <text>";
        case Kind::Choice:
            return " <" + joined(declaration.choices, "|", "") + ">";
        case Kind::List:
            return " <text>...";
        default:
            return {};
    }
}

std::string positionalText(const Declaration& declaration)
{
    if (declaration.kind == Kind::Rest) {
        return "[" + declaration.name + "...]";
    }

    return declaration.required ? "<" + declaration.name + ">" : "[" + declaration.name + "]";
}

std::string usage(const ParserData& data)
{
    std::string text = "Usage: " + data.program + " [options]";

    for (const auto& declaration : data.declarations) {
        if (!declaration.isOption()) {
            text += " " + positionalText(declaration);
        }
    }

    if (!data.commands.empty()) {
        text += " <command> [arguments]";
    }

    return text;
}

std::string help(const ParserData& data)
{
    std::vector<std::pair<std::string, std::string>> arguments;
    std::vector<std::pair<std::string, std::string>> commands;
    std::vector<std::pair<std::string, std::string>> options;

    for (const auto& declaration : data.declarations) {
        if (declaration.isOption()) {
            const auto shortText = declaration.shortName.empty() ? "    " : "-" + declaration.shortName + ", ";
            options.emplace_back(shortText + "--" + declaration.name + valueName(declaration), declaration.help);
        }
        else {
            arguments.emplace_back(positionalText(declaration), declaration.help);
        }
    }

    for (const auto& command : data.commands) {
        commands.emplace_back(command.name, command.help);
    }

    options.emplace_back("-h, --help", "print this help");
    // The descriptions in a column after the longest name that is not too long; after a longer one, on the next line.
    constexpr std::size_t MAX_WIDTH = 28;
    std::size_t width = 0;

    for (const auto* list : {&arguments, &commands, &options}) {
        for (const auto& [left, right] : *list) {
            if (left.size() <= MAX_WIDTH) {
                width = std::max(width, left.size());
            }
        }
    }

    std::string text = usage(data) + "\n";

    if (!data.description.empty()) {
        text += "\n" + data.description + "\n";
    }

    const auto section = [&](const char* title, const std::vector<std::pair<std::string, std::string>>& lines) {
        if (lines.empty()) {
            return;
        }

        text += std::string("\n") + title + ":\n";

        for (const auto& [left, right] : lines) {
            auto line = "  " + left;

            if (!right.empty()) {
                if (left.size() > width) {
                    line += "\n  " + std::string(width, ' ');
                }
                else {
                    line += std::string(width - left.size(), ' ');
                }

                line += "  " + right;
            }

            text += line + "\n";
        }
    };
    section("Arguments", arguments);
    section("Commands", commands);
    section("Options", options);

    if (!commands.empty()) {
        text += "\nRun `" + data.program + " <command> --help` for the options of a command.\n";
    }

    return text;
}

// What is wrong in a command line, and the parser that says it: the one of the program or of a command.
struct Mistake
{
    std::string message;
    std::shared_ptr<const ParserData> parser;
};

// The index of the command in a line: its first argument that is not an option nor the value of one (the size of the line
// when there is none).
std::size_t commandIndex(const ParserData& data, std::span<const std::string> arguments)
{
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto& argument = arguments[i];

        if (argument == "--") {
            return std::min(i + 1, arguments.size());
        }

        if (argument.size() < 2 || argument[0] != '-') {
            return i;
        }

        if (argument[1] == '-') {
            const auto* declaration = data.find(argument.substr(2));

            if (declaration && declaration->kind != Kind::Flag) {
                ++i;
            }

            continue;
        }

        for (std::size_t j = 1; j < argument.size(); ++j) {
            const auto* declaration = data.findShort(argument.substr(j, 1));

            if (!declaration || declaration->kind != Kind::Flag) {
                // The value is the rest of the argument, or the next one.
                i += declaration && j + 1 == argument.size() ? 1 : 0;
                break;
            }
        }
    }

    return arguments.size();
}

// The command line read with the declarations: the arguments, or nullptr and the mistake.
std::shared_ptr<ArgumentsData> parse(const std::shared_ptr<const ParserData>& data,
                                     std::span<const std::string> line,
                                     Mistake& mistake)
{
    // What follows a command is read by its parser.
    const auto commandAt = data->commands.empty() ? line.size() : commandIndex(*data, line);
    const auto arguments = line.first(commandAt);
    auto& error = mistake.message;
    mistake.parser = data;
    auto result = std::make_shared<ArgumentsData>();
    result->parser = data;

    // `--help` or `-h` before `--`: the help, whatever the rest of the line.
    for (const auto& argument : arguments) {
        if (argument == "--") {
            break;
        }

        if (argument == "--help" || argument == "-h") {
            result->help = true;
            return result;
        }
    }

    std::vector<std::string> positionals;

    // The value of an option, read from its text.
    const auto setValue = [&](const Declaration& declaration, const std::string& written, const std::string& text) {
        bool outOfRange = false;

        switch (declaration.kind) {
            case Kind::Int:
                if (const auto value = parseInteger(text, outOfRange)) {
                    result->values[declaration.name] = *value;
                    return true;
                }

                error = "the option `" + written + "` takes an int: `" + text + "` is " +
                        (outOfRange ? "out of the range of `int`" : "not one");
                return false;
            case Kind::Real:
                if (const auto value = parseNumber(text, outOfRange)) {
                    result->values[declaration.name] = *value;
                    return true;
                }

                error = "the option `" + written + "` takes a real: `" + text + "` is " +
                        (outOfRange ? "out of the range of `real`" : "not one");
                return false;
            case Kind::Choice:
                if (std::find(declaration.choices.begin(), declaration.choices.end(), text) ==
                    declaration.choices.end()) {
                    error = "the option `" + written + "` takes one of " + joined(declaration.choices, ", ", "`") +
                            ", not `" + text + "`";
                    return false;
                }

                result->values[declaration.name] = text;
                return true;
            case Kind::List: {
                auto& value = result->values.try_emplace(declaration.name, std::vector<std::string>()).first->second;
                std::get<std::vector<std::string>>(value).push_back(text);
                return true;
            }
            default:
                result->values[declaration.name] = text;
                return true;
        }
    };

    bool optionsEnded = false;

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto& argument = arguments[i];

        if (optionsEnded || argument == "-" || argument.size() < 2 || argument[0] != '-') {
            positionals.push_back(argument);
            continue;
        }

        if (argument == "--") {
            optionsEnded = true;
            continue;
        }

        if (argument[1] == '-') {
            // `--name`, `--name=value`, `--name value`.
            const auto equals = argument.find('=');
            const auto name = argument.substr(2, equals == std::string::npos ? std::string::npos : equals - 2);
            const auto written = "--" + name;

            if (name == "help") {
                // `--help=...`; `--help` alone was found first.
                error = "the flag `--help` takes no value";
                return nullptr;
            }

            const auto* declaration = data->find(name);

            if (!declaration || !declaration->isOption()) {
                error = "unknown option `" + written + "`";
                return nullptr;
            }

            if (declaration->kind == Kind::Flag) {
                if (equals != std::string::npos) {
                    error = "the flag `" + written + "` takes no value";
                    return nullptr;
                }

                result->values[name] = true;
                continue;
            }

            std::string value;

            if (equals != std::string::npos) {
                value = argument.substr(equals + 1);
            }
            else if (i + 1 < arguments.size()) {
                value = arguments[++i];
            }
            else {
                error = "the option `" + written + "` needs a value";
                return nullptr;
            }

            if (!setValue(*declaration, written, value)) {
                return nullptr;
            }

            continue;
        }

        // `-l`, `-abc` (flags together), `-w10`, `-w 10`.
        for (std::size_t j = 1; j < argument.size(); ++j) {
            const auto shortName = argument.substr(j, 1);
            const auto written = "-" + shortName;

            if (shortName == "h") {
                // `-vh`: the help.
                result->help = true;
                return result;
            }

            const auto* declaration = data->findShort(shortName);

            if (!declaration) {
                error = "unknown option `" + written + "`";
                return nullptr;
            }

            if (declaration->kind == Kind::Flag) {
                result->values[declaration->name] = true;
                continue;
            }

            std::string value;

            if (j + 1 < argument.size()) {
                value = argument.substr(j + 1);
            }
            else if (i + 1 < arguments.size()) {
                value = arguments[++i];
            }
            else {
                error = "the option `" + written + "` needs a value";
                return nullptr;
            }

            if (!setValue(*declaration, written, value)) {
                return nullptr;
            }

            break;
        }
    }

    if (commandAt < line.size()) {
        const auto* command = data->findCommand(line[commandAt]);

        if (!command) {
            std::vector<std::string> names;

            for (const auto& known : data->commands) {
                names.push_back(known.name);
            }

            error = "unknown command `" + line[commandAt] + "`: expected one of " + joined(names, ", ", "`");
            return nullptr;
        }

        result->command = command->name;
        result->commandArguments = parse(command->parser, line.subspan(commandAt + 1), mistake);

        if (!result->commandArguments) {
            return nullptr;
        }

        result->help = result->commandArguments->help;
        return result;
    }

    // The positional arguments, in order.
    std::size_t next = 0;

    for (const auto& declaration : data->declarations) {
        if (declaration.kind == Kind::Positional) {
            if (next < positionals.size()) {
                result->values[declaration.name] = positionals[next++];
            }
            else if (declaration.required) {
                error = "the argument <" + declaration.name + "> is missing";
                return nullptr;
            }
        }
        else if (declaration.kind == Kind::Rest) {
            result->values[declaration.name] =
                std::vector<std::string>(positionals.begin() + static_cast<std::ptrdiff_t>(next), positionals.end());
            next = positionals.size();
        }
    }

    if (next < positionals.size()) {
        error = "unexpected argument `" + positionals[next] + "`";
        return nullptr;
    }

    return result;
}

const ArgumentsData& argumentsOf(const Constant& instance)
{
    return *hostData<ArgumentsData>(instance);
}

// The value of a declared name, checked against the kinds the getter reads; nullptr when it was not given.
const Value* lookup(Args args, const char* method, std::initializer_list<Kind> kinds)
{
    const auto& data = argumentsOf(args[0]);
    const auto& name = asString(args[1]);
    const auto* declaration = data.parser->find(name);

    if (!declaration) {
        invalidArgument(std::string("args::Arguments.") + method + ": `" + name + "` is not declared");
    }

    if (std::find(kinds.begin(), kinds.end(), declaration->kind) == kinds.end()) {
        invalidArgument(std::string("args::Arguments.") + method + ": `" + name + "` is " + declaration->kindName());
    }

    const auto it = data.values.find(name);
    return it == data.values.end() ? nullptr : &it->second;
}

} // namespace

void ikizama::core::stdlib::support::addArgs(NativeRegistry& registry)
{
    auto& module = registry.module("args");
    auto& arguments = module.addClass("Arguments");
    auto& parserClass = module.addClass("Parser");

    parserClass.constructor({STRING, STRING},
                            [&parserClass](NativeContext& context, Args args) {
                                auto data = std::make_shared<ParserData>();
                                data->program = asString(args[0]);
                                data->description = asString(args[1]);
                                return context.makeInstance(parserClass, std::move(data));
                            },
                            {"program", {"description", Variant(RawString())}});
    const std::pair<const char*, Kind> options[] = {
        {"flag", Kind::Flag},
        {"intOption", Kind::Int},
        {"realOption", Kind::Real},
        {"stringOption", Kind::String},
        {"listOption", Kind::List},
    };

    for (const auto& [method, kind] : options) {
        parserClass.method(method,
                           fn({STRING, STRING, STRING}, NONE),
                           [method, kind](NativeContext&, Args args) {
                               Declaration declaration;
                               declaration.kind = kind;
                               declaration.name = asString(args[1]);
                               declaration.shortName = asString(args[2]);
                               declaration.help = asString(args[3]);
                               declare(parser(args[0]), std::move(declaration), method);
                               return none();
                           },
                           {"name", {"short", Variant(RawString())}, {"help", Variant(RawString())}});
    }

    parserClass.method("choiceOption",
                       fn({STRING, STRING_LIST, STRING, STRING}, NONE),
                       [](NativeContext&, Args args) {
                           constexpr const char* METHOD = "choiceOption";
                           Declaration declaration;
                           declaration.kind = Kind::Choice;
                           declaration.name = asString(args[1]);
                           declaration.shortName = asString(args[3]);
                           declaration.help = asString(args[4]);

                           for (const auto& item : asList(args[2])) {
                               const auto& choice = asString(item);

                               if (choice.empty()) {
                                   invalidDeclaration(METHOD, "a choice of `" + declaration.name + "` is empty");
                               }

                               if (std::find(declaration.choices.begin(), declaration.choices.end(), choice) !=
                                   declaration.choices.end()) {
                                   invalidDeclaration(
                                       METHOD,
                                       "the choice `" + choice + "` of `" + declaration.name + "` is written twice");
                               }

                               declaration.choices.push_back(choice);
                           }

                           if (declaration.choices.empty()) {
                               invalidDeclaration(METHOD, "`" + declaration.name + "` has no choices");
                           }

                           declare(parser(args[0]), std::move(declaration), METHOD);
                           return none();
                       },
                       {"name", "choices", {"short", Variant(RawString())}, {"help", Variant(RawString())}});
    parserClass.method("command",
                       fn({STRING, STRING}, parserClass.type()),
                       [&parserClass](NativeContext& context, Args args) {
                           return context.makeInstance(
                               parserClass, declareCommand(parser(args[0]), asString(args[1]), asString(args[2])));
                       },
                       {"name", {"help", Variant(RawString())}});
    parserClass.document("choiceOption",
                         "An option that takes one of these texts only (`--format <png|jpg>`), read with `getString`; "
                         "another one is the error E0523.");
    parserClass.document("listOption",
                         "An option that can be given again (`-I a -I b`), its values read with `getList`.");
    parserClass.document("command",
                         "A command of the program (`git commit`): the parser returned declares the options and the "
                         "arguments that follow its name. `Arguments.command()` tells which one was given.");

    parserClass.method("positional",
                       fn({STRING, STRING, BOOL}, NONE),
                       [](NativeContext&, Args args) {
                           Declaration declaration;
                           declaration.kind = Kind::Positional;
                           declaration.name = asString(args[1]);
                           declaration.help = asString(args[2]);
                           declaration.required = asBool(args[3]);
                           declare(parser(args[0]), std::move(declaration), "positional");
                           return none();
                       },
                       {"name", {"help", Variant(RawString())}, {"required", Variant(true)}});
    parserClass.method("rest",
                       fn({STRING, STRING}, NONE),
                       [](NativeContext&, Args args) {
                           Declaration declaration;
                           declaration.kind = Kind::Rest;
                           declaration.name = asString(args[1]);
                           declaration.help = asString(args[2]);
                           declare(parser(args[0]), std::move(declaration), "rest");
                           return none();
                       },
                       {"name", {"help", Variant(RawString())}});
    parserClass.method("usage", fn({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(usage(parser(args[0])));
    });
    parserClass.method("help", fn({}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(help(parser(args[0])));
    });
    parserClass.method("parse",
                       fn({STRING_LIST}, orError(arguments.type())),
                       [&arguments](NativeContext& context, Args args) {
                           std::vector<std::string> list;

                           for (const auto& item : asList(args[1])) {
                               list.push_back(asString(item));
                           }

                           const auto& program = parser(args[0]);
                           Mistake mistake;
                           auto result = parse(snapshotOf(program), list, mistake);

                           if (!result) {
                               // Of a command: after its name, `commit: unknown option `--nope``.
                               const auto command = mistake.parser->program.substr(program.program.size());
                               return context.makeError(
                                   "E0523", (command.empty() ? "" : command.substr(1) + ": ") + mistake.message);
                           }

                           return context.makeInstance(arguments, std::move(result));
                       },
                       {"arguments"});
    // The help on the standard output (exit code 0), or the error with the usage on the standard error (exit code 2).
    parserClass.method("parseOrExit",
                       fn({STRING_LIST}, arguments.type()),
                       [&arguments](NativeContext& context, Args args) {
                           std::vector<std::string> list;

                           for (const auto& item : asList(args[1])) {
                               list.push_back(asString(item));
                           }

                           Mistake mistake;
                           auto result = parse(snapshotOf(parser(args[0])), list, mistake);

                           if (!result) {
                               const auto& data = *mistake.parser;
                               context.out().flush();
                               context.err() << data.program << ": " << mistake.message << "\n"
                                             << usage(data) << "\n"
                                             << "Run `" << data.program << " --help` for the options.\n";
                               context.err().flush();
                               throw ProgramExit(2);
                           }

                           if (result->help) {
                               // Of the command that was asked for it.
                               const auto* asked = result.get();

                               while (asked->commandArguments) {
                                   asked = asked->commandArguments.get();
                               }

                               context.out() << help(*asked->parser);
                               context.out().flush();
                               throw ProgramExit(0);
                           }

                           return context.makeInstance(arguments, std::move(result));
                       },
                       {"arguments"});

    arguments.method("helpRequested", fn({}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(argumentsOf(args[0]).help));
    });
    arguments.method("has",
                     fn({STRING}, BOOL),
                     [](NativeContext&, Args args) {
                         const auto* value = lookup(args,
                                                    "has",
                                                    {Kind::Flag,
                                                     Kind::Int,
                                                     Kind::Real,
                                                     Kind::String,
                                                     Kind::Choice,
                                                     Kind::List,
                                                     Kind::Positional,
                                                     Kind::Rest});
                         const auto* list = value ? std::get_if<std::vector<std::string>>(value) : nullptr;
                         return scalar(static_cast<ikibool_t>(value && (!list || !list->empty())));
                     },
                     {"name"});
    arguments.method("getFlag",
                     fn({STRING}, BOOL),
                     [](NativeContext&, Args args) {
                         return scalar(static_cast<ikibool_t>(lookup(args, "getFlag", {Kind::Flag}) != nullptr));
                     },
                     {"name"});
    arguments.method("getInt",
                     fn({STRING}, OPTIONAL_INT),
                     [](NativeContext&, Args args) {
                         const auto* value = lookup(args, "getInt", {Kind::Int});
                         return value ? scalar(std::get<ikiint64_t>(*value)) : none();
                     },
                     {"name"});
    arguments.method("getReal",
                     fn({STRING}, OPTIONAL_REAL),
                     [](NativeContext&, Args args) {
                         const auto* value = lookup(args, "getReal", {Kind::Real});
                         return value ? scalar(std::get<ikireal64_t>(*value)) : none();
                     },
                     {"name"});
    arguments.method("getString",
                     fn({STRING}, OPTIONAL_STRING),
                     [](NativeContext& context, Args args) {
                         const auto* value = lookup(args, "getString", {Kind::String, Kind::Choice, Kind::Positional});
                         return value ? context.makeString(std::get<std::string>(*value)) : none();
                     },
                     {"name"});
    arguments.method("getList",
                     fn({STRING}, STRING_LIST),
                     [](NativeContext& context, Args args) {
                         const auto* value = lookup(args, "getList", {Kind::List, Kind::Rest});
                         const auto& list =
                             value ? std::get<std::vector<std::string>>(*value) : std::vector<std::string>();
                         return makeStringList(context, std::vector<RawString>(list.begin(), list.end()));
                     },
                     {"name"});
    arguments.method("command", fn({}, OPTIONAL_STRING), [](NativeContext& context, Args args) {
        const auto& data = argumentsOf(args[0]);
        return data.commandArguments ? context.makeString(data.command) : none();
    });
    arguments.method("commandArguments",
                     fn({}, Type::unionOf({arguments.type(), NONE})),
                     [&arguments](NativeContext& context, Args args) {
                         const auto& data = argumentsOf(args[0]);
                         return data.commandArguments ? context.makeInstance(arguments, data.commandArguments) : none();
                     });
    arguments.document("command", "The name of the command of the line, `none` when it has none.");
    arguments.document("commandArguments", "The arguments of the command, `none` when the line has no command.");
}

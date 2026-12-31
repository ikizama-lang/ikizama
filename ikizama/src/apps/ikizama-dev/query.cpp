#include "query.h"

#include <ikizama/core/driver/driver.h>
#include <ikizama/query/query.h>

#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace query = ikizama::query;

namespace {

const std::string USAGE = R"(Usage: ikizama-dev query [options] <question> <file>:<line>:<column>
       ikizama-dev query [options] <question> <file> <name>
       ikizama-dev query [options] symbols <file>
       ikizama-dev query [options] outline <file.iki|.ikui|library.ikl|library>

Asks the compiler about a program, with the modules and the libraries that it imports: the answers of the language server
in the editors, on stdout. A program with errors is answered about too. Lines and columns start at 1, as in the
diagnostics; a name is one of the top level of the file, with its namespaces and members: `area`, `geo::area`,
`geo::Point.length`, `list<int>.push`.

Questions:
  type          the type of the expression at a place, or of a name
  definition    what a name is and where it is declared, with its documentation
  references    every place where a name is used, in the program of the file
  members       the members of a value, a type, a namespace, a module or a library
  signature     how the function called at a place, or the one with a name, is called
  visible       the names that can be written at a place
  symbols       the declarations of the file
  outline       the interface of a file, of a compiled library or of a library by its name (`strings`): its
                declarations with their types and their documentation, without the bodies

Options:
  --all                 outline: also what the file does not export; members: also what is not public
  --json                the answer as JSON (its members are in docs/tools.md)
  --lib-path <dir>      look for the compiled libraries (.ikl) in <dir> (repeatable), as ikizamac
  --natives <path>      the declarations of native modules of an application (a .json file or a directory of
                        them; repeatable), as ikizamac
  --color <when>        colors of the messages: auto (default), always, never
  -h, --help            print this help and exit

Exit codes: 0 there is an answer, 1 there is none (no name there, a place outside the file, an unknown name or library),
3 invalid .ikl file, 64 wrong command line, 66 file not readable.
)";

struct Arguments
{
    query::Request request;
    bool json = false;
    bool help = false;
    std::optional<bool> colors;
    std::vector<std::string> libraryPaths;
    std::vector<std::string> natives;
};

void checkTarget(const query::Request& request)
{
    using enum query::Question;
    const std::string name = query::questionName(request.question);
    const bool hasPosition = request.target.position.has_value();
    const bool hasName = !request.name.empty();

    if (request.question == Symbols || request.question == Outline) {
        if (hasPosition || hasName) {
            throw driver::UsageError("`" + name + "` is about a whole file: no position nor name");
        }
    }
    else if (request.question == Visible) {
        if (!hasPosition || hasName) {
            throw driver::UsageError("`visible` needs a position: <file>:<line>:<column>");
        }
    }
    else if (hasPosition == hasName) {
        throw driver::UsageError("`" + name + "` needs a position, <file>:<line>:<column>, or a name after the file" +
                                 (hasName ? ", not both" : ""));
    }

    if (request.all && request.question != Outline && request.question != Members) {
        throw driver::UsageError("--all is an option of `outline` and of `members`");
    }
}

Arguments parse(const std::vector<std::string>& args)
{
    Arguments result;
    std::vector<std::string> words;

    for (std::size_t i = 1; i < args.size(); ++i) {
        const auto& arg = args[i];
        const auto value = [&](const std::string& name) {
            if (arg.size() > name.size()) {
                return arg.substr(name.size() + 1);
            }

            if (i + 1 >= args.size()) {
                throw driver::UsageError("missing value after " + name);
            }

            return args[++i];
        };
        const auto is = [&arg](const std::string& name) {
            return arg == name || arg.starts_with(name + "=");
        };

        if (arg == "-h" || arg == "--help") {
            result.help = true;
        }
        else if (arg == "--json") {
            result.json = true;
        }
        else if (arg == "--all") {
            result.request.all = true;
        }
        else if (is("--lib-path")) {
            result.libraryPaths.push_back(value("--lib-path"));
        }
        else if (is("--natives")) {
            result.natives.push_back(value("--natives"));
        }
        else if (is("--color")) {
            result.colors = driver::colorsFromOption(value("--color"));
        }
        else if (arg.starts_with("-")) {
            throw driver::UsageError("unknown option '" + arg + "'");
        }
        else {
            words.push_back(arg);
        }
    }

    if (result.help) {
        return result;
    }

    if (words.empty()) {
        throw driver::UsageError("no question");
    }

    const auto question = query::questionNamed(words[0]);

    if (!question) {
        throw driver::UsageError("unknown question '" + words[0] + "'");
    }

    if (words.size() < 2) {
        throw driver::UsageError("no input file");
    }

    if (words.size() > 3) {
        throw driver::UsageError("too many arguments: '" + words[3] + "'");
    }

    result.request.question = *question;

    try {
        result.request.target = query::Target::parse(words[1]);
    } catch (const std::invalid_argument& e) {
        throw driver::UsageError(e.what());
    }

    if (words.size() == 3) {
        result.request.name = words[2];
    }

    checkTarget(result.request);
    return result;
}

int exitCode(query::Answer::Status status)
{
    switch (status) {
        case query::Answer::Status::Found:
            return driver::EXIT_OK;
        case query::Answer::Status::NotFound:
            return driver::EXIT_COMPILE_ERROR;
        case query::Answer::Status::Unreadable:
            return driver::EXIT_NO_INPUT;
        case query::Answer::Status::InvalidLibrary:
            return driver::EXIT_INVALID_BYTECODE;
    }

    return driver::EXIT_INTERNAL_ERROR;
}

} // namespace

int runQueryCommand(const std::vector<std::string>& args)
{
    Arguments arguments;

    try {
        arguments = parse(args);
    } catch (const driver::UsageError& e) {
        driver::printError(std::cerr, e.what(), driver::defaultColors());
        std::cerr << "\n" << USAGE;
        return driver::EXIT_USAGE;
    }

    if (arguments.help) {
        std::cout << USAGE;
        return driver::EXIT_OK;
    }

    const auto colors = arguments.colors.value_or(driver::defaultColors());
    std::shared_ptr<const common::NativeRegistry> natives;

    try {
        natives = driver::readNatives(driver::nativeDeclarationFiles(arguments.natives));
    } catch (const std::runtime_error& e) {
        driver::printError(
            std::cerr, "cannot read the declarations of the native modules: " + std::string(e.what()), colors);
        return driver::EXIT_NO_INPUT;
    }

    query::Options options;
    options.natives = natives.get();
    options.libraryPaths = driver::librarySearchPath(arguments.libraryPaths, {});
    options.folder = ".";

    const auto answer = query::ask(arguments.request, options);

    if (arguments.json) {
        std::cout << answer.json(arguments.request).dump() << "\n";
        return exitCode(answer.status);
    }

    std::cout << answer.text;

    if (!answer.message.empty()) {
        driver::printError(std::cerr, answer.message, colors);
    }

    if (!answer.projectError.empty()) {
        std::cerr << "note: the project has an error: " << answer.projectError << "\n";
    }

    if (answer.errors > 0) {
        std::cerr << "note: the program has " << answer.errors << (answer.errors == 1 ? " error" : " errors")
                  << ": the answer can be incomplete\n";
    }

    return exitCode(answer.status);
}

// T52: `ikizama-dev fmt`: formats .iki and .ikui files in place, or checks that they are formatted.

#include "format.h"

#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;

namespace {

const std::string BYTE_ORDER_MARK = "\xEF\xBB\xBF";

// The files of an input: the file, or the `.iki` and `.ikui` files of a directory and of its subdirectories, by name.
std::vector<std::filesystem::path> inputFiles(const std::string& input)
{
    const auto path = driver::pathFromUtf8(input);
    std::error_code error;

    if (!std::filesystem::is_directory(path, error)) {
        return {path};
    }

    std::vector<std::filesystem::path> files;

    for (std::filesystem::recursive_directory_iterator it(path, error), end; !error && it != end; it.increment(error)) {
        const auto extension = it->path().extension();

        if (it->is_regular_file(error) && (extension == ".iki" || extension == ".ikui")) {
            files.push_back(it->path());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

std::string readBytes(std::istream& in)
{
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct Formatted
{
    // 0, or the exit code of a failure (already reported).
    int failure = 0;
    std::string text;
};

// The formatted text of a source (with its byte order mark, when it has one); reports the syntax errors.
Formatted formatText(const std::string& name,
                     const std::string& source,
                     const compiler::FormatOptions& options,
                     bool colors)
{
    const bool bom = source.starts_with(BYTE_ORDER_MARK);
    const auto text = bom ? source.substr(BYTE_ORDER_MARK.size()) : source;

    try {
        auto result = compiler::formatSource(text, options);

        if (!result.text) {
            const auto file = common::SourceFile::fromUtf8(name, text);
            const common::DiagnosticRenderer renderer({&file}, common::DiagnosticRenderer::Options{colors});
            std::cerr << renderer.render(result.diagnostics);
            return {driver::EXIT_COMPILE_ERROR, {}};
        }

        return {0, (bom ? BYTE_ORDER_MARK : std::string()) + *result.text};
    } catch (const compiler::FormatterError& e) {
        driver::printError(std::cerr,
                           "internal error of the formatter in '" + name + "': " + e.what() +
                               " (the file is not changed; please report the bug)",
                           colors);
        return {driver::EXIT_INTERNAL_ERROR, {}};
    }
}

} // namespace

int runFormatCommand(const FormatArguments& args, bool colors)
{
    int exitCode = driver::EXIT_OK;
    const auto fail = [&](int code) {
        // The worst failure wins: a bug, then a file that cannot be read, then the syntax errors.
        if (code == driver::EXIT_INTERNAL_ERROR || exitCode == driver::EXIT_OK ||
            (code == driver::EXIT_NO_INPUT && exitCode == driver::EXIT_COMPILE_ERROR)) {
            exitCode = code;
        }
    };

    for (const auto& input : args.inputs) {
        if (input == "-") {
            // The line ends of the source, on every platform.
            common::platform::setBinaryStdio();
            const auto source = readBytes(std::cin);
            const auto result = formatText("<stdin>", source, args.options, colors);

            if (result.failure != 0) {
                fail(result.failure);

                if (!args.check) {
                    std::cout << source;
                }

                continue;
            }

            if (args.check) {
                if (result.text != source) {
                    std::cout << "<stdin>\n";
                    fail(driver::EXIT_COMPILE_ERROR);
                }
            }
            else {
                std::cout << result.text;
            }

            continue;
        }

        for (const auto& path : inputFiles(input)) {
            const auto name = driver::pathToUtf8(path.generic_u8string());
            std::ifstream in(path, std::ios::binary);

            if (!in) {
                driver::printError(std::cerr, "cannot read '" + name + "'", colors);
                fail(driver::EXIT_NO_INPUT);
                continue;
            }

            const auto source = readBytes(in);
            in.close();
            auto options = args.options;
            options.components = compiler::isComponentFile(name);
            const auto result = formatText(name, source, options, colors);

            if (result.failure != 0) {
                fail(result.failure);
                continue;
            }

            if (result.text == source) {
                continue;
            }

            if (args.check) {
                // The files that are not formatted, one per line.
                std::cout << name << "\n";
                fail(driver::EXIT_COMPILE_ERROR);
                continue;
            }

            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out << result.text;

            if (!out) {
                driver::printError(std::cerr, "cannot write '" + name + "'", colors);
                fail(driver::EXIT_NO_INPUT);
            }
        }
    }

    return exitCode;
}

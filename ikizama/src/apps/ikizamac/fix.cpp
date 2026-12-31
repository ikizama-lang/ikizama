#include "fix.h"

#include <ikizama/core/common/string.h>
#include <ikizama/core/compiler/fixer.h>
#include <ikizama/core/driver/driver.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;

namespace {

constexpr std::string_view BYTE_ORDER_MARK = "\xEF\xBB\xBF";

void writeFixed(const std::filesystem::path& path, const std::string& text)
{
    std::string before;
    {
        std::ifstream in(path, std::ios::binary);
        before.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());

        if (!in) {
            throw std::runtime_error("cannot read the file");
        }
    }

    // The compiler reads the bytes that are not UTF-8 as U+FFFD: writing what it read would lose them.
    std::string read;
    common::UnicodeString::fromUTF8(before).toUTF8String(read);

    if (read != before) {
        throw std::runtime_error("the file is not valid UTF-8");
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << (before.starts_with(BYTE_ORDER_MARK) ? BYTE_ORDER_MARK : std::string_view()) << text;
    out.close();

    if (!out) {
        throw std::runtime_error("write error");
    }
}

} // namespace

FixOutcome fixProgramFiles(const FixRequest& request, bool colors)
{
    const auto mainFile = request.files.identify(request.path);
    auto fixed = compiler::fixProgram(
        [&](const compiler::ChangedFiles& changed) {
            const compiler::ChangedModuleLoader loader(request.files, changed);
            const auto textOf = [&](const std::filesystem::path& path, const std::string& text) {
                const auto it = changed.find(request.files.identify(path));
                return it != changed.end() ? it->second : text;
            };
            auto options = request.options;

            for (auto& file : options.libraryFiles) {
                file.text = textOf(file.path, file.text);
            }

            return compiler::compileProgram(
                request.name, request.path, textOf(mainFile, request.text), loader, options);
        },
        {request.unsafe, {}});

    FixOutcome outcome{std::move(fixed.compilation)};
    std::string names;

    for (std::size_t i = 0; i < outcome.compilation.paths.size(); ++i) {
        const auto it = fixed.files.find(outcome.compilation.paths[i]);

        if (it == fixed.files.end()) {
            continue;
        }

        const auto& name = outcome.compilation.sources[i].name();

        try {
            writeFixed(it->first, it->second);
            names += (names.empty() ? "`" : ", `") + name + "`";
        } catch (const std::runtime_error& e) {
            driver::printError(std::cerr, "cannot write the fixes of '" + name + "': " + e.what(), colors);
            outcome.written = false;
        }
    }

    if (!names.empty()) {
        std::cerr << "fixed " << fixed.count << (fixed.count == 1 ? " problem in " : " problems in ") << names << "\n";
    }

    return outcome;
}

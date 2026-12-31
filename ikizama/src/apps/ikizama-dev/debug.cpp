// T86: `ikizama-dev run --break ... --print ... --trace-calls`: the debugger for who cannot stop in front of a program (an
// AI assistant, a script, a CI job): ikizama/probe/probe.h, docs/tools.md.

#include "debug.h"

#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/embed.h>
#include <ikizama/testing/testreport.h>

#include <iostream>
#include <stdexcept>

namespace driver = ikizama::core::driver;
namespace embed = ikizama::embed;
namespace probe = ikizama::probe;

namespace {

int positiveNumber(const std::string& text, const std::string& option)
{
    const bool digits = !text.empty() && text.size() <= 9 && text.find_first_not_of("0123456789") == std::string::npos;
    const int number = digits ? std::stoi(text) : 0;

    if (number < 1) {
        throw driver::UsageError("invalid value '" + text + "' for " + option + ": a number from 1");
    }

    return number;
}

} // namespace

bool parseDebugOption(const std::vector<std::string>& args, std::size_t& index, probe::Options& options)
{
    const auto& arg = args[index];
    const auto equal = arg.find('=');
    const auto name = arg.substr(0, equal);
    const auto value = [&] {
        if (equal != std::string::npos) {
            return arg.substr(equal + 1);
        }

        if (index + 1 >= args.size()) {
            throw driver::UsageError("missing value after " + name);
        }

        return args[++index];
    };

    if (name == "--break" || name == "--print") {
        const auto text = value();

        try {
            options.points.push_back(name == "--break" ? probe::parseBreak(text) : probe::parsePrint(text));
        } catch (const std::invalid_argument& e) {
            throw driver::UsageError(
                "invalid value '" + text + "' for " + name + ": " + e.what() + " (" +
                (name == "--break" ? "[<file>:]<line>[:<condition>]" : "[<file>:]<line>=<expression>") + ")");
        }
    }
    else if (name == "--trace-calls") {
        options.calls = true;

        // The names only after `=`: what follows is the file to run.
        for (std::size_t start = equal; start != std::string::npos;) {
            const auto end = arg.find(',', start + 1);
            auto function = arg.substr(start + 1, end == std::string::npos ? end : end - start - 1);

            if (function.empty()) {
                throw driver::UsageError("invalid value '" + arg.substr(equal + 1) +
                                         "' for --trace-calls: names of functions with commas between them");
            }

            options.functions.push_back(std::move(function));
            start = end;
        }
    }
    else if (name == "--trace-depth") {
        options.callDepth = positiveNumber(value(), name);
    }
    else if (arg == "--on-error") {
        options.errors = true;
    }
    else if (name == "--debug-limit") {
        options.limit = positiveNumber(value(), name);
    }
    else if (name == "--debug-format") {
        options.json = driver::jsonFromOption(value(), name);
    }
    else {
        return false;
    }

    return true;
}

int runWithDebugger(const DebugArguments& args, bool colors)
{
    embed::Options options;
    options.natives = args.natives;
    options.libraries = args.libraries;
    options.compilerOptions = args.compilerOptions;
    options.permissions = args.permissions;
    options.deterministic = args.deterministic;
    options.stepLimit = args.limits.steps;
    options.memoryLimit = args.limits.memory;
    options.arguments = args.programArguments;
    options.input = &std::cin;
    embed::Vm vm(options);
    const ikizama::core::compiler::FileModuleLoader loader;
    const auto compiled = vm.compile(args.text, args.input, driver::pathFromUtf8(args.input), loader);

    if (!compiled) {
        // A file changed since the compilation that succeeded.
        std::cerr << compiled.error().text;
        return driver::EXIT_COMPILE_ERROR;
    }

    const auto& program = compiled.value();
    probe::Probe debugger(vm, program, args.debug, [](std::string_view text) {
        // In the order in which things happened, when both are the same terminal or file.
        std::cout.flush();
        std::cerr << text << std::flush;
    });

    if (!debugger.problems().empty()) {
        for (const auto& problem : debugger.problems()) {
            driver::printError(std::cerr, problem, colors, args.jsonErrors);
        }

        return driver::EXIT_USAGE;
    }

    driver::Watchdog watchdog(
        args.limits.time,
        [&] { vm.interrupt(args.limits.time); },
        [&] { driver::exitStuckProgram(args.limits.time, colors, args.jsonErrors); });
    debugger.onPause = [&] {
        watchdog.pause();
    };
    debugger.onResume = [&] {
        watchdog.resume();
    };
    watchdog.start();
    const auto ran = vm.run(program);
    watchdog.stop();
    std::cout.flush();
    debugger.finish();

    if (ran) {
        return driver::EXIT_OK;
    }

    const auto& error = ran.error();

    if (error.kind == embed::Error::Kind::Exit) {
        return error.exitCode;
    }

    if (args.jsonErrors && !error.json.empty()) {
        std::cerr << ikizama::core::common::diagnosticsToJsonLine({error.json});
    }
    else if (args.jsonErrors) {
        driver::printError(std::cerr, error.message, colors, true);
    }
    else {
        std::cerr << ikizama::testing::ProgramDiagnostics(program, colors).render(error);
    }

    if (error.kind == embed::Error::Kind::Link) {
        return driver::EXIT_LINK_ERROR;
    }

    return driver::isLimitError(error.code) ? driver::EXIT_LIMIT_EXCEEDED : driver::EXIT_RUNTIME_ERROR;
}

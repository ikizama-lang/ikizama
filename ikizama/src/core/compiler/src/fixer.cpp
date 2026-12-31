#include <ikizama/core/compiler/fixer.h>

#include <ikizama/core/common/fixes.h>

#include <algorithm>
#include <iterator>
#include <set>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

FixedProgram ikizama::core::compiler::fixProgram(const std::function<Compilation(const ChangedFiles&)>& compile,
                                                 const FixOptions& options)
{
    // More than enough for the problems hidden by others; two fixes that undo each other stop before.
    constexpr int MAX_ROUNDS = 20;
    FixedProgram result;
    std::set<ChangedFiles> seen{result.files};
    result.compilation = compile(result.files);

    for (int round = 0; round < MAX_ROUNDS; ++round) {
        const auto& compilation = result.compilation;
        std::vector<const SourceFile*> sources;

        for (const auto& source : compilation.sources) {
            sources.push_back(&source);
        }

        ApplyOptions apply;
        apply.unsafe = options.unsafe;

        if (!options.onlyFile.empty()) {
            const auto it = std::find(compilation.paths.begin(), compilation.paths.end(), options.onlyFile);

            if (it == compilation.paths.end()) {
                break;
            }

            apply.onlyFile = static_cast<std::int32_t>(it - compilation.paths.begin());
        }

        // The errors first: a name is often unused only because its use is misspelled.
        const auto& diagnostics = compilation.diagnostics.diagnostics();
        std::vector<Diagnostic> errors;
        std::copy_if(diagnostics.begin(), diagnostics.end(), std::back_inserter(errors), [](const auto& diagnostic) {
            return diagnostic.severity == Severity::Error;
        });
        auto applied = applyFixes(errors, sources, apply);

        if (applied.count == 0) {
            applied = applyFixes(diagnostics, sources, apply);
        }

        if (applied.count == 0) {
            break;
        }

        auto files = result.files;

        for (const auto& [file, text] : applied.texts) {
            std::string utf8;
            text.toUTF8String(utf8);
            files[compilation.paths[static_cast<std::size_t>(file)]] = std::move(utf8);
        }

        if (!seen.insert(files).second) {
            break;
        }

        result.files = std::move(files);
        result.count += applied.count;
        result.compilation = compile(result.files);
    }

    return result;
}

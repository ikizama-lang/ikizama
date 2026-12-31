// The language server: the requests of the extension of VS Code: the project, the tests, the visual editor.
#include "serverimpl.h"

#include <ikizama/core/compiler/attributes.h>
#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/project/project.h>
#include <ikizama/project/sources.h>

#include "designer.h"

#include <memory>
#include <stdexcept>

namespace ikizama::core::lsp {

// T77c: what the editor needs of the project of a file: its targets, with their files.
Value Server::Impl::projectInfo(const Value& params)
{
    auto& doc = document(params["textDocument"]["uri"].asString());
    const auto* entry = projectOf(doc);

    if (!entry) {
        return Value();
    }

    auto result = Value::makeObject({{"file", uriOf(entry->source.file())}});

    if (entry->source.error()) {
        result.set("error", entry->source.error()->message);
    }

    if (!entry->source.project()) {
        return result;
    }

    const auto& project = *entry->source.project();
    auto targets = Value::makeArray();

    for (const auto& target : project.targets) {
        // The targets of the other projects are not built by name.
        if (target.dependency) {
            continue;
        }

        auto sources = Value::makeArray();

        for (std::size_t i = 0; i < target.sources.size(); ++i) {
            sources.push(uriOf(m_loader.identify(project::sourcePath(target, i))));
        }

        targets.push(Value::makeObject(
            {{"name", target.name}, {"kind", project::kindName(target.kind)}, {"sources", std::move(sources)}}));
    }

    result.set("name", project.name).set("version", project.version).set("targets", std::move(targets));
    return result;
}

// T54: the `#[test]` functions of a file (for the Test panel of the editor), in the order of the source: the shown name
// (`#[test("...")]`, else the function's), the function with its namespaces and the ranges of the declaration and of the
// name. Read from the syntax tree, so a test is listed while the file has errors elsewhere; the errors of a test itself
// (E0253, ...) are diagnostics.
Value Server::Impl::tests(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    Value result = Value::makeArray();
    auto statements = analysis.compilation->statements;

    if (analysis.file != 0) {
        // T77c: another file of a library: its own syntax tree, as its compilation left it.
        const auto& doc = document(params["textDocument"]["uri"].asString());
        const auto* parsed = m_cache.find(doc.identity, analysis.file, true, doc.text);
        statements = parsed ? parsed->statements : nullptr;
    }

    if (!statements) {
        return result;
    }

    const auto walk =
        [&](const auto& self, const std::vector<std::shared_ptr<Stmt>>& list, const std::string& prefix) -> void {
        for (const auto& stmt : list) {
            if (!stmt) {
                continue;
            }

            if (stmt->type() == Stmt::Type::Namespace) {
                const auto& space = static_cast<const NamespaceStmt&>(*stmt);

                if (space.name() && space.members()) {
                    self(self, *space.members(), prefix + space.name()->lexeme().toString() + "::");
                }

                continue;
            }

            if (stmt->type() != Stmt::Type::FunDeclaration) {
                continue;
            }

            const auto& function = static_cast<const FunDeclarationStmt&>(*stmt);

            if (!function.name() || function.name()->isMissing()) {
                continue;
            }

            for (const auto& attribute : stmt->attributes()) {
                if (!attribute.qualifier.empty() || !attribute.name || attribute.name->lexeme().toString() != "test") {
                    continue;
                }

                const auto qualified = prefix + function.name()->lexeme().toString();
                std::string shown = qualified;

                for (const auto& argument : attribute.arguments) {
                    if (argument.value && (!argument.name || argument.name->lexeme().toString() == "name")) {
                        shown = argument.value->lexeme().toString();
                    }
                }

                result.push(Value::makeObject({{"name", shown},
                                               {"function", qualified},
                                               {"range", range(analysis, stmt->span())},
                                               {"selectionRange", range(analysis, function.name()->span())}}));
                break;
            }
        }
    };
    walk(walk, *statements, "");
    return result;
}

// U35: the classes for the palette, also of the libraries that the document could import: the ones of its directories, and
// T77c the ones of its project that its target uses.
Value Server::Impl::palette(Document& doc, const designer::Document& current)
{
    const auto* entry = projectOf(doc);
    std::vector<std::string> names;
    std::vector<std::filesystem::path> directories = m_options.libraryPaths;
    std::unique_ptr<LibraryLoader> own;

    if (entry && entry->source.project()) {
        const auto& targets = entry->source.project()->targets;
        const auto source = entry->source.sourceOf(doc.identity);
        const auto target = source ? std::optional(source->first) : std::nullopt;
        own = entry->source.libraries()->forTarget(target);

        if (target) {
            for (const auto library : entry->source.project()->librariesOf(*target)) {
                names.push_back(targets[library].name);
            }
        }
        else {
            for (const auto& library : targets) {
                if (library.kind == project::Target::Kind::Library) {
                    names.push_back(library.name);
                }
            }
        }
    }
    else {
        directories = librariesFor(doc.path).directories();
    }

    for (const auto& directory : directories) {
        std::error_code error;

        for (const auto& file : std::filesystem::directory_iterator(directory, error)) {
            if (file.path().extension() == ::ikizama::core::common::LIBRARY_EXTENSION) {
                names.push_back(toUtf8(file.path().stem()));
            }
        }
    }

    const LibraryLoader& libraries = own ? *own : static_cast<const LibraryLoader&>(librariesFor(doc.path));
    return designer::palette(current, *m_natives, libraries, names);
}

// U35 (DU15): the requests of the visual editor (gui/docs/designer.md), on the compilation of the document.
Value Server::Impl::designer(const std::string& method, const Value& params)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    auto& analysis = this->analysis(uri);
    auto& doc = document(uri);

    if (!analysis.compilation || !analysis.compilation->model) {
        throw RequestError{REQUEST_FAILED, "no semantic model of " + uri};
    }

    const designer::Document current{uri, doc.path, doc.text, doc.version, *analysis.compilation, analysis.file};

    try {
        if (method == "ikui/designer/model") {
            return designer::model(current);
        }

        if (method == "ikui/designer/properties") {
            return designer::properties(current, params["object"].asString());
        }

        if (method == "ikui/designer/palette") {
            return palette(doc, current);
        }

        if (method == "ikui/designer/apply") {
            return designer::apply(current, params, m_formatOptions, [&](const std::string& text) {
                return *analyze(doc, text, nullptr, nullptr).compilation;
            });
        }
    } catch (const std::invalid_argument& error) {
        throw RequestError{INVALID_PARAMS, error.what()};
    }

    throw RequestError{METHOD_NOT_FOUND, "unknown method " + method};
}

} // namespace ikizama::core::lsp

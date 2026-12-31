#include <ikizama/core/compiler/pipeline.h>

#include <ikizama/core/common/fixes.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/semanticrecorder.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <fstream>
#include <iterator>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

std::filesystem::path pathFromUtf8(const std::string& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string pathToUtf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

// A valid module name: one identifier token (not a keyword).
bool isIdentifier(const std::string& text)
{
    Scanner scanner(UnicodeString::fromUTF8(text));
    const auto [status, info] = scanner.scanTokens();
    return status == Scanner::StatusType::OK && scanner.tokens()->size() == 2 &&
           scanner.tokens()->front()->type() == Token::TokenType::IDENTIFIER;
}

struct ModuleInfo
{
    std::filesystem::path id;
    std::string name;
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
    std::vector<Compiler::Module::Import> imports;
    bool visiting = false;
};

// U20: the files of a library may each import what they use: the same import once.
void addImport(std::vector<Compiler::Module::Import>& imports, Compiler::Module::Import import)
{
    const auto same = [&import](const Compiler::Module::Import& other) {
        return other.module == import.module && other.library == import.library && other.compiled == import.compiled &&
               labelName(other.name) == labelName(import.name);
    };

    if (std::none_of(imports.begin(), imports.end(), same)) {
        imports.push_back(std::move(import));
    }
}

} // namespace

std::filesystem::path FileModuleLoader::identify(const std::filesystem::path& path) const
{
    std::error_code error;
    const auto canonical = std::filesystem::weakly_canonical(path, error);
    return error ? path.lexically_normal() : canonical;
}

bool FileModuleLoader::isAllowed(const std::filesystem::path& path)
{
    if (!platform::environmentVariable(FOLDERS_VARIABLE)) {
        return true;
    }

    Permissions permissions;

    for (const auto& folder : platform::environmentPaths(FOLDERS_VARIABLE)) {
        permissions.allow(Permission::read(pathToUtf8(folder)));
    }

    return permissions.allows(Permission::read(pathToUtf8(path)));
}

std::optional<std::string> FileModuleLoader::read(const std::filesystem::path& path) const
{
    std::error_code error;

    if (!isAllowed(path) || std::filesystem::is_directory(path, error)) {
        return std::nullopt;
    }

    std::ifstream in(path, std::ios::binary);

    if (!in) {
        return std::nullopt;
    }

    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    if (in.bad()) {
        return std::nullopt;
    }

    if (text.starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3);
    }

    return text;
}

namespace {

Compilation compileFiles(const std::string& mainName,
                         const std::filesystem::path& mainPath,
                         const std::string& mainText,
                         const ModuleLoader& loader,
                         const CompilationOptions& options)
{
    Compilation result;
    const auto& natives = options.natives ? *options.natives : ::ikizama::core::stdlib::standardLibrary();
    std::vector<ModuleInfo> modules;
    std::vector<std::size_t> order;
    std::optional<Compilation::Stage> syntaxFailure;
    const bool model = options.semanticModel && !options.parseOnly;
    // T50: the documentation of the declarations of every file.
    std::map<const Token*, std::string> documentation;

    // Scanner and parser of a module; its statements are kept also with syntax errors (to follow its imports). For the
    // semantic model the scanner recovers from its errors and the parser runs anyway (only the first error of the
    // scanner is reported, as without the model).
    const auto checkCancelled = [&options] {
        if (options.cancel && options.cancel->load()) {
            throw CompilationCancelled();
        }
    };
    const auto apply = [&](std::size_t index, const ParseCache::Entry& entry) {
        for (const auto& diagnostic : entry.diagnostics) {
            result.diagnostics.add(diagnostic);
        }

        if (entry.scanFailed) {
            syntaxFailure = Compilation::Stage::Scan;
        }
        else if (entry.parseFailed && !syntaxFailure) {
            syntaxFailure = Compilation::Stage::Parse;
        }

        modules[index].statements = entry.statements;

        if (model || options.components || options.libraryName) {
            documentation.insert(entry.documentation.begin(), entry.documentation.end());
        }
    };
    const auto parse = [&](std::size_t index, const std::string& text) {
        checkCancelled();
        const auto fileId = static_cast<int32_t>(index);

        if (options.cache) {
            if (const auto* entry = options.cache->find(modules[index].id, fileId, model, text)) {
                apply(index, *entry);
                return;
            }
        }

        ParseCache::Entry entry;
        entry.text = text;
        Scanner scanner(UnicodeString::fromUTF8(text), fileId);
        scanner.setRecovery(model);
        scanner.setForeign(true);

        if (auto [status, info] = scanner.scanTokens(); status != Scanner::StatusType::OK) {
            entry.diagnostics.push_back(info ? toDiagnostic(*info) : Diagnostic::error("", "scanner error"));
            entry.scanFailed = true;
        }

        if (!entry.scanFailed || model) {
            // U17: the components are declared in the `.ikui` files.
            Parser parser(
                scanner.tokens(),
                isComponentFile(pathToUtf8(modules[index].id)) ? Parser::Source::Components : Parser::Source::Program);
            try {
                parser.parse();
            } catch (const ParserException&) {
                // Only the first error of the scanner is reported when it failed.
                if (!entry.scanFailed) {
                    for (const auto& error : parser.errors()) {
                        entry.diagnostics.push_back(toDiagnostic(error));
                    }
                }

                entry.parseFailed = true;
            }

            // T84: the comments and the strings of other languages, among the errors of the parser.
            if (!scanner.foreign().empty() && !entry.scanFailed) {
                entry.parseFailed = true;
                entry.diagnostics.insert(entry.diagnostics.end(), scanner.foreign().begin(), scanner.foreign().end());
                std::stable_sort(
                    entry.diagnostics.begin(), entry.diagnostics.end(), [](const Diagnostic& a, const Diagnostic& b) {
                        return a.primary && b.primary && a.primary->span && b.primary->span &&
                               a.primary->span->start < b.primary->span->start;
                    });
            }

            entry.statements = parser.statements();

            if (model || options.components || options.libraryName) {
                entry.documentation = parser.documentation();
            }
        }

        apply(index, entry);

        if (options.cache) {
            options.cache->store(modules[index].id, fileId, model, std::move(entry));
        }
    };

    const auto mainId = loader.identify(mainPath);
    const auto mainDirectory = mainId.parent_path();
    modules.push_back(ModuleInfo{mainId, mainName, nullptr, {}, false});
    result.sources.push_back(SourceFile::fromUtf8(mainName, mainText));
    result.paths.push_back(mainId);

    // U20: the files of a library are the first ones; they are one module, whose imports are those of the first.
    for (const auto& file : options.libraryFiles) {
        const auto id = loader.identify(file.path);
        modules.push_back(ModuleInfo{id, file.name, nullptr, {}, true});
        result.sources.push_back(SourceFile::fromUtf8(file.name, file.text));
        result.paths.push_back(id);
    }

    const std::size_t mainFiles = modules.size();

    try {
        parse(0, mainText);

        for (std::size_t index = 1; index < mainFiles; ++index) {
            parse(index, options.libraryFiles[index - 1].text);
        }

        // Depth-first: every module is added to the order after the ones it imports.
        std::vector<std::size_t> stack;
        const auto visit = [&](const auto& self, std::size_t index) -> void {
            modules[index].visiting = true;
            stack.push_back(index);
            std::vector<std::shared_ptr<Stmt>> imports;
            // The files that import them, for their paths (U20: those of a library).
            std::vector<std::size_t> importers;

            for (std::size_t file = index; file < (index == 0 ? mainFiles : index + 1); ++file) {
                for (const auto& stmt :
                     modules[file].statements ? *modules[file].statements : std::vector<std::shared_ptr<Stmt>>{}) {
                    if (stmt && stmt->type() == Stmt::Type::Import) {
                        imports.push_back(stmt);
                        importers.push_back(file);
                    }
                }
            }

            for (std::size_t i = 0; i < imports.size(); ++i) {
                const auto& stmt = imports[i];
                const auto importer = importers[i];
                const auto& import = static_cast<const ImportStmt&>(*stmt);
                const auto& pathToken = import.path();

                if (import.isLibrary()) {
                    // T27: `import io;`, a library of the registry.
                    const auto libraryName = labelName(pathToken);
                    const auto* library = natives.findModule(libraryName);
                    // T28: then a compiled library.
                    std::shared_ptr<const BytecodeReader::Program> compiled;

                    if (!library && options.libraryName && *options.libraryName == libraryName) {
                        auto diagnostic =
                            Diagnostic::error("E0224", "the library `" + libraryName + "` imports itself");
                        diagnostic.primary = Label::at(pathToken->span(), "the library being compiled");
                        result.diagnostics.add(std::move(diagnostic));
                        continue;
                    }

                    if (!library && options.libraries) {
                        try {
                            compiled = options.libraries->load(libraryName);
                        } catch (const LibraryLoadError& e) {
                            auto diagnostic =
                                Diagnostic::error("E0223", "cannot use the library `" + libraryName + "`");
                            diagnostic.primary = Label::at(pathToken->span(), "imported here");
                            diagnostic.notes.push_back(e.what());
                            result.diagnostics.add(std::move(diagnostic));
                            continue;
                        }
                    }

                    if (compiled) {
                        addImport(modules[index].imports,
                                  Compiler::Module::Import{
                                      0, import.alias() ? import.alias() : pathToken, nullptr, compiled});
                        continue;
                    }

                    if (!library) {
                        auto diagnostic = Diagnostic::error("E0214", "unknown library `" + libraryName + "`");
                        diagnostic.primary = Label::at(pathToken->span(), "not a library");

                        semantic::suggestName(diagnostic, libraryName, natives.moduleNames());

                        diagnostic.notes.push_back("to import a file, write its path in quotes: `import \"" +
                                                   libraryName + ".iki\";`");
                        if (options.libraries) {
                            if (const auto where = options.libraries->describe(); !where.empty()) {
                                diagnostic.notes.push_back("compiled libraries: " + where);
                            }
                        }

                        result.diagnostics.add(std::move(diagnostic));
                        continue;
                    }

                    addImport(modules[index].imports,
                              Compiler::Module::Import{0, import.alias() ? import.alias() : pathToken, library});
                    continue;
                }

                const auto relative = pathFromUtf8(labelName(pathToken));
                const auto target = loader.identify(modules[importer].id.parent_path() / relative);

                // The name of the module in the importing one.
                auto name = import.alias();

                if (!name) {
                    const auto stem = pathToUtf8(relative.stem());

                    if (!isIdentifier(stem)) {
                        auto diagnostic =
                            Diagnostic::error("E0213", "the file name `" + stem + "` is not a valid module name");
                        diagnostic.primary = Label::at(pathToken->span(), "cannot be used as a name");
                        diagnostic.help.push_back("give the module a name: `import \"" + labelName(pathToken) +
                                                  "\" as name;`");
                        result.diagnostics.add(std::move(diagnostic));
                        continue;
                    }

                    name = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   pathToken->line(),
                                                   pathToken->column(),
                                                   pathToken->span().start,
                                                   Variant(stem),
                                                   pathToken->span());
                }

                auto found =
                    std::find_if(modules.begin(), modules.end(), [&](const auto& m) { return m.id == target; });
                if (found != modules.end() && mainFiles > 1 && found - modules.begin() < std::ptrdiff_t(mainFiles)) {
                    auto diagnostic =
                        Diagnostic::error("E0211", "`" + found->name + "` is a file of the library being compiled");
                    diagnostic.primary = Label::at(pathToken->span(), "imported here");
                    diagnostic.notes.push_back(
                        "the files of a library are one module: its names are seen here without importing it");
                    result.diagnostics.add(std::move(diagnostic));
                    continue;
                }

                if (found != modules.end() && found->visiting) {
                    // A cycle: the chain from the imported module to this import.
                    const auto first = static_cast<std::size_t>(found - modules.begin());
                    std::string chain;

                    for (auto it = std::find(stack.begin(), stack.end(), first); it != stack.end(); ++it) {
                        chain += modules[*it].name + " -> ";
                    }

                    chain += found->name;
                    auto diagnostic = Diagnostic::error("E0211", "import cycle: " + chain);
                    diagnostic.primary = Label::at(pathToken->span(), "imports a module that imports this one");
                    diagnostic.notes.push_back(
                        "a module runs after the modules it imports, so they cannot import each "
                        "other");
                    result.diagnostics.add(std::move(diagnostic));
                    continue;
                }

                std::size_t imported = 0;

                if (found != modules.end()) {
                    imported = static_cast<std::size_t>(found - modules.begin());
                }
                else {
                    // Compiled code is not a module: a library is imported by its name, a program not at all.
                    if (const auto extension = target.extension(); extension == ".ikl" || extension == ".ikb") {
                        const auto library = extension == ".ikl";
                        auto diagnostic = Diagnostic::error(
                            "E0250",
                            "`" + labelName(pathToken) + "` is " +
                                (library ? "a compiled library" : "a compiled program") + ", not a module");
                        diagnostic.primary = Label::at(pathToken->span(), "a path in quotes imports a source file");

                        if (library) {
                            diagnostic.help.push_back("import the library by its name, without quotes: `import " +
                                                      pathToUtf8(target.stem()) + ";`");

                            if (const auto stem = pathToUtf8(target.stem()); isIdentifier(stem)) {
                                diagnostic.fixes.push_back(Fix{"import the library " + semantic::quoted(stem),
                                                               {FixEdit{pathToken->span(), stem, {}}},
                                                               Fix::Safety::Safe});
                            }
                        }
                        else {
                            diagnostic.notes.push_back(
                                "a program cannot be imported: import its source (`.iki`), or compile it as a "
                                "library (`ikizamac --lib`)");
                        }

                        result.diagnostics.add(std::move(diagnostic));
                        continue;
                    }

                    const auto text = loader.read(target);

                    if (!text) {
                        auto diagnostic =
                            Diagnostic::error("E0210", "cannot find the module `" + labelName(pathToken) + "`");
                        diagnostic.primary = Label::at(pathToken->span(), "file not found");
                        // Shown relative to the directory of the main file.
                        auto shown = pathToUtf8(target.lexically_relative(mainDirectory));
                        diagnostic.notes.push_back("the path is relative to the importing file: looked for `" +
                                                   (shown.empty() ? pathToUtf8(target) : shown) + "`");

                        if (!FileModuleLoader::isAllowed(target)) {
                            diagnostic.notes.push_back("only the files of some folders are read here (" +
                                                       std::string(FileModuleLoader::FOLDERS_VARIABLE) + ")");
                        }

                        result.diagnostics.add(std::move(diagnostic));
                        continue;
                    }

                    // Shown relative to the directory of the main file.
                    auto shown = pathToUtf8(target.lexically_relative(mainDirectory));

                    if (shown.empty()) {
                        shown = pathToUtf8(target);
                    }

                    imported = modules.size();
                    modules.push_back(ModuleInfo{target, shown, nullptr, {}, false});
                    result.sources.push_back(SourceFile::fromUtf8(shown, *text));
                    result.paths.push_back(target);
                    parse(imported, *text);
                    self(self, imported);
                }

                addImport(modules[index].imports, Compiler::Module::Import{imported, name});
            }

            modules[index].visiting = false;
            stack.pop_back();
            order.push_back(index);
        };
        visit(visit, 0);

        result.statements = modules[0].statements;
        // T50: with errors, the program is still compiled for the semantic model (its diagnostics not reported).
        const bool failed = syntaxFailure || result.diagnostics.hasErrors();

        if (failed) {
            result.failedStage = syntaxFailure.value_or(Compilation::Stage::Compile);

            if (!model) {
                return result;
            }
        }

        if (options.parseOnly) {
            return result;
        }

        if (options.beforeCompile && result.statements && !failed) {
            options.beforeCompile(*result.statements);
        }

        // In the order of execution, the imports referring to the positions in it.
        std::vector<std::size_t> position(modules.size());

        for (std::size_t i = 0; i < order.size(); ++i) {
            position[order[i]] = i;
        }

        std::vector<Compiler::Module> program;

        for (const auto index : order) {
            auto statements = modules[index].statements;

            if (index == 0 && mainFiles > 1) {
                // A vector of its own: those of the files may be kept by the cache.
                statements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>();

                for (std::size_t file = 0; file < mainFiles; ++file) {
                    if (modules[file].statements) {
                        statements->insert(
                            statements->end(), modules[file].statements->begin(), modules[file].statements->end());
                    }
                }
            }

            Compiler::Module module{
                statements, {}, static_cast<int32_t>(index), {}, isComponentFile(pathToUtf8(modules[index].id))};

            // T77c.
            for (std::size_t file = 1; index == 0 && file < mainFiles; ++file) {
                module.otherFiles.push_back(static_cast<int32_t>(file));
            }

            for (const auto& import : modules[index].imports) {
                module.imports.push_back(
                    Compiler::Module::Import{import.library || import.compiled ? 0 : position[import.module],
                                             import.name,
                                             import.library,
                                             import.compiled});
            }

            program.push_back(std::move(module));
        }

        Compiler compiler(options.compilerOptions);

        if (options.libraryName) {
            compiler.setLibraryName(*options.libraryName);
        }

        compiler.setLibraryLoader(options.libraries);
        compiler.setNatives(&natives);
        compiler.setSources(&result.sources);
        compiler.setDocumentation(&documentation);
        compiler.setCancel(options.cancel);
        SemanticRecorder recorder;

        if (model) {
            compiler.setSemanticRecorder(&recorder);
            compiler.setTolerant(failed);
        }

        DiagnosticBag unreported;
        bool compiled = false;
        std::string internalError;

        try {
            compiled = compiler.compileModules(program, failed ? unreported : result.diagnostics);
        } catch (const InternalCompilerError& e) {
            if (!model) {
                throw;
            }

            internalError = e.what();

            if (!failed) {
                result.diagnostics.add(toDiagnostic(e));
                result.failedStage = Compilation::Stage::Internal;
            }
        }

        if (model) {
            std::vector<std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>> files;

            for (const auto& module : modules) {
                files.push_back(module.statements);
            }

            // U19.
            const auto* items = natives.componentsModule();
            const auto itemClass = items ? items->name() + "::" + items->components()->item : std::string();
            SemanticRecorder::Input input{
                result.sources, std::move(documentation), std::move(files), internalError, itemClass};
            // U15.
            if (items) {
                for (const auto& name : items->components()->objects) {
                    input.objectClasses.push_back(items->name() + "::" + name);
                }

                for (const auto& name : items->components()->animated) {
                    input.animatedClasses.push_back(items->name() + "::" + name);
                }

                // U35.
                for (const auto& [attribute, name] :
                     {std::pair{&input.metadataAttribute, &items->components()->metadata},
                      std::pair{&input.paletteAttribute, &items->components()->palette}}) {
                    if (!name->empty()) {
                        *attribute = items->name() + "::" + *name;
                    }
                }
            }

            input.libraryName = options.libraryName.value_or(std::string());
            input.attributes = [&compiler](const Token* name) {
                return compiler.moduleAttributes(name);
            };
            result.model = recorder.finish(std::move(input), compiler.classes(), compiler.enums());
        }

        if (failed || !internalError.empty()) {
            return result;
        }

        if (!compiled) {
            result.failedStage = Compilation::Stage::Compile;
            return result;
        }

        if (options.components) {
            // U18: in the order of the files, then of the declarations.
            const auto documentationOf = [&documentation](const Token* name) {
                const auto it = documentation.find(name);
                return it == documentation.end() ? std::string() : it->second;
            };

            for (std::size_t index = 0; index < modules.size(); ++index) {
                for (const auto& statement :
                     modules[index].statements ? *modules[index].statements : std::vector<std::shared_ptr<Stmt>>{}) {
                    if (!statement || statement->type() != Stmt::Type::Component) {
                        continue;
                    }

                    const auto& component = static_cast<const ComponentStmt&>(*statement);

                    for (const auto& [id, klass] : compiler.classes()) {
                        if (klass.declaration && klass.declaration->name() == component.name()) {
                            result.components.push_back(describeComponent(
                                component,
                                klass,
                                result.sources[index],
                                documentationOf,
                                [&compiler](const Token* name) { return compiler.moduleAttributes(name); }));
                        }
                    }
                }
            }
        }

        result.script = compiler.function();
    } catch (const InternalCompilerError& e) {
        result.diagnostics.add(toDiagnostic(e));
        result.failedStage = Compilation::Stage::Internal;
        result.script.reset();
    }

    return result;
}

} // namespace

Compilation ikizama::core::compiler::compileProgram(const std::string& mainName,
                                                    const std::filesystem::path& mainPath,
                                                    const std::string& mainText,
                                                    const ModuleLoader& loader,
                                                    const CompilationOptions& options)
{
    auto result = compileFiles(mainName, mainPath, mainText, loader, options);
    std::vector<const SourceFile*> sources;

    for (const auto& source : result.sources) {
        sources.push_back(&source);
    }

    // T66.
    prepareFixes(result.diagnostics, sources);
    return result;
}

const ParseCache::Entry* ParseCache::find(const std::filesystem::path& identity,
                                          int32_t fileId,
                                          bool recovery,
                                          const std::string& text)
{
    const auto it = m_entries.find(Key{identity.generic_u8string(), fileId, recovery});

    if (it == m_entries.end() || it->second.text != text) {
        ++m_misses;
        return nullptr;
    }

    ++m_hits;
    it->second.lastUse = ++m_clock;
    return &it->second;
}

void ParseCache::store(const std::filesystem::path& identity, int32_t fileId, bool recovery, Entry entry)
{
    entry.lastUse = ++m_clock;
    m_entries[Key{identity.generic_u8string(), fileId, recovery}] = std::move(entry);

    while (m_entries.size() > m_capacity) {
        const auto oldest = std::min_element(m_entries.begin(), m_entries.end(), [](const auto& a, const auto& b) {
            return a.second.lastUse < b.second.lastUse;
        });
        m_entries.erase(oldest);
    }
}

Compilation ikizama::core::compiler::compileSource(const UnicodeString& source, const CompilationOptions& options)
{
    // A program of one file, which can import only libraries.
    std::string text;
    source.toUTF8String(text);
    const MemoryModuleLoader loader;
    return compileProgram("<input>", "<input>", text, loader, options);
}

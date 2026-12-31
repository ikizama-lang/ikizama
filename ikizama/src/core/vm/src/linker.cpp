#include <ikizama/core/vm/linker.h>

#include <algorithm>
#include <map>
#include <optional>
#include <set>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

namespace {

const char* kindName(Function::Export::Kind kind)
{
    switch (kind) {
        case Function::Export::Kind::Variable:
            return "variable";
        case Function::Export::Kind::Constant:
            return "constant";
        case Function::Export::Kind::Function:
            return "function";
        case Function::Export::Kind::Method:
            return "method";
        case Function::Export::Kind::Class:
            return "class";
    }

    return "name";
}

class Linker
{
public:
    explicit Linker(const LibraryLoader* libraries) : m_libraries(libraries)
    {
    }

    LinkedProgram run(const std::shared_ptr<Function>& script, const std::vector<std::string>& sourceNames)
    {
        add(script, "", "", sourceNames, {});
        return std::move(m_program);
    }

private:
    // Adds a unit after the libraries it imports; returns its index.
    std::size_t add(const std::shared_ptr<Function>& script,
                    const std::string& name,
                    const std::string& version,
                    const std::vector<std::string>& sourceNames,
                    std::vector<std::string> chain)
    {
        chain.push_back(name.empty() ? "the program" : "`" + name + "`");
        const auto& imports = script->imports();
        // The units of the imported libraries, by index in imports.libraries.
        std::vector<std::size_t> units;

        for (const auto& library : imports.libraries) {
            units.push_back(unitOf(library, describe(name, version), chain));
        }

        LinkedProgram::Unit unit{script, name, version, sourceNames, {}};
        const auto who = describe(name, version);

        for (const auto& symbol : imports.symbols) {
            const auto& library = imports.libraries.at(symbol.library);
            const auto& target = m_program.units[units.at(symbol.library)];
            unit.bindings.push_back(
                LinkedProgram::Unit::Binding{units[symbol.library], slotOf(symbol, library, target, who)});
        }

        for (const auto& used : imports.classes) {
            const auto& library = imports.libraries.at(used.library);
            const auto& target = m_program.units[units.at(used.library)];
            const auto* klass = target.script->findClass(used.id);
            const auto shown = "`" + Type::shownClassName(used.id) + "`";

            if (!klass) {
                throw incompatible(library, target, who, "has no class " + shown);
            }

            // T34: with the fields and the methods of its base classes (in the libraries linked before).
            const auto layout = layoutOf(used.id, target);

            if (!layout || layout->first != used.fields) {
                throw incompatible(library,
                                   target,
                                   who,
                                   "has a class " + shown + " with other fields",
                                   "where the class has other fields");
            }

            for (const auto& method : used.methods) {
                const auto found = std::find_if(
                    layout->second.begin(), layout->second.end(), [&](const auto& m) { return m.name == method.name; });
                if (found == layout->second.end()) {
                    throw incompatible(
                        library, target, who, "has no method `" + method.name + "` in the class " + shown);
                }

                if (found->type != method.type) {
                    throw incompatible(library,
                                       target,
                                       who,
                                       "has the method `" + method.name + "` of " + shown + " with type `" +
                                           found->type.toString() + "`",
                                       expectedType(who, method.type));
                }
            }

            if (layout->second != used.methods) {
                throw incompatible(library,
                                   target,
                                   who,
                                   "has a class " + shown + " with other methods",
                                   "where the class has other methods");
            }
        }

        // T28b: the enums whose values or variants the code uses (folded into it).
        for (const auto& used : imports.enums) {
            const auto& library = imports.libraries.at(used.library);
            const auto& target = m_program.units[units.at(used.library)];
            const auto* enumeration = target.script->findEnum(used.id);
            const auto shown = "`" + Type::shownClassName(used.id) + "`";

            if (!enumeration) {
                throw incompatible(library, target, who, "has no enum " + shown);
            }

            if (enumeration->shape() != used.shape) {
                throw incompatible(library,
                                   target,
                                   who,
                                   "has an enum " + shown + " with other values or variants",
                                   "where the enum has other values or variants");
            }
        }

        m_program.units.push_back(std::move(unit));
        return m_program.units.size() - 1;
    }

    std::size_t unitOf(const Function::Imports::Library& library,
                       const std::string& importer,
                       const std::vector<std::string>& chain)
    {
        if (const auto it = m_done.find(library.name); it != m_done.end()) {
            return it->second;
        }

        if (m_visiting.contains(library.name)) {
            std::string text;
            bool inCycle = false;

            for (const auto& link : chain) {
                inCycle = inCycle || link == "`" + library.name + "`";

                if (inCycle) {
                    text += link + " -> ";
                }
            }

            throw LinkError("E0602", "the libraries import each other: " + text + "`" + library.name + "`");
        }

        std::shared_ptr<const BytecodeReader::Program> loaded;

        try {
            loaded = m_libraries ? m_libraries->load(library.name) : nullptr;
        } catch (const LibraryLoadError& e) {
            throw LinkError("E0603", "cannot use the library `" + library.name + "`", {e.what()});
        }

        if (!loaded) {
            std::vector<std::string> notes{importer + " imports it"};

            if (m_libraries) {
                if (const auto where = m_libraries->describe(); !where.empty()) {
                    notes.push_back(where);
                }
            }
            else {
                notes.push_back("no compiled libraries are available here");
            }

            throw LinkError("E0600", "cannot find the library `" + library.name + "`", std::move(notes));
        }

        m_visiting.insert(library.name);
        const auto index = add(loaded->script, library.name, loaded->library->version, loaded->sourceNames, chain);
        m_program.units[index].sourceRoot = loaded->sourceRoot;
        m_visiting.erase(library.name);
        m_done.emplace(library.name, index);
        return index;
    }

    // T34: a class of the units linked so far (or of the unit being linked).
    const Function::ClassExport* findClass(const RawString& id, const LinkedProgram::Unit& current) const
    {
        if (const auto* klass = current.script->findClass(id)) {
            return klass;
        }

        for (const auto& unit : m_program.units) {
            if (const auto* klass = unit.script->findClass(id)) {
                return klass;
            }
        }

        return nullptr;
    }

    // T34: the fields of the instances of a class (the ones of the base classes first) and the names of the methods of
    // its table: the ones of the base class, then the methods it adds, in the order of the export (as the compiler
    // builds them). Empty when a class is missing.
    std::optional<std::pair<std::vector<Function::ClassExport::Field>, std::vector<Function::ClassExport::Field>>>
    layoutOf(const RawString& id, const LinkedProgram::Unit& current, std::size_t depth = 0) const
    {
        const auto* klass = findClass(id, current);

        if (!klass || depth > 1000) {
            return std::nullopt;
        }

        std::pair<std::vector<Function::ClassExport::Field>, std::vector<Function::ClassExport::Field>> layout;

        if (!klass->base.empty()) {
            auto base = layoutOf(klass->base, current, depth + 1);

            // T78c: a class of the host (the unique names of the classes of the programs are prefixed; the reader
            // checked it with its registry): the field of its data first.
            if (!base && klass->baseType && !klass->base.starts_with("%") && !klass->base.starts_with("$") &&
                !findClass(klass->base, current)) {
                base.emplace();
                base->first.push_back(Function::ClassExport::Field{"$host", *klass->baseType});
            }

            if (!base) {
                return std::nullopt;
            }

            layout = std::move(*base);
        }

        layout.first.insert(layout.first.end(), klass->fields.begin(), klass->fields.end());

        for (const auto& method : klass->methods) {
            // T63: the hidden methods of the default values (`$m`) are not in the table: they are called directly.
            if (method.name == "init" || method.name.starts_with("$")) {
                continue;
            }

            const auto inherited = std::find_if(
                layout.second.begin(), layout.second.end(), [&](const auto& m) { return m.name == method.name; });
            if (inherited != layout.second.end()) {
                inherited->type = method.type; // an override
            }
            else {
                layout.second.push_back(Function::ClassExport::Field{method.name, method.type});
            }
        }

        return layout;
    }

    ikisize_t slotOf(const Function::Imports::Symbol& symbol,
                     const Function::Imports::Library& library,
                     const LinkedProgram::Unit& target,
                     const std::string& who)
    {
        if (symbol.kind == Function::Export::Kind::Class) {
            const auto* klass = target.script->findClass(symbol.name);

            if (!klass) {
                throw incompatible(library, target, who, "has no class `" + Type::shownClassName(symbol.name) + "`");
            }

            return klass->classSlot;
        }

        if (symbol.kind == Function::Export::Kind::Method) {
            const auto separator = symbol.name.rfind("::");
            const auto classId = symbol.name.substr(0, separator == RawString::npos ? 0 : separator);
            const auto methodName = separator == RawString::npos ? symbol.name : symbol.name.substr(separator + 2);
            const auto shown = "`" + Type::shownClassName(classId) + "`";
            const auto* klass = target.script->findClass(classId);

            if (!klass) {
                throw incompatible(library, target, who, "has no class " + shown);
            }

            const auto* method = klass->findMethod(methodName);

            if (!method) {
                throw incompatible(library, target, who, "has no method `" + methodName + "` in the class " + shown);
            }

            if (method->type != symbol.type) {
                throw incompatible(
                    library,
                    target,
                    who,
                    "has the method `" + methodName + "` of " + shown + " with type `" + method->type.toString() + "`",
                    expectedType(who, symbol.type));
            }

            return method->slot;
        }

        const auto* exported = target.script->findExport(symbol.name);

        if (!exported) {
            throw incompatible(library, target, who, "does not export `" + symbol.name + "`");
        }

        if (exported->kind != symbol.kind) {
            throw incompatible(
                library,
                target,
                who,
                "exports `" + symbol.name + "` as a " + kindName(exported->kind) + ", not a " + kindName(symbol.kind));
        }

        if (exported->type != symbol.type) {
            throw incompatible(library,
                               target,
                               who,
                               "exports `" + symbol.name + "` with type `" + exported->type.toString() + "`",
                               expectedType(who, symbol.type));
        }

        return exported->slot;
    }

    static std::string describe(const std::string& name, const std::string& version)
    {
        return name.empty() ? "the program" : "the library `" + name + "` " + version;
    }

    static std::string expectedType(const std::string&, const Type& type)
    {
        return "where it has the type `" + type.toString() + "`";
    }

    static LinkError incompatible(const Function::Imports::Library& library,
                                  const LinkedProgram::Unit& target,
                                  const std::string& who,
                                  const std::string& problem,
                                  const std::string& detail = {})
    {
        std::vector<std::string> notes{who + " was compiled with `" + library.name + "` " + library.version +
                                       (detail.empty() ? "" : ", " + detail)};
        notes.push_back("compile it again with the version of the library that is installed");
        return LinkError(
            "E0601", "the library `" + library.name + "` " + target.version + " " + problem, std::move(notes));
    }

    const LibraryLoader* m_libraries;
    LinkedProgram m_program;
    std::map<std::string, std::size_t> m_done;
    std::set<std::string> m_visiting;
};

} // namespace

LinkedProgram ikizama::core::vm::link(const std::shared_ptr<Function>& script,
                                      const std::vector<std::string>& sourceNames,
                                      const LibraryLoader* libraries)
{
    return Linker(libraries).run(script, sourceNames);
}

void ikizama::core::vm::setSourcePaths(LinkedProgram& program, const std::vector<std::filesystem::path>& paths)
{
    const auto fromUtf8 = [](const std::string& text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    };
    const auto absolute = [](const std::filesystem::path& path) -> std::string {
        std::error_code error;
        const auto whole = std::filesystem::absolute(path, error);

        if (path.empty() || error) {
            return {};
        }

        const auto text = whole.lexically_normal().generic_u8string();
        return std::string(text.begin(), text.end());
    };

    for (auto& unit : program.units) {
        unit.sourcePaths.clear();

        for (std::size_t i = 0; i < unit.sourceNames.size(); ++i) {
            if (unit.name.empty()) {
                unit.sourcePaths.push_back(i < paths.size() ? absolute(paths[i]) : std::string());
            }
            else {
                unit.sourcePaths.push_back(unit.sourceRoot.empty()
                                               ? std::string()
                                               : absolute(fromUtf8(unit.sourceRoot) / fromUtf8(unit.sourceNames[i])));
            }
        }
    }
}

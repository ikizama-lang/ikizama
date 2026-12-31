// T44d: `#[derive(json)]`. The class gets the method `toJson() : json::Value` and the static function
// `fromJson(value : json::Value) : C | error`, whose bodies call the hidden functions of the module `json` of the
// standard library: `json::$encode(this, fields)` writes the fields by their names (the values as `json::of` converts
// them), `json::$decode(value, description, classes)` reads them by the description of their types that the compiler
// writes here (the format is read by parseSchema() in stdlib/src/json.cpp) and makes the instance without its `init`.
// T82: a class of the library that JSON holds as a text (a date, a duration, a UUID) has the hidden static function
// `$fromJson(text) : C | error`, which `$decode` gets after the classes; its `toString` writes the text.
#include <ikizama/core/compiler/compiler.h>

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using semantic::nameOf;
using semantic::quoted;

std::shared_ptr<Token> nameToken(const RawString& name, const Token& at)
{
    return std::make_shared<Token>(
        Token::TokenType::IDENTIFIER, at.line(), at.column(), at.span().start, Variant(name), at.span());
}

const NativeFunction* jsonFunction(const NativeRegistry* natives, const char* name)
{
    const auto* module = natives ? natives->findModule("json") : nullptr;
    const auto overloads = module ? module->overloads(name) : std::vector<const NativeFunction*>{};
    return overloads.empty() ? nullptr : overloads.front();
}

} // namespace

const NativeClass* Compiler::jsonValueClass() const
{
    return m_natives ? m_natives->findClass("json::Value") : nullptr;
}

void Compiler::declareJson(ClassInfo& klass,
                           const std::shared_ptr<Token>& at,
                           const AddMethod& addMethod,
                           std::vector<std::shared_ptr<FunDeclarationStmt>>& functions)
{
    const auto* valueClass = jsonValueClass();

    if (!valueClass || !jsonFunction(m_natives, "$encode") || !jsonFunction(m_natives, "$decode")) {
        auto diagnostic = Diagnostic::error(
            "E0249", "cannot derive `json` for " + quoted(klass.type) + ": the module `json` is not available");
        diagnostic.primary = Label::at(at->span(), "derived here");
        diagnostic.notes.push_back("the methods of `#[derive(json)]` use the module `json` of the standard library");
        report(std::move(diagnostic));
        return;
    }

    const auto valueType = declareHostClass(*valueClass).type;
    const auto& classStmt = *klass.declaration;

    // `toJson()`, public, a method of the table (a subclass that derives it too has its own).
    if (const auto written = klass.methods.find("toJson"); written != klass.methods.end()) {
        auto diagnostic =
            Diagnostic::error("E0248", "the method `toJson` of " + quoted(klass.type) + " is both written and derived");
        diagnostic.primary = Label::at(written->second->name()->span(), "written here");
        diagnostic.secondary.push_back(Label::at(at->span(), "derived by `json`"));
        diagnostic.help.push_back("remove the method, or `json` from `#[derive(...)]`");
        report(std::move(diagnostic));
    }
    else {
        auto body =
            std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(), nameToken("}", *at));
        body->setSpan(at->span());
        klass.methodFlags["toJson"] = ClassInfo::MethodFlags{Function::Visibility::Public, false, false, true};
        const auto before = m_generatedMethods.size();
        addMethod(nameToken("toJson", *at),
                  std::make_shared<FunDeclarationStmt::ParametersListType>(),
                  valueType,
                  body,
                  at->span(),
                  std::nullopt,
                  {},
                  {});
        if (m_generatedMethods.size() > before) {
            m_generatedMethods[before]->setJsonMethod(FunDeclarationStmt::JsonMethod::ToJson);
        }
    }

    // `static fromJson(value : json::Value) : C | error`, a function of the scope of the members.
    const auto written = std::find_if(classStmt.methods().begin(), classStmt.methods().end(), [](const auto& method) {
        return method->modifiers().staticKeyword && nameOf(method->name()) == "fromJson";
    });

    if (written != classStmt.methods().end()) {
        auto diagnostic = Diagnostic::error(
            "E0248", "the static function `fromJson` of " + quoted(klass.type) + " is both written and derived");
        diagnostic.primary = Label::at((*written)->name()->span(), "written here");
        diagnostic.secondary.push_back(Label::at(at->span(), "derived by `json`"));
        diagnostic.help.push_back("remove the function, or `json` from `#[derive(...)]`");
        report(std::move(diagnostic));
        return;
    }

    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
    parameters->emplace_back(nameToken("value", *at), valueType);
    auto body =
        std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(), nameToken("}", *at));
    body->setSpan(at->span());
    const auto name = nameToken("fromJson", *at);
    auto function = std::make_shared<FunDeclarationStmt>(
        name, parameters, Type::unionOf({klass.type, Type(VariableType::Error)}), body);
    function->setSignatureSpans(at->span(), std::nullopt);
    function->setSpan(at->span());
    function->setStaticOf(klass.id);
    function->setExported(classStmt.isExported());
    function->setJsonMethod(FunDeclarationStmt::JsonMethod::FromJson);
    m_staticMembers[name.get()] = StaticMember{klass.id, Function::Visibility::Public};
    m_generatedMethods.push_back(function);
    functions.push_back(function);
}

std::optional<Compiler::JsonDescription> Compiler::describeJson(const ClassInfo& klass,
                                                                std::string& problem,
                                                                const ClassInfo::Field*& field,
                                                                const ClassInfo*& owner) const
{
    const auto* valueClass = jsonValueClass();
    JsonDescription description;
    json::Value::Array classes;
    json::Value::Array enums;
    json::Value::Array texts;
    std::vector<RawString> enumIds;
    field = nullptr;
    owner = &klass;

    // The reason why a class cannot be read (empty when it can).
    const auto classProblem = [](const ClassInfo& c) -> std::string {
        if (!c.declaration) {
            return "it is a class of a compiled library";
        }

        if (c.isGeneric()) {
            return "it is generic";
        }

        if (c.isAbstract) {
            return "it is abstract";
        }

        if (c.hostBase) {
            return "it extends a class of the host";
        }

        if (!c.derives.contains("json")) {
            return "it does not derive `json`";
        }

        return {};
    };

    if (auto reason = classProblem(klass); !reason.empty()) {
        problem = std::move(reason);
        return std::nullopt;
    }

    // The type of a field, or the reason why it is not one that JSON holds.
    const auto typeOf = [&](const Type& type, const auto& self) -> std::optional<json::Value> {
        switch (type.kind()) {
            case VariableType::Bool:
                return json::Value("bool");
            case VariableType::Int:
                return json::Value("int");
            case VariableType::Real:
                return json::Value("real");
            case VariableType::String:
                return json::Value("string");
            case VariableType::List: {
                auto element = self(type.element(), self);

                if (!element) {
                    return std::nullopt;
                }

                return json::Value::makeObject({{"list", std::move(*element)}});
            }
            case VariableType::Map: {
                if (type.key().kind() != VariableType::String) {
                    problem = "the keys of a map in JSON are strings, not " + quoted(type.key());
                    return std::nullopt;
                }

                auto value = self(type.value(), self);

                if (!value) {
                    return std::nullopt;
                }

                return json::Value::makeObject({{"map", std::move(*value)}});
            }
            case VariableType::Union: {
                // `T?`: null or a missing member is `none`.
                const auto members = type.members();
                const auto other = std::find_if(members.begin(), members.end(), [](const Type& member) {
                    return member.kind() != VariableType::None;
                });

                if (members.size() != 2 || other == members.end() ||
                    std::none_of(members.begin(), members.end(), [](const Type& member) {
                        return member.kind() == VariableType::None;
                    })) {
                    problem = "of the unions JSON holds only `T?` (`T | none`), not " + quoted(type);
                    return std::nullopt;
                }

                auto inner = self(*other, self);

                if (!inner) {
                    return std::nullopt;
                }

                return json::Value::makeObject({{"optional", std::move(*inner)}});
            }
            case VariableType::Enum: {
                const auto it = m_enums.find(type.classId());

                if (it == m_enums.end()) {
                    problem = "the enum " + quoted(type) + " is not known";
                    return std::nullopt;
                }

                auto index = std::find(enumIds.begin(), enumIds.end(), type.classId()) - enumIds.begin();

                if (static_cast<std::size_t>(index) == enumIds.size()) {
                    enumIds.push_back(type.classId());
                    enums.emplace_back(it->second.descriptor());
                }

                return json::Value::makeObject({{"enum", static_cast<std::int64_t>(index)}});
            }
            case VariableType::Class: {
                const auto it = m_classes.find(type.classId());

                if (it != m_classes.end() && valueClass && it->second.host == valueClass) {
                    return json::Value("value");
                }

                if (it != m_classes.end() && it->second.host) {
                    if (const auto readers = it->second.host->staticOverloads("$fromJson"); !readers.empty()) {
                        const auto index =
                            std::find(description.texts.begin(), description.texts.end(), readers.front()) -
                            description.texts.begin();

                        if (static_cast<std::size_t>(index) == description.texts.size()) {
                            description.texts.push_back(readers.front());
                            texts.emplace_back(it->second.host->qualifiedName());
                        }

                        return json::Value::makeObject({{"text", static_cast<std::int64_t>(index)}});
                    }
                }

                if (it == m_classes.end() || it->second.host) {
                    problem = "the class of the host " + quoted(type) + " is not one that JSON holds";
                    return std::nullopt;
                }

                const auto& nested = it->second;
                auto index = std::find(description.classes.begin(), description.classes.end(), &nested) -
                             description.classes.begin();
                if (static_cast<std::size_t>(index) == description.classes.size()) {
                    if (auto reason = classProblem(nested); !reason.empty()) {
                        problem = "the class " + quoted(type) + " cannot be read from JSON: " + reason;
                        return std::nullopt;
                    }

                    description.classes.push_back(&nested);
                }

                return json::Value::makeObject({{"class", static_cast<std::int64_t>(index)}});
            }
            default:
                problem = "a value of type " + quoted(type) + " is not one that JSON holds";
                return std::nullopt;
        }
    };

    // The classes in the order they are found (the first one is the class read); their fields after.
    description.classes.push_back(&klass);

    for (std::size_t i = 0; i < description.classes.size(); ++i) {
        const auto& current = *description.classes[i];
        json::Value::Array fields;

        for (const auto& candidate : current.fields) {
            if (!candidate.type) {
                // Not resolved: reported.
                problem.clear();
                return std::nullopt;
            }

            auto type = typeOf(*candidate.type, typeOf);

            if (!type) {
                field = &candidate;
                owner = &current;
                return std::nullopt;
            }

            fields.push_back(json::Value::makeArray({json::Value(candidate.name), std::move(*type)}));
        }

        classes.push_back(json::Value::makeObject(
            {{"name", json::Value(current.type.className())}, {"fields", json::Value(std::move(fields))}}));
    }

    auto object = json::Value::makeObject(
        {{"classes", json::Value(std::move(classes))}, {"enums", json::Value(std::move(enums))}});

    if (!texts.empty()) {
        object.set("texts", json::Value(std::move(texts)));
    }

    description.text = object.dump();
    return description;
}

void Compiler::checkJson(const ClassInfo& klass)
{
    const auto derived = klass.derives.find("json");

    if (!klass.declaration || derived == klass.derives.end() || !jsonValueClass()) {
        return;
    }

    std::string problem;
    const ClassInfo::Field* field = nullptr;
    const ClassInfo* owner = nullptr;

    if (describeJson(klass, problem, field, owner) || problem.empty()) {
        return;
    }

    const auto shown = quoted(klass.type);

    if (!field) {
        auto diagnostic = Diagnostic::error("E0249", "cannot derive `json` for " + shown + ": " + problem);
        diagnostic.primary = Label::at(derived->second->span(), "derived here");
        diagnostic.notes.push_back("`fromJson` makes an instance of the class from its fields");
        report(std::move(diagnostic));
        return;
    }

    const bool own = owner == &klass && field->owner == klass.id && field->token;
    auto diagnostic = Diagnostic::error("E0249",
                                        "cannot derive `json` for " + shown + ": its field " + quoted(field->name) +
                                            (owner == &klass ? "" : " of " + quoted(owner->type)) + " of type " +
                                            quoted(*field->type) + " cannot be read from JSON");
    if (own) {
        diagnostic.primary = Label::at(field->token->span(), "of type " + quoted(*field->type));
        diagnostic.secondary.push_back(Label::at(derived->second->span(), "derived here"));
    }
    else {
        diagnostic.primary = Label::at(derived->second->span(), "derived here");
    }

    diagnostic.notes.push_back(problem);
    diagnostic.notes.push_back(
        "JSON holds `bool`, `int`, `real`, `string`, `json::Value`, `T?`, `list<T>`, "
        "`map<string, T>`, the enums without data, the classes that derive `json`, `time::Date`, `time::DateTime`, "
        "`time::Duration` and `uuid::Uuid`");
    diagnostic.help.push_back("write `toJson` and `fromJson` by hand, with `json::Value`");
    report(std::move(diagnostic));
}

void Compiler::compileJsonMethod(const FunDeclarationStmt& stmt)
{
    const auto line = stmt.name()->line();
    const bool toJson = *stmt.jsonMethod() == FunDeclarationStmt::JsonMethod::ToJson;
    const auto klass = m_classes.find(toJson ? stmt.methodOf() : stmt.staticOf());
    const auto* native = jsonFunction(m_natives, toJson ? "$encode" : "$decode");

    if (klass == m_classes.end() || !native) {
        throw InternalCompilerError(
            "code generation", "a function of `#[derive(json)]` without its class", stmt.name());
    }

    OpConstantWriter(chunk(), line, createNativeFunctionConstant(native, chunk().constantObjects())).write();
    m_env->incStack(chunk());
    OpLocalVariableWriter(chunk(), line, 0).write();
    m_env->incStack(chunk());

    if (toJson) {
        OpConstantWriter(
            chunk(),
            line,
            Variant(static_cast<ikiint64_t>(klass->second.fields.size())).toConstant(chunk().constantObjects()))
            .write();
        m_env->incStack(chunk());
        OpCallWriter(chunk(), line, 2).write();
        m_env->decStack(chunk(), 2);
    }
    else {
        std::string problem;
        const ClassInfo::Field* field = nullptr;
        const ClassInfo* owner = nullptr;
        auto description = describeJson(klass->second, problem, field, owner);

        if (!description) {
            // Reported by checkJson(): the program is not run.
            description = JsonDescription{"{}", {}, {}};
        }

        OpConstantWriter(chunk(), line, Variant(RawString(description->text)).toConstant(chunk().constantObjects()))
            .write();
        m_env->incStack(chunk());

        for (const auto* nested : description->classes) {
            emitClassObjectOf(*nested, stmt.name());
        }

        for (const auto* reader : description->texts) {
            OpConstantWriter(chunk(), line, createNativeFunctionConstant(reader, chunk().constantObjects())).write();
            m_env->incStack(chunk());
        }

        const auto count = static_cast<ikisize_t>(description->classes.size() + description->texts.size());
        OpNewListWriter(chunk(), line, count).write();
        m_env->decStack(chunk(), count);
        m_env->incStack(chunk());
        OpCallWriter(chunk(), line, 3).write();
        m_env->decStack(chunk(), 3);
    }

    OpReturnWriter(chunk(), line).write();
    m_env->decStack(chunk());

    for (const auto& [name, symbol] : m_env->symbols()) {
        symbol.used = true;
    }
}

#pragma once

#include <ikizama/core/compiler/attributes.h>
#include <ikizama/core/compiler/blockfunctions.h>
#include <ikizama/core/compiler/classes.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/stmtvisitor.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/semanticrecorder.h>
#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/library.h>

#include <atomic>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

namespace ikizama {
namespace core {
namespace compiler {

class Compiler
    : public StmtVisitor
    , public ExprVisitor
{
public:
    Compiler();
    explicit Compiler(CompilerOptions options);
    virtual ~Compiler() = default;

    // Compiles a script; the errors go to diagnostics. Returns false when there were errors (the bytecode of
    // function() is then not usable).
    bool compile(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
                 ::ikizama::core::common::DiagnosticBag& diagnostics);

    // A module of a program (T26): its statements and, for each of its imports, the index of the imported module in
    // the list (always an earlier one) and the name under which it is imported.
    struct Module
    {
        std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
        struct Import
        {
            // The index of the imported module, unless library is set.
            std::size_t module;
            // The name of the module in the importing one: the alias, or a token with the file name (the span of the
            // path).
            std::shared_ptr<Token> name;
            // `import io;` (T27): a library of native functions.
            const ::ikizama::core::common::NativeModule* library = nullptr;
            // `import geo;` (T28): a compiled library (a .ikl file).
            std::shared_ptr<const ::ikizama::core::common::BytecodeReader::Program> compiled;
        };
        std::vector<Import> imports;
        // The source file of the module (the file id of its spans), T50.
        int32_t fileId = 0;
        // T77c: the other files of a library written in several files, which are this module too.
        std::vector<int32_t> otherFiles = {};
        // U18: a file of components (`.ikui`).
        bool isComponentFile = false;
    };
    // Compiles a program made of modules into one script: the modules run in the order of the list, which must put
    // every module after the ones it imports (the main module last). Each module has its own scope; an imported
    // module is reached through its name, and only its exported members are visible.
    bool compileModules(const std::vector<Module>& modules, ::ikizama::core::common::DiagnosticBag& diagnostics);

    [[nodiscard]] const std::shared_ptr<::ikizama::core::common::Function>& function() const;

    // T28: compile a library with this name (before compile()/compileModules()): the unique names of its classes
    // start with it, and its classes are listed in the script (Function::classes()) for the programs that import it.
    void setLibraryName(const ::ikizama::core::common::RawString& name)
    {
        m_libraryName = name;
    }
    // T28: where the libraries that the imported compiled libraries depend on are found (for the types of their
    // classes); nullptr: not looked for.
    void setLibraryLoader(const ::ikizama::core::common::LibraryLoader* libraries)
    {
        m_libraryLoader = libraries;
    }

    // T58: the native libraries that give the methods of the basic types (before compile()/compileModules()); nullptr:
    // the standard library.
    // T44f: the source files of the compilation, by file id (the text of the condition of a failed `assert`); none:
    // the message of an `assert` does not quote its condition.
    // U19: the documentation of the declarations (Parser::documentation()), kept by the compiled libraries for the tools
    // of the programs that import them.
    using Documentation = std::map<const Token*, std::string>;
    void setDocumentation(const Documentation* documentation)
    {
        m_documentation = documentation;
    }
    void setSources(const std::vector<::ikizama::core::common::SourceFile>* sources)
    {
        m_sources = sources;
    }
    void setNatives(const ::ikizama::core::common::NativeRegistry* natives)
    {
        m_natives = natives;
    }

    // T50: the recorder of the semantic model (before compile()/compileModules()); nullptr: none.
    void setSemanticRecorder(SemanticRecorder* recorder)
    {
        m_recorder = recorder;
        m_env->setRecorder(recorder);
    }
    // T50: the program has syntax errors and is compiled only for its semantic model: the statements that the parser
    // reported but kept in the tree (a `break` outside of a loop, an `import` in a block, ...) are skipped instead of
    // being internal errors.
    void setTolerant(bool tolerant)
    {
        m_tolerant = tolerant;
    }
    // T51: the compilation stops with CompilationCancelled when the flag becomes true (checked before every
    // top-level statement); nullptr: never.
    void setCancel(const std::atomic<bool>* cancel)
    {
        m_cancel = cancel;
    }
    // The classes of the program and of the libraries (after the compilation).
    [[nodiscard]] const ClassTable& classes() const
    {
        return m_classes;
    }
    // U18: the attributes of the native modules written before a declaration, by the token of its name.
    [[nodiscard]] std::vector<::ikizama::core::common::Function::Attribute> moduleAttributes(const Token* name) const
    {
        const auto it = m_moduleAttributeValues.find(name);
        return it == m_moduleAttributeValues.end() ? std::vector<::ikizama::core::common::Function::Attribute>{}
                                                   : it->second;
    }
    // T64: the enums of the compilation (the semantic model keeps the layouts of the enums with data).
    [[nodiscard]] const EnumTable& enums() const
    {
        return m_enums;
    }

private:
    // Declares the functions of a block (hoisting, T10): reserves their stack slots and analyses when their
    // closures can be created. Must be called on entering the block, before any statement.
    // scopes: the scope of each statement (the members of namespaces at the top level, T25); nullptr: m_env.
    [[nodiscard]] BlockFunctions declareBlockFunctions(
        const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
        const std::vector<std::shared_ptr<Environment>>* scopes = nullptr);
    // To be called right before compiling the statement with the given index of the block: checks that the
    // functions it uses exist and creates the closures that can be created at this point.
    void beforeBlockStatement(const BlockFunctions& functions,
                              std::size_t index,
                              const std::vector<std::shared_ptr<Environment>>* scopes = nullptr);
    // T25: replaces the namespaces of statements (declared in scope) with their members, recursively, and gives the
    // scope of each resulting statement. Declares (or reopens) the namespaces.
    void flattenNamespaces(const std::vector<std::shared_ptr<Stmt>>& statements,
                           const std::shared_ptr<Environment>& scope,
                           std::vector<std::shared_ptr<Stmt>>& flat,
                           std::vector<std::shared_ptr<Environment>>& scopes);

    void compile(const std::shared_ptr<Stmt>& stmt);
    // Analyzes a root expression (ExpressionAnalyzer) and emits its code; returns its type, empty for the Error
    // type. An expression with errors emits a placeholder value instead of its code. expected: the type the value
    // must have, when there is one (it chooses the overload of a library function used as a value, T27).
    const std::optional<::ikizama::core::common::Type>& compile(
        const std::shared_ptr<Expr>& expr, const std::optional<::ikizama::core::common::Type>& expected = std::nullopt);
    // U18 (compilercomponents.cpp). The class of a component: its properties, signals and objects as fields, its
    // `init` the steps that make its tree (ComponentExpr); nullptr after an error (E0259).
    [[nodiscard]] std::shared_ptr<ClassStmt> lowerComponent(const ComponentStmt& component);
    // The classes of the host that the fields of the components are of, in the table; nullptr without a module for the
    // components.
    const ::ikizama::core::common::NativeModule* declareComponentClasses();
    // The program of a file of components: its last component (the last exported one, when there is one) made and shown.
    void showComponent(const Module& module,
                       const std::shared_ptr<Environment>& scope,
                       std::vector<std::shared_ptr<Stmt>>& flat,
                       std::vector<std::shared_ptr<Environment>>& scopes);
    // The object of a property of a component, from the instance on the stack.
    void emitPropertyObject(const Expr& object, const MemberAccess& member, ikisize_t line);
    void emitSignal(const CallExpr& expr, const GetExpr& signal);
    // Around the call that makes a component (or an instance of a class that extends one) outside of a tree: its
    // `onCompleted` handlers run before its value is used. False when there is nothing to do.
    [[nodiscard]] bool beginComponent(const CallExpr& expr, const ClassInfo& klass);
    void endComponent(const CallExpr& expr);
    // After `items.push(x)` or `items[0] = x` on the container of a property of a component: the property changed.
    void emitPropertyTouched(const Expr& expr);
    // T34a: declares a class (its symbol, its ClassInfo and the scope of its members) and adds to flat the class
    // statement and the functions of its methods (with `this` as first parameter; `init` written or generated, with
    // the assignments of the fields first).
    // T63: the hidden method `$m` of a method that declares default values (see the definition).
    void addDefaultsMethod(ClassInfo& klass,
                           FunDeclarationStmt& method,
                           const FunDeclarationStmt& written,
                           std::vector<std::shared_ptr<FunDeclarationStmt>>& functions);
    void flattenClass(const std::shared_ptr<Stmt>& stmt,
                      const std::shared_ptr<Environment>& scope,
                      std::vector<std::shared_ptr<Stmt>>& flat,
                      std::vector<std::shared_ptr<Environment>>& scopes);
    // T34c: adds a method to a class being declared (the name, the parameters without `this`, the return type, the
    // body, the span of the signature and of the return type, the names in the types, the default values).
    using AddMethod = std::function<void(const std::shared_ptr<Token>&,
                                         const FunDeclarationStmt::ParametersListPtrType&,
                                         const ::ikizama::core::common::Type&,
                                         const std::shared_ptr<Stmt>&,
                                         const ::ikizama::core::common::Span&,
                                         const std::optional<::ikizama::core::common::Span>&,
                                         const std::vector<std::shared_ptr<Token>>&,
                                         const std::vector<std::shared_ptr<Expr>>&)>;
    // T34c: the constraints that a class writes in `#[derive(...)]` and `#[implements(...)]` (ClassInfo::derives,
    // implements) and its derived methods (E0248 when one is also written).
    void declareContracts(ClassInfo& klass,
                          const ClassStmt& classStmt,
                          const AddMethod& addMethod,
                          std::vector<std::shared_ptr<FunDeclarationStmt>>& functions);
    // T44d: `#[derive(json)]`: the method `toJson() : json::Value` and the static function
    // `fromJson(value : json::Value) : C | error` (the class of the host json::Value of the registry, nullptr without
    // the module `json`).
    void declareJson(ClassInfo& klass,
                     const std::shared_ptr<Token>& at,
                     const AddMethod& addMethod,
                     std::vector<std::shared_ptr<FunDeclarationStmt>>& functions);
    [[nodiscard]] const ::ikizama::core::common::NativeClass* jsonValueClass() const;
    // T44d: what `fromJson` reads (the text of the description of the types of the fields, read by `json::$decode`:
    // the class, then the classes of its fields, the enums of its fields), or the first field that JSON cannot hold
    // (its message in problem, the field in field: nullptr when the class itself cannot be read).
    struct JsonDescription
    {
        std::string text;
        std::vector<const ClassInfo*> classes;
        // T82: the functions that read the classes of the library written as a text (`time::Date::$fromJson`).
        std::vector<const ::ikizama::core::common::NativeFunction*> texts;
    };
    [[nodiscard]] std::optional<JsonDescription> describeJson(const ClassInfo& klass,
                                                              std::string& problem,
                                                              const ClassInfo::Field*& field,
                                                              const ClassInfo*& owner) const;
    // T44d: after completeClasses(): the fields of `#[derive(json)]` (E0249).
    void checkJson(const ClassInfo& klass);
    // T44d: the body of a function of `#[derive(json)]`.
    void compileJsonMethod(const FunDeclarationStmt& stmt);
    // T34c: after resolveClassHierarchy(): the constraints of every class, its own and the inherited ones
    // (ClassInfo::constraints, shared with its type).
    void resolveConstraints();
    void resolveConstraints(ClassInfo& klass);
    // T34c: after completeClasses(): the methods of the constraints implemented by a class (E0247), the fields of the
    // derived ones (E0249) and a derived `ordered` or `key` with a written `equals` (E0248).
    void checkContracts(const ClassInfo& klass);
    // T34d: the methods of the operators that a class implements (E0247, E0201 for overloads of an operator it does
    // not implement); the flags of ClassConstraints for the type parameters; the index of the method of an operator
    // that takes an instance of the class (the one the VM calls for a type parameter).
    void checkOperators(const ClassInfo& klass);
    void resolveOperators(ClassInfo& klass);
    [[nodiscard]] std::optional<std::size_t> operatorSlot(const ClassInfo& klass,
                                                          const OperatorContract& contract) const;
    // T34a: replaces the class names written in the types of a statement (and of the statements in it) with the
    // classes they name, looked up from scope; reports the names that are not classes.
    void resolveTypes(const Stmt& stmt, const std::shared_ptr<Environment>& scope);
    // T34: the base classes of the classes of the program (written in the class statements of flat, declared in
    // scopes) and of the libraries: their unique names and the ancestors of every class (errors E0230, E0231); then
    // the types of the compiled libraries get the ancestors of their classes.
    // T34b: checks the attributes of the declarations of a file, before anything is declared (a deprecated function
    // can be used before its declaration), and records the deprecated ones in m_deprecations.
    void checkAttributes(const std::vector<std::shared_ptr<Stmt>>& statements);
    void checkAttributes(const Stmt& stmt);
    // Records a deprecated declaration (also for the semantic model).
    void deprecate(const Token* name, Deprecation deprecation);
    void resolveClassHierarchy(const std::vector<std::shared_ptr<Stmt>>& flat,
                               const std::vector<std::shared_ptr<Environment>>& scopes);
    // T34: after resolveTypes(): the fields and the table of the methods of every class (with the ones of its base
    // class), the checks of the overrides and of the abstract methods, the call of the constructor of the base class.
    void completeClasses();
    void completeClass(ClassInfo& klass);
    // T34: the constructor of a subclass calls the one of the base class (`super.init(...)`, written or added).
    void completeInit(ClassInfo& klass, const ClassInfo& base);
    // T34: a type of a compiled library (read from its file) with the classes of the compilation (their ancestors).
    [[nodiscard]] ::ikizama::core::common::Type canonicalType(const ::ikizama::core::common::Type& type) const;
    // T34: the names of classes, aliases and enums in a type, for the semantic model (T51).
    void recordTypeNames(const std::vector<std::shared_ptr<Token>>& names, const std::shared_ptr<Environment>& scope);
    // T34: the class objects (NewClass) of the classes of the top level whose methods can all be created before the
    // statement with the given index (BlockFunctions), and their creation.
    void planClassObjects(BlockFunctions& functions,
                          const std::vector<std::shared_ptr<Stmt>>& statements,
                          const std::vector<std::shared_ptr<Environment>>& scopes);
    void emitClassObject(const ClassInfo& klass);
    // T34: pushes the class object of a class (for NewInstance).
    void emitClassObjectOf(const ClassInfo& klass, const std::shared_ptr<Token>& use);
    // T33: the types of the type parameters of a generic function (and the errors of their constraints).
    void declareTypeParameters(const FunDeclarationStmt& function);
    // T33, T35: the types of type parameters as written (unique names; E0228 for an unknown constraint).
    [[nodiscard]] std::vector<::ikizama::core::common::Type> makeTypeParameters(
        const std::vector<FunDeclarationStmt::TypeParameter>& parameters);
    // T33: records the names of type parameters among the names in a type (the other names are recorded by
    // resolveTypes()).
    void recordTypeParameterNames(const std::vector<std::shared_ptr<Token>>& names);
    // T35: the same for the type parameters of a class, among the names in the types of its fields and of its base.
    void recordClassTypeParameters(const std::vector<std::shared_ptr<Token>>& names, const ClassInfo& klass);
    [[nodiscard]] ::ikizama::core::common::Type resolveType(const ::ikizama::core::common::Type& type,
                                                            const std::shared_ptr<Environment>& scope,
                                                            const ::ikizama::core::common::Span& span);
    // T35: a class as written with its type arguments (`Box<int>`): resolved, as many as its type parameters (E0325),
    // satisfying their constraints (E0324, checkTypeArguments()); the type as written after an error.
    [[nodiscard]] ::ikizama::core::common::Type classWithArguments(const ClassInfo& klass,
                                                                   const ::ikizama::core::common::Type& written,
                                                                   const std::shared_ptr<Environment>& scope,
                                                                   const ::ikizama::core::common::Span& span);
    void checkTypeArguments(const ::ikizama::core::common::Type& type, const ::ikizama::core::common::Span& span);
    // T35: the same for a generic enum with data (`Option<int>`).
    [[nodiscard]] ::ikizama::core::common::Type enumWithArguments(const EnumInfo& info,
                                                                  const ::ikizama::core::common::Type& written,
                                                                  const std::shared_ptr<Environment>& scope,
                                                                  const ::ikizama::core::common::Span& span);
    // T30: the type named by an alias (resolved once, the first time it is needed); empty after an error (an undefined
    // type, or an alias that names itself: E0226). use: the place of the use, for the error of a cycle.
    [[nodiscard]] std::optional<::ikizama::core::common::Type> resolveAlias(const TypeAliasStmt& alias,
                                                                            const ::ikizama::core::common::Span& use);
    // T32: the facts of an analyzed condition (narrowed types when it is true and when it is false).
    [[nodiscard]] ExpressionAnalyzer::Facts conditionFacts(const Expr& condition);
    // T32: forgets the narrowings of these names (assigned), in a frame or in all of them.
    static void forgetNarrowings(ExpressionAnalyzer::NarrowingFrame& frame,
                                 const std::set<::ikizama::core::common::RawString>& names);
    void forgetNarrowings(const std::set<::ikizama::core::common::RawString>& names);
    // The scope m_env (or some, one in the other) ends: back to previous, the one around. The narrowings of its names are
    // forgotten: they are found by the address of the symbol, which another name may take.
    void endScope(const std::shared_ptr<Environment>& previous);
    // T32: a name of a type seen from scope, also across the functions (a type is not a captured value).
    [[nodiscard]] const Symbol* findTypeName(const std::shared_ptr<Environment>& scope,
                                             const ::ikizama::core::common::RawString& name) const;
    // T32: gives the analyzer the narrowed types, the unstable names and the resolution of the types in expressions.
    void prepareAnalyzer(ExpressionAnalyzer& analyzer);
    // T32: E0317 for a union whose members the VM cannot tell apart (in the type or in its parts).
    void checkUnion(const ::ikizama::core::common::Type& type, const ::ikizama::core::common::Span& span);
    // T31: the constant of the descriptor of an enum, for the Enum instruction.
    [[nodiscard]] ::ikizama::core::common::Constant enumDescriptor(const EnumInfo& info);
    // T64: `Shape::Circle(1.0)`: the fields in the order of the variant, then the value.
    void emitVariant(const CallExpr& expr, const VariableExpr& variant);
    // T31: declares an enum (its symbol, its values as constants of its scope, its functions) and adds the statement.
    // T64: the variants of an enum with data, declared in its scope; the types of their fields (once every type is
    // declared).
    void declareVariants(EnumInfo& info);
    void resolveVariants();
    void flattenEnum(const std::shared_ptr<Stmt>& stmt,
                     const std::shared_ptr<Environment>& scope,
                     std::vector<std::shared_ptr<Stmt>>& flat,
                     std::vector<std::shared_ptr<Environment>>& scopes);
    // T30: declares a type alias of the top level or of a namespace (hoisted, like the classes).
    void declareTypeAlias(const std::shared_ptr<Stmt>& stmt, const std::shared_ptr<Environment>& scope);
    // T35a: E0311 for the maps of a declared type whose keys are not int, string or bool.
    void checkMapKeys(const ::ikizama::core::common::Type& type, const ::ikizama::core::common::Span& span);
    // T34a: pushes the function of a method of a class of the program (resolved from the current function).
    // T63: the Call (CallWithDefaults when some parameters are left to their default values) of a call.
    void writeCall(const CallExpr& expr, ikisize_t argCount, std::uint32_t defaults);
    // T63: whether the call leaves out some arguments; the hidden method that computes the default values of a method
    // (of the first declaration, for an override), nullptr when it has none.
    [[nodiscard]] static bool leavesOut(const CallExpr& expr);
    [[nodiscard]] const FunDeclarationStmt* defaultsMethodOf(const FunDeclarationStmt& method) const;
    void emitMethod(const FunDeclarationStmt& method, const std::shared_ptr<Token>& use);
    // T58: the value before the `.` of a method of the host or of a basic type, converted to its text for
    // `x.toString()` when its type is known only at run time.
    void emitReceiver(const GetExpr& expr);
    // T62: the element of the tuple in a slot (a path of indices); the names of a pattern declared with the elements
    // of the tuple on top of the stack (declared: called for each new symbol).
    void emitElement(ikisize_t slot, const std::vector<std::size_t>& path, ikisize_t line);
    void declarePattern(const Pattern& pattern,
                        const std::optional<::ikizama::core::common::Type>& type,
                        const ::ikizama::core::common::Span& where,
                        Symbol::Kind kind,
                        const std::function<void(Symbol&)>& declared);
    // T32b: the tag of the enum of a value (Enum Tag), and the type tags of a value (TypeTest Tag, Expr::entryTags()).
    void emitEnumTag(const ::ikizama::core::common::Type& type, ikisize_t line);
    void emitEntryTags(const std::vector<::ikizama::core::common::Type>& tags, ikisize_t line);
    // T34a: the fields of class or function type must be assigned by `init` before any other use of `this`.
    void checkFieldInitialization(const ClassStmt& stmt, const ClassInfo& klass);
    // T45: the names exported by the main module (or the single file), for the host (Function::exports()).
    void collectExports(const Environment& mainScope);
    // T28: declares in scope the name of an imported compiled library, whose members are its exports (external
    // names) and its classes.
    void importCompiledLibrary(const std::shared_ptr<Environment>& scope,
                               const std::shared_ptr<const ::ikizama::core::common::BytecodeReader::Program>& library,
                               const std::shared_ptr<Token>& name);
    // T28: the index of a compiled library in the imports of the script (added the first time), and the declaration
    // of its classes (also of the libraries it depends on, whose classes can appear in its types).
    std::uint32_t linkLibrary(const std::shared_ptr<const ::ikizama::core::common::BytecodeReader::Program>& library,
                              const std::shared_ptr<Token>& at);
    // T28: a class of a compiled library whose layout the code uses (instances, fields): recorded in the imports.
    void useClassLayout(const ClassInfo& klass);
    void useClassLayoutOf(const Expr& object);
    // T28: the classes of a library being compiled, for Function::classes().
    void collectClasses(const Environment& mainScope);
    // T78a: the Enum Tag of the result of a call of a native function that returns a value of an enum.
    void emitNativeEnumTag(const ::ikizama::core::common::NativeFunction* native, ikisize_t line);
    // T28b: an enum of a compiled library (from its file), declared in the table of the enums with its values or
    // variants (made once: the libraries share it); its name is declared by importCompiledLibrary() when exported.
    void declareLibraryEnum(const ::ikizama::core::common::Function::EnumExport& exported,
                            std::uint32_t library,
                            const ::ikizama::core::common::Function::Documentation& documentation,
                            const std::shared_ptr<Token>& at);
    // U19: tells the semantic model the documentation of a name of a compiled library, by the token made for it.
    void documented(const ::ikizama::core::common::Function::Documentation& documentation,
                    const Token* token,
                    const ::ikizama::core::common::RawString& name);
    // T28b: an enum as a library exports it (the deprecations through deprecationOf).
    [[nodiscard]] ::ikizama::core::common::Function::EnumExport enumExportOf(
        const EnumInfo& info,
        const std::function<std::optional<::ikizama::core::common::Function::Deprecation>(const Token*)>& deprecationOf)
        const;
    // T78a: declares an enum of a native module in the scope of its library.
    void declareNativeEnum(const std::shared_ptr<Environment>& libraryScope,
                           const ::ikizama::core::common::NativeEnum& enumeration,
                           const std::shared_ptr<Token>& at);
    // T34a: the ClassInfo of a class of the host (made once; T78a: with its base classes).
    ClassInfo& declareHostClass(const ::ikizama::core::common::NativeClass& klass);
    // T27: declares in scope the name of an imported library, whose members are its functions.
    void importLibrary(const std::shared_ptr<Environment>& scope,
                       const ::ikizama::core::common::NativeModule& library,
                       const std::shared_ptr<Token>& name);
    // Emits the code of an analyzed expression (its subexpressions are emitted with emit(), never re-analyzed).
    void emit(const std::shared_ptr<Expr>& expr);
    // Chains of binary and logical operators, emitted with a loop (T16b); the operator functions expect the
    // left value on the stack.
    void emitChain(const Expr& root);
    void emitBinaryOperator(const BinaryExpr& expr);
    // T34d: the call of the method of an operator (the left operand, or the only one, on the stack); right: the
    // right operand (nullptr for `-v`); operation: the expression (its line and span).
    void emitOperatorMethod(const OperatorMethod& method,
                            const Expr& receiver,
                            const std::shared_ptr<Expr>& right,
                            const Expr& operation);
    void emitLogicalOperator(const LogicalExpr& expr);
    // T57: `value` -> `value bool`, whether it is none.
    void emitIsNoneOnTop(ikisize_t line);

    // Emits `return none`, used at the end of every function and of a script without a trailing expression.
    void writeImplicitReturn(ikisize_t line);
    // Reports an error and goes on (T16c).
    void report(const class CompileException& error);
    void report(::ikizama::core::common::Diagnostic diagnostic);
    // T53: a statement compiled into function from the instruction at offset, for the debugger.
    static void recordStatement(::ikizama::core::common::Function& function,
                                ikisize_t offset,
                                ikisize_t line,
                                const ::ikizama::core::common::Span& span);
    // Environment::define() that reports a redefinition (E0201); returns the new symbol, or nullptr after a
    // redefinition.
    Symbol* define(Symbol::Kind kind,
                   const std::shared_ptr<Token>& name,
                   const std::optional<::ikizama::core::common::Type>& type,
                   ikisize_t stackIndex);
    // resolve() with capture, for the code generation of a name already checked by the analysis; empty (and
    // reported) when the capture exceeds the limits.
    [[nodiscard]] std::optional<Resolution> resolveForEmit(const std::shared_ptr<Token>& name);
    // Reports E0301 when the condition of if/elif/while/for is not of type bool, otherwise the warnings on it
    // (warnCondition()). body: the statement the condition guards.
    void checkCondition(const Expr& condition, bool isLoop, const Stmt* body);

    // Warnings (T17), filtered and possibly turned into errors by the CompilerOptions.
    void warn(::ikizama::core::common::Diagnostic diagnostic);
    // T53: the locals of the debug information (Function::DebugInfo::locals): opened by define(), closed with their
    // scope (env), or, env nullptr, all those of a function whose code is complete.
    void closeLocals(const Environment* env, ::ikizama::core::common::Function* function);
    // W0001-W0003 and W0007 for the names of a scope that ends.
    void warnUnused(const Environment& env);
    // W0005 (assignment as condition) and W0006 (constant condition).
    void warnCondition(const Expr& condition, bool isLoop, const Stmt* body);
    // W0004 for the statements of a list that follow one that never completes.
    void warnUnreachable(const std::vector<std::shared_ptr<Stmt>>& statements);
    // True when the statement never completes normally: every path returns, or a loop never ends. Uses the
    // annotations of the analysis, so it is called after the statement has been compiled.
    [[nodiscard]] static bool diverges(const Stmt& stmt);
    // True when the statement, part of the body of a loop with the given label (empty: none), contains a `break`
    // that exits that loop: a `break` without label not inside a nested loop, or a `break` with its label (T37).
    [[nodiscard]] static bool breaksOut(const Stmt& stmt, const ::ikizama::core::common::RawString& label);
    // Body of visit(ForStmt), compiled inside the loop scope.
    void compileForLoop(const ForStmt& stmt);

    [[nodiscard]] ::ikizama::core::common::Variant visit(const ExpressionStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const FunDeclarationStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const VarDeclarationStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const BlockStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const IfStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const WhileStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ForStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ReturnStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const LoopControlStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const NamespaceStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ImportStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const UseStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ClassStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const TypeAliasStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const EnumStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const TryStmt& stmt) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const PanicStmt& stmt) override;
    // T43.
    [[nodiscard]] ::ikizama::core::common::Variant visit(const YieldStmt& stmt) override;
    // T32a.
    [[nodiscard]] ::ikizama::core::common::Variant visit(const MatchStmt& stmt) override;
    // U17.
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ComponentStmt& stmt) override;

    [[nodiscard]] ::ikizama::core::common::Variant visit(const BinaryExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const GroupingExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const LiteralExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const UnaryExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const VariableExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const AssignmentExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const LogicalExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const CallExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const GetExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const SetExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ListExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const MapExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const IndexExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const InterpolationExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const TypeofExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const IsExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ErrorExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const PropagateExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const FunctionExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const IfExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const OptionalChainExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const TupleExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const DestructureExpr& expr) override;
    [[nodiscard]] ::ikizama::core::common::Variant visit(const MatchExpr& expr) override;
    // U18.
    [[nodiscard]] ::ikizama::core::common::Variant visit(const ComponentExpr& expr) override;
    // T32a: the start of an arm on the value in slot: its alternatives tried in order, the parts that its names take
    // pushed (in m_env); returns the jumps to the next arm (the stack as before).
    std::vector<ikisize_t> emitArmEntry(const MatchArm& arm, ikisize_t slot, ikisize_t line);
    // T32a: where no arm matched (the jumps of the tests of the last arm; reached: the code before falls into it, a guard
    // that is false): a panic. Nothing when no value gets there (the last arm matches every value).
    // T32a: E0301 for a guard that is not a `bool` (W0005, W0006 as for a condition).
    void checkGuard(const Expr& guard);
    void emitNoArmMatched(const std::vector<ikisize_t>& toNext, bool reached, ikisize_t line);
    // T32a: the scope of the names of an arm of a `match` expression (ExpressionAnalyzer::ArmScopes).
    std::shared_ptr<const Environment> enterArmScope(const MatchArm& arm);
    void leaveArmScope();
    // The body of a function into fn, in a scope of its own (also an anonymous function, T56): the parameters with
    // these types (empty: the Error type). inferReturn: `(x) => value` without an expected return type, which is the
    // type of the value (set on fn).
    // T63: the code that computes the default value of a parameter when its call left out its argument.
    void compileDefaultValue(const FunDeclarationStmt& stmt,
                             std::size_t parameter,
                             const std::optional<::ikizama::core::common::Type>& type);
    void compileFunctionBody(const FunDeclarationStmt& stmt,
                             const std::shared_ptr<::ikizama::core::common::Function>& fn,
                             const std::vector<std::optional<::ikizama::core::common::Type>>& parameterTypes,
                             const FunctionExpr* anonymous = nullptr,
                             bool inferReturn = false);
    // T56: the body of `(x) => value`, in the function being compiled.
    void compileShortBody(const FunctionExpr& expr, bool inferReturn);
    // T56: an anonymous function, compiled where the analyzer meets it (ExpressionAnalyzer::FunctionCompiler); its
    // closure is made by visit(FunctionExpr).
    [[nodiscard]] std::optional<::ikizama::core::common::Type> compileFunctionExpr(
        const FunctionExpr& expr,
        const std::optional<::ikizama::core::common::Type>& expected,
        const std::set<::ikizama::core::common::RawString>& unknown);
    // T35a: `for (x in container)`, in the scope of the loop.
    void compileForIn(const ForStmt& stmt);
    // T44e: `for (i in range(...))` counts without a list: the start, end and step in the slots from `start`.
    void compileForRange(const ForStmt& stmt, ikisize_t start);
    // T44e: the collection functions of the containers and `range` (compilercollections.cpp).
    void compileCollectionCall(const CallExpr& expr);
    // The arguments of `range`: returns the slot of the start (the end and the step follow).
    ikisize_t emitRangeArguments(const CallExpr& expr);
    // T44f: `assert(condition, message)` (compilerassert.cpp).
    void compileAssert(const CallExpr& expr);
    // T44f: E0253 for the `#[test]` functions of a wrong shape (after the types are resolved).
    void checkTests();

    [[nodiscard]] const common::Chunk& chunk() const;
    [[nodiscard]] common::Chunk& chunk();

    // Pushes the value of a resolved name (local slot or upvalue).
    void writeLoad(const Resolution& resolution, ikisize_t line);

    std::shared_ptr<::ikizama::core::common::Function> m_function;
    // T53: the locals whose scope has not ended yet: their symbol, their function, their first instruction.
    struct OpenLocal
    {
        const Symbol* symbol;
        // Keeps the symbol alive (a scope that ends without warnUnused() is closed with its function).
        std::shared_ptr<const Environment> scope;
        ::ikizama::core::common::Function* function;
        ikisize_t start;
    };
    std::vector<OpenLocal> m_openLocals;
    // T53: how many functions have each id (Function::DebugInfo::id) so far.
    std::unordered_map<::ikizama::core::common::RawString, int> m_functionIds;
    std::shared_ptr<Environment> m_env;
    std::shared_ptr<FunctionContext> m_currentContext;
    CompilerOptions m_options;
    // Where the errors go, during compile().
    ::ikizama::core::common::DiagnosticBag* m_diagnostics = nullptr;
    // The function whose body is being compiled (nullptr for the script), for the labels of the diagnostics.
    const FunDeclarationStmt* m_currentDeclaration = nullptr;

    // Functions whose closure has been emitted but whose body is compiled at the declaration, with the
    // stack size when the closure was created (the body may capture only the slots below it).
    struct PendingFunction
    {
        std::shared_ptr<::ikizama::core::common::Function> function;
        ikisize_t stackSizeAtCreation;
        // False for a redefined function (E0201): its body is checked, but it has no closure.
        bool hasClosure = true;
    };
    std::unordered_map<const FunDeclarationStmt*, PendingFunction> m_pendingFunctions;
    // T56: the anonymous functions compiled by the analysis of their expression (again for the same node: the same),
    // with their type (empty after an error).
    struct CompiledFunctionExpr
    {
        std::shared_ptr<::ikizama::core::common::Function> function;
        std::optional<::ikizama::core::common::Type> type;
    };
    std::unordered_map<const FunctionExpr*, CompiledFunctionExpr> m_functionExprs;
    // T32a: the scopes of the names of the arms of the `match` expressions, made by their analysis: the slots of the
    // names are known only when the code of the expression is written (there, symbols get them). Until then a name has
    // a placeholder slot, ARM_SLOT_PLACEHOLDER + its index in m_armNames: the anonymous functions of the arm compiled
    // by the analysis capture it, and their closure gets the real slot (visit(const FunctionExpr&)).
    static constexpr ikisize_t ARM_SLOT_PLACEHOLDER = 1 << 28;
    struct ArmScope
    {
        std::shared_ptr<Environment> scope;
        std::vector<Symbol*> names;
    };
    std::unordered_map<const MatchArm*, ArmScope> m_armScopes;
    std::vector<std::shared_ptr<Environment>> m_armScopesEntered;
    std::vector<Symbol*> m_armNames;

    // The loops around the statement being compiled, in the current function, innermost last (T23).
    struct LoopContext
    {
        // Stack size of the loop (its own scope included, for `for`): break and continue drop the slots above it.
        ikisize_t stackSize;
        // Where `continue` jumps; -1 while it is not known yet (the increment of a `for` is after the body).
        ikisize_t continueTarget;
        // Jumps to patch: to the end of the loop (after `else`), to the continue target.
        std::vector<ikisize_t> breakJumps;
        std::vector<ikisize_t> continueJumps;
        // The label of the loop (T37), nullptr without one, and whether a break/continue used it (W0008).
        std::shared_ptr<Token> label;
        bool labelUsed = false;
    };
    // Pops the innermost loop context (W0008 for an unused label).
    LoopContext popLoop();
    std::vector<LoopContext> m_loops;

    // T42: the `try` statements around the code being compiled, in the current function, innermost last.
    struct TryContext
    {
        enum class Kind {
            // The body of a `try` with a catch: its handler is registered (TryEnd when leaving it).
            Catch,
            // The body of a `try` with a finally (and the catch, if any): its handler is registered, and every way
            // out goes through the finally block, which then continues it.
            Finally,
            // The finally block: return, `?` and the break/continue to a loop outside of it cannot leave it (E0404).
            FinallyBlock
        };
        Kind kind;
        // Finally: the stack size before the two hidden slots of the way out (its code, then the value returned or
        // the error), which the finally block reads; the handler is registered above them.
        ikisize_t stackSize = 0;
        // The number of loops around the `try` (m_loops.size()): a break/continue to a loop with a smaller index
        // leaves it.
        std::size_t loopDepth = 0;
        // FinallyBlock: the keyword, for the errors.
        std::shared_ptr<Token> keyword;
        // Finally: the ways out of the body other than its end, by code (FINALLY_EXIT_*, or a break/continue: the
        // index of the loop, and whether it is a break), and the jumps to the finally block to patch.
        struct Exit
        {
            int code;
            bool isReturn;
            bool isBreak;
            std::size_t loop;
        };
        std::vector<Exit> exits;
        std::vector<ikisize_t> jumps;
    };
    std::vector<TryContext> m_tries;
    // T57: the OptionalChainExprs being emitted, innermost last: the jumps of their `?.` over `none` (the Goto to patch
    // and the stack size there, the none on top).
    struct ChainJump
    {
        ikisize_t pc;
        ikisize_t stackSize;
    };
    std::vector<std::vector<ChainJump>> m_chains;
    // T44e: the `range(...)` call of the `for` loop being compiled, whose code leaves its operands (their slot) instead
    // of a list.
    const Expr* m_rangeLoop = nullptr;
    std::optional<ikisize_t> m_rangeOperands;
    // T39: the typed instructions. The family of a binary operation of two ints (BinaryInt) or two reals (BinaryReal)
    // with an operator they have, else none (Binary).
    [[nodiscard]] std::optional<::ikizama::core::common::OpCode> typedBinary(const BinaryExpr& expr) const;
    // T39: the condition of an `if` or a loop: a comparison of two numbers leaves its operands for JumpIfNotInt /
    // JumpIfNotReal (m_fusedCondition, m_conditionJump), written by writeConditionJump() in place of GotoIfFalse, which
    // pops the condition (or the operands); its target is set by landConditionJump().
    void compileCondition(const std::shared_ptr<Expr>& condition);
    [[nodiscard]] ikisize_t writeConditionJump();
    void landConditionJump(ikisize_t pc);
    const Expr* m_fusedCondition = nullptr;
    std::optional<std::pair<::ikizama::core::common::OpCode, ::ikizama::core::common::OpBinaryOperatorType>>
        m_conditionJump;
    // T39: an expression whose value is not used (an expression statement, the increment of a `for`): an assignment to
    // a local is LocalVariableStore, or IncrementLocal for `i = i + k` / `i -= k` (m_discardedAssignment, done when
    // m_assignmentDiscarded), else the value is popped.
    void compileDiscarded(const std::shared_ptr<Expr>& expr);
    [[nodiscard]] std::optional<ikisize_t> incrementAmount(const AssignmentExpr& expr, ikisize_t slot);
    const Expr* m_discardedAssignment = nullptr;
    bool m_assignmentDiscarded = false;
    // T42: the value on top of the stack is returned from the function, through the finally blocks around (each one
    // then goes on with the return); the TryEnd of the handlers around. what: `return` or `?`, for E0404.
    void emitReturn(ikisize_t line, const std::string& what, const ::ikizama::core::common::Span& at);
    // T42: break/continue to the loop with this index, through the finally blocks around it (its StackPop and jump).
    void emitLoopExit(std::size_t loopIndex, bool isBreak, ikisize_t line, const ::ikizama::core::common::Span& at);
    // T42: the body of a `try` with a catch (the catch included); its finally (if any) is compiled around it.
    void compileTryCatch(const TryStmt& stmt);
    // T42: the code of body() with the code of finallyBlock() after every way out of it (T43: also the `for` loops over a
    // generator, which close it).
    void compileWithFinally(ikisize_t line,
                            const ::ikizama::core::common::Span& span,
                            const std::shared_ptr<Token>& finallyKeyword,
                            const std::function<void()>& body,
                            const std::function<void()>& finallyBlock);
    // T43: `for (x in generator)`, in the scope of the loop: the generator in the slot `generator`, closed by every way
    // out of the loop.
    void compileForGenerator(const ForStmt& stmt, const ::ikizama::core::common::Type& type, ikisize_t generator);
    // T43: a function whose frame is a generator: a `yield` in its body and the return type `generator<T>`.
    [[nodiscard]] bool compilingGenerator() const;
    // T42: E0404, a way out of a finally block.
    void reportFinallyExit(const TryContext& block, const std::string& what, const ::ikizama::core::common::Span& at);
    // The scopes of the namespaces (T25), owned here for the compilation (the symbols refer to them weakly).
    std::vector<std::shared_ptr<Environment>> m_namespaceScopes;
    // The scope of each imported library (T27), shared by the modules that import it.
    std::map<const ::ikizama::core::common::NativeModule*, std::shared_ptr<Environment>> m_libraryScopes;
    // The classes of the program and of the imported libraries (T34a).
    ClassTable m_classes;
    // T31: the enums of the program.
    EnumTable m_enums;
    // T32: the narrowed types (ExpressionAnalyzer::Narrowings): a frame per statement that narrows; reset at each
    // function (a nested function never sees the narrowings of the enclosing one).
    ExpressionAnalyzer::Narrowings m_narrowings;
    // T32: the names assigned inside functions that do not declare them (never narrowed).
    std::set<::ikizama::core::common::RawString> m_unstableNames;
    // U29: those of each module of a program, by the scope of the module.
    std::map<const Environment*, std::set<::ikizama::core::common::RawString>> m_moduleUnstableNames;
    // T34b.
    Deprecations m_deprecations;
    // T78a: the attributes of the native modules imported by the file being checked (checkAttributes()), and the valid
    // ones written before the declarations, by the token of their name (for the exports).
    ModuleAttributes m_moduleAttributes;
    std::map<const Token*, std::vector<::ikizama::core::common::Function::Attribute>> m_moduleAttributeValues;
    // T30: the type aliases. The ones of the top level and of the namespaces are symbols from the start (hoisted); the
    // ones of a block are visible to the types of the block through m_blockAliases while resolveTypes() walks it, and
    // become symbols when the block is compiled.
    using BlockAliases = std::map<::ikizama::core::common::RawString, const TypeAliasStmt*>;
    struct AliasInfo
    {
        enum class State {
            Pending,
            Resolving,
            Done
        };
        // Where its type is resolved: the scope of the declaration, and the aliases of the enclosing blocks.
        std::shared_ptr<Environment> scope;
        std::vector<BlockAliases> blockAliases;
        State state = State::Pending;
        bool cyclic = false;
        std::optional<::ikizama::core::common::Type> type;
        // An alias of a block: the names in the types that use it (recorded in the semantic model with the symbol).
        std::vector<std::shared_ptr<Token>> uses;
        // Its symbol, which gets the type once resolved (for the tools).
        Symbol* symbol = nullptr;
        // Declared by flattenNamespaces() (top level, namespace), not by the compilation of its block.
        bool hoisted = false;
        // T33: the generic functions around it (their type parameters are visible to its type).
        std::vector<const FunDeclarationStmt*> genericFunctions;
    };
    std::map<const TypeAliasStmt*, AliasInfo> m_aliases;
    std::vector<BlockAliases> m_blockAliases;
    // T33: the generic functions around the types that resolveTypes() resolves (their type parameters are visible to
    // them; while compiling, the type parameters are symbols of the scope of the function), and a counter that makes the
    // unique names of the type parameters.
    std::vector<const FunDeclarationStmt*> m_genericFunctions;
    std::size_t m_typeParameterCount = 0;
    // T35: the types of a static member are being resolved (the type parameters of its class are not visible, E0347).
    bool m_staticMemberTypes = false;
    // T35: the constraints of the type arguments of the classes are checked after resolveConstraints(): until then
    // (the bases of the classes) the types to check wait here.
    struct PendingTypeArguments
    {
        ::ikizama::core::common::Type type;
        ::ikizama::core::common::Span span;
    };
    bool m_deferTypeArgumentChecks = false;
    std::vector<PendingTypeArguments> m_pendingTypeArguments;
    // The functions of the methods made by flattenClass(): the symbols and the ClassTable refer to them.
    std::vector<std::shared_ptr<FunDeclarationStmt>> m_generatedMethods;
    // T61: the static members of the classes, by the token of their name (set on their symbols by define()).
    struct StaticMember
    {
        ::ikizama::core::common::RawString classId;
        ::ikizama::core::common::Function::Visibility visibility;
    };
    std::map<const Token*, StaticMember> m_staticMembers;
    // T34: the nodes made by the compiler for the calls of `super.init()` it adds (kept alive here).
    std::vector<std::shared_ptr<Stmt>> m_generatedStatements;
    // T34: the class objects created before each statement of the top level (by index), and the symbols of the
    // compiled libraries whose types name their classes (canonicalType() once the ancestors are known).
    std::map<std::size_t, std::vector<const ClassInfo*>> m_classObjects;
    std::vector<Symbol*> m_libraryTypedSymbols;
    // T28: the library being compiled (empty for a program), the scope of each imported compiled library (by name)
    // and where their dependencies are found.
    ::ikizama::core::common::RawString m_libraryName;
    std::map<::ikizama::core::common::RawString, std::shared_ptr<Environment>> m_compiledScopes;
    const ::ikizama::core::common::LibraryLoader* m_libraryLoader = nullptr;
    const ::ikizama::core::common::NativeRegistry* m_natives = nullptr;
    const std::vector<::ikizama::core::common::SourceFile>* m_sources = nullptr;
    const Documentation* m_documentation = nullptr;
    // T44f: the `#[test]` functions, by the token of their name (checked by checkTests(), listed in the layout), and
    // the depth of the functions and classes around the statements whose attributes are checked.
    struct TestFunction
    {
        const FunDeclarationStmt* declaration = nullptr;
        // Given to the attribute, else empty.
        std::string name;
    };
    std::map<const Token*, TestFunction> m_tests;
    int m_attributeNesting = 0;
    SemanticRecorder* m_recorder = nullptr;
    bool m_tolerant = false;
    const std::atomic<bool>* m_cancel = nullptr;
};

} // namespace compiler
} // namespace core
} // namespace ikizama

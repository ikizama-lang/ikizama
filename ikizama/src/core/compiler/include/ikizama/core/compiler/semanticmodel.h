#pragma once

#include <ikizama/core/compiler/attributes.h>

#include <ikizama/core/common/opcode.h>
#include <ikizama/core/compiler/collectionmethod.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/types.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// T50: what the compiler knows of a program, for the tools (the language server of T51): the symbols, where they are
// declared and used, the scopes with their range in the source, the type of the expressions, the member accesses and
// the calls. Produced by a compilation with CompilationOptions::semanticModel, also when the program has errors: then
// the model covers the statements that the parser could keep (see Parser).
//
// Positions are offsets in UTF-16 code units of the source files (Span, like LSP); the queries take a file id (the
// index in sources()) and an offset. The model is plain data: it does not refer to the syntax tree or to the compiler.
class SemanticModel
{
public:
    using SymbolId = std::size_t;
    using ScopeId = std::size_t;

    // U35: an attribute of a native module written before a declaration (Function::Attribute): its name with the module
    // of its definition (`ui::palette`) and its arguments by parameter name, as written.
    struct Attribute
    {
        std::string name;
        std::vector<std::pair<std::string, std::string>> arguments;

        // The argument given to a parameter, nullptr when not given.
        [[nodiscard]] const std::string* argument(const std::string& parameter) const;
    };

    // U35 (DU15): how the tools show a property: the PropertyMetadata of a property of the host, or the attribute of
    // the module of the components that gives it to the property of a component (NativeComponents::metadata).
    struct PropertyMetadata
    {
        std::string group;
        std::string editor;
        // The value of a new instance as a literal (`0.0`, `"OK"`, `true`), empty when not known.
        std::string defaultValue;
        std::optional<double> minimum;
        std::optional<double> maximum;
        std::optional<double> step;
    };

    // U35 (DU15): how the palette of the visual editor shows a component (the attribute NativeComponents::palette).
    struct PaletteEntry
    {
        std::string category;
        std::string icon;
    };

    struct Parameter
    {
        // Empty when not known (function values).
        std::string name;
        ::ikizama::core::common::Type type;
        // T63: its default value as written (`"hi"`; `...` for a function of a compiled library), empty without one.
        std::string defaultValue;

        // `name : type = value`.
        [[nodiscard]] std::string label() const;
    };

    // The signature of a function that can be called at a point.
    struct Signature
    {
        // The name of the function (`area`, `Point`, `push`), empty for an expression.
        std::string name;
        std::vector<Parameter> parameters;
        ::ikizama::core::common::Type returnType;
        std::string documentation;

        // `area(w : real, h : real) : real`.
        [[nodiscard]] std::string label() const;
    };

    struct SymbolInfo
    {
        enum class Kind {
            Variable,
            Constant,
            Parameter,
            Function,
            // A method of a class (its type has no `this`).
            Method,
            Field,
            Class,
            Namespace,
            // The name of an imported module (`import "geo.iki";`): its members are the exported ones.
            Module,
            // The name of an imported library (`import io;`, native or compiled).
            Library,
            // A function of a native library, with its overloads.
            NativeFunction,
            // A name given by `use` (target: the symbol it names).
            Alias,
            // T30: `typename Name = type;` (type: the type it names).
            TypeAlias,
            // T31: an enum (type: the enum; members: its values and functions).
            Enum,
            // The label of a loop (`@outer`).
            Label,
            // T33: a type parameter of a generic function (type: the parameter, with its constraint).
            TypeParameter,
            // U19: the members of a component (a class with `component`): a property (type: the one of its value), a
            // signal (type: the function that emits it), an object of its tree, named by its `id` (type: its class).
            Property,
            Signal,
            Object
        };

        SymbolId id = 0;
        Kind kind = Kind::Variable;
        // The name as declared (`area`), and with its namespaces and class (`geo::area`, `Point::x`, `io::println`).
        std::string name;
        std::string qualifiedName;
        // Empty when not known (a declaration with an error) and for the names that are not values (namespaces, ...).
        // Methods: without `this`. Classes: the type of their instances.
        std::optional<::ikizama::core::common::Type> type;
        // NativeFunction: the type of each overload.
        std::vector<::ikizama::core::common::Type> overloads;
        // The name in the source. Empty for the names of the libraries and for the names that the compiler makes up
        // (`this`, the generated `init`); a module: the import.
        std::optional<::ikizama::core::common::Span> declaration;
        // The library that declares it (native or compiled, `io`), empty for the names of the program.
        std::string library;
        // The comments of the declaration (Parser::documentation()).
        std::string documentation;
        // T34b: `deprecated since 1.2: use area` for a deprecated declaration, empty otherwise.
        std::string deprecation;
        // T67: the arguments of its `#[deprecated]` attribute.
        std::string deprecationNote;
        std::string deprecationSince;
        // Functions and methods: the names of the parameters (without `this`).
        std::vector<std::string> parameters;
        // T67: how it is called, with the names and the default values of the parameters: one for a function, a method and
        // a variant with data, one per overload of a NativeFunction, the `init` of a class (none for a class of the host
        // that a program cannot make).
        std::vector<Signature> signatures;
        // T67: a constant known by the compiler, as a literal of the language (`3.14`, `"a"`; a value of an enum: its int).
        std::string value;
        bool exported = false;
        bool isMutable = false;
        // T61: a static member of a class (`Point::origin`), and whether it is public.
        bool isStatic = false;
        bool isPublic = true;
        // T67: ... or only for the classes that extend it.
        bool isProtected = false;
        // T51: a variable or constant declared without a type (`var x = 1;`, the variables of a `for-in`).
        bool inferred = false;
        // Namespaces, modules, libraries and classes: the scope of their members.
        std::optional<ScopeId> members;
        // The namespace or class that declares it.
        std::optional<SymbolId> container;
        // Alias: the symbol it names (followed through other aliases).
        std::optional<SymbolId> target;
        // Module: the source file of the module.
        std::optional<int32_t> moduleFile;
        // U19: a class that is a component; whether the class can be an object of the tree of a component (a component, an
        // item of the host). A class: its base class as written in the messages (`ui::Window`, empty without one).
        bool component = false;
        std::string base;
        bool treeObject = false;
        // T67: a class: whether it is abstract, the constraints of its `#[derive(...)]` and `#[implements(...)]`.
        bool isAbstract = false;
        // ... a class of the host: without signatures, a program cannot make its instances.
        bool isHost = false;
        std::vector<std::string> derives;
        std::vector<std::string> implements;
        // U35: the attributes of the native modules written before its declaration (also in a compiled library); a
        // class in the palette.
        std::vector<Attribute> attributes;
        std::optional<PaletteEntry> palette;
    };

    struct ScopeInfo
    {
        enum class Kind {
            // The top level of a file (or of a module).
            File,
            Namespace,
            // The members of a class (fields and methods): reached through an instance, never visible by name.
            Class,
            // U19: the members of a component: visible by their names in the whole component (its range).
            Component,
            // The members of an imported library.
            Library,
            // The parameters and the body of a function.
            Function,
            // A block, the scope of a loop.
            Block
        };

        ScopeId id = 0;
        Kind kind = Kind::Block;
        // The enclosing scope (empty for the outermost one).
        std::optional<ScopeId> parent;
        // Where its names are visible (several ranges for a namespace opened more than once); empty for the scopes
        // reached only through a name (classes, libraries).
        std::vector<::ikizama::core::common::Span> ranges;
        // The symbols declared in it, in order of declaration.
        std::vector<SymbolId> symbols;
    };

    // A name in the source and the symbol it is.
    struct Occurrence
    {
        enum class Role {
            Declaration,
            Read,
            Write
        };
        // U19: how the name is written: as it is, or as a handler of a component (`onOpened` for the signal `opened`,
        // `onTitleChanged` for the property `title`).
        enum class Spelling {
            Name,
            Handler,
            ChangeHandler
        };

        ::ikizama::core::common::Span span;
        SymbolId symbol = 0;
        Role role = Role::Read;
        Spelling spelling = Spelling::Name;

        // The name of the symbol as this occurrence writes it.
        [[nodiscard]] std::string written(const std::string& name) const;
    };

    // A name visible at a point: the symbol of an alias is its target (name is the alias).
    struct VisibleSymbol
    {
        std::string name;
        SymbolId symbol = 0;
    };

    // A field or a method of a type (classes, lists, maps).
    struct Member
    {
        enum class Kind {
            Field,
            Method,
            // T78a: a property of a class of the host (read and written like a field). U19: also of a component.
            Property,
            // U19: a signal of a component (type: the function that emits it).
            Signal
        };

        std::string name;
        Kind kind = Kind::Field;
        // T78a: a read-only property.
        bool isReadOnly = false;
        // Methods: the function type without `this`. Empty for a member with an error in its type.
        std::optional<::ikizama::core::common::Type> type;
        // The symbol of the member, when it has one (the members of the classes of the program and of the compiled
        // libraries; not the methods of the classes of the host and of lists and maps).
        std::optional<SymbolId> symbol;
        std::vector<std::string> parameters;
        std::string documentation;
        // T34: only public members are proposed after an expression other than `this` and `super`.
        bool isPublic = true;
        // T67: the default values of the last parameters, as Parameter::defaultValue (empty: none has one).
        std::vector<std::string> defaults;
        // T67: a member of a class: the name of the class that declares it (for a method, that implements it), and what
        // its declaration says. Derived: generated by `#[derive(...)]`.
        std::string owner;
        // The name in its declaration, for one without a symbol (an abstract method of the program).
        std::optional<::ikizama::core::common::Span> declaration;
        bool isProtected = false;
        bool isConst = false;
        bool isAbstract = false;
        bool isOverride = false;
        bool isDerived = false;
        std::string deprecation;
        // U35: a property with what the tools know of it.
        std::optional<PropertyMetadata> metadata;
    };

    struct SignatureHelp
    {
        // One per overload of a native function, else one.
        std::vector<Signature> signatures;
        std::size_t activeSignature = 0;
        // The argument where the point is (may be past the last parameter).
        std::size_t activeParameter = 0;
    };

    // The structure of a file: its declarations, nested (namespaces, classes, functions).
    struct DocumentSymbol
    {
        std::string name;
        SymbolInfo::Kind kind = SymbolInfo::Kind::Variable;
        // The type, when known.
        std::string detail;
        // The whole declaration, and its name.
        ::ikizama::core::common::Span range;
        ::ikizama::core::common::Span selection;
        std::vector<DocumentSymbol> children;
    };

    // What the builder records (see SemanticRecorder).
    struct ExpressionType
    {
        ::ikizama::core::common::Span span;
        ::ikizama::core::common::Type type;
        // T89: the decimal value of an int literal written in another way (`0xff`, `1_000`); else empty.
        std::string value;
    };

    struct MemberAccess
    {
        // From the end of the object to the end of the name: `p.x`, `p .x`, `p.` (a missing name).
        ::ikizama::core::common::Span site;
        ::ikizama::core::common::Type objectType;
        // The name and where it is written. U19: also without an object, in the tree of a component (`width: 100.0;`,
        // a handler: `onWidthChanged` is the member `width`).
        std::string name;
        ::ikizama::core::common::Span nameSpan;
    };

    struct Call
    {
        // The whole call; the end of the callee (the `(` follows).
        ::ikizama::core::common::Span span;
        int32_t calleeEnd = 0;
        // False when the `)` is missing (code being typed).
        bool closed = true;
        std::vector<Signature> signatures;
        std::size_t activeSignature = 0;
    };

    // U19: the tree of a component (gui/docs/ikui.md), for the completion and for the tools that change the file (DU15):
    // every object with its members and where each of them is written, in source order, also in an incomplete file.
    struct TreeMember
    {
        enum class Kind {
            // `id: name;` (name: the name).
            Id,
            // `width: 100.0;`, `anchors.fill: parent;` (name: `anchors.fill`; value: its value).
            Property,
            // `onClicked { ... }` (value: its body).
            Handler,
            // A child (object).
            Object,
            // `for (x in items) ...` (value: what it repeats; one block), `if (a) ... elif (b) ... else ...` (a block for
            // each branch).
            Repeat,
            Condition,
            // `property`, `signal`, a field or a function of the component (name: its name; value: the one of a property
            // or of a field).
            Declaration,
            // U15: `behavior opacity: ui::Ease(150);` (name: the property, `opacity`; value: the motion).
            Behavior,
            // U16: `states { ... }`, `transitions { ... }`: a block for each one, whose members are properties (the value
            // in the state, the motion in the transition).
            States,
            Transitions
        };

        // The objects of a repeater or of a branch of a condition; U16: a state, a transition.
        struct Block
        {
            // U16: the name of the state, or the states of the transition (`* -> pressed`).
            std::string name;
            ::ikizama::core::common::Span nameSpan;
            // The condition of the branch (not the one of a repeater or of `else`).
            std::optional<::ikizama::core::common::Span> condition;
            ::ikizama::core::common::Span range;
            bool braces = false;
            std::vector<TreeMember> members;
        };

        Kind kind = Kind::Property;
        std::string name;
        // From the first to the last character (its `;`, its `}`).
        ::ikizama::core::common::Span range;
        ::ikizama::core::common::Span nameSpan;
        std::optional<::ikizama::core::common::Span> value;
        // A property: a literal value (the tools change it in a form), not an expression.
        bool isLiteral = false;
        // The index of the child in ComponentTree::objects.
        std::size_t object = 0;
        std::vector<Block> blocks;
    };

    struct TreeObject
    {
        // Its class as written (`ui::Text`; for the component itself its base class, with an empty span without one),
        // and as a type when it is known.
        std::string className;
        ::ikizama::core::common::Span classSpan;
        std::optional<::ikizama::core::common::Type> type;
        // The name given by `id`, empty without one.
        std::string id;
        // U35: where it is in the component, its key for the tools (componentObjectPaths(): `Main/Column/Text#2`).
        std::string path;
        ::ikizama::core::common::Span range;
        // Between its braces, where its members go; up to the end of what is around it while the `}` is missing.
        ::ikizama::core::common::Span body;
        bool closed = true;
        // The object around it (through the repeaters and the conditions); empty for the component.
        std::optional<std::size_t> parent;
        std::vector<TreeMember> members;
    };

    struct ComponentTree
    {
        std::string name;
        ::ikizama::core::common::Span nameSpan;
        ::ikizama::core::common::Span range;
        std::optional<SymbolId> symbol;
        // The component itself first, then its objects in source order.
        std::vector<TreeObject> objects;

        // U16: the object with the `id`, nullptr when none.
        [[nodiscard]] const TreeObject* objectNamed(const std::string& id) const;
    };

    // U19: where a member of an object can be written.
    struct TreePosition
    {
        const ComponentTree* component = nullptr;
        // The object whose member it is (in component->objects).
        std::size_t object = 0;
        // What is written of it: the groups (`anchors` of `anchors.fi`) and the start of the name (`fi`).
        std::vector<std::string> groups;
        std::string prefix;
        // Only an object can be there: after `for (...)`, `if (...)` and `else`, in their braces, after `ui::`.
        bool objectsOnly = false;
        // U15: after `behavior`: a property it animates. U16: also in a transition.
        bool behavior = false;
        // U16: in a state or in a transition: a property of the object, or first the name of another object of the tree
        // (`label.color`); the ones given already there.
        bool inState = false;
        std::vector<std::string> given;
        // U16: where the name of a state goes: a new one in `states`, in `transitions` (behavior) one of the object.
        bool stateName = false;
        std::vector<std::string> states;
    };

    struct ClassMembers
    {
        ::ikizama::core::common::Type type;
        std::vector<Member> members;
        // T35: the type parameters of a generic class, which the types of the members use (also the inherited ones):
        // replaced by the type arguments of the type whose members are asked.
        std::vector<::ikizama::core::common::Type> typeParameters;
    };

    explicit SemanticModel(std::vector<::ikizama::core::common::SourceFile> sources);

    [[nodiscard]] const std::vector<::ikizama::core::common::SourceFile>& sources() const
    {
        return m_sources;
    }

    [[nodiscard]] const std::vector<SymbolInfo>& symbols() const
    {
        return m_symbols;
    }

    [[nodiscard]] const SymbolInfo& symbol(SymbolId id) const
    {
        return m_symbols.at(id);
    }

    [[nodiscard]] const std::vector<ScopeInfo>& scopes() const
    {
        return m_scopes;
    }

    // Every occurrence of every symbol (declarations included), by file and position.
    [[nodiscard]] const std::vector<Occurrence>& occurrences() const
    {
        return m_occurrences;
    }

    // A bug of the compiler met while building the model (the model is then partial); empty when there was none.
    [[nodiscard]] const std::string& internalError() const
    {
        return m_internalError;
    }

    // --- Queries ---

    // The occurrence of a symbol at the offset (the cursor on a name or right after it); the innermost one.
    [[nodiscard]] std::optional<Occurrence> symbolAt(int32_t fileId, int32_t offset) const;
    // Where the symbol at the offset is declared: its name, or the beginning of the file of a module. Empty for the
    // names without a declaration in the source (libraries).
    [[nodiscard]] std::optional<::ikizama::core::common::Span> definition(int32_t fileId, int32_t offset) const;
    // Every occurrence of a symbol, its declaration included, in order of file and position.
    [[nodiscard]] std::vector<Occurrence> references(SymbolId symbol) const;
    // The names that can be written at the offset, the innermost first (a name shadows the outer ones with the same
    // name); the variables declared later in the same scope are not visible. After `a::` or `a::b::` (and a part of a
    // name), the members of that namespace, module or library (only the exported ones of a module), or nothing when
    // the name is not one.
    [[nodiscard]] std::vector<VisibleSymbol> visibleSymbolsAt(int32_t fileId, int32_t offset) const;
    // After `expression.` (and a part of a name): the members of the type of the expression. Empty optional when the
    // offset is not after a `.`; an empty list when the type has no members or is not known.
    [[nodiscard]] std::optional<std::vector<Member>> membersAt(int32_t fileId, int32_t offset) const;
    // The members of a type.
    [[nodiscard]] std::vector<Member> membersOf(const ::ikizama::core::common::Type& type) const;
    // T78a: the member named at the offset (`p.x` with the offset in `x`), when the type of the object is known.
    [[nodiscard]] std::optional<Member> memberAt(int32_t fileId, int32_t offset) const;
    // The type of the innermost expression around the offset.
    [[nodiscard]] std::optional<::ikizama::core::common::Type> typeAt(int32_t fileId, int32_t offset) const;
    // T67: ... and the expression.
    [[nodiscard]] const ExpressionType* expressionAt(int32_t fileId, int32_t offset) const;
    // T89: the decimal value of the int literal at the offset, when it is written in another way; else empty.
    [[nodiscard]] std::string literalValueAt(int32_t fileId, int32_t offset) const;
    // The function called by the innermost call whose arguments contain the offset.
    [[nodiscard]] std::optional<SignatureHelp> signatureAt(int32_t fileId, int32_t offset) const;
    // The declarations of a file, nested.
    [[nodiscard]] std::vector<DocumentSymbol> documentSymbols(int32_t fileId) const;
    // U19: the components of a file, in source order.
    [[nodiscard]] std::vector<const ComponentTree*> components(int32_t fileId) const;
    // U19: the member of an object of a component that can be written at the offset; empty inside a value, a handler, a
    // function, and outside the components.
    [[nodiscard]] std::optional<TreePosition> treePositionAt(int32_t fileId, int32_t offset) const;
    // U19: the property given its value at the offset (`color: |`): the type of its value, when it is known.
    [[nodiscard]] std::optional<::ikizama::core::common::Type> assignedTypeAt(int32_t fileId, int32_t offset) const;
    // U19: whether the offset is in the tree of a component, where `self` and `parent` are objects.
    [[nodiscard]] bool insideTree(int32_t fileId, int32_t offset) const;
    // T34b: the name of an attribute (`deprecated` in `#[deprecated]`) at the offset.
    struct AttributeName
    {
        ::ikizama::core::common::Span span;
        std::string name;
        // T78a: the description of an attribute of a native module (the ones of the language are in attributes.h).
        std::optional<std::string> description;
    };
    [[nodiscard]] std::optional<AttributeName> attributeAt(int32_t fileId, int32_t offset) const;
    // T78a: the attributes that can be written in a file: the ones of the language (attributes.h), then the ones of the
    // native modules it imports, by their names as written there (`ui::preview`); the definition of one, or nullptr.
    // U15: a behavior animates a property of the type: a number, or a value of one of the classes of the module of the
    // items (`ui::Color`), given by setAnimatedClasses().
    [[nodiscard]] bool isAnimated(const ::ikizama::core::common::Type& type) const;
    void setAnimatedClasses(std::vector<std::string> classes)
    {
        m_animatedClasses = std::move(classes);
    }
    [[nodiscard]] std::vector<std::pair<std::string, const AttributeDefinition*>> attributesOf(int32_t fileId) const;
    [[nodiscard]] const AttributeDefinition* findAttribute(int32_t fileId, const std::string& name) const;

    // The symbol an alias names (the symbol itself for the other kinds).
    [[nodiscard]] const SymbolInfo& resolve(const SymbolInfo& symbol) const;
    // The innermost scope with a range around the offset (the scope of the file when there is no other).
    [[nodiscard]] std::optional<ScopeId> scopeAt(int32_t fileId, int32_t offset) const;

    // Offsets and LSP positions (0-based line, column in UTF-16 code units); positions out of range are clamped.
    [[nodiscard]] int32_t offsetOf(int32_t fileId, int32_t line, int32_t column) const;
    [[nodiscard]] std::pair<int32_t, int32_t> positionOf(int32_t fileId, int32_t offset) const;

    // --- Building (SemanticRecorder) ---

    SymbolInfo& addSymbol(SymbolInfo symbol);
    ScopeInfo& addScope(ScopeInfo scope);
    [[nodiscard]] SymbolInfo& mutableSymbol(SymbolId id)
    {
        return m_symbols.at(id);
    }
    [[nodiscard]] ScopeInfo& mutableScope(ScopeId id)
    {
        return m_scopes.at(id);
    }
    void addOccurrence(const Occurrence& occurrence);
    void addExpression(ExpressionType expression);
    void addMemberAccess(MemberAccess access);
    void addCall(Call call);
    void addClass(const std::string& id, ClassMembers members);
    // T64: the layout of an enum with data, kept alive with the model (the types of the enum refer to it weakly).
    void keepLayout(std::shared_ptr<const ::ikizama::core::common::SumLayout> layout)
    {
        m_layouts.push_back(std::move(layout));
    }
    void addDocumentSymbols(int32_t fileId, std::vector<DocumentSymbol> symbols);
    void addComponent(ComponentTree component)
    {
        m_components.push_back(std::move(component));
    }
    // T61: whether the offset is inside the declaration whose name is at this span (from the document symbols).
    [[nodiscard]] bool insideDeclaration(const ::ikizama::core::common::Span& name,
                                         int32_t fileId,
                                         int32_t offset) const;
    void setModuleAttributes(int32_t fileId, ModuleAttributes attributes)
    {
        m_moduleAttributes[fileId] = std::move(attributes);
    }
    void addAttribute(AttributeName attribute)
    {
        m_attributes.push_back(std::move(attribute));
    }
    void setInternalError(std::string message);
    // Sorts the occurrences (after the last addOccurrence()).
    void finish();

private:
    [[nodiscard]] bool contains(const ::ikizama::core::common::Span& span, int32_t fileId, int32_t offset) const;
    // The text of a file between two offsets (UTF-8).
    [[nodiscard]] std::string text(int32_t fileId, int32_t start, int32_t end) const;
    [[nodiscard]] int32_t depth(ScopeId scope) const;

    std::vector<::ikizama::core::common::SourceFile> m_sources;
    std::vector<SymbolInfo> m_symbols;
    std::vector<ScopeInfo> m_scopes;
    std::vector<Occurrence> m_occurrences;
    std::vector<ExpressionType> m_expressions;
    std::vector<MemberAccess> m_memberAccesses;
    std::vector<Call> m_calls;
    std::vector<std::pair<std::string, ClassMembers>> m_classes;
    std::vector<std::shared_ptr<const ::ikizama::core::common::SumLayout>> m_layouts;
    std::vector<std::vector<DocumentSymbol>> m_documentSymbols;
    std::vector<ComponentTree> m_components;
    std::vector<AttributeName> m_attributes;
    std::map<int32_t, ModuleAttributes> m_moduleAttributes;
    std::vector<std::string> m_animatedClasses;
    std::string m_internalError;
};

// T35a: the methods of a list or a map type, with their types (shared by the analysis and the semantic model).
struct ContainerMethod
{
    const char* name;
    ::ikizama::core::common::ContainerOperation operation;
    ::ikizama::core::common::Type type;
    // T35: the names of the parameters (`items.insert(index: 0, value: x)`).
    std::vector<const char*> parameters = {};
    // T44e: written by the compiler (CollectionMethod in expr.h); the text of the default value of the parameters that
    // can be left out, the last ones (`slice(start, end = length())`).
    CollectionMethod collection = CollectionMethod::None;
    std::vector<const char*> defaults = {};
};
[[nodiscard]] std::vector<ContainerMethod> containerMethods(const ::ikizama::core::common::Type& container);

// T31: the methods of the values of an enum type: `toInt()`, `name()`, `toString()`.
struct EnumMethod
{
    const char* name;
    // The operation of the Enum instruction (T32b: `ToInt` for `toInt()`, which removes the tag of the enum).
    std::optional<::ikizama::core::common::EnumOperation> operation;
    ::ikizama::core::common::Type type;
};
[[nodiscard]] std::vector<EnumMethod> enumMethods(const ::ikizama::core::common::Type& type);

// T42: the fields of the `error` values: `message`, `code`, `trace` (strings).
struct ErrorField
{
    const char* name;
    ::ikizama::core::common::ErrorOperation operation;
};
[[nodiscard]] std::vector<ErrorField> errorFields();

} // namespace compiler
} // namespace core
} // namespace ikizama

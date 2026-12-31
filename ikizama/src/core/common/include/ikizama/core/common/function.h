#pragma once

#include <ikizama/core/common/chunk.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

class Function
{
public:
    enum class Type {
        Function,
        Script
    };

    struct UpvalueDesc
    {
        ikibool_t isLocal;
        ikisize_t index;
    };

    explicit Function(Type type,
                      const ::ikizama::core::common::RawString& name,
                      const ::ikizama::core::common::Type& returnType,
                      ikisize_t arity);

    [[nodiscard]] Type type() const;
    [[nodiscard]] const ::ikizama::core::common::RawString& name() const;
    [[nodiscard]] const ::ikizama::core::common::Chunk& chunk() const;
    [[nodiscard]] ::ikizama::core::common::Chunk& chunk();
    [[nodiscard]] const ::ikizama::core::common::Type& returnType() const;
    // T56: the return type of an anonymous function is known after its body (`(x) => x * 2`).
    void setReturnType(const ::ikizama::core::common::Type& type)
    {
        m_returnType = type;
    }
    [[nodiscard]] ikisize_t arity() const;
    [[nodiscard]] const std::vector<UpvalueDesc>& upvalues() const;
    [[nodiscard]] ikisize_t upvalueCount() const;

    // T53: name, the name of the variable captured, for the debugger (Function::DebugInfo::upvalueNames).
    ikisize_t addUpvalue(ikibool_t isLocal, ikisize_t index, const ::ikizama::core::common::RawString& name = {});

    // T38: the most values that the code of the function has on the stack of its frame at once (its parameters
    // included), computed by BytecodeVerifier; UNKNOWN_STACK_HEIGHT before the function is verified. The VM gives a
    // frame this room when it enters it (and verifies the code that it is given unverified). Atomic: functions may be
    // shared by VMs of different threads (T45), which may verify them at the same time.
    static constexpr ikisize_t UNKNOWN_STACK_HEIGHT = -1;
    [[nodiscard]] ikisize_t maxStackHeight() const
    {
        return m_maxStackHeight.load(std::memory_order_acquire);
    }
    void setMaxStackHeight(ikisize_t height) const
    {
        m_maxStackHeight.store(height, std::memory_order_release);
    }
    // T32a: the slot captured by an upvalue that captures a local, known after the function is compiled (a name of an
    // arm of a `match` expression, whose slot is known only when the code of the expression is written).
    void setUpvalueSlot(ikisize_t upvalue, ikisize_t index)
    {
        m_upvalues.at(static_cast<std::size_t>(upvalue)).index = index;
    }

    // T34b: `#[deprecated(note, since)]` of an exported name, of a class of a library or of one of its members
    // (empty strings when not written).
    struct Deprecation
    {
        ::ikizama::core::common::RawString note;
        ::ikizama::core::common::RawString since;
    };

    // T78a: an attribute of a native module written before a declaration (`#[ui::preview(width = 300)]`), kept with the
    // exports for the tools of the host: its name with the module of its definition (`ui::preview`, whatever the name of
    // the import) and its arguments by parameter name, as written (the text of a string, a name, a number, `true`).
    struct Attribute
    {
        ::ikizama::core::common::RawString name;
        std::vector<std::pair<::ikizama::core::common::RawString, ::ikizama::core::common::RawString>> arguments;
        [[nodiscard]] bool operator==(const Attribute& other) const = default;
    };

    // T63: a parameter of an exported function or of a method of a library, as the calls of the importers see it: its
    // name (for the named arguments) and whether it has a default value (computed by the function of the library).
    struct Parameter
    {
        ::ikizama::core::common::RawString name;
        bool hasDefault = false;
        [[nodiscard]] bool operator==(const Parameter& other) const = default;
    };

    // T34: who can use a member of a class.
    enum class Visibility : ikibyte_t {
        Public,
        Protected,
        Private
    };

    // T45: a name exported by the main file of a script (`export var`, `export fun`, members of an exported namespace,
    // with their qualified name): the slot of the top-level variable that holds it, for the host.
    struct Export
    {
        enum class Kind : ikibyte_t {
            Variable,
            Constant,
            Function,
            // T28: a method of a class of a library (only in the imports of a script, Imports::Symbol).
            Method,
            // T34: the class object of a class of a library (only in the imports, named by the unique name of the
            // class; its type is the class).
            Class
        };
        ::ikizama::core::common::RawString name;
        ikisize_t slot = 0;
        Kind kind = Kind::Variable;
        ::ikizama::core::common::Type type;
        // T34b.
        std::optional<Deprecation> deprecation;
        // T63: the parameters of a function (empty for the other kinds, and in a file before 4.4).
        std::vector<Parameter> parameters;
        // T61: a static member of a class (`Point::origin`, named by the exported name of its class), with its
        // visibility (public or protected: the private ones are not exported); empty for the other names (and in a
        // file before 4.8).
        std::optional<Visibility> staticVisibility;
        // T78a (4.19).
        std::vector<Attribute> attributes;
    };

    // Only for a script; sorted by name.
    [[nodiscard]] const std::vector<Export>& exports() const
    {
        return m_exports;
    }
    void setExports(std::vector<Export> exports)
    {
        m_exports = std::move(exports);
    }
    // The export with this name, or nullptr.
    [[nodiscard]] const Export* findExport(const ::ikizama::core::common::RawString& name) const
    {
        for (const auto& e : m_exports) {
            if (e.name == name) {
                return &e;
            }
        }

        return nullptr;
    }

    // T28: a class of a compiled library, as the programs that import the library see it.
    // U18 (4.25): what a field of the class of a component holds: the object of a property (its type is `ui::Property<T>`,
    // the members of the instances see a T) or of a signal, an object of its tree (an `id`). U21 (4.26): the object of
    // its tree that holds the objects written in an instance of the component (`#[container(content)]`).
    enum class ComponentField : std::uint8_t {
        None,
        Property,
        Signal,
        Object,
        Container
    };
    [[nodiscard]] static constexpr bool isTreeObject(ComponentField field)
    {
        return field == ComponentField::Object || field == ComponentField::Container;
    }

    struct ClassExport
    {
        struct Field
        {
            ::ikizama::core::common::RawString name;
            ::ikizama::core::common::Type type;
            // T34 (not compared: the layout is the names and the types).
            Visibility visibility = Visibility::Public;
            // T34b (not compared).
            std::optional<Deprecation> deprecation;
            // T61: a `const` field (not compared; false in a file before 4.8).
            bool isConst = false;
            // T78a (4.19, not compared).
            std::vector<Attribute> attributes;
            // U18 (4.25, not compared: its type tells it).
            ComponentField component = ComponentField::None;
            // U19 (4.27, not compared): the names of the values of a signal.
            std::vector<::ikizama::core::common::RawString> signalParameters = {};

            [[nodiscard]] bool operator==(const Field& other) const
            {
                return name == other.name && type == other.type;
            }
        };
        struct Method
        {
            ::ikizama::core::common::RawString name;
            // The top-level variable of the library that holds the function of the method (unused for an abstract
            // method).
            ikisize_t slot = 0;
            // With the instance as first parameter.
            ::ikizama::core::common::Type type;
            // T34.
            Visibility visibility = Visibility::Public;
            bool isAbstract = false;
            // T34b.
            std::optional<Deprecation> deprecation;
            // T63: the parameters after `this` (empty in a file before 4.4). A method that declares default values has
            // the hidden method `<name>#defaults` next to it (Compiler::flattenClass()).
            std::vector<Parameter> parameters;
            // T78a (4.19).
            std::vector<Attribute> attributes;
        };
        // The name under which the library exports it (`Point`, `shapes::Circle`); empty for a class that is not
        // exported (its instances can still reach the importers through the exported functions).
        ::ikizama::core::common::RawString name;
        // The unique name (Type::classId()): the name of the library first (`geo::Point`).
        ::ikizama::core::common::RawString id;
        // The name in the messages of the library itself (`Point`).
        ::ikizama::core::common::RawString shown;
        // T34: the unique name of its base class (empty without one), whether it is abstract, the top-level variable
        // of the library that holds its class object (none for an abstract class).
        ::ikizama::core::common::RawString base;
        bool isAbstract = false;
        ikisize_t classSlot = 0;
        // Its own fields (T34: the ones of the base classes come first in the instances).
        std::vector<Field> fields;
        // The methods declared in the class (T34: also the overrides; the others are inherited), `init` (the
        // constructor) included.
        std::vector<Method> methods;
        // T34b.
        std::optional<Deprecation> deprecation;
        // T34c (4.9): the constraints written in `#[derive(...)]` and `#[implements(...)]` (with `equatable` when
        // `ordered` or `key` needs it): bit 0 equatable, 1 ordered, 2 key, 3 printable.
        std::uint8_t derives = 0;
        std::uint8_t implements = 0;
        // T34d (4.10): the operators written in `#[implements(...)]`: bit 0 add, 1 subtract, 2 multiply, 3 divide, 4
        // remainder, 5 negate.
        std::uint8_t operators = 0;
        // T35 (4.11): the type parameters of a generic class (their ids are their names, with their constraints), and its
        // base class with its type arguments, written with them (`%geo::Box<'T>`; empty without a base).
        std::vector<::ikizama::core::common::Type> typeParameters;
        std::optional<::ikizama::core::common::Type> baseType;
        // T78a (4.19).
        std::vector<Attribute> attributes;
        // U18 (4.25): a component.
        bool isComponent = false;

        [[nodiscard]] const Method* findMethod(const ::ikizama::core::common::RawString& methodName) const
        {
            for (const auto& m : methods) {
                if (m.name == methodName) {
                    return &m;
                }
            }

            return nullptr;
        }
    };

    // T28: only for the script of a library: all its classes, sorted by unique name.
    [[nodiscard]] const std::vector<ClassExport>& classes() const
    {
        return m_classes;
    }
    void setClasses(std::vector<ClassExport> classes)
    {
        m_classes = std::move(classes);
    }
    [[nodiscard]] const ClassExport* findClass(const ::ikizama::core::common::RawString& id) const
    {
        for (const auto& c : m_classes) {
            if (c.id == id) {
                return &c;
            }
        }

        return nullptr;
    }

    // T28b (4.24): an enum of a compiled library, as the programs that import it see it: its values (an enum without
    // data) or its variants with the types of their fields (T64; T35: the type parameters of a generic enum named by
    // their names, `'T`).
    struct EnumExport
    {
        struct Member
        {
            ::ikizama::core::common::RawString name;
            // The int of a value (an enum without data).
            ikiint64_t value = 0;
            // A variant written by name (`Rect { width: real }`): the names of its fields; by position, empty names.
            bool named = false;
            std::vector<::ikizama::core::common::RawString> fieldNames;
            std::vector<::ikizama::core::common::Type> fieldTypes;
            // T34b.
            std::optional<Deprecation> deprecation;
        };
        // The name under which the library exports it (`Color`, `shapes::Kind`); empty for an enum that is not exported
        // (its values can still reach the importers through the exported functions).
        ::ikizama::core::common::RawString name;
        // The unique name (`%geo::Color`).
        ::ikizama::core::common::RawString id;
        bool hasData = false;
        std::vector<::ikizama::core::common::Type> typeParameters;
        // Its values or its variants, in the order of the declaration.
        std::vector<Member> members;
        std::optional<Deprecation> deprecation;

        // What the code of an importer assumes of the enum (Imports::Enum, compared when a program is linked): the
        // values with their ints, or the variants with their fields and the signatures of their types.
        [[nodiscard]] ::ikizama::core::common::RawString shape() const;
    };

    // T28b: only for the script of a library: all its enums, sorted by unique name.
    [[nodiscard]] const std::vector<EnumExport>& enums() const
    {
        return m_enums;
    }
    void setEnums(std::vector<EnumExport> enums)
    {
        m_enums = std::move(enums);
    }
    [[nodiscard]] const EnumExport* findEnum(const ::ikizama::core::common::RawString& id) const
    {
        for (const auto& e : m_enums) {
            if (e.id == id) {
                return &e;
            }
        }

        return nullptr;
    }

    // U19 (4.27): only for the script of a library: the comments that document what it exports, for the tools of the
    // programs that import it, by name: an export by its exported name (`area`), a class and an enum by their unique
    // names (`%geo::Point`), their members after a dot (`%geo::Point.x`).
    using Documentation = std::map<::ikizama::core::common::RawString, ::ikizama::core::common::RawString>;
    [[nodiscard]] const Documentation& documentation() const
    {
        return m_documentation;
    }
    void setDocumentation(Documentation documentation)
    {
        m_documentation = std::move(documentation);
    }

    // T28: what a script uses of the compiled libraries it imports. The imported names are the upvalues of the script:
    // upvalue i is symbols[i], bound when the program is linked to the libraries (by name and type: a library with
    // another version works as long as the names that the script uses are there with the same types).
    struct Imports
    {
        struct Library
        {
            ::ikizama::core::common::RawString name;
            // The version the script was compiled with (for the messages).
            ::ikizama::core::common::RawString version;
        };
        struct Symbol
        {
            // Index in libraries.
            std::uint32_t library = 0;
            // The exported name (`area`, `shapes::area`), or the unique name of the class and the method for a
            // method (`geo::Point::length`).
            ::ikizama::core::common::RawString name;
            Export::Kind kind = Export::Kind::Variable;
            ::ikizama::core::common::Type type;
        };
        // A class whose instances the script creates or whose fields it reads: the fields must be the same. T34: the
        // fields of the base classes included, and the table of the methods (their names and types, `this` first, in
        // the order of their indexes), which the script uses for the calls and its subclasses extend.
        struct Class
        {
            std::uint32_t library = 0;
            ::ikizama::core::common::RawString id;
            std::vector<ClassExport::Field> fields;
            std::vector<ClassExport::Field> methods;
        };
        // T28b: an enum whose values or variants the code of the script uses (folded ints, descriptors of the Enum and
        // Variant instructions, patterns): its shape (EnumExport::shape()) must be the same.
        struct Enum
        {
            std::uint32_t library = 0;
            ::ikizama::core::common::RawString id;
            ::ikizama::core::common::RawString shape;
        };
        std::vector<Library> libraries;
        std::vector<Symbol> symbols;
        std::vector<Class> classes;
        std::vector<Enum> enums;

        [[nodiscard]] bool empty() const
        {
            return libraries.empty();
        }
    };

    // T78a (4.19): what the script assumes of the native modules it imports, besides the functions (named by their
    // qualified name and type, Constant tag 6): the classes of the host that have base classes (T78b: or type
    // parameters), with their bases (an
    // instance of `ui::Rectangle` is used as a `ui::Item`), and the enums with their values (folded into the code). The
    // reader checks them against its NativeRegistry.
    struct HostTypes
    {
        struct Class
        {
            ::ikizama::core::common::RawString id;
            // The nearest first. T78b (4.20): as types, with their type arguments (`ui::ListModel<int>`; the signature
            // of a class without type arguments is its id, as in 4.19).
            std::vector<::ikizama::core::common::RawString> ancestors;
            // T78b (4.20): the type parameters of a generic class (`'T`, `'T:ordered`).
            std::vector<::ikizama::core::common::RawString> typeParameters;
        };
        struct Enum
        {
            ::ikizama::core::common::RawString id;
            std::vector<std::pair<::ikizama::core::common::RawString, ikiint64_t>> members;
        };
        std::vector<Class> classes;
        std::vector<Enum> enums;
    };
    // Only for a script.
    [[nodiscard]] const HostTypes& hostTypes() const
    {
        return m_hostTypes;
    }
    [[nodiscard]] HostTypes& hostTypes()
    {
        return m_hostTypes;
    }

    // Only for a script.
    [[nodiscard]] const Imports& imports() const
    {
        return m_imports;
    }
    [[nodiscard]] Imports& imports()
    {
        return m_imports;
    }

    // T53: what a debugger needs of a function, besides the lines and spans of its chunk (written in a .ikb file with
    // them, since 4.17; empty without debug information).
    struct DebugInfo
    {
        // A named slot of the frame (a parameter, a variable, a constant, a function declared in a block), alive from the
        // instruction at start (its value is there) to the one before end. Slots are reused: two locals with the same
        // slot never overlap.
        struct Local
        {
            ::ikizama::core::common::RawString name;
            ikisize_t slot = 0;
            ikisize_t start = 0;
            ikisize_t end = 0;
            ::ikizama::core::common::Type type;
        };
        // The first instruction of a statement (the innermost statement that starts there), where a debugger stops: the
        // line of the statement (0-based) and its source range.
        struct Statement
        {
            ikisize_t offset = 0;
            ikisize_t line = 0;
            ::ikizama::core::common::Span span;
        };
        // The identity of the function across two compilations of the same program (T53b): the ids of the enclosing
        // functions, then its own name (`<lambda>#2` for the second anonymous function of its enclosing function).
        ::ikizama::core::common::RawString id;
        // Sorted by start.
        std::vector<Local> locals;
        // The name of each upvalue (empty when unknown).
        std::vector<::ikizama::core::common::RawString> upvalueNames;
        // Offsets strictly increasing.
        std::vector<Statement> statements;
        // T53b: the name of the function where it is declared (the whole function when it has no name), for the
        // messages of Vm::reload(); written by the compiler, not in a .ikb file.
        std::optional<::ikizama::core::common::Span> declaration;
    };

    [[nodiscard]] const DebugInfo& debugInfo() const
    {
        return m_debugInfo;
    }
    [[nodiscard]] DebugInfo& debugInfo()
    {
        return m_debugInfo;
    }

    // T53b: what the top level of a script declares, as the compiler saw it (not written in a .ikb file): a program
    // compiled again is compared with it before its functions replace the running ones (Vm::reload()), because the
    // values that the program already made depend on it.
    struct Layout
    {
        // A top-level name with a slot of the script: a variable, a constant, a function, the object of a class. The
        // names have the prefix of their module (`$1::area`).
        struct Global
        {
            enum class Kind : ikibyte_t {
                Variable,
                Constant,
                Function,
                Class
            };
            ::ikizama::core::common::RawString name;
            ikisize_t slot = 0;
            Kind kind = Kind::Variable;
            ::ikizama::core::common::Type type;
            // Its name where it is declared (for the messages).
            std::optional<::ikizama::core::common::Span> span;
        };
        // An enum: its unique name and its values or variants with the types of their fields, as text.
        struct Enum
        {
            ::ikizama::core::common::RawString id;
            ::ikizama::core::common::RawString shape;
            std::optional<::ikizama::core::common::Span> span;
        };
        // Sorted by name.
        std::vector<Global> globals;
        // Every class of the program (also the ones that are not exported), as a library exports them; sorted by id.
        std::vector<ClassExport> classes;
        // The place of each class, by index in classes.
        std::vector<std::optional<::ikizama::core::common::Span>> classSpans;
        // Sorted by id.
        std::vector<Enum> enums;
        // T44f: a `#[test]` function of the main file: its global, the name of the test (the one given to the
        // attribute, else the name of the function) and the name of the function where it is declared.
        struct Test
        {
            ::ikizama::core::common::RawString global;
            std::string name;
            ::ikizama::core::common::Span span;
        };
        // In the order of their declarations.
        std::vector<Test> tests;
    };
    // Only for a script compiled from its sources (empty for a .ikb file).
    [[nodiscard]] const std::optional<Layout>& layout() const
    {
        return m_layout;
    }
    void setLayout(Layout layout)
    {
        m_layout = std::move(layout);
    }

    // T53b: the code of `replacement` (its chunk, its debug information, its upvalues and what a script declares)
    // becomes the code of this function, which keeps its identity: the closures, the classes and the host see the new
    // code from their next call. Returns a function with the code that this one had, whose buffers are the same (the
    // frames that run it keep their instruction pointers). replacement is left without code.
    [[nodiscard]] std::shared_ptr<Function> exchangeCode(Function& replacement);
    // T53b: the lines, spans and debug information of `replacement`, whose code is the same as this function's (the
    // positions moved): its instructions are not touched.
    void takePositions(Function& replacement);

private:
    Type m_type = Type::Script;
    ::ikizama::core::common::RawString m_name;
    ::ikizama::core::common::Chunk m_chunk;
    ::ikizama::core::common::Type m_returnType;
    ikisize_t m_arity;
    std::vector<UpvalueDesc> m_upvalues;
    std::vector<Export> m_exports;
    std::vector<ClassExport> m_classes;
    std::vector<EnumExport> m_enums;
    Imports m_imports;
    HostTypes m_hostTypes;
    Documentation m_documentation;
    DebugInfo m_debugInfo;
    std::optional<Layout> m_layout;
    // Computed from the code, not part of the function written in a file.
    mutable std::atomic<ikisize_t> m_maxStackHeight{UNKNOWN_STACK_HEIGHT};
};

} // namespace common
} // namespace core
} // namespace ikizama

#pragma once

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/enums.h>
#include <ikizama/core/common/hostreference.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/common/variant.h>

#include <cstdint>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// What a native function can do with the VM that calls it (T27). Implemented by the VM.
class NativeClass;
struct NativeEnum;
class Snapshots;
struct NativeFunction;

// T71: determinism.h.
class Determinism;

class NativeContext
{
public:
    virtual ~NativeContext() = default;

    // The output stream of the VM (the one of print/println).
    [[nodiscard]] virtual std::ostream& out() = 0;
    // T44b: the error stream of the VM (the one of io::eprint/io::eprintln). The VM gives its own (std::cerr by
    // default); this default is out().
    [[nodiscard]] virtual std::ostream& err()
    {
        return out();
    }
    // T44b: the input of the VM (the one of io::readLine/io::readAll), nullptr when the program has none (the input
    // ends at once). The VM gives its own (std::cin by default); this default has none.
    [[nodiscard]] virtual std::istream* in()
    {
        return nullptr;
    }
    // T44b: the arguments of the program (os::args()), without the name of the program. The VM gives its own
    // (VirtualMachine::setArguments()); this default has none.
    [[nodiscard]] virtual const std::vector<std::string>& arguments() const;
    // A string value allocated in the heap of the VM.
    [[nodiscard]] virtual Constant makeString(RawString value) = 0;
    // T65: a `bytes` value allocated in the heap of the VM (any byte).
    [[nodiscard]] virtual Constant makeBytes(RawString value) = 0;
    // An instance of a class of the host (T34a) allocated in the heap of the VM, with the data of the host. When the
    // instance is collected the VM releases its reference to the data (a custom deleter is the finalizer).
    [[nodiscard]] virtual Constant makeInstance(const NativeClass& klass, std::shared_ptr<void> data) = 0;
    // T44a: a `list<T>` allocated in the heap of the VM, with these elements (values of the type T of the signature).
    [[nodiscard]] virtual Constant makeList(std::vector<Constant> items) = 0;
    // T82: a `generator<T>` whose values come from a function of the host, called for one value at a time when the program
    // asks for it: it returns the next value (of the type T of the signature), nullopt at the end; it may throw a
    // NativeError, which stops the program and ends the generator. It is released when the generator ends or is
    // collected; the values of the scripts that it holds are not roots of the collector (TracedValue is not either: keep
    // data of the host only). The VM implements it; this default throws a NativeError (E0508).
    [[nodiscard]] virtual Constant makeGenerator(std::function<std::optional<Constant>(NativeContext&)> next);
    // T44d: a `map<K, V>` allocated in the heap of the VM, with these entries in order (keys of a key type, all
    // different). The VM implements it; this default throws a NativeError (E0508).
    [[nodiscard]] virtual Constant makeMap(std::vector<std::pair<Constant, Constant>> entries);
    // T44d: a value of an enum of the program (without data, described as the Enum instruction describes it), tagged
    // with its enum like the values the program makes. The VM implements it; this default returns the int.
    [[nodiscard]] virtual Constant makeEnumValue(const EnumDescriptor& descriptor, ikiint64_t value);
    // T44d: an instance of a class of the program, from its class object (a ClassObject: the value of the class in the
    // program), with the values of all its fields in their order and without running its `init` (`#[derive(json)]`).
    // The VM implements it; this default throws a NativeError (E0508).
    [[nodiscard]] virtual Constant makeObject(const Constant& classObject, std::vector<Constant> fields);
    // T65: an `error` value, the result of a function that can fail (`T | error`): its code (a code of the catalog,
    // docs/errors.md, like the runtime errors), its message and the stack trace of the call. The VM implements it;
    // this default throws a NativeError with the code and the message (a runtime error instead of a value).
    [[nodiscard]] virtual Constant makeError(const RawString& code, const RawString& message);
    // T78a: a value of an enum of a native module, which carries its enum (printed by its name, told apart in a union).
    // A native function that returns the enum itself can return the int: the compiler gives it its enum.
    [[nodiscard]] virtual Constant makeEnum(const NativeEnum& enumeration, ikiint64_t value);
    // T32b: a printable value (none, bool, int, real, string) as print writes it: the value of an enum (an int tagged
    // with its enum, e.g. an element of a `list<T>` given by a `list<Color>`) by its name, `Color::Red`.
    [[nodiscard]] virtual Variant printableValue(const Constant& value)
    {
        return Variant::fromConstant(value);
    }
    // T44h: the text of any value, for who looks for a mistake (`debug::inspect`): the strings as literals, the containers
    // with their elements, an instance by its `toString` or by its fields, `...` for a value inside itself. The VM
    // implements it; this default writes the basic types.
    [[nodiscard]] virtual RawString inspect(const Constant& value);
    // T44h: the stack trace of the call of the native function, as the `trace` of an `error` (T42): a line per frame,
    // `f (main.iki:3)`, innermost first, without the native function. The VM implements it; this default is empty.
    [[nodiscard]] virtual RawString stackTrace() const
    {
        return {};
    }
    // T44h: calls a function of the program (an argument of a function type) with arguments of the types of its
    // parameters. A runtime error of the function stops the program through the native function. The arguments and the
    // result are not roots of the collector. The value returned is of the type `result` (the one that the parameter of the
    // native function declares): a corrupted `.ikb` may return another one, which is refused here. The VM implements it;
    // this default throws a NativeError (E0508).
    virtual Constant callFunction(const Constant& function, std::span<const Constant> arguments, const Type& result);
    // T91: keeps values alive until the native function that runs returns (or gives its next value, for a generator), when
    // it needs them after code of the program that may take them out of where they were. The VM implements it.
    virtual void hold(std::span<const Constant> values)
    {
        std::ignore = values;
    }
    // T34c: whether a < b, two values of a type that is `ordered` (the VM calls the `compare` of the instances of a
    // class); a runtime error of `compare` goes through the native function.
    [[nodiscard]] virtual bool lessThan(const Constant& a, const Constant& b);
    // T78c: calls a method of an instance by its name (without the instance in the arguments, of the types of its
    // parameters), as a script calls it: on an instance of a class of the program that extends a class of the host, its
    // override of an overridable method (NativeClass::overridable()) or of one of its own methods, else the method of
    // the class of the host. A runtime error of the method stops the program through the native function. The VM
    // implements it; this default throws a NativeError (E0508).
    [[nodiscard]] virtual Constant callMethod(const Constant& instance,
                                              const RawString& name,
                                              std::span<const Constant> arguments);
    // T78c: what the function of `super.init(...)` of a class of the host (NativeClass::baseConstructor()) does: runs
    // its constructor for an instance of a class of the program that extends the class, whose makeInstance() of the
    // class gives the data to that instance and returns it. The VM implements it; this default throws a NativeError.
    virtual Constant constructBase(const NativeFunction& constructor,
                                   const Constant& instance,
                                   std::span<const Constant> arguments);
    // T79: the handles of the VM (TracedValue, WeakValue: their set() takes the context). The VM implements it; this
    // default throws a NativeError (E0508).
    [[nodiscard]] virtual HostReferences& hostReferences();
    // T69: the permissions of the program (permissions.h). The VM gives its own (VirtualMachine::setPermissions()); this
    // default grants nothing.
    [[nodiscard]] virtual const Permissions& permissions() const;
    // T44f: the snapshots of the tests (test::snapshot), given by the test runner; nullptr outside of it. The VM gives its
    // own (VirtualMachine::setSnapshots()); this default has none.
    [[nodiscard]] virtual Snapshots* snapshots()
    {
        return nullptr;
    }
    // T71: the state of a deterministic run, nullptr for an ordinary one: a function that would ask the system for the time,
    // the time zone, random numbers or something else that changes between two runs takes it from here instead. The VM
    // gives its own (VirtualMachine::setDeterministic()); this default has none.
    [[nodiscard]] virtual Determinism* determinism()
    {
        return nullptr;
    }
    // T44: called from time to time by a function that can work for long without calling the program (the search of a
    // regular expression): counts as many steps as given (Options::stepLimit, the time of a deterministic run) and stops the
    // program, by an exception to let through, at the step limit or when the host interrupts it. The VM implements it;
    // this default does nothing.
    virtual void countSteps(std::size_t)
    {
    }
    // T69: checks a permission that depends on the arguments (the path of a file), before the function does anything:
    // nullopt when it is granted, otherwise the `error` value E0518 to return (`T | error`), whose message names the
    // option that grants it. A function that touches several targets checks them all first (no partial access). A
    // function that cannot return an error throws NativeError("E0518", permission.deniedMessage()) instead.
    [[nodiscard]] std::optional<Constant> require(const Permission& permission);
};

// Thrown by a native function to stop the program with a runtime error: the VM reports it with the stack trace,
// with the native function as the innermost frame. code is a catalog code (docs/errors.md), e.g. "E0505".
class NativeError : public std::exception
{
public:
    NativeError(std::string code, std::string message) : m_code(std::move(code)), m_message(std::move(message))
    {
    }

    [[nodiscard]] const char* what() const noexcept override
    {
        return m_message.c_str();
    }

    [[nodiscard]] const std::string& code() const
    {
        return m_code;
    }

    [[nodiscard]] const std::string& message() const
    {
        return m_message;
    }

private:
    std::string m_code;
    std::string m_message;
};

// T44b: thrown by a native function (os::exit) to end the program at once with an exit code: the VM stops it with
// the runtime error E0519, which no `catch` handles and whose `finally` blocks do not run; the tools exit with the code
// (VirtualMachineException::exitCode(), embed: Error::Kind::Exit).
class ProgramExit : public std::exception
{
public:
    explicit ProgramExit(int code) : m_code(code)
    {
    }

    [[nodiscard]] const char* what() const noexcept override
    {
        return "the program exited";
    }

    [[nodiscard]] int code() const
    {
        return m_code;
    }

private:
    int m_code;
};

// The implementation of a native function: receives the arguments (as many as the parameters of its type, of those
// types: the compiler checks them) and returns the result (none for the functions that return `none`).
using NativeImplementation = std::function<Constant(NativeContext&, std::span<const Constant>)>;

// T79: the trace function of a class of the host (NativeClass::trace()): marks the values of the scripts that the data
// of an instance holds (its TracedValues) as alive while the instance is: `tracer(data.onClick)`.
using NativeTraceFunction = std::function<void(const void* data, Tracer& tracer)>;

// T63: a parameter of a native function: its name (for the named arguments, `strings::find(text, part, start: 2)`) and
// its default value, a constant (none, bool, int, real or string) of the type of the parameter that the compiler passes
// when the argument is left out. The parameters with a default value come after the other ones.
struct NativeParameter
{
    NativeParameter(RawString name) : name(std::move(name))
    {
    }
    NativeParameter(const char* name) : name(name)
    {
    }
    NativeParameter(RawString name, Variant defaultValue) : name(std::move(name)), defaultValue(std::move(defaultValue))
    {
    }

    RawString name;
    std::optional<Variant> defaultValue;
    // U05: the path of a resource (an image of the GUI): a string literal given to it is relative to the file where it
    // is written, so the compiler makes it relative to the folder of the program (resourcePath()). A property is one
    // when its editor is "file" (PropertyMetadata).
    bool resource = false;
    // T44: a regular expression: the compiler checks the pattern given to it when it knows its text (E0352).
    bool regex = false;
};

// U05: a path of a resource written in a file, made relative to the folder of the main file of the program (the one the
// application reads its resources from): "logo.png" in views/card.ikui is "views/logo.png". A name without a folder or an
// extension (a built-in icon), an absolute path and a path with a scheme or a drive (":") are left as they are. The file
// is the name of a module as the compiler gives it (relative to the folder of the main file; an absolute name, a module
// on another drive, leaves the path as it is).
[[nodiscard]] std::string resourcePath(std::string_view path, std::string_view file);

// A function implemented in C++ (T27), member of a native module. A name can have several overloads (decided by the
// user on 15/11/2026): functions with the same name and different parameter types, chosen by the compiler.
struct NativeFunction
{
    RawString module;
    RawString name;
    // Always a function type.
    Type type;
    NativeImplementation implementation;
    // T33a: its `string` parameters also take a printable value whose type is known only at run time (a union of
    // `none`, `bool`, `int`, `real` and `string`, a `T : printable`), converted to its text by the compiler (the
    // `Format` instruction). Set for `io::print`, `io::println` and `strings::toString` (NativeModule::convertToText).
    bool convertsToText = false;
    // T63: the parameters, one per parameter of the type (the instance first for a method of a class of the host,
    // named `this`); empty when they were not given (no named arguments, no default values).
    std::vector<NativeParameter> parameters;
    // T78a: a method or an accessor of a property of a class of the host: the class that declares it, the name of the
    // member (`say`, `width`) and which accessor it is. A call on an instance of a subclass that redefines the member
    // runs the subclass's one (NativeClass::implementationFor()). nullptr for the other functions (also the constructor
    // and the static functions).
    enum class Accessor : std::uint8_t {
        None,
        Getter,
        Setter
    };
    const NativeClass* ofClass = nullptr;
    RawString member;
    Accessor accessor = Accessor::None;
    // T78c: a method that the classes of the program extending its class can override (NativeClass::overridable()): a
    // call on an instance of one of them that overrides it runs the override. Its twin `direct` runs the method of the
    // host itself (`super.paint()`).
    bool overridable = false;
    const NativeFunction* direct = nullptr;
    // T78c: the name that a .ikb gives the function when it is not its qualified name (without the module): the twin
    // of an overridable method `Item::super.paint`, the function of `super.init(...)` `Item::super.init`.
    RawString linkName;
    // T78c: the function of `super.init(...)` (NativeClass::baseConstructor()): its instance has no data yet.
    bool constructsBase = false;
    // T80: for the tools (hover, completion), markdown; empty when not given (NativeModule::document(),
    // NativeClass::document()).
    RawString documentation;
    // T69: the permission of a whole kind that the function needs whatever its arguments (`os::environment()` reads
    // every variable): the VM checks it before the call and, when it is not granted, the call gives the `error` E0518
    // (a runtime error when the function cannot return an `error`). A permission that depends on the arguments is
    // checked by the function itself (NativeContext::require()). Set by NativeModule::permission().
    std::optional<PermissionKind> permission;
    // U18: the result depends on the arguments only: it reads no property that the components follow (`ui::color()`,
    // the standard library). The value of a property written with such functions alone is constant, and the dependencies
    // of a binding that calls them are known by the compiler. Set by NativeModule::pure(), NativeClass::pure().
    bool pure = false;
    // T93: its time is a wait, for a person, a clock or the events of a window, not work: the profiler keeps it apart. Set
    // by NativeModule::waits().
    bool waits = false;

    // "io::println".
    [[nodiscard]] RawString qualifiedName() const
    {
        return module + "::" + name;
    }

    // T78c: the name in a .ikb, which NativeRegistry::find() takes ("ui::Item::super.paint" for a twin).
    [[nodiscard]] RawString serializedName() const
    {
        return linkName.empty() ? qualifiedName() : module + "::" + linkName;
    }
};

// T33a: whether an argument of this type, passed to this parameter of the function, is converted to its text (a
// printable value whose type is known only at run time, given to a `string` parameter of a function that converts it).
[[nodiscard]] bool isConvertedToText(const NativeFunction* function, const Type& parameter, const Type& argument);

// T78a: a property of a class of the host (`rect.width`): read and written by the scripts like a field, through the
// native functions of its accessors. The getter receives the instance and returns the value; the setter receives the
// instance and the value (its result is the value: an assignment is an expression). Without a setter it is read-only.
// U10 (DU15): what the tools know of a property besides its type and its documentation: the panel of the properties of
// the visual editor (the GUI, U36) shows it in its group, with its default, its range and the editor that fits it.
struct PropertyMetadata
{
    // The group of the panel ("Geometry", "Layout", "Appearance", "Text", "Input"); empty: none.
    RawString group;
    // The value of a new instance, when it is a constant (none, bool, int, real, string; an enum by its int).
    std::optional<Variant> defaultValue;
    // The range and the step of a number, when it has them.
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::optional<double> step;
    // The editor that fits the property when its type does not tell it ("color", "font", "file", "multiline"); empty:
    // the one of its type. U05: "file" is the path of a resource (NativeParameter::resource).
    RawString editor;

    [[nodiscard]] bool empty() const
    {
        return group.empty() && !defaultValue && !minimum && !maximum && !step && editor.empty();
    }
};

// U18: what a binding of a component (a `.ikui` file) that reads a property of a class of the host depends on.
enum class PropertyTracking : std::uint8_t {
    // Known only when it runs (a view, a value made from other properties): the host finds what it read.
    Dynamic,
    // The property itself, followed by its name.
    Followed,
    // Nothing: its value never changes (`item.left`, the line of an item for the anchors).
    Constant
};

struct NativeProperty
{
    RawString name;
    Type type;
    const NativeClass* owner = nullptr;
    // `Item::width`, of type `(Item) -> T`, and `(Item, T) -> T`.
    std::unique_ptr<NativeFunction> getter;
    std::unique_ptr<NativeFunction> setter;
    // One sentence, for the tools (empty when not given).
    RawString documentation;
    // U10: for the tools (NativeClass::metadata()).
    PropertyMetadata metadata;
    // U18 (NativeClass::tracking()).
    PropertyTracking tracking = PropertyTracking::Dynamic;

    [[nodiscard]] bool isReadOnly() const
    {
        return !setter;
    }
};

// A class of the host (T34a): a type of the scripts (`stage::Actor`) whose instances hold data of the host and whose
// methods are native functions. Scripts create its instances only through its constructor, when it has one, or get
// them from native functions (NativeContext::makeInstance()). T78a: properties, and a base class of the host (single
// inheritance): its instances are instances of the base, the members of the base are inherited and the class can
// redefine its methods and properties (same types), which the calls through the base then run. T78b: type parameters
// (`ui::Property<T>`), erased like the ones of the generic classes of the scripts: the native code receives values.
class NativeClass
{
public:
    NativeClass(RawString module, RawString name) : m_module(std::move(module)), m_name(std::move(name))
    {
    }

    NativeClass(const NativeClass&) = delete;
    NativeClass& operator=(const NativeClass&) = delete;

    [[nodiscard]] const RawString& module() const
    {
        return m_module;
    }

    [[nodiscard]] const RawString& name() const
    {
        return m_name;
    }

    // "stage::Actor", also the unique name of its type.
    [[nodiscard]] RawString qualifiedName() const
    {
        return m_module + "::" + m_name;
    }

    // The type of the class; T78b: of a generic class, with its type parameters as type arguments (`ui::Property<'T>`),
    // the type the members are written with.
    [[nodiscard]] Type type() const;

    // T78b: the type parameters (Type::typeParameter(), their unique names equal to their names, as for the generic
    // native functions: `Type::typeParameter("T", "T")`, with constraints when the class needs them), declared first.
    // The constructor is then a generic function (`ui::Property(0)` is a `ui::Property<int>`) and the types of the
    // members use them. Returns the class.
    NativeClass& typeParameters(std::vector<Type> parameters);
    [[nodiscard]] const std::vector<Type>& typeParameters() const
    {
        return m_generics->typeParameters;
    }
    [[nodiscard]] bool isGeneric() const
    {
        return !m_generics->typeParameters.empty();
    }
    // T78b: the base classes as types, the nearest first, with the type arguments that the class gives them
    // (`ui::Model<'T>` for `ListModel<T> : Model<T>`); shared with the type of the class.
    [[nodiscard]] const std::vector<Type>& ancestorTypes() const
    {
        return m_generics->ancestors;
    }
    // T78b: what a .ikb records of the class (Function::HostTypes): its type parameters (`'T`, `'T:ordered`) and its
    // base classes as types (`ui::ListModel<int>`, `ui::Model`: the qualified name of a class without type arguments).
    [[nodiscard]] std::vector<RawString> typeParameterSignatures() const;
    [[nodiscard]] std::vector<RawString> ancestorSignatures() const;

    // T78a: the base class (a class of the same registry, whose own base is already declared), declared before the
    // members of the class: the class inherits its members and constraints and its instances are instances of the base.
    // T78b: the type arguments of a generic base, written with the type parameters of the class (declared before) or
    // other types (`base(model, {T})`, `base(model, {INT})`). Returns the class.
    NativeClass& base(const NativeClass& base, std::vector<Type> typeArguments = {});
    // The base class, or nullptr.
    [[nodiscard]] const NativeClass* baseClass() const
    {
        return m_base;
    }
    // The qualified names of the base classes, the nearest first.
    [[nodiscard]] const std::vector<RawString>& ancestors() const
    {
        return *m_ancestors;
    }
    // Whether the class is the class with this qualified name or one of its subclasses.
    [[nodiscard]] bool isOrDerivesFrom(const RawString& qualifiedName) const;

    // T78a: a property (`rect.width`) of type type; without setter it is read-only. A property of the base can be
    // redefined with the same type (and a setter when the base has one); U14: a read-only one with a type assignable to
    // the base's (a subclass). Returns the class.
    NativeClass& property(const RawString& name,
                          const Type& type,
                          NativeImplementation getter,
                          NativeImplementation setter = {},
                          RawString documentation = {});
    // The property with this name, declared by the class or inherited, or nullptr.
    [[nodiscard]] const NativeProperty* findProperty(const RawString& name) const;
    // The names of the properties, also the inherited ones, sorted.
    [[nodiscard]] std::vector<RawString> propertyNames() const;
    // T78a: the function that an instance of this class runs for a method or an accessor of one of its base classes:
    // its redefinition by the class or by the nearest base, else the function itself.
    [[nodiscard]] const NativeFunction* implementationFor(const NativeFunction& function) const;

    // T34c: the class satisfies a constraint with its methods, declared before: `printable` with `toString`
    // (`() -> string`), `equatable` with `equals` (`(C) -> bool`), `ordered` with `compare` (`(C) -> int`, also
    // `equatable`), `key` with `hash` (`() -> int`, also `equatable`). Then `==`, `<`, the keys of the maps and the text
    // of its instances call them. Returns the class.
    NativeClass& implements(TypeConstraint constraint);
    [[nodiscard]] const ClassConstraints& constraints() const
    {
        return *m_constraints;
    }

    // A method: type is its type without the instance (`(string) -> none` for `hana.say("…")`); the implementation
    // receives the instance as its first argument. One method per name (T78a: a method of a base class can be
    // redefined with the same type). Returns the class, to chain the declarations.
    // T63: parameters, when given, names one parameter of the type each (without the instance), with their default
    // values (NativeParameter).
    NativeClass& method(const RawString& name,
                        const Type& type,
                        NativeImplementation implementation,
                        std::vector<NativeParameter> parameters = {});
    // The constructor, called by `stage::Actor(...)` in the scripts: it receives the arguments and returns the
    // instance (made with NativeContext::makeInstance()).
    NativeClass& constructor(std::vector<Type> parameters,
                             NativeImplementation implementation,
                             std::vector<NativeParameter> names = {});

    // T61: a static function (`stage::Actor::find("mio")`): a function of the class, without instance; a name can have
    // overloads (as in a module), not the name of a method. Returns the class.
    NativeClass& staticFunction(const RawString& name,
                                const Type& type,
                                NativeImplementation implementation,
                                std::vector<NativeParameter> parameters = {});
    // T61: a static constant (`stage::Actor::MAX`), folded by the compiler into the code that uses it: a none, bool,
    // int, real or string. Returns the class.
    NativeClass& constant(const RawString& name, Variant value);

    // The method with this name (its type has the instance as first parameter), or nullptr. T78a: also an inherited
    // one (the redefinition nearest to the class).
    [[nodiscard]] const NativeFunction* findMethod(const RawString& name) const;
    // T61: the overloads of a static function (empty when there is none), the names of the static functions (sorted),
    // the static constants.
    [[nodiscard]] std::vector<const NativeFunction*> staticOverloads(const RawString& name) const;
    [[nodiscard]] std::vector<RawString> staticNames() const;
    [[nodiscard]] const std::map<RawString, Variant>& constants() const
    {
        return m_constants;
    }
    // The names of the methods, sorted (T78a: also the inherited ones).
    [[nodiscard]] std::vector<RawString> methodNames() const;
    // The constructor (named `<class>::init`, returning the class), or nullptr.
    [[nodiscard]] const NativeFunction* constructorFunction() const
    {
        return m_constructor.get();
    }

    // T80: the documentation of the class (member empty) or of one of its own members, declared before: a method, a
    // property, a static function (all its overloads), a static constant, the constructor (`init`). Markdown, for the
    // tools. Returns the class.
    NativeClass& document(const RawString& member, RawString text);
    [[nodiscard]] const RawString& documentation() const
    {
        return m_documentation;
    }
    // The documentation of a static constant (empty when not given).
    [[nodiscard]] RawString constantDocumentation(const RawString& name) const;
    // U10 (DU15): the metadata of one of its own properties, declared before, for the tools. Returns the class.
    NativeClass& metadata(const RawString& property, PropertyMetadata metadata);
    // U10 (DU15): the class of the instances that the instances of this class take as their children, for the tools (the
    // palette of the visual editor drops only those into it): `ui::Item`; empty (the default) when it takes none. Its
    // subclasses inherit it unless they set their own. Returns the class.
    NativeClass& children(RawString qualifiedClass);
    // Its own (empty when the class did not set it), and the one it follows (its own, else its base's).
    [[nodiscard]] const RawString& ownChildren() const
    {
        return m_children;
    }
    [[nodiscard]] const RawString& childrenClass() const;
    // U18: how a binding follows one of its own properties, declared before. Returns the class.
    NativeClass& tracking(const RawString& property, PropertyTracking tracking);
    // U18: the property (declared before) whose value holds the objects written inside an instance in a component: the
    // `content` of a window, which is their `parent`; by default the instance itself. Its subclasses inherit it. Returns
    // the class.
    NativeClass& container(RawString property);
    [[nodiscard]] const RawString& ownContainer() const
    {
        return m_container;
    }
    [[nodiscard]] const RawString& containerProperty() const;
    // U18: its constructor and its static functions, declared before, are pure (NativeFunction::pure): a class of values
    // (`ui::Color`). Returns the class.
    NativeClass& pure();
    // U20: its instances never change and its methods, declared before or after, are pure too (`ui::Color`): a binding
    // can call them on what it reads (`theme.accent.withAlpha(0.1)`) with its dependencies known. Returns the class.
    NativeClass& immutable();
    [[nodiscard]] bool isImmutable() const
    {
        return m_immutable;
    }
    // T80: whether the class has a trace function itself (not its bases).
    [[nodiscard]] bool hasOwnTrace() const
    {
        return static_cast<bool>(m_trace);
    }
    // T80: the methods and properties that the class declares (not the inherited ones), by name.
    [[nodiscard]] std::vector<const NativeFunction*> ownMethods() const;
    [[nodiscard]] std::vector<const NativeProperty*> ownProperties() const;

    // T78c: the methods (declared by the class, before) that a class of the program extending this class (or one of
    // its subclasses) can override with `override fun`: a call of the method on an instance of such a class, from a
    // script or from the host (NativeContext::callMethod()), runs the override; `super.name()` the method of the host.
    // A redefinition of the method by a subclass of the host is overridable too. The other methods and the properties
    // cannot be overridden. Returns the class.
    NativeClass& overridable(std::initializer_list<const char*> names);
    // T79: the function that lists the TracedValues of the data of an instance (NativeTraceFunction), called by the
    // marking of the GC while the instance is alive (its finalizer, the deleter of its data, runs after the collection
    // finds it unreachable). It must not call the VM nor change the handles. The trace functions of the base classes run
    // too (the data of a subclass derives from the data of its base). Returns the class.
    NativeClass& trace(NativeTraceFunction function);
    // T79: runs the trace functions of the class and of its bases on the data of an instance.
    void traceData(const void* data, Tracer& tracer) const;
    // T79: whether the class or one of its bases has a trace function.
    [[nodiscard]] bool isTraced() const;

    // T78c: the function of `super.init(...)` in the `init` of a class of the program that extends this class: the
    // instance then the parameters of the constructor, returning none (named `<class>::init`, `<class>::super.init` in a
    // .ikb); nullptr without a constructor (the class cannot be extended).
    [[nodiscard]] const NativeFunction* baseConstructor() const
    {
        return m_baseConstructor.get();
    }

private:
    RawString m_module;
    RawString m_name;
    std::map<RawString, std::unique_ptr<NativeFunction>> m_methods;
    std::unique_ptr<NativeFunction> m_constructor;
    // T78c: the twins of the overridable methods (NativeFunction::direct), the function of `super.init(...)`.
    std::map<RawString, std::unique_ptr<NativeFunction>> m_directMethods;
    std::unique_ptr<NativeFunction> m_baseConstructor;
    // T79.
    NativeTraceFunction m_trace;

    // T78c: makes a method overridable, with its twin.
    void makeOverridable(NativeFunction& method);
    std::map<RawString, std::vector<std::unique_ptr<NativeFunction>>> m_statics;
    std::map<RawString, Variant> m_constants;
    // T80.
    RawString m_documentation;
    std::map<RawString, RawString> m_constantDocumentation;
    // U10.
    RawString m_children;
    // U18.
    RawString m_container;
    bool m_immutable = false;
    std::shared_ptr<ClassConstraints> m_constraints = std::make_shared<ClassConstraints>();
    // T78a.
    std::map<RawString, std::unique_ptr<NativeProperty>> m_properties;
    const NativeClass* m_base = nullptr;
    std::shared_ptr<std::vector<RawString>> m_ancestors = std::make_shared<std::vector<RawString>>();
    // T78b: the type parameters and the base classes as types (shared, weakly, with the types of the class).
    std::shared_ptr<ClassGenerics> m_generics = std::make_shared<ClassGenerics>();

    // T78b: the types of a member of a base class (its type parameters) as this class gives them.
    [[nodiscard]] Type asSeenHere(const Type& type, const NativeClass& owner) const;
};

// T78a: an enum of a native module (`ui::Align`), used by the scripts like their own enums (T31): its values are ints,
// folded by the compiler into the code that uses them.
struct NativeEnum
{
    RawString module;
    RawString name;
    // In the order of the declaration, all different.
    std::vector<std::pair<RawString, ikiint64_t>> members;
    // T80: for the tools (NativeModule::document()).
    RawString documentation;

    // "ui::Align", also the unique name of its type.
    [[nodiscard]] RawString qualifiedName() const
    {
        return module + "::" + name;
    }
    [[nodiscard]] Type type() const
    {
        return Type::enumType(qualifiedName(), qualifiedName());
    }
};

// T34b: what an attribute is written before (the attributes of the language, attributes.h of the compiler, and the ones
// of the native modules, T78a).
enum class AttributeTarget : unsigned {
    Function = 1u << 0,
    Method = 1u << 1,
    Class = 1u << 2,
    Field = 1u << 3,
    Enum = 1u << 4,
    EnumValue = 1u << 5,
    Variable = 1u << 6,
    Constant = 1u << 7,
    TypeAlias = 1u << 8,
    // A statement that declares nothing (`if`, `while`, an expression, ...), or a namespace, an import, a `use`.
    Statement = 1u << 9
};

[[nodiscard]] constexpr unsigned operator|(AttributeTarget a, AttributeTarget b)
{
    return static_cast<unsigned>(a) | static_cast<unsigned>(b);
}
[[nodiscard]] constexpr unsigned operator|(unsigned a, AttributeTarget b)
{
    return a | static_cast<unsigned>(b);
}

// T78a: an attribute declared by a native module, written qualified where the module is imported
// (`#[ui::preview(width = 300)]`) and checked by the compiler like the attributes of the language; the compiler keeps
// the ones of the exported declarations in the exports of the program (Function::Export::attributes), where the
// tools of the host read them.
struct NativeAttribute
{
    struct Parameter
    {
        enum class Kind {
            String,
            // A name (an identifier).
            Name,
            Int,
            // A number (`300` or `0.5`).
            Real,
            Bool
        };
        RawString name;
        Kind kind = Kind::String;
        // Can be written without its name, in this position.
        bool positional = false;
        bool required = false;
    };

    // Without the module (`preview`).
    RawString name;
    // One sentence, for the hover of the tools and the messages.
    RawString description;
    // AttributeTarget values (`AttributeTarget::Class | AttributeTarget::Function`).
    unsigned targets = 0;
    std::vector<Parameter> parameters;
};

// U18: what a module of the host gives to the components (the `.ikui` files): the names of its classes that the compiler
// uses. The module has the hidden functions that the code of the components calls too (gui/docs/ikui.md).
struct NativeComponents
{
    // The root class of the objects of a tree (`Item`), the class of the value of a property (`Property`, generic) and
    // the one of a signal (`Signal`, generic).
    RawString item;
    RawString property;
    RawString signal;
    // U15: the class of the motions (`Motion`: the value of `behavior name: motion;`), the classes of the values that a
    // behavior animates besides `real` and `int` (`Color`), and the root classes of the objects of a tree that are not
    // items (`Animation`: kept by the item around them; a class takes them inside it with NativeClass::children()).
    // Empty: none.
    RawString motion;
    std::vector<RawString> animated;
    std::vector<RawString> objects;
    // U23: the root class of the items that make the objects of their `for` only where they are seen (`ItemView`): the
    // element and the index are then values of the class of the properties, which the module changes when it gives the
    // objects to another element (the hidden function `$view`). And the class of what a `for` goes over besides the
    // lists (`Model`, generic: `Model<T>` has elements of type T). Empty: none.
    RawString view;
    RawString model;
    // U35 (DU15): the attributes of the module (NativeModule::attribute()) that tell the tools how to show the property of
    // a component (parameters as the fields of PropertyMetadata: `group`, `editor`, `minimum`, `maximum`, `step`) and a
    // component in the palette of the visual editor (`category`, `icon`). Empty: none.
    RawString metadata;
    RawString palette;
};

// A module of native functions (`import io;`).
class NativeModule
{
public:
    explicit NativeModule(RawString name) : m_name(std::move(name))
    {
    }

    NativeModule(const NativeModule&) = delete;
    NativeModule& operator=(const NativeModule&) = delete;

    [[nodiscard]] const RawString& name() const
    {
        return m_name;
    }

    // Adds a function (or an overload of an existing name); type must be a function type different from the types of
    // the other overloads of the name. Returns the module, to chain the declarations.
    // T63: parameters, when given, names one parameter of the type each, with their default values (NativeParameter).
    NativeModule& add(const RawString& name,
                      const Type& type,
                      NativeImplementation implementation,
                      std::vector<NativeParameter> parameters = {});
    // T33a: the `string` parameters of the overload of a name with this type (added before) also take the printable
    // values converted to their text (NativeFunction::convertsToText). Returns the module.
    NativeModule& convertToText(const RawString& name, const Type& type);
    // T63: the parameters (names and default values) of the overloads of a name that have as many parameters (at least
    // one). Returns the module.
    NativeModule& parameters(const RawString& name, const std::vector<NativeParameter>& parameters);
    // T69: every overload of a name (added before) needs the whole kind of permission (NativeFunction::permission).
    // Returns the module.
    NativeModule& permission(const RawString& name, PermissionKind kind);
    // U18: every overload of a name (added before) is pure (NativeFunction::pure); without a name every function, and
    // the constructors and static functions of every class. Returns the module.
    NativeModule& pure(const RawString& name = {});
    // T93: the overloads of a function wait (NativeFunction::waits).
    NativeModule& waits(const RawString& name);
    // U18: the classes of the module that the components use. Returns the module.
    NativeModule& components(NativeComponents components);
    [[nodiscard]] const std::optional<NativeComponents>& components() const
    {
        return m_components;
    }

    // The overloads of a name, in the order in which they were added; empty when there is no such function.
    [[nodiscard]] std::vector<const NativeFunction*> overloads(const RawString& name) const;
    // The overload of a name with exactly this type, or nullptr.
    [[nodiscard]] const NativeFunction* find(const RawString& name, const Type& type) const;
    // The names of the functions, sorted.
    [[nodiscard]] std::vector<RawString> names() const;

    // T44a: a constant (`math::PI`), folded by the compiler into the code that uses it: a none, bool, int, real or
    // string. Returns the module, to chain the declarations.
    NativeModule& constant(const RawString& name, Variant value);
    // The constants, by name.
    [[nodiscard]] const std::map<RawString, Variant>& constants() const
    {
        return m_constants;
    }

    // A class of the host (T34a), created when missing.
    NativeClass& addClass(const RawString& name);
    // The class with this name, or nullptr.
    [[nodiscard]] const NativeClass* findClass(const RawString& name) const;
    // The names of the classes, sorted.
    [[nodiscard]] std::vector<RawString> classNames() const;

    // T78a: an enum, with its values (names and ints, all different); a name used once in the module. Returns the enum
    // (its type for the signatures: NativeEnum::type()).
    const NativeEnum& addEnum(const RawString& name, std::vector<std::pair<RawString, ikiint64_t>> members);
    // An enum whose values are 0, 1, 2... in order.
    const NativeEnum& addEnum(const RawString& name, std::initializer_list<const char*> members);
    // The enum with this name, or nullptr.
    [[nodiscard]] const NativeEnum* findEnum(const RawString& name) const;
    // The names of the enums, sorted.
    [[nodiscard]] std::vector<RawString> enumNames() const;

    // T78a: an attribute of the module (one per name). Returns the module.
    NativeModule& attribute(NativeAttribute attribute);
    // The attribute with this name (without the module), or nullptr.
    [[nodiscard]] const NativeAttribute* findAttribute(const RawString& name) const;
    // The attributes, by name.
    [[nodiscard]] const std::map<RawString, NativeAttribute>& attributes() const
    {
        return m_attributes;
    }

    // T80: the documentation (markdown, for the tools: hover, completion) of a member declared before: a function (all
    // its overloads), a class, an enum or a constant; the module itself with an empty name. Returns the module.
    NativeModule& document(const RawString& name, RawString text);
    [[nodiscard]] const RawString& documentation() const
    {
        return m_documentation;
    }
    // The documentation of a constant (empty when not given).
    [[nodiscard]] RawString constantDocumentation(const RawString& name) const;

private:
    RawString m_name;
    std::map<RawString, std::vector<std::unique_ptr<NativeFunction>>> m_functions;
    std::map<RawString, std::unique_ptr<NativeClass>> m_classes;
    std::map<RawString, std::unique_ptr<NativeEnum>> m_enums;
    std::map<RawString, NativeAttribute> m_attributes;
    std::map<RawString, Variant> m_constants;
    // T80.
    RawString m_documentation;
    std::map<RawString, RawString> m_constantDocumentation;
    // U18.
    std::optional<NativeComponents> m_components;
};

// The native modules known to a compilation and to the programs it produces (the standard library of T27, the modules
// of an application that embeds the VM, T45). The compiled code refers to its functions, so the registry must
// outlive it; a .ikb file refers to them by name and signature, resolved by BytecodeReader.
class NativeRegistry
{
public:
    NativeRegistry() = default;
    NativeRegistry(const NativeRegistry&) = delete;
    NativeRegistry& operator=(const NativeRegistry&) = delete;

    // The module with the given name, created when missing.
    NativeModule& module(const RawString& name);
    // The module with the given name, or nullptr.
    [[nodiscard]] const NativeModule* findModule(const RawString& name) const;
    // The function with this qualified name ("io::println", or a method or constructor of a class:
    // "stage::Actor::say", "stage::Actor::init") and type, or nullptr.
    [[nodiscard]] const NativeFunction* find(const RawString& qualifiedName, const Type& type) const;
    // The names of the modules, sorted.
    [[nodiscard]] std::vector<RawString> moduleNames() const;
    // T78a: the class of the host with this qualified name (`ui::Item`), or nullptr.
    [[nodiscard]] const NativeClass* findClass(const RawString& qualifiedName) const;
    // T78a: the enum of a native module with this qualified name (`ui::Align`), or nullptr.
    [[nodiscard]] const NativeEnum* findEnum(const RawString& qualifiedName) const;
    // U18: the module that gives the components their classes (the first one that has NativeModule::components()), or
    // nullptr.
    [[nodiscard]] const NativeModule* componentsModule() const;

private:
    std::map<RawString, std::unique_ptr<NativeModule>> m_modules;
};

// A native function as a value of the VM: the constant that the compiler emits for it. The function belongs to its
// registry; the object only refers to it.
class NativeFunctionObject : public ikiobject
{
public:
    explicit NativeFunctionObject(const NativeFunction* function)
        : ikiobject(IkiObjectType::NativeFunction)
        , m_function(function)
    {
    }

    ~NativeFunctionObject() override = default;

    [[nodiscard]] const NativeFunction* function() const
    {
        return m_function;
    }

private:
    const NativeFunction* m_function;
};

// An instance of a class of the host (T34a): the class and the data of the host.
class HostInstance : public ikiobject
{
public:
    HostInstance(const NativeClass* klass, std::shared_ptr<void> data)
        : ikiobject(IkiObjectType::HostInstance)
        , m_class(klass)
        , m_data(std::move(data))
    {
    }

    ~HostInstance() override = default;

    [[nodiscard]] const NativeClass* klass() const
    {
        return m_class;
    }

    [[nodiscard]] const std::shared_ptr<void>& data() const
    {
        return m_data;
    }

private:
    const NativeClass* m_class;
    std::shared_ptr<void> m_data;
};

// The part of the host of a value: an instance of a class of the host, or T78c the data of the host of an instance of a
// class of the program that extends one (its first field, made by its `super.init(...)`: nullptr before); nullptr for
// the other values.
[[nodiscard]] inline const HostInstance* hostInstanceOf(const Constant& c)
{
    if (c.p.data.type != ConstantType::IkiObject || !c.p.data.as.ikiObject) {
        return nullptr;
    }

    const auto* object = c.p.data.as.ikiObject;

    if (object->type() == IkiObjectType::HostInstance) {
        return static_cast<const HostInstance*>(object);
    }

    if (object->type() == IkiObjectType::Instance) {
        const auto* instance = static_cast<const Instance*>(object);

        if (instance->klass()->hostClass() && !instance->fields().empty()) {
            const auto& part = instance->fields()[0].p.data;

            if (part.type == ConstantType::IkiObject && part.as.ikiObject &&
                part.as.ikiObject->type() == IkiObjectType::HostInstance) {
                return static_cast<const HostInstance*>(part.as.ikiObject);
            }
        }
    }

    return nullptr;
}

// The data of the host in a value that is an instance of a class of the host, or nullptr (for the implementations of
// the methods: their first argument). T78c: also an instance of a class of the program that extends a class of the host
// (the data made by the constructor of the host in its `super.init(...)`).
template <typename T>
[[nodiscard]] T* hostData(const Constant& c)
{
    const auto* instance = hostInstanceOf(c);
    return instance ? static_cast<T*>(instance->data().get()) : nullptr;
}

// A constant for a native function, owned by objects (a constant pool).
[[nodiscard]] inline Constant createNativeFunctionConstant(const NativeFunction* function,
                                                           GarbageObjectsListType& objects)
{
    Constant c = createConstant();
    auto* object = new NativeFunctionObject(function);
    objects.push_back(object);
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = object;
    return c;
}

// The native function of a constant, or nullptr when the constant is not one.
[[nodiscard]] inline const NativeFunction* nativeFunctionOf(const Constant& c)
{
    if (c.p.data.type != ConstantType::IkiObject || !c.p.data.as.ikiObject ||
        c.p.data.as.ikiObject->type() != IkiObjectType::NativeFunction) {
        return nullptr;
    }

    return static_cast<const NativeFunctionObject*>(c.p.data.as.ikiObject)->function();
}

} // namespace common
} // namespace core
} // namespace ikizama

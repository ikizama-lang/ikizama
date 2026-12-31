// Compiler: the calls and the members of the objects.
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/common/opwriter.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Variant Compiler::visit(const CallExpr& expr)
{
    const auto line = expr.paren()->line();
    // The function value, then the arguments. T34a: a method gets the instance as its first argument; a class
    // called to create an instance runs `init` on a new instance (a class of the host runs its constructor).
    ikisize_t extraArguments = 0;
    // U18: a component made outside of a tree.
    bool component = false;
    const auto* callee = expr.callee().get();
    const auto* variable = dynamic_cast<const VariableExpr*>(callee);
    const auto* get = dynamic_cast<const GetExpr*>(callee);

    // T44e: `range(...)` and the collection functions of the containers.
    if ((variable && variable->isRange()) || (get && get->member().kind == MemberAccess::Kind::Container &&
                                              get->member().collection != CollectionMethod::None)) {
        compileCollectionCall(expr);
        return Variant();
    }

    if (variable && variable->isAssert()) {
        compileAssert(expr);
        return Variant();
    }

    if (variable && variable->isErrorConstructor()) {
        // T42: `error(message)`, `error(message, code)`: the code is "" when not given.
        emit((*expr.arguments())[0]);

        if (expr.arguments()->size() > 1) {
            emit((*expr.arguments())[1]);
        }
        else {
            OpConstantWriter(
                chunk(), line, createConstant(RawString(), chunk().constantObjects(), IkiObjectType::RawString))
                .write();
            m_env->incStack(chunk());
        }

        OpErrorWriter(chunk(), line, ErrorOperation::New).withSpan(expr.span()).write();
        m_env->decStack(chunk());
        return Variant();
    }

    if (variable && !variable->variantOf().empty()) {
        emitVariant(expr, *variable);
        return Variant();
    }

    if (get && get->member().kind == MemberAccess::Kind::Signal) {
        emitSignal(expr, *get);
        return Variant();
    }

    if (get && get->member().kind == MemberAccess::Kind::VariantMethod) {
        // T64: `s.name()`, `s.toString()`.
        emit(get->object());

        if (get->member().variantText) {
            OpFormatWriter(chunk(), line, Variant(RawString()).toConstant(chunk().constantObjects())).write();
        }
        else {
            OpVariantWriter(chunk(), line, VariantOperation::Name, 0, enumDescriptor(m_enums.at(get->member().enumId)))
                .write();
        }

        return Variant();
    }

    if (variable && !variable->enumFunctionOf().empty()) {
        // T31: `Color::values()`: a new list of the values; `Color::fromInt(i)`: the int, checked.
        const auto& info = m_enums.at(variable->enumFunctionOf());

        if (variable->isFromInt()) {
            emit(expr.arguments()->front());
            OpEnumWriter(chunk(), line, EnumOperation::FromInt, enumDescriptor(info)).withSpan(expr.span()).write();
            return Variant();
        }

        for (const auto& [name, value] : info.members) {
            GarbageObjectsListType unused;
            OpConstantWriter(chunk(), line, createConstant(value, unused)).write();
            m_env->incStack(chunk());
            // T32b.
            emitEnumTag(info.type, line);
        }

        const auto count = static_cast<ikisize_t>(info.members.size());
        OpNewListWriter(chunk(), line, count).write();
        m_env->decStack(chunk(), count);
        m_env->incStack(chunk());
        return Variant();
    }

    if (get && get->member().kind == MemberAccess::Kind::Enum) {
        // T31: `c.toInt()` (the int itself), `c.name()`, `c.toString()`.
        emit(get->object());

        if (get->member().enumOperation) {
            OpEnumWriter(chunk(), line, *get->member().enumOperation, enumDescriptor(m_enums.at(get->member().enumId)))
                .write();
        }

        return Variant();
    }

    if (variable && !variable->constructedClass().empty()) {
        const auto& klass = m_classes.at(variable->constructedClass());
        component = beginComponent(expr, klass);

        if (klass.host) {
            OpConstantWriter(chunk(),
                             line,
                             createNativeFunctionConstant(klass.host->constructorFunction(), chunk().constantObjects()))
                .write();
            m_env->incStack(chunk());
        }
        else {
            useClassLayout(klass);
            emitMethod(*klass.methods.at("init"), variable->name());
            // T34: the instance of the class object (its methods).
            emitClassObjectOf(klass, variable->name());
            OpNewInstanceWriter(chunk(), line).write();
            extraArguments = 1;
        }
    }
    else if (get && get->member().kind == MemberAccess::Kind::Method) {
        // T63: a method called with some arguments left out: its hidden method `$m` computes them, then calls it
        // through the table of the class.
        const auto* defaultsMethod = leavesOut(expr) ? defaultsMethodOf(*get->member().method) : nullptr;

        if (get->member().isVirtual && defaultsMethod) {
            emitMethod(*defaultsMethod, get->name());
            emit(get->object());
        }
        else if (get->member().isVirtual) {
            // T34: the function from the class of the instance.
            useClassLayoutOf(*get->object());
            emit(get->object());
            OpMethodWriter(chunk(), line, get->member().methodIndex).withSpan(expr.span()).write();
            m_env->incStack(chunk());
        }
        else {
            // `super.m(...)`: the method of the base class.
            emitMethod(*get->member().method, get->name());
            emit(get->object());
        }

        extraArguments = 1;
    }
    else if (get && get->member().kind == MemberAccess::Kind::Container) {
        // T35a: a method of a list or a map: the container, the arguments, one instruction.
        emit(get->object());
        const ikisize_t count = expr.arguments() ? static_cast<ikisize_t>(expr.arguments()->size()) : 0;
        // T35: named arguments in another order (`m.get(default: 0, key: k)`): evaluated in the order in which they are
        // written into temporaries, copied with the container in the order of the parameters, then removed below the
        // result.
        const auto& binding = expr.parameterArguments();
        bool inOrder = true;

        for (std::size_t p = 0; p < binding.size(); ++p) {
            inOrder = inOrder && binding[p] == static_cast<int>(p);
        }

        const auto containerSlot = m_env->stackSize() - 1;

        for (const auto& argument : *expr.arguments()) {
            emit(argument);
        }

        if (!inOrder) {
            OpLocalVariableWriter(chunk(), line, containerSlot).write();
            m_env->incStack(chunk());

            for (const auto argument : binding) {
                OpLocalVariableWriter(chunk(), line, containerSlot + 1 + argument).write();
                m_env->incStack(chunk());
            }
        }

        OpContainerWriter(chunk(), line, get->member().operation).withSpan(expr.span()).write();
        m_env->decStack(chunk(), count + 1);
        m_env->incStack(chunk());

        if (!inOrder) {
            // The container and the arguments as written are removed: the result takes the slot of the container.
            OpLocalVariableSetWriter(chunk(), line, containerSlot).write();
            OpStackPopWriter(chunk(), line, containerSlot + 1).write();
            m_env->decStack(chunk(), count + 1);
        }

        return Variant();
    }
    else if (get && get->member().kind == MemberAccess::Kind::NativeMethod) {
        OpConstantWriter(chunk(), line, createNativeFunctionConstant(get->member().native, chunk().constantObjects()))
            .write();
        m_env->incStack(chunk());
        emitReceiver(*get);
        extraArguments = 1;
    }
    else {
        emit(expr.callee());
    }

    // T63: a native function gets the default values as constants; a function of the program computes them
    // (CallWithDefaults with the parameters left out, a placeholder in their place).
    const NativeFunction* native = variable ? variable->native() : nullptr;
    std::size_t nativeOffset = 0;

    if (get && get->member().kind == MemberAccess::Kind::NativeMethod) {
        native = get->member().native;
        nativeOffset = 1;
    }
    else if (variable && !variable->constructedClass().empty() && m_classes.at(variable->constructedClass()).host) {
        native = m_classes.at(variable->constructedClass()).host->constructorFunction();
    }

    const auto writtenCount = expr.arguments() ? expr.arguments()->size() : 0;
    const auto& binding = expr.parameterArguments();
    const auto parameterCount = binding.empty() ? writtenCount : binding.size();
    const ikisize_t argCount = static_cast<ikisize_t>(parameterCount) + extraArguments;

    // An argument, converted for the parameter of a native function.
    const auto emitArgument = [&](std::size_t argument, std::size_t parameter) {
        const auto& value = (*expr.arguments())[argument];
        emit(value);
        // T31: a library function that takes a string gets the name of an enum value.
        const auto& type = value->analyzedType();
        const auto& parameters = native ? native->type.parameters() : std::vector<Type>{};
        const auto index = parameter + nativeOffset;

        if (native && native->convertsToText && type && type->isEnum() && index < parameters.size() &&
            parameters[index].kind() == VariableType::String) {
            OpEnumWriter(chunk(), line, EnumOperation::QualifiedName, enumDescriptor(m_enums.at(type->classId())))
                .write();
        }

        // T33a: a printable value of a type known only at run time (a union, a `T : printable`) gets its text.
        else if (native && type && index < parameters.size() && isConvertedToText(native, parameters[index], *type)) {
            OpFormatWriter(chunk(), line, Variant(RawString()).toConstant(chunk().constantObjects())).write();
        }
    };
    // A parameter left to its default value.
    std::uint32_t defaults = 0;
    const auto emitDefault = [&](std::size_t parameter) {
        const auto index = parameter + nativeOffset;

        if (native && index < native->parameters.size() && native->parameters[index].defaultValue) {
            OpConstantWriter(
                chunk(), line, native->parameters[index].defaultValue->toConstant(chunk().constantObjects()))
                .write();
        }
        else {
            // Beyond 32 parameters: E0339, reported at the declaration (no code is run).
            if (const auto bit = parameter + static_cast<std::size_t>(extraArguments); bit < 32) {
                defaults |= std::uint32_t{1} << bit;
            }

            OpConstantWriter(chunk(), line, createConstant()).write();
        }

        m_env->incStack(chunk());
    };

    if (binding.empty()) {
        for (std::size_t i = 0; i < writtenCount; ++i) {
            emitArgument(i, i);
        }
    }
    else {
        // The arguments are evaluated in the order in which they are written: directly in the order of the
        // parameters when that keeps the order of the ones that are not constants, else into temporaries copied in
        // the order of the parameters, then removed below the result.
        bool direct = true;
        int last = -1;

        for (const auto argument : binding) {
            if (argument == CallExpr::NO_ARGUMENT ||
                (*expr.arguments())[static_cast<std::size_t>(argument)]->constantValue()) {
                continue;
            }

            direct = direct && argument > last;
            last = argument;
        }

        if (direct) {
            for (std::size_t p = 0; p < binding.size(); ++p) {
                if (binding[p] == CallExpr::NO_ARGUMENT) {
                    emitDefault(p);
                }
                else {
                    emitArgument(static_cast<std::size_t>(binding[p]), p);
                }
            }
        }
        else {
            const auto calleeSlot = m_env->stackSize() - 1 - extraArguments;
            const auto temporaries = m_env->stackSize();
            std::vector<std::size_t> parameterOf(writtenCount);

            for (std::size_t p = 0; p < binding.size(); ++p) {
                if (binding[p] != CallExpr::NO_ARGUMENT) {
                    parameterOf[static_cast<std::size_t>(binding[p])] = p;
                }
            }

            for (std::size_t i = 0; i < writtenCount; ++i) {
                emitArgument(i, parameterOf[i]);
            }

            for (ikisize_t k = 0; k <= extraArguments; ++k) {
                OpLocalVariableWriter(chunk(), line, calleeSlot + k).write();
                m_env->incStack(chunk());
            }

            for (std::size_t p = 0; p < binding.size(); ++p) {
                if (binding[p] == CallExpr::NO_ARGUMENT) {
                    emitDefault(p);
                }
                else {
                    OpLocalVariableWriter(chunk(), line, temporaries + binding[p]).write();
                    m_env->incStack(chunk());
                }
            }

            writeCall(expr, argCount, defaults);
            // The result in the slot of the callee, the rest removed.
            OpLocalVariableSetWriter(chunk(), line, calleeSlot).write();
            OpStackPopWriter(chunk(), line, calleeSlot + 1).write();
            m_env->decStack(chunk(), static_cast<ikisize_t>(writtenCount) + extraArguments + 1);
            emitNativeEnumTag(native, line);

            if (component) {
                endComponent(expr);
            }

            return Variant();
        }
    }

    writeCall(expr, argCount, defaults);
    emitNativeEnumTag(native, line);

    if (component) {
        endComponent(expr);
    }

    return Variant();
}

void Compiler::emitNativeEnumTag(const NativeFunction* native, ikisize_t line)
{
    // T78a: the int returned by a native function for a value of an enum gets its enum (NativeContext::makeEnum() gives
    // it already: the instruction keeps it).
    if (native && native->type.returnType().isEnum() && m_enums.contains(native->type.returnType().classId())) {
        emitEnumTag(native->type.returnType(), line);
    }
}

void Compiler::emitVariant(const CallExpr& expr, const VariableExpr& variant)
{
    const auto line = expr.paren()->line();
    const auto& arguments = *expr.arguments();
    const auto& binding = expr.parameterArguments();
    const auto count = static_cast<ikisize_t>(arguments.size());
    // The arguments are evaluated in the order in which they are written: directly in the order of the fields when
    // they are in that order (or constants), else into temporaries copied in the order of the fields (as for a call).
    bool direct = true;
    int last = -1;

    for (const auto argument : binding) {
        if (arguments[static_cast<std::size_t>(argument)]->constantValue()) {
            continue;
        }

        direct = direct && argument > last;
        last = argument;
    }

    const auto temporaries = m_env->stackSize();

    if (binding.empty()) {
        for (const auto& argument : arguments) {
            emit(argument);
        }
    }
    else if (direct) {
        for (const auto argument : binding) {
            emit(arguments[static_cast<std::size_t>(argument)]);
        }
    }
    else {
        for (const auto& argument : arguments) {
            emit(argument);
        }

        for (const auto argument : binding) {
            OpLocalVariableWriter(chunk(), line, temporaries + argument).write();
            m_env->incStack(chunk());
        }
    }

    OpVariantWriter(chunk(),
                    line,
                    VariantOperation::New,
                    static_cast<ikisize_t>(variant.variantIndex()),
                    enumDescriptor(m_enums.at(variant.variantOf())))
        .withSpan(expr.span())
        .write();
    m_env->decStack(chunk(), count);
    m_env->incStack(chunk());

    if (!binding.empty() && !direct) {
        // The value in the slot of the first temporary, the rest removed.
        OpLocalVariableSetWriter(chunk(), line, temporaries).write();
        OpStackPopWriter(chunk(), line, temporaries + 1).write();
        m_env->decStack(chunk(), count);
    }
}

void Compiler::writeCall(const CallExpr& expr, ikisize_t argCount, std::uint32_t defaults)
{
    const auto line = expr.paren()->line();

    if (defaults != 0) {
        OpCallWithDefaultsWriter(chunk(), line, argCount, static_cast<ikisize_t>(defaults))
            .withSpan(expr.span())
            .write();
    }
    else {
        OpCallWriter(chunk(), line, argCount).withSpan(expr.span()).write();
    }

    // The call consumes the function and the arguments, and leaves the return value.
    m_env->decStack(chunk(), argCount + 1);
    m_env->incStack(chunk());
}

bool Compiler::leavesOut(const CallExpr& expr)
{
    const auto& binding = expr.parameterArguments();
    return std::find(binding.begin(), binding.end(), CallExpr::NO_ARGUMENT) != binding.end();
}

const FunDeclarationStmt* Compiler::defaultsMethodOf(const FunDeclarationStmt& method) const
{
    // The first declaration of the method (an override has its default values).
    const auto& klass = m_classes.at(method.methodOf());

    if (const auto index = klass.slotOf(&method)) {
        const auto& owner = m_classes.at(klass.vtable[*index].owner);

        if (*index < owner.vtable.size() && owner.vtable[*index].declaration) {
            return owner.vtable[*index].declaration->defaultsMethod();
        }
    }

    return method.defaultsMethod();
}

void Compiler::emitMethod(const FunDeclarationStmt& method, const std::shared_ptr<Token>& use)
{
    const auto& klass = m_classes.at(method.methodOf());
    const auto* symbol = klass.scope->findMember(semantic::nameOf(method.name()), false);

    if (!symbol || symbol->function != &method) {
        // U29: a member of the same name took its place (E0201, reported): a value in its place, the code does not run.
        if (m_diagnostics->errorCount() > 0) {
            OpConstantWriter(chunk(), use->line(), createConstant()).write();
            m_env->incStack(chunk());
            return;
        }

        throw InternalCompilerError("code generation", "the function of a method is not declared", use);
    }

    try {
        const auto resolution = resolveSymbol(*symbol, use, m_env, m_currentContext, true);

        if (resolution.kind == Resolution::Kind::NotFound) {
            throw InternalCompilerError("code generation", "the function of a method is not reachable", use);
        }

        writeLoad(resolution, use->line());
    } catch (const CompileException& e) {
        auto diagnostic = toDiagnostic(e);
        diagnostic.help.push_back("pass some values as parameters instead of capturing them");
        report(std::move(diagnostic));
        OpConstantWriter(chunk(), use->line(), createConstant()).write();
        m_env->incStack(chunk());
    }
}

Variant Compiler::visit(const GetExpr& expr)
{
    const auto line = expr.name()->line();
    const auto& member = expr.member();

    switch (member.kind) {
        case MemberAccess::Kind::Field:
            useClassLayoutOf(*expr.object());
            emit(expr.object());
            OpGetFieldWriter(chunk(), line, member.field).withSpan(expr.span()).write();
            break;
        case MemberAccess::Kind::Method:
            // A method as a value: bound to its instance.
            if (member.isVirtual) {
                useClassLayoutOf(*expr.object());
                emit(expr.object());
                OpMethodWriter(chunk(), line, member.methodIndex).withSpan(expr.span()).write();
                m_env->incStack(chunk());
            }
            else {
                emitMethod(*member.method, expr.name());
                emit(expr.object());
            }

            OpBindMethodWriter(chunk(), line).write();
            m_env->decStack(chunk());
            break;
        case MemberAccess::Kind::NativeMethod:
            OpConstantWriter(chunk(), line, createNativeFunctionConstant(member.native, chunk().constantObjects()))
                .write();
            m_env->incStack(chunk());
            emitReceiver(expr);
            OpBindMethodWriter(chunk(), line).write();
            m_env->decStack(chunk());
            break;
        case MemberAccess::Kind::NativeProperty:
            // T78a: the getter, called with the instance.
            OpConstantWriter(chunk(), line, createNativeFunctionConstant(member.native, chunk().constantObjects()))
                .write();
            m_env->incStack(chunk());
            emit(expr.object());
            emitPropertyObject(*expr.object(), member, line);
            OpCallWriter(chunk(), line, 1).withSpan(expr.span()).write();
            m_env->decStack(chunk(), 2);
            m_env->incStack(chunk());
            emitNativeEnumTag(member.native, line);
            break;
        case MemberAccess::Kind::ErrorField:
            // T42: `e.message`, `e.code`, `e.trace`.
            emit(expr.object());
            OpErrorWriter(chunk(), line, member.errorOperation).write();
            break;
        case MemberAccess::Kind::TupleElement:
        case MemberAccess::Kind::VariantField:
            // T62: `t.0`; T64: `c.0`, `r.width` (the value of a variant is a tuple of its fields in the VM).
            emit(expr.object());
            OpTupleWriter(chunk(), line, TupleOperation::Get, member.field).write();
            break;
        case MemberAccess::Kind::None:
        case MemberAccess::Kind::Container:
        case MemberAccess::Kind::Enum:
        case MemberAccess::Kind::VariantMethod:
        case MemberAccess::Kind::Signal:
            // The methods of the containers and of the enums are only called (E0313).
            throw InternalCompilerError("code generation", "a member access without analysis", expr.name());
    }

    return Variant();
}

void Compiler::emitReceiver(const GetExpr& expr)
{
    emit(expr.object());
    // T58: `x.toString()` of a printable value whose type is known only at run time (a union, a `T : printable`) passes
    // its text to `strings::toString`.
    const auto* native = expr.member().native;
    const auto& type = expr.object()->analyzedType();

    if (native && type && !native->type.parameters().empty() &&
        isConvertedToText(native, native->type.parameters().front(), *type)) {
        OpFormatWriter(chunk(), expr.name()->line(), Variant(RawString()).toConstant(chunk().constantObjects()))
            .write();
    }
}

Variant Compiler::visit(const SetExpr& expr)
{
    if (expr.member().kind == MemberAccess::Kind::NativeProperty) {
        // T78a: the setter, called with the instance and the value (it returns the value). Compound: the instance is
        // kept in its slot and read again by the getter.
        const auto line = expr.name()->line();
        const auto& property = *expr.member().property;
        const auto* setter = property.setter.get();

        if (expr.member().input) {
            // U21.
            const auto* module =
                (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();
            const auto overloads = module ? module->overloads("$input") : std::vector<const NativeFunction*>{};
            setter = overloads.empty() ? setter : overloads.front();
        }

        OpConstantWriter(chunk(), line, createNativeFunctionConstant(setter, chunk().constantObjects())).write();
        m_env->incStack(chunk());
        emit(expr.object());
        emitPropertyObject(*expr.object(), expr.member(), line);

        if (expr.isCompound()) {
            const auto& operation = static_cast<const BinaryExpr&>(*expr.value());
            const auto object = m_env->stackSize() - 1;
            OpConstantWriter(
                chunk(), line, createNativeFunctionConstant(property.getter.get(), chunk().constantObjects()))
                .write();
            m_env->incStack(chunk());
            OpLocalVariableWriter(chunk(), line, object).write();
            m_env->incStack(chunk());
            OpCallWriter(chunk(), line, 1).withSpan(operation.leftExpr()->span()).write();
            m_env->decStack(chunk(), 2);
            m_env->incStack(chunk());
            emitBinaryOperator(operation);
        }
        else {
            emit(expr.value());
        }

        OpCallWriter(chunk(), line, 2).withSpan(expr.span()).write();
        m_env->decStack(chunk(), 3);
        m_env->incStack(chunk());
        return Variant();
    }

    if (expr.isCompound()) {
        // T41: object (kept in its slot); copy, GetField; the right operand; the operator; SetField. The object is
        // evaluated once.
        const auto& operation = static_cast<const BinaryExpr&>(*expr.value());
        const auto line = expr.name()->line();
        useClassLayoutOf(*expr.object());
        emit(expr.object());
        OpLocalVariableWriter(chunk(), line, m_env->stackSize() - 1).write();
        m_env->incStack(chunk());
        OpGetFieldWriter(chunk(), line, expr.member().field).withSpan(operation.leftExpr()->span()).write();
        emitBinaryOperator(operation);
        OpSetFieldWriter(chunk(), line, expr.member().field).withSpan(expr.span()).write();
        m_env->decStack(chunk());
        return Variant();
    }

    if (expr.member().kind != MemberAccess::Kind::Field) {
        throw InternalCompilerError("code generation", "an assignment of a member that is not a field", expr.name());
    }

    useClassLayoutOf(*expr.object());
    emit(expr.object());
    emit(expr.value());
    OpSetFieldWriter(chunk(), expr.name()->line(), expr.member().field).withSpan(expr.span()).write();
    // The value stays on the stack (assignment is an expression).
    m_env->decStack(chunk());
    return Variant();
}

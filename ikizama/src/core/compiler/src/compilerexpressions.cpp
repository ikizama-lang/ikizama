// Compiler: the code of the expressions, but the calls and the members (compilercalls.cpp).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/common/opwriter.h>

#include <algorithm>
#include <utility>
#include <cassert>
#include <limits>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::optional<OpCode> Compiler::typedBinary(const BinaryExpr& expr) const
{
    if (expr.operatorMethod()) {
        return std::nullopt;
    }

    const auto& left = expr.leftExpr()->analyzedType();
    const auto& right = expr.rightExpr()->analyzedType();
    const auto op = Token::opBinaryFromTokenType(expr.operatorToken()->type());

    if (!left || !right || !op || left->kind() != right->kind()) {
        return std::nullopt;
    }

    if (left->kind() == VariableType::Int && isIntOperator(*op)) {
        return OpCode::BinaryInt;
    }

    if (left->kind() == VariableType::Real && isRealOperator(*op)) {
        return OpCode::BinaryReal;
    }

    return std::nullopt;
}

Variant Compiler::visit(const BinaryExpr& expr)
{
    emitChain(expr);
    return Variant();
}

Variant Compiler::visit(const LogicalExpr& expr)
{
    emitChain(expr);
    return Variant();
}

void Compiler::emitChain(const Expr& root)
{
    // The left spine with a loop (T16b), down to the leftmost operand or to a node folded to a constant (a
    // single instruction, emitted by emit()). Each operator node then finds its left value on the stack.
    const auto spine = leftSpine(root, [](const Expr& node) { return !node.constantValue().has_value(); });
    assert(!spine.empty() && spine.back() == &root);

    emit(chainLeft(*spine.front()));

    for (const auto* node : spine) {
        if (node->type() == Expr::Type::BINARY) {
            emitBinaryOperator(static_cast<const BinaryExpr&>(*node));
        }
        else {
            emitLogicalOperator(static_cast<const LogicalExpr&>(*node));
        }
    }
}

void Compiler::emitBinaryOperator(const BinaryExpr& expr)
{
    // T34d: the method of a class.
    if (const auto& method = expr.operatorMethod()) {
        emitOperatorMethod(*method, method->right ? *expr.rightExpr() : *expr.leftExpr(), expr.rightExpr(), expr);
        return;
    }

    const auto op = Token::opBinaryFromTokenType(expr.operatorToken()->type());
    assert(op.has_value());
    const auto line = expr.operatorToken()->line();

    // T39: two numbers.
    if (const auto typed = typedBinary(expr)) {
        const auto& right = expr.rightExpr();

        if (&expr == m_fusedCondition && isComparison(*op) && expr.entryTags().empty()) {
            // The condition of an `if` or a loop: its operands stay for the jump (writeConditionJump()).
            m_fusedCondition = nullptr;
            emit(right);
            m_conditionJump.emplace(*typed == OpCode::BinaryInt ? OpCode::JumpIfNotInt : OpCode::JumpIfNotReal, *op);
            m_env->decStack(chunk());
            return;
        }

        if (const auto& constant = right->constantValue(); constant && right->entryTags().empty()) {
            OpTypedBinaryConstantWriter(
                chunk(),
                line,
                *typed == OpCode::BinaryInt ? OpCode::BinaryIntConstant : OpCode::BinaryRealConstant,
                *op,
                constant->toConstant(chunk().constantObjects()))
                .withSpan(expr.span())
                .write();
            return;
        }

        emit(right);
        OpTypedBinaryWriter(chunk(), line, *typed, *op).withSpan(expr.span()).write();
        m_env->decStack(chunk());
        return;
    }

    emit(expr.rightExpr());
    OpBinaryWriter(chunk(), line, *op).withSpan(expr.span()).write();
    m_env->decStack(chunk());
}

void Compiler::emitOperatorMethod(const OperatorMethod& method,
                                  const Expr& receiver,
                                  const std::shared_ptr<Expr>& right,
                                  const Expr& operation)
{
    // The left operand (or the only one) is on the stack, in this slot: `a.add(b)` takes it as the instance, the other
    // ones (`b.addRight(a)`, a method of the host) as an argument, copied, and the result replaces it.
    const auto line = operation.line();
    const auto slot = m_env->stackSize() - 1;
    const bool virtualCall = method.member.kind == MemberAccess::Kind::Method;
    useClassLayoutOf(receiver);

    if (virtualCall && !method.right) {
        // a -> function a -> function a b -> result
        OpMethodWriter(chunk(), line, method.member.methodIndex).withSpan(operation.span()).write();
        m_env->incStack(chunk());

        if (right) {
            emit(right);
        }
    }
    else {
        if (virtualCall) {
            // a -> a b -> a function b
            emit(right);
            OpMethodWriter(chunk(), line, method.member.methodIndex).withSpan(operation.span()).write();
            m_env->incStack(chunk());
        }
        else {
            // a -> a function, then the instance and the operand in their order
            OpConstantWriter(
                chunk(), line, createNativeFunctionConstant(method.member.native, chunk().constantObjects()))
                .write();
            m_env->incStack(chunk());

            if (method.right) {
                emit(right);
            }
        }

        OpLocalVariableWriter(chunk(), line, slot).write();
        m_env->incStack(chunk());

        if (!virtualCall && !method.right && right) {
            emit(right);
        }
    }

    const ikisize_t arguments = right ? 2 : 1;
    OpCallWriter(chunk(), line, arguments).withSpan(operation.span()).write();
    m_env->decStack(chunk(), arguments + 1);
    m_env->incStack(chunk());

    if (virtualCall && !method.right) {
        return;
    }

    // a result -> result
    OpLocalVariableSetWriter(chunk(), line, slot).write();
    OpPopWriter(chunk(), line).write();
    m_env->decStack(chunk());
}

Variant Compiler::visit(const GroupingExpr& expr)
{
    emit(expr.expr());

    return Variant();
}

Variant Compiler::visit(const LiteralExpr& expr)
{
    if (expr.literal()->type() == Token::TokenType::BYTES) {
        // T65: the bytes of the literal (a RawString lexeme).
        OpConstantWriter(
            chunk(),
            expr.literal()->line(),
            createConstant(expr.literal()->lexeme().toString(), chunk().constantObjects(), IkiObjectType::Bytes))
            .write();
        m_env->incStack(chunk());
        return Variant();
    }

    OpConstantWriter(chunk(), expr.literal()->line(), expr.literal()->lexeme().toConstant(chunk().constantObjects()))
        .write();
    m_env->incStack(chunk());

    return Variant();
}

Variant Compiler::visit(const UnaryExpr& expr)
{
    emit(expr.rightExpr());

    // T34d: `-v` is `v.negate()`.
    if (const auto& method = expr.operatorMethod()) {
        emitOperatorMethod(*method, *expr.rightExpr(), {}, expr);
        return Variant();
    }

    const auto op = Token::opUnaryFromTokenType(expr.operatorToken()->type());
    assert(op.has_value());

    // T39: a number.
    if (const auto& type = expr.rightExpr()->analyzedType()) {
        if (type->kind() == VariableType::Int && isIntOperator(*op)) {
            OpTypedUnaryWriter(chunk(), expr.operatorToken()->line(), OpCode::UnaryInt, *op)
                .withSpan(expr.span())
                .write();
            return Variant();
        }

        if (type->kind() == VariableType::Real && isRealOperator(*op)) {
            OpTypedUnaryWriter(chunk(), expr.operatorToken()->line(), OpCode::UnaryReal, *op)
                .withSpan(expr.span())
                .write();
            return Variant();
        }
    }

    OpUnaryWriter(chunk(), expr.operatorToken()->line(), *op).withSpan(expr.span()).write();

    return Variant();
}

Variant Compiler::visit(const VariableExpr& expr)
{
    // T27: a library function is a constant (the overload chosen by the analysis).
    if (const auto* native = expr.native(); native) {
        OpConstantWriter(chunk(), expr.name()->line(), createNativeFunctionConstant(native, chunk().constantObjects()))
            .write();
        m_env->incStack(chunk());
        return Variant();
    }

    // T64: a variant without data.
    if (!expr.variantOf().empty()) {
        OpVariantWriter(chunk(),
                        expr.name()->line(),
                        VariantOperation::New,
                        static_cast<ikisize_t>(expr.variantIndex()),
                        enumDescriptor(m_enums.at(expr.variantOf())))
            .write();
        m_env->incStack(chunk());
        return Variant();
    }

    if (const auto resolution = resolveForEmit(expr.name())) {
        writeLoad(*resolution, expr.name()->line());
    }
    else {
        OpConstantWriter(chunk(), expr.name()->line(), createConstant()).write(); // placeholder, see compile()
        m_env->incStack(chunk());
    }

    return Variant();
}

Variant Compiler::visit(const AssignmentExpr& expr)
{
    const auto resolution = resolveForEmit(expr.name());

    // T39: an assignment to a local whose value is not used.
    if (&expr == m_discardedAssignment && resolution && resolution->kind == Resolution::Kind::Local &&
        expr.entryTags().empty()) {
        m_discardedAssignment = nullptr;
        m_assignmentDiscarded = true;

        if (const auto amount = incrementAmount(expr, resolution->index)) {
            OpIncrementLocalWriter(chunk(), expr.name()->line(), resolution->index, *amount)
                .withSpan(expr.value()->span())
                .write();
            // The value that the statement drops, not on the stack.
            m_env->incStack(chunk());
        }
        else {
            emit(expr.value());
            OpLocalVariableStoreWriter(chunk(), expr.name()->line(), resolution->index).write();
        }

        return Variant();
    }

    emit(expr.value());

    if (!resolution) {
        // Reported by resolveForEmit(): the value stays as the (unused) result.
    }
    else if (resolution->kind == Resolution::Kind::Local) {
        OpLocalVariableSetWriter(chunk(), expr.name()->line(), resolution->index).write();
    }
    else {
        OpUpvalueVariableSetWriter(chunk(), expr.name()->line(), resolution->index).write();
    }

    // The assigned value stays on the stack as the value of the assignment expression (`a = b = 1`).

    return Variant();
}

std::optional<ikisize_t> Compiler::incrementAmount(const AssignmentExpr& expr, ikisize_t slot)
{
    // `i = i + k` (also `i += k`) and `i = i - k` with ints, k a constant from 0 to 2^31 - 1.
    if (expr.value()->type() != Expr::Type::BINARY || expr.value()->constantValue() ||
        !expr.value()->entryTags().empty()) {
        return std::nullopt;
    }

    const auto& binary = static_cast<const BinaryExpr&>(*expr.value());
    const auto op = Token::opBinaryFromTokenType(binary.operatorToken()->type());

    if (typedBinary(binary) != OpCode::BinaryInt ||
        (op != OpBinaryOperatorType::Plus && op != OpBinaryOperatorType::Minus)) {
        return std::nullopt;
    }

    const auto& left = binary.leftExpr();
    const auto& amount = binary.rightExpr()->constantValue();

    if (left->type() != Expr::Type::VARIABLE || left->constantValue() || !left->entryTags().empty() || !amount ||
        !std::holds_alternative<ikiint64_t>(*amount)) {
        return std::nullopt;
    }

    const auto k = std::get<ikiint64_t>(*amount);
    const auto& variable = static_cast<const VariableExpr&>(*left);

    if (k < 0 || k > std::numeric_limits<ikisize_t>::max() || variable.native() ||
        labelName(variable.name()) != labelName(expr.name())) {
        return std::nullopt;
    }

    // As the load of the variable would (marked as used); the same local as the target.
    const auto resolution = resolve(variable.name(), m_env, m_currentContext, true);

    if (resolution.kind != Resolution::Kind::Local || resolution.index != slot) {
        return std::nullopt;
    }

    const auto value = static_cast<ikisize_t>(k);
    return op == OpBinaryOperatorType::Plus ? value : -value;
}

void Compiler::emitLogicalOperator(const LogicalExpr& expr)
{
    const auto& op = expr.operatorToken();

    // Short-circuit (same scheme as clox): the left value (already on the stack) stays as the result when it
    // decides the outcome, otherwise it is popped and replaced by the right value.
    //   a and b:  a; GotoIfFalseNoPop end; Pop; b; end:
    //   a or b:   a; GotoIfFalseNoPop right; Goto end; right: Pop; b; end:

    if (op->type() == Token::TokenType::QUESTION_QUESTION) {
        // T57: a ?? b:  a; LocalVariable top; TypeTest none; GotoIfFalse end; Pop; b; end:
        emitIsNoneOnTop(op->line());
        const auto pcJumpToEnd = chunk().codeSize();
        OpGotoIfFalseWriter(chunk(), op->line(), 0).write();
        m_env->decStack(chunk());
        OpPopWriter(chunk(), op->line()).write();
        m_env->decStack(chunk());
        emit(expr.rightExpr());
        OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcJumpToEnd);
    }
    else if (op->type() == Token::TokenType::AND) {
        const auto pcJumpToEnd = chunk().codeSize();
        OpGotoIfFalseNoPopWriter(chunk(), op->line(), 0).write();

        OpPopWriter(chunk(), op->line()).write();
        m_env->decStack(chunk());
        emit(expr.rightExpr());

        OpGotoIfFalseNoPopWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcJumpToEnd);
    }
    else {
        const auto pcJumpToRight = chunk().codeSize();
        OpGotoIfFalseNoPopWriter(chunk(), op->line(), 0).write();
        const auto pcJumpToEnd = chunk().codeSize();
        OpGotoWriter(chunk(), op->line(), 0).write();

        OpGotoIfFalseNoPopWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcJumpToRight);
        OpPopWriter(chunk(), op->line()).write();
        m_env->decStack(chunk());
        emit(expr.rightExpr());

        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcJumpToEnd);
    }
}

Variant Compiler::visit(const TupleExpr& expr)
{
    // T62.
    for (const auto& element : expr.elements()) {
        emit(element);
    }

    const auto count = static_cast<ikisize_t>(expr.elements().size());
    OpTupleWriter(chunk(), expr.paren()->line(), TupleOperation::New, count).withSpan(expr.span()).write();
    m_env->decStack(chunk(), count);
    m_env->incStack(chunk());
    return Variant();
}

void Compiler::emitElement(ikisize_t slot, const std::vector<std::size_t>& path, ikisize_t line)
{
    // T62: the element of the tuple in a slot, through the path of indices of a pattern.
    OpLocalVariableWriter(chunk(), line, slot).write();
    m_env->incStack(chunk());

    for (const auto index : path) {
        OpTupleWriter(chunk(), line, TupleOperation::Get, static_cast<ikisize_t>(index)).write();
    }
}

Variant Compiler::visit(const DestructureExpr& expr)
{
    // T62: the tuple stays as the value of the expression; every name takes its element (checked by the analysis).
    const auto line = expr.equals()->line();
    emit(expr.value());
    const auto slot = m_env->stackSize() - 1;
    const auto& valueType = expr.value()->analyzedType();
    DiagnosticBag reported; // by the analysis
    ExpressionAnalyzer::matchPattern(
        expr.target(),
        valueType,
        expr.value()->span(),
        reported,
        [&](const Pattern& leaf, const std::vector<std::size_t>& path, const std::optional<Type>& elementType) {
            const auto resolution = resolveForEmit(leaf.name);

            if (!resolution) {
                return;
            }

            emitElement(slot, path, line);

            if (elementType && resolution->symbol && resolution->symbol->type) {
                emitEntryTags(entryTags(*elementType, *resolution->symbol->type), line);
            }

            if (resolution->kind == Resolution::Kind::Local) {
                OpLocalVariableSetWriter(chunk(), line, resolution->index).write();
            }
            else {
                OpUpvalueVariableSetWriter(chunk(), line, resolution->index).write();
            }

            OpPopWriter(chunk(), line).write();
            m_env->decStack(chunk());
        });
    return Variant();
}

Variant Compiler::visit(const ListExpr& expr)
{
    for (const auto& element : expr.elements()) {
        emit(element);
    }

    const auto count = static_cast<ikisize_t>(expr.elements().size());
    OpNewListWriter(chunk(), expr.bracket()->line(), count).write();
    m_env->decStack(chunk(), count);
    m_env->incStack(chunk());

    // T35: a deque, a heap, made from the list.
    if (const auto& type = expr.analyzedType(); type && type->kind() != VariableType::List) {
        OpContainerWriter(
            chunk(),
            expr.bracket()->line(),
            type->kind() == VariableType::Deque ? ContainerOperation::ToDeque : ContainerOperation::ToHeap)
            .withSpan(expr.span())
            .write();
    }

    return Variant();
}

Variant Compiler::visit(const MapExpr& expr)
{
    // T35: a set, made from the list of its elements.
    if (const auto& type = expr.analyzedType(); type && type->kind() == VariableType::Set) {
        for (const auto& [key, value] : expr.entries()) {
            emit(key);
        }

        const auto count = static_cast<ikisize_t>(expr.entries().size());
        OpNewListWriter(chunk(), expr.brace()->line(), count).write();
        m_env->decStack(chunk(), count);
        m_env->incStack(chunk());
        OpContainerWriter(chunk(), expr.brace()->line(), ContainerOperation::ToSet).withSpan(expr.span()).write();
        return Variant();
    }

    for (const auto& [key, value] : expr.entries()) {
        emit(key);
        emit(value);
    }

    const auto count = static_cast<ikisize_t>(expr.entries().size());
    OpNewMapWriter(chunk(), expr.brace()->line(), count).write();
    m_env->decStack(chunk(), 2 * count);
    m_env->incStack(chunk());
    return Variant();
}

Variant Compiler::visit(const IndexExpr& expr)
{
    if (expr.isCompound()) {
        // T41: container, index (kept in their slots); copies, Index; the right operand; the operator; IndexSet.
        const auto& operation = static_cast<const BinaryExpr&>(*expr.value());
        const auto line = expr.bracket()->line();
        emit(expr.object());
        emit(expr.index());
        const auto slot = m_env->stackSize() - 2;
        OpLocalVariableWriter(chunk(), line, slot).write();
        OpLocalVariableWriter(chunk(), line, slot + 1).write();
        m_env->incStack(chunk(), 2);
        OpContainerWriter(chunk(), line, ContainerOperation::Index).withSpan(operation.leftExpr()->span()).write();
        m_env->decStack(chunk());
        emitBinaryOperator(operation);
        OpContainerWriter(chunk(), line, ContainerOperation::IndexSet).withSpan(expr.span()).write();
        m_env->decStack(chunk(), 2);
        return Variant();
    }

    emit(expr.object());
    emit(expr.index());

    if (expr.value()) {
        emit(expr.value());
    }

    OpContainerWriter(
        chunk(), expr.bracket()->line(), expr.value() ? ContainerOperation::IndexSet : ContainerOperation::Index)
        .withSpan(expr.span())
        .write();
    m_env->decStack(chunk(), expr.value() ? 2 : 1);
    return Variant();
}

Constant Compiler::enumDescriptor(const EnumInfo& info)
{
    // T28b: the code knows its values (an enum of a compiled library: checked when the program is linked).
    info.used = true;
    return Variant(info.descriptor()).toConstant(chunk().constantObjects());
}

Variant Compiler::visit(const InterpolationExpr& expr)
{
    // T44a: the texts and the formatted values, joined in order. T40: one Concat instruction joins them in one
    // allocation; the values of type none, bool, int and real without a specification are converted by it (the same text
    // as Format with the empty specification), the other ones are formatted first; a string value without a
    // specification is used as it is.
    const auto line = expr.line();
    ikisize_t pieces = 0;
    // Whether the only piece is a string (nothing to join).
    bool onlyString = false;
    const auto text = [&](const RawString& value) {
        OpConstantWriter(chunk(), line, Variant(value).toConstant(chunk().constantObjects())).write();
        m_env->incStack(chunk());
        ++pieces;
        onlyString = pieces == 1;
    };
    const auto& texts = expr.texts();

    if (!texts.front().empty()) {
        text(texts.front());
    }

    for (std::size_t i = 0; i < expr.placeholders().size(); ++i) {
        const auto& placeholder = expr.placeholders()[i];
        emit(placeholder.value);
        ++pieces;
        const auto spec = placeholder.spec ? placeholder.spec->lexeme().toString() : RawString();
        const auto& type = placeholder.value->analyzedType();
        // T31: an enum value by its name, a string.
        const bool isEnum = type && type->isEnum();

        if (isEnum) {
            OpEnumWriter(chunk(), line, EnumOperation::QualifiedName, enumDescriptor(m_enums.at(type->classId())))
                .write();
        }

        const auto kind = type ? type->kind() : VariableType::Error;
        const bool isText = isEnum || kind == VariableType::String;
        const bool isScalar = kind == VariableType::None || kind == VariableType::Bool || kind == VariableType::Int ||
                              kind == VariableType::Real;
        if (!spec.empty() || (!isText && !isScalar)) {
            OpFormatWriter(chunk(), line, Variant(spec).toConstant(chunk().constantObjects())).write();
        }

        onlyString = pieces == 1 && (isText || !spec.empty() || !isScalar);

        if (!texts[i + 1].empty()) {
            text(texts[i + 1]);
        }
    }

    if (pieces == 0) {
        text(RawString());
    }

    if (!onlyString) {
        OpConcatWriter(chunk(), line, pieces).write();
        m_env->decStack(chunk(), pieces - 1);
    }

    return Variant();
}

Variant Compiler::visit(const IsExpr& expr)
{
    // T32: the value, then the test of its type.
    emit(expr.operand());
    const auto& tested = *expr.testedType();
    OpTypeTestWriter(
        chunk(), expr.line(), TypeTestOperation::Is, Variant(tested.signature()).toConstant(chunk().constantObjects()))
        .write();
    return Variant();
}

Variant Compiler::visit(const TypeofExpr& expr)
{
    // T32: a union: the type of the value, at run time.
    if (const auto& operandType = expr.operand()->analyzedType(); operandType && operandType->isUnion()) {
        emit(expr.operand());
        OpTypeTestWriter(chunk(),
                         expr.line(),
                         TypeTestOperation::Name,
                         Variant(operandType->signature()).toConstant(chunk().constantObjects()))
            .write();
        return Variant();
    }

    // A constant (folded by emit()): the operand is not evaluated.
    const auto& type = expr.operand()->analyzedType();
    const RawString text = type ? type->structuralString() : RawString();
    OpConstantWriter(chunk(), expr.line(), Variant(text).toConstant(chunk().constantObjects())).write();
    m_env->incStack(chunk());
    return Variant();
}

void Compiler::emitIsNoneOnTop(ikisize_t line)
{
    // T57: a copy of the value on top of the stack (it is the slot of the stack size - 1), tested: `value bool`.
    OpLocalVariableWriter(chunk(), line, m_env->stackSize() - 1).write();
    m_env->incStack(chunk());
    OpTypeTestWriter(chunk(),
                     line,
                     TypeTestOperation::Is,
                     Variant(Type(VariableType::None).signature()).toConstant(chunk().constantObjects()))
        .write();
}

Variant Compiler::visit(const OptionalChainExpr& expr)
{
    // T57: the chain; each `?.` over none jumps past it with the none on top, from where it was (a native method has
    // its function below its instance): the values below it are dropped and the result is none.
    //   chain; Goto end; (for each other height) pad: Pop...; Constant none; Goto end; end:
    const auto stackSize = m_env->stackSize();
    m_chains.emplace_back();

    try {
        emit(expr.chain());
    } catch (...) {
        m_chains.pop_back();
        throw;
    }

    auto jumps = std::move(m_chains.back());
    m_chains.pop_back();

    if (jumps.empty()) {
        return Variant();
    }

    const auto line = expr.line();
    std::vector<ikisize_t> toEnd;
    // The jumps with the none where the result goes need no pad.
    std::vector<ChainJump> pads;

    for (const auto& jump : jumps) {
        if (jump.stackSize == stackSize + 1) {
            toEnd.push_back(jump.pc);
        }
        else {
            pads.push_back(jump);
        }
    }

    std::sort(
        pads.begin(), pads.end(), [](const ChainJump& a, const ChainJump& b) { return a.stackSize < b.stackSize; });
    if (!pads.empty()) {
        toEnd.push_back(chunk().codeSize());
        OpGotoWriter(chunk(), line, 0).write();
    }

    for (std::size_t i = 0; i < pads.size();) {
        const auto height = pads[i].stackSize;

        for (; i < pads.size() && pads[i].stackSize == height; ++i) {
            OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pads[i].pc);
        }

        // Here the stack has `height` values (the bookkeeping has stackSize + 1, the result of the chain).
        m_env->incStack(chunk(), height - stackSize - 1);

        for (auto n = height; n > stackSize; --n) {
            OpPopWriter(chunk(), line).write();
        }

        m_env->decStack(chunk(), height - stackSize);
        OpConstantWriter(chunk(), line, createConstant()).write();
        m_env->incStack(chunk());

        if (i < pads.size()) {
            toEnd.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
        }
    }

    for (const auto pc : toEnd) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return Variant();
}

Variant Compiler::visit(const PropagateExpr& expr)
{
    const auto line = expr.question()->line();

    if (expr.isChaining()) {
        // T57: `x?.m` over none: the value; none jumps to the end of the chain, with it on top.
        //   x; LocalVariable top; TypeTest none; GotoIfFalse on; Goto <end of the chain>; on:
        emit(expr.operand());
        emitIsNoneOnTop(line);
        const auto pcOn = chunk().codeSize();
        OpGotoIfFalseWriter(chunk(), line, 0).write();
        m_env->decStack(chunk());

        if (m_chains.empty()) {
            throw InternalCompilerError("code generation", "`?.` outside of an optional chain");
        }

        m_chains.back().push_back(ChainJump{chunk().codeSize(), m_env->stackSize()});
        OpGotoWriter(chunk(), line, 0).write();
        OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcOn);
        return Variant();
    }

    // T42: the value; when it is an error, the function returns it (the script panics with it).
    emit(expr.operand());
    OpErrorWriter(chunk(), line, ErrorOperation::Check).write();
    m_env->incStack(chunk());
    const auto pcCheck = chunk().codeSize();
    OpGotoIfFalseWriter(chunk(), line, 0).write();
    m_env->decStack(chunk());

    if (function()->type() == Function::Type::Script) {
        // A panic, which a finally block may do.
        OpErrorWriter(chunk(), line, ErrorOperation::Panic).withSpan(expr.span()).write();
    }
    else {
        emitReturn(line, "`?`", expr.question()->span());
    }

    OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcCheck);
    return Variant();
}

Variant Compiler::visit(const ErrorExpr& expr)
{
    // T50: a missing expression (only in programs with syntax errors, compiled for the semantic model): a placeholder.
    OpConstantWriter(chunk(), expr.line(), createConstant()).write();
    m_env->incStack(chunk());
    return Variant();
}

Variant Compiler::visit(const IfExpr& expr)
{
    // T56: each condition jumps to the next one when false; each value jumps to the end.
    std::vector<ikisize_t> toEnd;

    for (const auto& branch : expr.branches()) {
        emit(branch.condition);
        const auto toNext = chunk().codeSize();
        OpGotoIfFalseWriter(chunk(), branch.keyword->line(), -1).write();
        m_env->decStack(chunk());
        emit(branch.value);
        // One value is left by the whole expression: the one of the last branch counts.
        m_env->decStack(chunk());
        toEnd.push_back(chunk().codeSize());
        OpGotoWriter(chunk(), branch.keyword->line(), 0).write();
        OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(toNext);
    }

    emit(expr.elseValue());

    for (const auto pc : toEnd) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return Variant();
}

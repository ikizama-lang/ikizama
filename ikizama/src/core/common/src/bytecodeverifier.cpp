#include <ikizama/core/common/bytecodeverifier.h>

#include <ikizama/core/common/enums.h>
#include <ikizama/core/common/formatting.h>

#include <ikizama/core/common/opmapper.h>

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace ::ikizama::core::common;

namespace {

class FunctionVerifier
{
    // T42: the stack heights of the handlers of runtime errors registered at an instruction, innermost last.
    using Handlers = std::vector<ikisize_t>;

public:
    explicit FunctionVerifier(const Function& function)
        : m_function(function)
        , m_chunk(function.chunk())
        , m_code(function.chunk().code())
        , m_size(static_cast<std::size_t>(function.chunk().codeSize()))
    {
    }

    // Returns the maximum height of the stack of the function.
    [[nodiscard]] ikisize_t verify()
    {
        decode();
        checkOperands();
        checkStack();
        // T38: the room that the VM gives the frame: the highest stack at the start of an instruction (an instruction
        // never leaves more than it finds at the next one).
        ikisize_t highest = m_function.arity();

        for (const auto height : m_heights) {
            highest = std::max(highest, height);
        }

        return highest;
    }

private:
    [[noreturn]] void fail(std::size_t offset, const std::string& message) const
    {
        throw BytecodeVerificationException(&m_function, offset, message);
    }

    OpCode opAt(std::size_t offset) const
    {
        return static_cast<OpCode>(m_code[offset]);
    }

    template <typename T>
    T read(std::size_t offset) const
    {
        return readInstruction<T>(m_code + offset);
    }

    // Splits the code in instructions: known opcodes, every operand inside the code, Return at the end.
    void decode()
    {
        if (m_size == 0) {
            fail(0, "empty code");
        }

        m_starts.assign(m_size, false);
        std::size_t offset = 0;
        std::size_t last = 0;

        while (offset < m_size) {
            const auto op = m_code[offset];

            if (op >= OP_CODE_ENUM_SIZE) {
                fail(offset, "unknown opcode " + std::to_string(op));
            }

            if (OP_CODE_SIZE[op] > m_size - offset) {
                fail(offset, "truncated instruction " + std::string(magic_enum::enum_name(static_cast<OpCode>(op))));
            }

            m_starts[offset] = true;
            last = offset;
            offset += OP_CODE_SIZE[op];
        }

        if (opAt(last) != OpCode::Return) {
            fail(last, "the code does not end with Return");
        }
    }

    void checkJumpTarget(std::size_t offset, ikisize_t target) const
    {
        if (target < 0 || static_cast<std::size_t>(target) >= m_size || !m_starts[static_cast<std::size_t>(target)]) {
            fail(offset, "jump to " + std::to_string(target) + ", not the start of an instruction");
        }
    }

    const Constant& constantAt(std::size_t offset, ikisize_t index) const
    {
        if (index < 0 || index >= m_chunk.constantsSize()) {
            fail(offset,
                 "constant index " + std::to_string(index) + " out of range (" +
                     std::to_string(m_chunk.constantsSize()) + " constants)");
        }

        return m_chunk.constants()[index];
    }

    // T64: the descriptor of an enum with data (the second pass reads it again: the first one checked it).
    EnumDescriptor variantDescriptor(std::size_t offset, ikisize_t index) const
    {
        const auto& constant = constantAt(offset, index);

        if (constant.p.data.type == ConstantType::IkiObject &&
            constant.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
            if (auto descriptor = EnumDescriptor::parse(*constant.p.data.as.ikiObject->toRawStringPtr());
                descriptor && descriptor->hasData()) {
                return std::move(*descriptor);
            }
        }

        fail(offset, "Variant refers to a constant that is not the descriptor of an enum with data");
    }

    static const Function* functionOf(const Constant& constant)
    {
        if (constant.p.data.type == ConstantType::IkiObject && constant.p.data.as.ikiObject != nullptr &&
            constant.p.data.as.ikiObject->type() == IkiObjectType::Function) {
            return constant.p.data.as.ikiObject->toFunctionPtr()->get();
        }

        return nullptr;
    }

    // T39.
    void checkTypedOperator(std::size_t offset, OpCode op, OpBinaryOperatorType oper) const
    {
        const bool intOperation = op == OpCode::BinaryInt || op == OpCode::BinaryIntConstant;

        if (!(intOperation ? isIntOperator(oper) : isRealOperator(oper))) {
            fail(offset,
                 "invalid operator " + std::to_string(static_cast<int>(oper)) + " of " +
                     std::string(magic_enum::enum_name(op)));
        }
    }

    void checkUpvalueIndex(std::size_t offset, ikisize_t index) const
    {
        if (index < 0 || static_cast<std::size_t>(index) >= m_function.upvalues().size()) {
            fail(offset,
                 "upvalue index " + std::to_string(index) + " out of range (" +
                     std::to_string(m_function.upvalues().size()) + " upvalues)");
        }
    }

    // The operands that do not depend on the stack, for every instruction (reachable or not).
    void checkOperands() const
    {
        for (std::size_t offset = 0; offset < m_size; offset += OP_CODE_SIZE[m_code[offset]]) {
            switch (opAt(offset)) {
                case OpCode::Constant: {
                    const auto& constant = constantAt(offset, read<OpConstantMapper>(offset).data.index);

                    if (functionOf(constant) != nullptr) {
                        fail(offset, "Constant refers to a function (only Closure can)");
                    }

                    if (constant.p.data.type == ConstantType::IkiObject &&
                        constant.p.data.as.ikiObject->type() == IkiObjectType::Class) {
                        fail(offset, "Constant refers to a class (only NewClass can)");
                    }

                    break;
                }
                case OpCode::Closure:
                    if (functionOf(constantAt(offset, read<OpClosureMapper>(offset).data.index)) == nullptr) {
                        fail(offset, "Closure refers to a constant that is not a function");
                    }

                    break;
                case OpCode::NewClass: {
                    const auto& constant = constantAt(offset, read<OpNewClassMapper>(offset).data.index);

                    if (constant.p.data.type != ConstantType::IkiObject ||
                        constant.p.data.as.ikiObject->type() != IkiObjectType::Class) {
                        fail(offset, "NewClass refers to a constant that is not a class");
                    }

                    break;
                }
                case OpCode::Method:
                    if (read<OpMethodMapper>(offset).data.index < 0) {
                        fail(offset, "negative method index");
                    }

                    break;
                case OpCode::TypeTest: {
                    const auto mapper = read<OpTypeTestMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >=
                        magic_enum::enum_count<TypeTestOperation>()) {
                        fail(offset,
                             "invalid type test operation " + std::to_string(static_cast<int>(mapper.data.operation)));
                    }

                    const auto& constant = constantAt(offset, mapper.data.index);

                    if (constant.p.data.type != ConstantType::IkiObject ||
                        constant.p.data.as.ikiObject->type() != IkiObjectType::RawString ||
                        !Type::parse(*constant.p.data.as.ikiObject->toRawStringPtr())) {
                        fail(offset, "TypeTest refers to a constant that is not a type");
                    }

                    break;
                }
                case OpCode::Enum: {
                    const auto mapper = read<OpEnumMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >= magic_enum::enum_count<EnumOperation>()) {
                        fail(offset,
                             "invalid enum operation " + std::to_string(static_cast<int>(mapper.data.operation)));
                    }

                    const auto& constant = constantAt(offset, mapper.data.index);

                    if (constant.p.data.type != ConstantType::IkiObject ||
                        constant.p.data.as.ikiObject->type() != IkiObjectType::RawString) {
                        fail(offset, "Enum refers to a constant that is not an enum descriptor");
                    }

                    const auto descriptor = EnumDescriptor::parse(*constant.p.data.as.ikiObject->toRawStringPtr());

                    if (!descriptor || descriptor->hasData()) {
                        fail(offset, "Enum refers to a constant that is not an enum descriptor");
                    }

                    break;
                }
                case OpCode::Variant: {
                    // T64: the descriptor of an enum with data, one of its variants.
                    const auto mapper = read<OpVariantMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >= magic_enum::enum_count<VariantOperation>()) {
                        fail(offset,
                             "invalid variant operation " + std::to_string(static_cast<int>(mapper.data.operation)));
                    }

                    const auto descriptor = variantDescriptor(offset, mapper.data.index);

                    if (mapper.data.variant < 0 ||
                        static_cast<std::size_t>(mapper.data.variant) >= descriptor.variants.size()) {
                        fail(offset, "invalid variant " + std::to_string(mapper.data.variant));
                    }

                    break;
                }
                case OpCode::Format: {
                    const auto& constant = constantAt(offset, read<OpFormatMapper>(offset).data.index);

                    if (constant.p.data.type != ConstantType::IkiObject ||
                        constant.p.data.as.ikiObject->type() != IkiObjectType::RawString) {
                        fail(offset, "Format refers to a constant that is not a string");
                    }

                    try {
                        std::ignore = formatting::parseSpec(*constant.p.data.as.ikiObject->toRawStringPtr());
                    } catch (const formatting::FormatError& error) {
                        fail(offset, std::string("Format: ") + error.what());
                    }

                    break;
                }
                case OpCode::Concat:
                    if (read<OpConcatMapper>(offset).data.count < 1) {
                        fail(offset, "Concat of less than one value");
                    }

                    break;
                case OpCode::NewList:
                    if (read<OpNewListMapper>(offset).data.count < 0) {
                        fail(offset, "negative element count");
                    }

                    break;
                case OpCode::NewMap:
                    if (read<OpNewMapMapper>(offset).data.count < 0) {
                        fail(offset, "negative entry count");
                    }

                    break;
                case OpCode::Container: {
                    const auto operation = static_cast<int>(read<OpContainerMapper>(offset).data.operation);

                    if (operation >= static_cast<int>(magic_enum::enum_count<ContainerOperation>())) {
                        fail(offset, "invalid container operation " + std::to_string(operation));
                    }

                    break;
                }
                case OpCode::GetField:
                    if (read<OpGetFieldMapper>(offset).data.index < 0) {
                        fail(offset, "negative field index");
                    }

                    break;
                case OpCode::SetField:
                    if (read<OpSetFieldMapper>(offset).data.index < 0) {
                        fail(offset, "negative field index");
                    }

                    break;
                case OpCode::Unary: {
                    const auto oper = static_cast<int>(read<OpUnaryMapper>(offset).data.oper);

                    if (oper >= static_cast<int>(magic_enum::enum_count<OpUnaryOperatorType>())) {
                        fail(offset, "invalid unary operator " + std::to_string(oper));
                    }

                    break;
                }
                case OpCode::Binary: {
                    const auto oper = static_cast<int>(read<OpBinaryMapper>(offset).data.oper);

                    if (oper >= static_cast<int>(magic_enum::enum_count<OpBinaryOperatorType>())) {
                        fail(offset, "invalid binary operator " + std::to_string(oper));
                    }

                    break;
                }
                case OpCode::Goto:
                    checkJumpTarget(offset, read<OpGotoMapper>(offset).data.pc);
                    break;
                case OpCode::GotoIfFalse:
                    checkJumpTarget(offset, read<OpGotoIfFalseMapper>(offset).data.pc);
                    break;
                case OpCode::GotoIfFalseNoPop:
                    checkJumpTarget(offset, read<OpGotoIfFalseNoPopMapper>(offset).data.pc);
                    break;
                case OpCode::TryBegin:
                    checkJumpTarget(offset, read<OpTryBeginMapper>(offset).data.pc);
                    break;
                case OpCode::ForRange:
                    checkJumpTarget(offset, read<OpForRangeMapper>(offset).data.pc);
                    break;
                // T39: the operators of each type; the constant of the right operand a number of that type.
                case OpCode::BinaryInt:
                case OpCode::BinaryReal: {
                    const auto mapper = read<OpTypedBinaryMapper>(offset);
                    checkTypedOperator(offset, mapper.data.op, mapper.data.oper);
                    break;
                }
                case OpCode::BinaryIntConstant:
                case OpCode::BinaryRealConstant: {
                    const auto mapper = read<OpTypedBinaryConstantMapper>(offset);
                    checkTypedOperator(offset, mapper.data.op, mapper.data.oper);
                    const auto expected =
                        mapper.data.op == OpCode::BinaryIntConstant ? ConstantType::IkiInt64 : ConstantType::IkiReal64;
                    if (constantAt(offset, mapper.data.index).p.data.type != expected) {
                        fail(offset,
                             std::string(magic_enum::enum_name(mapper.data.op)) +
                                 " refers to a constant that is not a number of its type");
                    }

                    break;
                }
                case OpCode::UnaryInt:
                case OpCode::UnaryReal: {
                    const auto mapper = read<OpTypedUnaryMapper>(offset);

                    if (!(mapper.data.op == OpCode::UnaryInt ? isIntOperator(mapper.data.oper)
                                                             : isRealOperator(mapper.data.oper))) {
                        fail(offset,
                             "invalid operator " + std::to_string(static_cast<int>(mapper.data.oper)) + " of " +
                                 std::string(magic_enum::enum_name(mapper.data.op)));
                    }

                    break;
                }
                case OpCode::JumpIfNotInt:
                case OpCode::JumpIfNotReal: {
                    const auto mapper = read<OpJumpIfNotMapper>(offset);

                    if (!isComparison(mapper.data.oper)) {
                        fail(offset,
                             "invalid comparison " + std::to_string(static_cast<int>(mapper.data.oper)) + " of " +
                                 std::string(magic_enum::enum_name(mapper.data.op)));
                    }

                    checkJumpTarget(offset, mapper.data.pc);
                    break;
                }
                case OpCode::Error: {
                    const auto operation = static_cast<int>(read<OpErrorMapper>(offset).data.operation);

                    if (operation >= static_cast<int>(magic_enum::enum_count<ErrorOperation>())) {
                        fail(offset, "invalid error operation " + std::to_string(operation));
                    }

                    break;
                }
                case OpCode::UpvalueVariable:
                    checkUpvalueIndex(offset, read<OpUpvalueVariableMapper>(offset).data.upvalueIndex);
                    break;
                case OpCode::UpvalueVariableSet:
                    checkUpvalueIndex(offset, read<OpUpvalueVariableSetMapper>(offset).data.upvalueIndex);
                    break;
                case OpCode::Call:
                    if (read<OpCallMapper>(offset).data.argCount < 0) {
                        fail(offset, "negative argument count");
                    }

                    break;
                case OpCode::CallWithDefaults: {
                    // T63: the parameters left to their default values are arguments of the call.
                    const auto mapper = read<OpCallWithDefaultsMapper>(offset);

                    if (mapper.data.argCount < 0) {
                        fail(offset, "negative argument count");
                    }

                    const auto mask = static_cast<std::uint32_t>(mapper.data.defaults);

                    if (mask == 0 || (mapper.data.argCount < 32 && (mask >> mapper.data.argCount) != 0)) {
                        fail(offset,
                             "invalid default values " + std::to_string(mask) + " for " +
                                 std::to_string(mapper.data.argCount) + " argument(s)");
                    }

                    break;
                }
                case OpCode::GotoIfArgument: {
                    // T63: in the prologue of a function, for one of its first 32 parameters.
                    const auto mapper = read<OpGotoIfArgumentMapper>(offset);

                    if (m_function.type() != Function::Type::Function || mapper.data.parameter < 0 ||
                        mapper.data.parameter >= std::min<ikisize_t>(m_function.arity(), 32)) {
                        fail(offset, "invalid parameter " + std::to_string(mapper.data.parameter));
                    }

                    checkJumpTarget(offset, mapper.data.pc);
                    break;
                }
                case OpCode::Generator: {
                    // T43: Start in a function; the way out of Yield.
                    const auto mapper = read<OpGeneratorMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >=
                        magic_enum::enum_count<GeneratorOperation>()) {
                        fail(offset,
                             "invalid generator operation " + std::to_string(static_cast<int>(mapper.data.operation)));
                    }

                    if ((mapper.data.operation == GeneratorOperation::Start ||
                         mapper.data.operation == GeneratorOperation::Yield) &&
                        m_function.type() != Function::Type::Function) {
                        fail(offset, "a generator operation outside of a function");
                    }

                    if ((mapper.data.operation == GeneratorOperation::Yield && mapper.data.operand != 0) ||
                        mapper.data.operation == GeneratorOperation::ForNext) {
                        checkJumpTarget(offset, mapper.data.operand);
                    }

                    break;
                }
                case OpCode::Derive: {
                    // T34c: the number of fields is checked at run time against the instance.
                    const auto mapper = read<OpDeriveMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >= magic_enum::enum_count<DeriveOperation>()) {
                        fail(offset, "invalid derive operation");
                    }

                    if (mapper.data.fields < 0) {
                        fail(offset, "invalid number of fields " + std::to_string(mapper.data.fields));
                    }

                    break;
                }
                case OpCode::Tuple: {
                    // T62: a tuple of at least two values; an element index (checked at run time against the tuple).
                    const auto mapper = read<OpTupleMapper>(offset);

                    if (static_cast<std::size_t>(mapper.data.operation) >= magic_enum::enum_count<TupleOperation>()) {
                        fail(offset, "invalid tuple operation");
                    }

                    if ((mapper.data.operation == TupleOperation::New && mapper.data.operand < 2) ||
                        mapper.data.operand < 0) {
                        fail(offset, "invalid tuple operand " + std::to_string(mapper.data.operand));
                    }

                    break;
                }
                default:
                    break;
            }
        }
    }

    void require(std::size_t offset, ikisize_t height, ikisize_t needed) const
    {
        if (height < needed) {
            fail(offset,
                 std::string(magic_enum::enum_name(opAt(offset))) + " needs " + std::to_string(needed) +
                     " value(s) on the stack, there are " + std::to_string(height));
        }
    }

    void checkSlot(std::size_t offset, ikisize_t slot, ikisize_t height) const
    {
        if (slot < 0 || slot >= height) {
            fail(offset,
                 "stack slot " + std::to_string(slot) + " out of range (stack height " + std::to_string(height) + ")");
        }
    }

    void checkHeight(std::size_t offset, ikisize_t height, ikisize_t newHeight) const
    {
        if (newHeight < 0 || newHeight > height) {
            fail(offset,
                 "stack height " + std::to_string(newHeight) + " out of range (stack height " + std::to_string(height) +
                     ")");
        }
    }

    // Reaching an instruction with a height and the handlers of runtime errors registered there (T42: the stack
    // heights of their TryBegin, innermost last): the first time they are recorded, then they must be the same. The
    // stack never goes below the height of the innermost handler (the values that a caught error leaves).
    void flowWith(std::size_t from, std::size_t to, ikisize_t height, const Handlers& handlers)
    {
        if (!handlers.empty() && height < handlers.back()) {
            fail(from,
                 "stack height " + std::to_string(height) + " below the height " + std::to_string(handlers.back()) +
                     " of the handler of runtime errors");
        }

        if (m_heights[to] == UNKNOWN) {
            m_heights[to] = height;
            m_handlers[to] = handlers;
            m_worklist.push_back(to);
        }
        else if (m_heights[to] != height) {
            fail(from,
                 "stack height " + std::to_string(height) + " at offset " + std::to_string(to) +
                     ", reached elsewhere with height " + std::to_string(m_heights[to]));
        }
        else if (m_handlers[to] != handlers) {
            fail(from,
                 std::to_string(handlers.size()) + " handler(s) of runtime errors at offset " + std::to_string(to) +
                     ", reached elsewhere with " + std::to_string(m_handlers[to].size()));
        }
    }

    // Abstract interpretation of the height of the stack (relative to the frame: the arguments are the first
    // slots) along every path from the entry point.
    void checkStack()
    {
        m_heights.assign(m_size, UNKNOWN);
        m_handlers.assign(m_size, {});
        flowWith(0, 0, m_function.arity(), {});

        while (!m_worklist.empty()) {
            const auto offset = m_worklist.back();
            m_worklist.pop_back();
            const auto height = m_heights[offset];
            // A copy: flow() may add to m_handlers.
            const auto handlers = m_handlers[offset];
            const auto flow = [&](std::size_t from, std::size_t to, ikisize_t newHeight) {
                flowWith(from, to, newHeight, handlers);
            };
            const auto next = offset + OP_CODE_SIZE[m_code[offset]];

            switch (opAt(offset)) {
                case OpCode::Return:
                    // T42: a function leaves no handler registered.
                    if (!handlers.empty()) {
                        fail(offset, "Return with a handler of runtime errors still registered");
                    }

                    break;
                case OpCode::TryBegin: {
                    // The handler starts with the error on the stack, at the height of TryBegin, without this handler.
                    flowWith(
                        offset, static_cast<std::size_t>(read<OpTryBeginMapper>(offset).data.pc), height + 1, handlers);
                    auto inner = handlers;
                    inner.push_back(height);
                    flowWith(offset, next, height, inner);
                    break;
                }
                case OpCode::TryEnd: {
                    if (handlers.empty()) {
                        fail(offset, "TryEnd without a handler of runtime errors");
                    }

                    auto outer = handlers;
                    outer.pop_back();
                    flowWith(offset, next, height, outer);
                    break;
                }
                case OpCode::Error: {
                    const auto operation = read<OpErrorMapper>(offset).data.operation;
                    const auto [takes, leaves] = errorOperationEffect(operation);
                    require(offset, height, takes);

                    // Panic and Assert do not go on.
                    if (operation != ErrorOperation::Panic && operation != ErrorOperation::Assert) {
                        flow(offset, next, height - takes + leaves);
                    }

                    break;
                }
                case OpCode::NewClass: {
                    // The operands were checked: the constant is a class.
                    const auto* descriptor = static_cast<const ClassDescriptor*>(
                        m_chunk.constants()[read<OpNewClassMapper>(offset).data.index].p.data.as.ikiObject);
                    const auto count = static_cast<std::int64_t>(descriptor->methods().size());

                    if (count > static_cast<std::int64_t>(height)) {
                        fail(offset,
                             "NewClass needs " + std::to_string(count) + " value(s) on the stack, there are " +
                                 std::to_string(height));
                    }

                    flow(offset, next, height - static_cast<ikisize_t>(count) + 1);
                    break;
                }
                case OpCode::Method:
                    require(offset, height, 1);
                    flow(offset, next, height + 1);
                    break;
                case OpCode::Concat: {
                    const auto count = read<OpConcatMapper>(offset).data.count;
                    require(offset, height, count);
                    flow(offset, next, height - count + 1);
                    break;
                }
                case OpCode::NewList: {
                    const auto count = read<OpNewListMapper>(offset).data.count;
                    require(offset, height, count);
                    flow(offset, next, height - count + 1);
                    break;
                }
                case OpCode::NewMap: {
                    const auto count = read<OpNewMapMapper>(offset).data.count;

                    // 64 bits: 2 * count of a corrupted file may not fit in an i32.
                    if (2 * static_cast<std::int64_t>(count) > height) {
                        fail(offset,
                             "NewMap needs " + std::to_string(2 * static_cast<std::int64_t>(count)) +
                                 " value(s) on the stack, there are " + std::to_string(height));
                    }

                    flow(offset, next, height - 2 * count + 1);
                    break;
                }
                case OpCode::Container: {
                    const auto [takes, leaves] =
                        containerOperationEffect(read<OpContainerMapper>(offset).data.operation);
                    require(offset, height, takes);
                    flow(offset, next, height - takes + leaves);
                    break;
                }
                case OpCode::GetField:
                case OpCode::NewInstance:
                case OpCode::Format:
                case OpCode::Enum:
                case OpCode::TypeTest:
                    require(offset, height, 1);
                    flow(offset, next, height);
                    break;
                case OpCode::SetField:
                case OpCode::BindMethod:
                    require(offset, height, 2);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::Pop:
                    require(offset, height, 1);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::Constant:
                case OpCode::UpvalueVariable:
                    flow(offset, next, height + 1);
                    break;
                case OpCode::Unary:
                case OpCode::UpvalueVariableSet:
                    require(offset, height, 1);
                    flow(offset, next, height);
                    break;
                case OpCode::Binary:
                    require(offset, height, 2);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::LocalVariable:
                    checkSlot(offset, read<OpLocalVariableMapper>(offset).data.stackIndex, height);
                    flow(offset, next, height + 1);
                    break;
                case OpCode::LocalVariableSet:
                    // The value stays on the stack: assignment is an expression.
                    require(offset, height, 1);
                    checkSlot(offset, read<OpLocalVariableSetMapper>(offset).data.stackIndex, height);
                    flow(offset, next, height);
                    break;
                case OpCode::StackPop: {
                    const auto newHeight = read<OpStackPopMapper>(offset).data.stackIndex;
                    checkHeight(offset, height, newHeight);
                    flow(offset, next, newHeight);
                    break;
                }
                case OpCode::CloseUpvalues:
                    checkHeight(offset, height, read<OpCloseUpvaluesMapper>(offset).data.stackIndex);
                    flow(offset, next, height);
                    break;
                case OpCode::Goto:
                    flow(offset, static_cast<std::size_t>(read<OpGotoMapper>(offset).data.pc), height);
                    break;
                case OpCode::GotoIfFalse:
                    require(offset, height, 1);
                    flow(offset, static_cast<std::size_t>(read<OpGotoIfFalseMapper>(offset).data.pc), height - 1);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::GotoIfFalseNoPop:
                    require(offset, height, 1);
                    flow(offset, static_cast<std::size_t>(read<OpGotoIfFalseNoPopMapper>(offset).data.pc), height);
                    flow(offset, next, height);
                    break;
                case OpCode::Call: {
                    // The callee and its arguments are replaced by the return value.
                    const auto argCount = read<OpCallMapper>(offset).data.argCount;
                    require(offset, height, argCount + 1);
                    flow(offset, next, height - argCount);
                    break;
                }
                case OpCode::CallWithDefaults: {
                    const auto argCount = read<OpCallWithDefaultsMapper>(offset).data.argCount;
                    require(offset, height, argCount + 1);
                    flow(offset, next, height - argCount);
                    break;
                }
                case OpCode::GotoIfArgument:
                    flow(offset, static_cast<std::size_t>(read<OpGotoIfArgumentMapper>(offset).data.pc), height);
                    flow(offset, next, height);
                    break;
                case OpCode::BinaryInt:
                case OpCode::BinaryReal:
                    require(offset, height, 2);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::BinaryIntConstant:
                case OpCode::BinaryRealConstant:
                case OpCode::UnaryInt:
                case OpCode::UnaryReal:
                    require(offset, height, 1);
                    flow(offset, next, height);
                    break;
                case OpCode::JumpIfNotInt:
                case OpCode::JumpIfNotReal:
                    require(offset, height, 2);
                    flow(offset, static_cast<std::size_t>(read<OpJumpIfNotMapper>(offset).data.pc), height - 2);
                    flow(offset, next, height - 2);
                    break;
                case OpCode::LocalVariableStore:
                    // The slot is below the value, which is popped.
                    require(offset, height, 1);
                    checkSlot(offset, read<OpLocalVariableStoreMapper>(offset).data.stackIndex, height - 1);
                    flow(offset, next, height - 1);
                    break;
                case OpCode::IncrementLocal:
                    checkSlot(offset, read<OpIncrementLocalMapper>(offset).data.stackIndex, height);
                    flow(offset, next, height);
                    break;
                case OpCode::ForRange: {
                    // Its three slots below the slots of the iteration, which it drops; the loop goes on with the next
                    // value pushed.
                    const auto mapper = read<OpForRangeMapper>(offset);

                    if (mapper.data.stackIndex < 0 || mapper.data.stackIndex > height - 3) {
                        fail(offset,
                             "ForRange slots from " + std::to_string(mapper.data.stackIndex) +
                                 " out of range (stack height " + std::to_string(height) + ")");
                    }

                    const auto iteration = mapper.data.stackIndex + 3;
                    flow(offset, static_cast<std::size_t>(mapper.data.pc), iteration + 1);
                    flow(offset, next, iteration);
                    break;
                }
                case OpCode::Generator: {
                    const auto mapper = read<OpGeneratorMapper>(offset);
                    const auto [takes, leaves] = generatorOperationEffect(mapper.data.operation);
                    require(offset, height, static_cast<ikisize_t>(takes));

                    if (mapper.data.operation == GeneratorOperation::Start) {
                        // The frame is saved with its arguments only, and no handler; it goes on at the next
                        // instruction when it runs.
                        if (height != m_function.arity() || !handlers.empty()) {
                            fail(offset, "Start with values other than the arguments on the stack");
                        }
                    }

                    if ((mapper.data.operation == GeneratorOperation::Yield && mapper.data.operand != 0) ||
                        mapper.data.operation == GeneratorOperation::ForNext) {
                        // T39: ForNext goes there without the generator.
                        flow(offset, static_cast<std::size_t>(mapper.data.operand), height - 1);
                    }

                    flow(offset, next, height - static_cast<ikisize_t>(takes) + static_cast<ikisize_t>(leaves));
                    break;
                }
                case OpCode::Derive: {
                    const auto operation = read<OpDeriveMapper>(offset).data.operation;
                    const ikisize_t takes =
                        operation == DeriveOperation::Equals || operation == DeriveOperation::Compare ? 2 : 1;
                    require(offset, height, takes);
                    flow(offset, next, height - takes + 1);
                    break;
                }
                case OpCode::Tuple: {
                    const auto mapper = read<OpTupleMapper>(offset);
                    const auto takes = mapper.data.operation == TupleOperation::New ? mapper.data.operand : 1;
                    require(offset, height, takes);
                    flow(offset, next, height - takes + 1);
                    break;
                }
                case OpCode::Variant: {
                    const auto mapper = read<OpVariantMapper>(offset);
                    // At most 255 fields (parseVariant).
                    const auto takes =
                        mapper.data.operation == VariantOperation::New
                            ? static_cast<ikisize_t>(variantDescriptor(offset, mapper.data.index)
                                                         .variants[static_cast<std::size_t>(mapper.data.variant)]
                                                         .fieldCount)
                            : ikisize_t{1};
                    require(offset, height, takes);
                    flow(offset, next, height - takes + 1);
                    break;
                }
                case OpCode::Closure: {
                    const auto& constant = m_chunk.constants()[read<OpClosureMapper>(offset).data.index];
                    const auto* function = functionOf(constant);

                    for (const auto& upvalue : function->upvalues()) {
                        if (upvalue.isLocal) {
                            if (upvalue.index >= height) {
                                fail(offset,
                                     "the function '" + function->name() + "' captures the stack slot " +
                                         std::to_string(upvalue.index) + " (stack height " + std::to_string(height) +
                                         ")");
                            }
                        }
                        else if (static_cast<std::size_t>(upvalue.index) >= m_function.upvalues().size()) {
                            fail(offset,
                                 "the function '" + function->name() + "' captures the upvalue " +
                                     std::to_string(upvalue.index) + " (" +
                                     std::to_string(m_function.upvalues().size()) + " upvalues)");
                        }
                    }

                    flow(offset, next, height + 1);
                    break;
                }
            }
        }
    }

    static constexpr ikisize_t UNKNOWN = -1;

    const Function& m_function;
    const Chunk& m_chunk;
    const ikibyte_t* m_code;
    std::size_t m_size;
    std::vector<bool> m_starts;
    std::vector<ikisize_t> m_heights;
    std::vector<Handlers> m_handlers;
    std::vector<std::size_t> m_worklist;
};

void verifyTree(const Function& function, int depth)
{
    for (const auto& upvalue : function.upvalues()) {
        if (upvalue.index < 0) {
            throw BytecodeVerificationException(&function, 0, "negative upvalue index");
        }
    }

    if (function.arity() < 0) {
        throw BytecodeVerificationException(&function, 0, "negative arity");
    }

    if (depth > 0 && function.type() == Function::Type::Script) {
        throw BytecodeVerificationException(&function, 0, "a script nested in a function");
    }

    const auto height = FunctionVerifier(function).verify();

    for (const auto& nested : function.chunk().functions()) {
        verifyTree(*nested, depth + 1);
    }

    // T40: known only after the functions inside it (the VM verifies a script whose height it does not know: a VM of
    // another thread running the same program must not find the script verified and the functions not yet).
    function.setMaxStackHeight(height);
}

} // namespace

void BytecodeVerifier::verify(const Function& script) const
{
    // T28: the upvalues of a script are the names it imports from compiled libraries: upvalue i is import i.
    bool importsOnly = script.upvalues().size() == script.imports().symbols.size();

    for (std::size_t i = 0; importsOnly && i < script.upvalues().size(); ++i) {
        importsOnly = !script.upvalues()[i].isLocal && script.upvalues()[i].index == static_cast<ikisize_t>(i);
    }

    if (script.type() != Function::Type::Script || script.arity() != 0 || !importsOnly) {
        throw BytecodeVerificationException(
            &script, 0, "the program is not a script (no parameters, upvalues only for the imported names)");
    }

    verifyTree(script, 0);
}

void BytecodeVerifier::verifyFunction(const Function& function) const
{
    if (function.type() == Function::Type::Script) {
        throw BytecodeVerificationException(&function, 0, "a script where a function is expected");
    }

    verifyTree(function, 1);
}

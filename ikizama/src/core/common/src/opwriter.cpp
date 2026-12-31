#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/common/opmapper.h>

using namespace ikizama::core::common;

OpWriter::OpWriter(Chunk& chunk, ikisize_t line, OpCode op) : m_chunk(chunk), m_line(line), m_op(op)
{
}

void OpWriter::write()
{
    writeOpCode();
}

void OpWriter::writeOpCode()
{
    if (m_span.has_value()) {
        m_chunk.addSpan(m_chunk.codeSize(), *m_span);
    }

    m_chunk.write(m_op, m_line);
}

OpReturnWriter::OpReturnWriter(Chunk& chunk, ikisize_t line) : OpWriter(chunk, line, OpCode::Return)
{
}

OpPopWriter::OpPopWriter(Chunk& chunk, ikisize_t line) : OpWriter(chunk, line, OpCode::Pop)
{
}

OpConstantWriter::OpConstantWriter(Chunk& chunk, ikisize_t line, const Constant& value)
    : OpWriter(chunk, line, OpCode::Constant)
    , m_value(value)
{
}

void OpConstantWriter::write()
{
    writeOpCode();

    OpConstantMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_chunk.writeConstant(m_value);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpUnaryWriter::OpUnaryWriter(Chunk& chunk, ikisize_t line, OpUnaryOperatorType oper)
    : OpWriter(chunk, line, OpCode::Unary)
    , m_oper(oper)
{
}

void OpUnaryWriter::write()
{
    writeOpCode();

    OpUnaryMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.oper = m_oper;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpBinaryWriter::OpBinaryWriter(Chunk& chunk, ikisize_t line, OpBinaryOperatorType oper)
    : OpWriter(chunk, line, OpCode::Binary)
    , m_oper(oper)
{
}

void OpBinaryWriter::write()
{
    writeOpCode();

    OpBinaryMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.oper = m_oper;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpLocalVariableWriter::OpLocalVariableWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex)
    : OpWriter(chunk, line, OpCode::LocalVariable)
    , m_stackIndex(stackIndex)
{
}

void OpLocalVariableWriter::write()
{
    writeOpCode();

    OpLocalVariableMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.stackIndex = m_stackIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpLocalVariableSetWriter::OpLocalVariableSetWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex)
    : OpWriter(chunk, line, OpCode::LocalVariableSet)
    , m_stackIndex(stackIndex)
{
}

void OpLocalVariableSetWriter::write()
{
    writeOpCode();

    OpLocalVariableSetMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.stackIndex = m_stackIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpStackPopWriter::OpStackPopWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex)
    : OpWriter(chunk, line, OpCode::StackPop)
    , m_stackIndex(stackIndex)
{
}

void OpStackPopWriter::write()
{
    writeOpCode();

    OpStackPopMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.stackIndex = m_stackIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpCloseUpvaluesWriter::OpCloseUpvaluesWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex)
    : OpWriter(chunk, line, OpCode::CloseUpvalues)
    , m_stackIndex(stackIndex)
{
}

void OpCloseUpvaluesWriter::write()
{
    writeOpCode();

    OpCloseUpvaluesMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.stackIndex = m_stackIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpGotoWriter::OpGotoWriter(Chunk& chunk, ikisize_t line, ikisize_t pc) : OpWriter(chunk, line, OpCode::Goto), m_pc(pc)
{
}

void OpGotoWriter::write()
{
    writeOpCode();

    OpGotoMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpGotoWriter::writeOnlyCodeAt(ikisize_t pc)
{
    OpGotoMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpGotoIfFalseWriter::OpGotoIfFalseWriter(Chunk& chunk, ikisize_t line, ikisize_t pc)
    : OpWriter(chunk, line, OpCode::GotoIfFalse)
    , m_pc(pc)
{
}

void OpGotoIfFalseWriter::write()
{
    writeOpCode();

    OpGotoIfFalseMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpGotoIfFalseWriter::writeOnlyCodeAt(ikisize_t pc)
{
    OpGotoIfFalseMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}
OpGotoIfFalseNoPopWriter::OpGotoIfFalseNoPopWriter(Chunk& chunk, ikisize_t line, ikisize_t pc)
    : OpWriter(chunk, line, OpCode::GotoIfFalseNoPop)
    , m_pc(pc)
{
}

void OpGotoIfFalseNoPopWriter::write()
{
    writeOpCode();

    OpGotoIfFalseNoPopMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpGotoIfFalseNoPopWriter::writeOnlyCodeAt(ikisize_t pc)
{
    OpGotoIfFalseNoPopMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpCallWriter::OpCallWriter(Chunk& chunk, ikisize_t line, ikisize_t argCount)
    : OpWriter(chunk, line, OpCode::Call)
    , m_argCount(argCount)
{
}

void OpCallWriter::write()
{
    writeOpCode();

    OpCallMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.argCount = m_argCount;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpCallWithDefaultsWriter::OpCallWithDefaultsWriter(Chunk& chunk, ikisize_t line, ikisize_t argCount, ikisize_t defaults)
    : OpWriter(chunk, line, OpCode::CallWithDefaults)
    , m_argCount(argCount)
    , m_defaults(defaults)
{
}

void OpCallWithDefaultsWriter::write()
{
    writeOpCode();

    OpCallWithDefaultsMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.argCount = m_argCount;
    mapper.data.defaults = m_defaults;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpTupleWriter::OpTupleWriter(Chunk& chunk, ikisize_t line, TupleOperation operation, ikisize_t operand)
    : OpWriter(chunk, line, OpCode::Tuple)
    , m_operation(operation)
    , m_operand(operand)
{
}

void OpTupleWriter::write()
{
    writeOpCode();

    OpTupleMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.operand = m_operand;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpDeriveWriter::OpDeriveWriter(Chunk& chunk, ikisize_t line, DeriveOperation operation, ikisize_t fields)
    : OpWriter(chunk, line, OpCode::Derive)
    , m_operation(operation)
    , m_fields(fields)
{
}

void OpDeriveWriter::write()
{
    writeOpCode();

    OpDeriveMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.fields = m_fields;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpGeneratorWriter::OpGeneratorWriter(Chunk& chunk, ikisize_t line, GeneratorOperation operation, ikisize_t operand)
    : OpWriter(chunk, line, OpCode::Generator)
    , m_operation(operation)
    , m_operand(operand)
{
}

void OpGeneratorWriter::write()
{
    writeOpCode();

    OpGeneratorMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.operand = m_operand;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpGeneratorWriter::writeOnlyOperandAt(ikisize_t pc)
{
    OpGeneratorMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.operand = m_operand;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpVariantWriter::OpVariantWriter(
    Chunk& chunk, ikisize_t line, VariantOperation operation, ikisize_t variant, const Constant& descriptor)
    : OpWriter(chunk, line, OpCode::Variant)
    , m_operation(operation)
    , m_variant(variant)
    , m_descriptor(descriptor)
{
}

void OpVariantWriter::write()
{
    writeOpCode();

    OpVariantMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.variant = m_variant;
    mapper.data.index = m_chunk.writeConstant(m_descriptor);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpGotoIfArgumentWriter::OpGotoIfArgumentWriter(Chunk& chunk, ikisize_t line, ikisize_t parameter, ikisize_t pc)
    : OpWriter(chunk, line, OpCode::GotoIfArgument)
    , m_parameter(parameter)
    , m_pc(pc)
{
}

void OpGotoIfArgumentWriter::write()
{
    writeOpCode();

    OpGotoIfArgumentMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.parameter = m_parameter;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpGotoIfArgumentWriter::writeOnlyCodeAt(ikisize_t pc)
{
    OpGotoIfArgumentMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.parameter = m_parameter;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpNewInstanceWriter::OpNewInstanceWriter(Chunk& chunk, ikisize_t line) : OpWriter(chunk, line, OpCode::NewInstance)
{
}

OpNewClassWriter::OpNewClassWriter(Chunk& chunk, ikisize_t line, const Constant& value)
    : OpWriter(chunk, line, OpCode::NewClass)
    , m_value(value)
{
}

void OpNewClassWriter::write()
{
    writeOpCode();

    OpNewClassMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_chunk.writeConstant(m_value);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpMethodWriter::OpMethodWriter(Chunk& chunk, ikisize_t line, ikisize_t index)
    : OpWriter(chunk, line, OpCode::Method)
    , m_index(index)
{
}

void OpMethodWriter::write()
{
    writeOpCode();

    OpMethodMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_index;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpGetFieldWriter::OpGetFieldWriter(Chunk& chunk, ikisize_t line, ikisize_t index)
    : OpWriter(chunk, line, OpCode::GetField)
    , m_index(index)
{
}

void OpGetFieldWriter::write()
{
    writeOpCode();

    OpGetFieldMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_index;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpSetFieldWriter::OpSetFieldWriter(Chunk& chunk, ikisize_t line, ikisize_t index)
    : OpWriter(chunk, line, OpCode::SetField)
    , m_index(index)
{
}

void OpSetFieldWriter::write()
{
    writeOpCode();

    OpSetFieldMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_index;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpBindMethodWriter::OpBindMethodWriter(Chunk& chunk, ikisize_t line) : OpWriter(chunk, line, OpCode::BindMethod)
{
}

OpConcatWriter::OpConcatWriter(Chunk& chunk, ikisize_t line, ikisize_t count)
    : OpWriter(chunk, line, OpCode::Concat)
    , m_count(count)
{
}

void OpConcatWriter::write()
{
    writeOpCode();

    OpConcatMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.count = m_count;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpForRangeWriter::OpForRangeWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex, ikisize_t pc)
    : OpWriter(chunk, line, OpCode::ForRange)
    , m_stackIndex(stackIndex)
    , m_pc(pc)
{
}

void OpForRangeWriter::write()
{
    writeOpCode();

    OpForRangeMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.stackIndex = m_stackIndex;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

namespace {

// The operands of an instruction (its mapper filled), after its opcode.
template <typename Mapper>
void writeOperands(Chunk& chunk, const Mapper& mapper, ikisize_t line)
{
    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        chunk.write(mapper.bytes[i], line);
    }
}

template <typename Mapper>
Mapper emptyMapper(OpCode op)
{
    Mapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = op;
    return mapper;
}

} // namespace

OpTypedBinaryWriter::OpTypedBinaryWriter(Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper)
    : OpWriter(chunk, line, op)
    , m_oper(oper)
{
}

void OpTypedBinaryWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpTypedBinaryMapper>(m_op);
    mapper.data.oper = m_oper;
    writeOperands(m_chunk, mapper, m_line);
}

OpTypedBinaryConstantWriter::OpTypedBinaryConstantWriter(
    Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper, const Constant& value)
    : OpWriter(chunk, line, op)
    , m_oper(oper)
    , m_value(value)
{
}

void OpTypedBinaryConstantWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpTypedBinaryConstantMapper>(m_op);
    mapper.data.oper = m_oper;
    mapper.data.index = m_chunk.writeConstant(m_value);
    writeOperands(m_chunk, mapper, m_line);
}

OpTypedUnaryWriter::OpTypedUnaryWriter(Chunk& chunk, ikisize_t line, OpCode op, OpUnaryOperatorType oper)
    : OpWriter(chunk, line, op)
    , m_oper(oper)
{
}

void OpTypedUnaryWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpTypedUnaryMapper>(m_op);
    mapper.data.oper = m_oper;
    writeOperands(m_chunk, mapper, m_line);
}

OpJumpIfNotWriter::OpJumpIfNotWriter(Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper, ikisize_t pc)
    : OpWriter(chunk, line, op)
    , m_oper(oper)
    , m_pc(pc)
{
}

void OpJumpIfNotWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpJumpIfNotMapper>(m_op);
    mapper.data.oper = m_oper;
    mapper.data.pc = m_pc;
    writeOperands(m_chunk, mapper, m_line);
}

void OpJumpIfNotWriter::writeOnlyCodeAt(ikisize_t pc)
{
    auto mapper = emptyMapper<OpJumpIfNotMapper>(m_op);
    mapper.data.oper = m_oper;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpLocalVariableStoreWriter::OpLocalVariableStoreWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex)
    : OpWriter(chunk, line, OpCode::LocalVariableStore)
    , m_stackIndex(stackIndex)
{
}

void OpLocalVariableStoreWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpLocalVariableStoreMapper>(m_op);
    mapper.data.stackIndex = m_stackIndex;
    writeOperands(m_chunk, mapper, m_line);
}

OpIncrementLocalWriter::OpIncrementLocalWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex, ikisize_t amount)
    : OpWriter(chunk, line, OpCode::IncrementLocal)
    , m_stackIndex(stackIndex)
    , m_amount(amount)
{
}

void OpIncrementLocalWriter::write()
{
    writeOpCode();
    auto mapper = emptyMapper<OpIncrementLocalMapper>(m_op);
    mapper.data.stackIndex = m_stackIndex;
    mapper.data.amount = m_amount;
    writeOperands(m_chunk, mapper, m_line);
}

OpNewListWriter::OpNewListWriter(Chunk& chunk, ikisize_t line, ikisize_t count)
    : OpWriter(chunk, line, OpCode::NewList)
    , m_count(count)
{
}

void OpNewListWriter::write()
{
    writeOpCode();

    OpNewListMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.count = m_count;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpNewMapWriter::OpNewMapWriter(Chunk& chunk, ikisize_t line, ikisize_t count)
    : OpWriter(chunk, line, OpCode::NewMap)
    , m_count(count)
{
}

void OpNewMapWriter::write()
{
    writeOpCode();

    OpNewMapMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.count = m_count;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpFormatWriter::OpFormatWriter(Chunk& chunk, ikisize_t line, const Constant& spec)
    : OpWriter(chunk, line, OpCode::Format)
    , m_spec(spec)
{
}

void OpFormatWriter::write()
{
    writeOpCode();

    OpFormatMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_chunk.writeConstant(m_spec);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpTypeTestWriter::OpTypeTestWriter(Chunk& chunk, ikisize_t line, TypeTestOperation operation, const Constant& type)
    : OpWriter(chunk, line, OpCode::TypeTest)
    , m_operation(operation)
    , m_type(type)
{
}

void OpTypeTestWriter::write()
{
    writeOpCode();

    OpTypeTestMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.index = m_chunk.writeConstant(m_type);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpEnumWriter::OpEnumWriter(Chunk& chunk, ikisize_t line, EnumOperation operation, const Constant& descriptor)
    : OpWriter(chunk, line, OpCode::Enum)
    , m_operation(operation)
    , m_descriptor(descriptor)
{
}

void OpEnumWriter::write()
{
    writeOpCode();

    OpEnumMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;
    mapper.data.index = m_chunk.writeConstant(m_descriptor);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpContainerWriter::OpContainerWriter(Chunk& chunk, ikisize_t line, ContainerOperation operation)
    : OpWriter(chunk, line, OpCode::Container)
    , m_operation(operation)
{
}

void OpContainerWriter::write()
{
    writeOpCode();

    OpContainerMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpClosureWriter::OpClosureWriter(Chunk& chunk, ikisize_t line, const Constant& value)
    : OpWriter(chunk, line, OpCode::Closure)
    , m_value(value)
{
}

void OpClosureWriter::write()
{
    writeOpCode();

    OpClosureMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.index = m_chunk.writeConstant(m_value);

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpUpvalueVariableWriter::OpUpvalueVariableWriter(Chunk& chunk, ikisize_t line, ikisize_t upvalueIndex)
    : OpWriter(chunk, line, OpCode::UpvalueVariable)
    , m_upvalueIndex(upvalueIndex)
{
}

void OpUpvalueVariableWriter::write()
{
    writeOpCode();

    OpUpvalueVariableMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.upvalueIndex = m_upvalueIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpUpvalueVariableSetWriter::OpUpvalueVariableSetWriter(Chunk& chunk, ikisize_t line, ikisize_t upvalueIndex)
    : OpWriter(chunk, line, OpCode::UpvalueVariableSet)
    , m_upvalueIndex(upvalueIndex)
{
}

void OpUpvalueVariableSetWriter::write()
{
    writeOpCode();

    OpUpvalueVariableSetMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.upvalueIndex = m_upvalueIndex;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

OpTryBeginWriter::OpTryBeginWriter(Chunk& chunk, ikisize_t line, ikisize_t pc)
    : OpWriter(chunk, line, OpCode::TryBegin)
    , m_pc(pc)
{
}

void OpTryBeginWriter::write()
{
    writeOpCode();

    OpTryBeginMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

void OpTryBeginWriter::writeOnlyCodeAt(ikisize_t pc)
{
    OpTryBeginMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.pc = m_pc;

    for (std::size_t i = 0; i < sizeof(mapper.bytes); ++i) {
        m_chunk.writeCodeAt(mapper.bytes[i], pc + static_cast<ikisize_t>(i));
    }
}

OpTryEndWriter::OpTryEndWriter(Chunk& chunk, ikisize_t line) : OpWriter(chunk, line, OpCode::TryEnd)
{
}

OpErrorWriter::OpErrorWriter(Chunk& chunk, ikisize_t line, ErrorOperation operation)
    : OpWriter(chunk, line, OpCode::Error)
    , m_operation(operation)
{
}

void OpErrorWriter::write()
{
    writeOpCode();

    OpErrorMapper mapper;
    std::memset(&mapper, 0, sizeof(mapper));
    mapper.data.op = m_op;
    mapper.data.operation = m_operation;

    for (std::size_t i = sizeof(mapper.data.op); i < sizeof(mapper.bytes); ++i) {
        m_chunk.write(mapper.bytes[i], m_line);
    }
}

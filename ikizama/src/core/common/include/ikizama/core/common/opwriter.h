#pragma once

#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/chunk.h>

namespace ikizama {
namespace core {
namespace common {

class OpWriter
{
public:
    virtual ~OpWriter() = default;

    virtual void write();

    // Records the source span of the instruction (for runtime errors): OpXxxWriter(...).withSpan(s).write().
    OpWriter& withSpan(const Span& span)
    {
        m_span = span;
        return *this;
    }

protected:
    explicit OpWriter(Chunk& chunk, ikisize_t line, OpCode op);

    // Writes the opcode byte, recording the span of the instruction if any.
    void writeOpCode();

protected:
    Chunk& m_chunk;
    ikisize_t m_line;
    OpCode m_op;
    std::optional<Span> m_span;
};

class OpReturnWriter : public OpWriter
{
public:
    explicit OpReturnWriter(Chunk& chunk, ikisize_t line);
    virtual ~OpReturnWriter() = default;
};

class OpPopWriter : public OpWriter
{
public:
    explicit OpPopWriter(Chunk& chunk, ikisize_t line);
    virtual ~OpPopWriter() = default;
};

class OpConstantWriter : public OpWriter
{
public:
    explicit OpConstantWriter(Chunk& chunk, ikisize_t line, const Constant& value);
    virtual ~OpConstantWriter() = default;

    void write() override;

private:
    Constant m_value;
};

class OpUnaryWriter : public OpWriter
{
public:
    explicit OpUnaryWriter(Chunk& chunk, ikisize_t line, OpUnaryOperatorType oper);
    virtual ~OpUnaryWriter() = default;

    void write() override;

private:
    OpUnaryOperatorType m_oper;
};

class OpBinaryWriter : public OpWriter
{
public:
    explicit OpBinaryWriter(Chunk& chunk, ikisize_t line, OpBinaryOperatorType oper);
    virtual ~OpBinaryWriter() = default;

    void write() override;

private:
    OpBinaryOperatorType m_oper;
};

class OpLocalVariableWriter : public OpWriter
{
public:
    explicit OpLocalVariableWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex);
    virtual ~OpLocalVariableWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
};

class OpLocalVariableSetWriter : public OpWriter
{
public:
    explicit OpLocalVariableSetWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex);
    virtual ~OpLocalVariableSetWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
};

class OpStackPopWriter : public OpWriter
{
public:
    explicit OpStackPopWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex);
    virtual ~OpStackPopWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
};

class OpCloseUpvaluesWriter : public OpWriter
{
public:
    explicit OpCloseUpvaluesWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex);
    virtual ~OpCloseUpvaluesWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
};

class OpGotoWriter : public OpWriter
{
public:
    explicit OpGotoWriter(Chunk& chunk, ikisize_t line, ikisize_t pc);
    virtual ~OpGotoWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    ikisize_t m_pc;
};

class OpGotoIfFalseWriter : public OpWriter
{
public:
    explicit OpGotoIfFalseWriter(Chunk& chunk, ikisize_t line, ikisize_t pc);
    virtual ~OpGotoIfFalseWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    ikisize_t m_pc;
};

class OpGotoIfFalseNoPopWriter : public OpWriter
{
public:
    explicit OpGotoIfFalseNoPopWriter(Chunk& chunk, ikisize_t line, ikisize_t pc);
    virtual ~OpGotoIfFalseNoPopWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    ikisize_t m_pc;
};

class OpCallWriter : public OpWriter
{
public:
    explicit OpCallWriter(Chunk& chunk, ikisize_t line, ikisize_t argCount);
    virtual ~OpCallWriter() = default;

    void write() override;

private:
    ikisize_t m_argCount;
};

// T63: a call with some arguments left to their default values (bit i of defaults: the parameter i).
class OpCallWithDefaultsWriter : public OpWriter
{
public:
    explicit OpCallWithDefaultsWriter(Chunk& chunk, ikisize_t line, ikisize_t argCount, ikisize_t defaults);
    virtual ~OpCallWithDefaultsWriter() = default;

    void write() override;

private:
    ikisize_t m_argCount;
    ikisize_t m_defaults;
};

// T63: jumps to pc when the call gave the argument of the parameter.
class OpGotoIfArgumentWriter : public OpWriter
{
public:
    explicit OpGotoIfArgumentWriter(Chunk& chunk, ikisize_t line, ikisize_t parameter, ikisize_t pc);
    virtual ~OpGotoIfArgumentWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    ikisize_t m_parameter;
    ikisize_t m_pc;
};

// T62: a tuple of the values on top of the stack (New, operand: their number), an element of the tuple on top of the
// stack (Get, operand: its index).
class OpTupleWriter : public OpWriter
{
public:
    explicit OpTupleWriter(Chunk& chunk, ikisize_t line, TupleOperation operation, ikisize_t operand);
    virtual ~OpTupleWriter() = default;

    void write() override;

private:
    TupleOperation m_operation;
    ikisize_t m_operand;
};

// T64: an operation of the values of an enum with data (variant: the index of a variant; descriptor: a string constant,
// EnumDescriptor::text()).
class OpVariantWriter : public OpWriter
{
public:
    explicit OpVariantWriter(
        Chunk& chunk, ikisize_t line, VariantOperation operation, ikisize_t variant, const Constant& descriptor);
    virtual ~OpVariantWriter() = default;

    void write() override;

private:
    VariantOperation m_operation;
    ikisize_t m_variant;
    Constant m_descriptor;
};

// T34c: the body of a derived method, on the given number of fields.
class OpDeriveWriter : public OpWriter
{
public:
    explicit OpDeriveWriter(Chunk& chunk, ikisize_t line, DeriveOperation operation, ikisize_t fields);
    virtual ~OpDeriveWriter() = default;

    void write() override;

private:
    DeriveOperation m_operation;
    ikisize_t m_fields;
};

// T43: an operation of the generators; operand: the address of Yield's way out when it is closed (0: none).
class OpGeneratorWriter : public OpWriter
{
public:
    explicit OpGeneratorWriter(Chunk& chunk, ikisize_t line, GeneratorOperation operation, ikisize_t operand = 0);
    virtual ~OpGeneratorWriter() = default;

    void write() override;
    // Writes only the operand of the instruction at pc (the address of the way out, known after the instruction).
    void writeOnlyOperandAt(ikisize_t pc);

private:
    GeneratorOperation m_operation;
    ikisize_t m_operand;
};

// T34a: the instance of the class object on top of the stack.
class OpNewInstanceWriter : public OpWriter
{
public:
    explicit OpNewInstanceWriter(Chunk& chunk, ikisize_t line);
    virtual ~OpNewInstanceWriter() = default;
};

// T34: the class object of a class (value: the ClassDescriptor constant).
class OpNewClassWriter : public OpWriter
{
public:
    explicit OpNewClassWriter(Chunk& chunk, ikisize_t line, const Constant& value);
    virtual ~OpNewClassWriter() = default;

    void write() override;

private:
    Constant m_value;
};

// T34: the function of the method with the given index of the class of an instance.
class OpMethodWriter : public OpWriter
{
public:
    explicit OpMethodWriter(Chunk& chunk, ikisize_t line, ikisize_t index);
    virtual ~OpMethodWriter() = default;

    void write() override;

private:
    ikisize_t m_index;
};

class OpGetFieldWriter : public OpWriter
{
public:
    explicit OpGetFieldWriter(Chunk& chunk, ikisize_t line, ikisize_t index);
    virtual ~OpGetFieldWriter() = default;

    void write() override;

private:
    ikisize_t m_index;
};

class OpSetFieldWriter : public OpWriter
{
public:
    explicit OpSetFieldWriter(Chunk& chunk, ikisize_t line, ikisize_t index);
    virtual ~OpSetFieldWriter() = default;

    void write() override;

private:
    ikisize_t m_index;
};

class OpBindMethodWriter : public OpWriter
{
public:
    explicit OpBindMethodWriter(Chunk& chunk, ikisize_t line);
    virtual ~OpBindMethodWriter() = default;
};

// T40.
class OpConcatWriter : public OpWriter
{
public:
    explicit OpConcatWriter(Chunk& chunk, ikisize_t line, ikisize_t count);
    virtual ~OpConcatWriter() = default;

    void write() override;

private:
    ikisize_t m_count;
};

class OpForRangeWriter : public OpWriter
{
public:
    explicit OpForRangeWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex, ikisize_t pc);
    virtual ~OpForRangeWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
    ikisize_t m_pc;
};

// T39: BinaryInt and BinaryReal (op).
class OpTypedBinaryWriter : public OpWriter
{
public:
    explicit OpTypedBinaryWriter(Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper);
    virtual ~OpTypedBinaryWriter() = default;

    void write() override;

private:
    OpBinaryOperatorType m_oper;
};

// T39: BinaryIntConstant and BinaryRealConstant (op).
class OpTypedBinaryConstantWriter : public OpWriter
{
public:
    explicit OpTypedBinaryConstantWriter(
        Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper, const Constant& value);
    virtual ~OpTypedBinaryConstantWriter() = default;

    void write() override;

private:
    OpBinaryOperatorType m_oper;
    Constant m_value;
};

// T39: UnaryInt and UnaryReal (op).
class OpTypedUnaryWriter : public OpWriter
{
public:
    explicit OpTypedUnaryWriter(Chunk& chunk, ikisize_t line, OpCode op, OpUnaryOperatorType oper);
    virtual ~OpTypedUnaryWriter() = default;

    void write() override;

private:
    OpUnaryOperatorType m_oper;
};

// T39: JumpIfNotInt and JumpIfNotReal (op).
class OpJumpIfNotWriter : public OpWriter
{
public:
    explicit OpJumpIfNotWriter(Chunk& chunk, ikisize_t line, OpCode op, OpBinaryOperatorType oper, ikisize_t pc);
    virtual ~OpJumpIfNotWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    OpBinaryOperatorType m_oper;
    ikisize_t m_pc;
};

// T39.
class OpLocalVariableStoreWriter : public OpWriter
{
public:
    explicit OpLocalVariableStoreWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex);
    virtual ~OpLocalVariableStoreWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
};

// T39.
class OpIncrementLocalWriter : public OpWriter
{
public:
    explicit OpIncrementLocalWriter(Chunk& chunk, ikisize_t line, ikisize_t stackIndex, ikisize_t amount);
    virtual ~OpIncrementLocalWriter() = default;

    void write() override;

private:
    ikisize_t m_stackIndex;
    ikisize_t m_amount;
};

// T35a.
class OpNewListWriter : public OpWriter
{
public:
    explicit OpNewListWriter(Chunk& chunk, ikisize_t line, ikisize_t count);
    virtual ~OpNewListWriter() = default;

    void write() override;

private:
    ikisize_t m_count;
};

class OpNewMapWriter : public OpWriter
{
public:
    explicit OpNewMapWriter(Chunk& chunk, ikisize_t line, ikisize_t count);
    virtual ~OpNewMapWriter() = default;

    void write() override;

private:
    ikisize_t m_count;
};

class OpContainerWriter : public OpWriter
{
public:
    explicit OpContainerWriter(Chunk& chunk, ikisize_t line, ContainerOperation operation);
    virtual ~OpContainerWriter() = default;

    void write() override;

private:
    ContainerOperation m_operation;
};

// T44a: the text of the value on top of the stack, with a format specification (value: a string constant).
class OpFormatWriter : public OpWriter
{
public:
    explicit OpFormatWriter(Chunk& chunk, ikisize_t line, const Constant& spec);
    virtual ~OpFormatWriter() = default;

    void write() override;

private:
    Constant m_spec;
};

// T31: an operation of the enums (descriptor: a string constant, EnumDescriptor::text()).
class OpEnumWriter : public OpWriter
{
public:
    explicit OpEnumWriter(Chunk& chunk, ikisize_t line, EnumOperation operation, const Constant& descriptor);
    virtual ~OpEnumWriter() = default;

    void write() override;

private:
    EnumOperation m_operation;
    Constant m_descriptor;
};

// T32: a test of the type of a value (type: a string constant with the signature of the type).
class OpTypeTestWriter : public OpWriter
{
public:
    explicit OpTypeTestWriter(Chunk& chunk, ikisize_t line, TypeTestOperation operation, const Constant& type);
    virtual ~OpTypeTestWriter() = default;

    void write() override;

private:
    TypeTestOperation m_operation;
    Constant m_type;
};

// T42: registers a handler of runtime errors at pc (patched with writeOnlyCodeAt() once the handler is known).
class OpTryBeginWriter : public OpWriter
{
public:
    explicit OpTryBeginWriter(Chunk& chunk, ikisize_t line, ikisize_t pc);
    virtual ~OpTryBeginWriter() = default;

    void write() override;
    void writeOnlyCodeAt(ikisize_t pc);

private:
    ikisize_t m_pc;
};

// T42.
class OpTryEndWriter : public OpWriter
{
public:
    explicit OpTryEndWriter(Chunk& chunk, ikisize_t line);
    virtual ~OpTryEndWriter() = default;
};

// T42: an operation of the error values.
class OpErrorWriter : public OpWriter
{
public:
    explicit OpErrorWriter(Chunk& chunk, ikisize_t line, ErrorOperation operation);
    virtual ~OpErrorWriter() = default;

    void write() override;

private:
    ErrorOperation m_operation;
};

class OpClosureWriter : public OpWriter
{
public:
    explicit OpClosureWriter(Chunk& chunk, ikisize_t line, const Constant& value);
    virtual ~OpClosureWriter() = default;

    void write() override;

private:
    Constant m_value;
};

class OpUpvalueVariableWriter : public OpWriter
{
public:
    explicit OpUpvalueVariableWriter(Chunk& chunk, ikisize_t line, ikisize_t upvalueIndex);
    virtual ~OpUpvalueVariableWriter() = default;

    void write() override;

private:
    ikisize_t m_upvalueIndex;
};

class OpUpvalueVariableSetWriter : public OpWriter
{
public:
    explicit OpUpvalueVariableSetWriter(Chunk& chunk, ikisize_t line, ikisize_t upvalueIndex);
    virtual ~OpUpvalueVariableSetWriter() = default;

    void write() override;

private:
    ikisize_t m_upvalueIndex;
};

} // namespace common
} // namespace core
} // namespace ikizama

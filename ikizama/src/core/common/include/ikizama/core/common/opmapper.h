#pragma once

#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/endian.h>

#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace ikizama {
namespace core {
namespace common {

// Layout of the instructions (D4, T18): an opcode byte followed by its operands, without padding. Operands are
// 32-bit signed integers (ikisize_t: indexes, offsets, counts) or bytes (operator kinds), little-endian. The layout in memory is the layout of the code in a .ikb file (docs/bytecode-format.md),
// so the code is serialized as a block of bytes; this requires a little-endian host, which every supported
// platform is (D7: x64 and arm64).
static_assert(std::endian::native == std::endian::little, "the bytecode layout requires a little-endian host");

PACK_START
union OpReturnMapper {
    struct _data
    {
        OpCode op;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpConstantMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpUnaryMapper {
    struct _data
    {
        OpCode op;
        OpUnaryOperatorType oper;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpBinaryMapper {
    struct _data
    {
        OpCode op;
        OpBinaryOperatorType oper;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpLocalVariableMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpLocalVariableSetMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpStackPopMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGotoMapper {
    struct _data
    {
        OpCode op;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGotoIfFalseMapper {
    struct _data
    {
        OpCode op;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGotoIfFalseNoPopMapper {
    struct _data
    {
        OpCode op;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpCloseUpvaluesMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpCallMapper {
    struct _data
    {
        OpCode op;
        ikisize_t argCount;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpCallWithDefaultsMapper {
    struct _data
    {
        OpCode op;
        ikisize_t argCount;
        ikisize_t defaults;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGotoIfArgumentMapper {
    struct _data
    {
        OpCode op;
        ikisize_t parameter;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpClosureMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpUpvalueVariableMapper {
    struct _data
    {
        OpCode op;
        ikisize_t upvalueIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpUpvalueVariableSetMapper {
    struct _data
    {
        OpCode op;
        ikisize_t upvalueIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpPopMapper {
    struct _data
    {
        OpCode op;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;
union OpNewInstanceMapper {
    struct _data
    {
        OpCode op;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

// T34.
union OpNewClassMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpMethodMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGetFieldMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpSetFieldMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpBindMethodMapper {
    struct _data
    {
        OpCode op;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;
union OpNewListMapper {
    struct _data
    {
        OpCode op;
        ikisize_t count;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

// T40.
union OpConcatMapper {
    struct _data
    {
        OpCode op;
        ikisize_t count;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpNewMapMapper {
    struct _data
    {
        OpCode op;
        ikisize_t count;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpContainerMapper {
    struct _data
    {
        OpCode op;
        ContainerOperation operation;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;
union OpTypeTestMapper {
    struct _data
    {
        OpCode op;
        TypeTestOperation operation;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpEnumMapper {
    struct _data
    {
        OpCode op;
        EnumOperation operation;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpTryBeginMapper {
    struct _data
    {
        OpCode op;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpTryEndMapper {
    struct _data
    {
        OpCode op;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpErrorMapper {
    struct _data
    {
        OpCode op;
        ErrorOperation operation;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpTupleMapper {
    struct _data
    {
        OpCode op;
        TupleOperation operation;
        ikisize_t operand;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpVariantMapper {
    struct _data
    {
        OpCode op;
        VariantOperation operation;
        ikisize_t variant;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpDeriveMapper {
    struct _data
    {
        OpCode op;
        DeriveOperation operation;
        ikisize_t fields;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpGeneratorMapper {
    struct _data
    {
        OpCode op;
        GeneratorOperation operation;
        ikisize_t operand;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpForRangeMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

// T39.
union OpTypedBinaryMapper {
    struct _data
    {
        OpCode op;
        OpBinaryOperatorType oper;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpTypedBinaryConstantMapper {
    struct _data
    {
        OpCode op;
        OpBinaryOperatorType oper;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpTypedUnaryMapper {
    struct _data
    {
        OpCode op;
        OpUnaryOperatorType oper;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpJumpIfNotMapper {
    struct _data
    {
        OpCode op;
        OpBinaryOperatorType oper;
        ikisize_t pc;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpLocalVariableStoreMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpIncrementLocalMapper {
    struct _data
    {
        OpCode op;
        ikisize_t stackIndex;
        ikisize_t amount;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;

union OpFormatMapper {
    struct _data
    {
        OpCode op;
        ikisize_t index;
    } PACK_END data;
    ikibyte_t bytes[sizeof(_data)];
} PACK_END;
PACK_STOP

constexpr ikibyte_t OP_CODE_SIZE[OP_CODE_ENUM_SIZE] = {sizeof(OpReturnMapper),
                                                       sizeof(OpConstantMapper),
                                                       sizeof(OpUnaryMapper),
                                                       sizeof(OpBinaryMapper),
                                                       sizeof(OpLocalVariableMapper),
                                                       sizeof(OpLocalVariableSetMapper),
                                                       sizeof(OpStackPopMapper),
                                                       sizeof(OpGotoMapper),
                                                       sizeof(OpGotoIfFalseMapper),
                                                       sizeof(OpCallMapper),
                                                       sizeof(OpClosureMapper),
                                                       sizeof(OpUpvalueVariableMapper),
                                                       sizeof(OpUpvalueVariableSetMapper),
                                                       sizeof(OpPopMapper),
                                                       sizeof(OpGotoIfFalseNoPopMapper),
                                                       sizeof(OpCloseUpvaluesMapper),
                                                       sizeof(OpNewInstanceMapper),
                                                       sizeof(OpGetFieldMapper),
                                                       sizeof(OpSetFieldMapper),
                                                       sizeof(OpBindMethodMapper),
                                                       sizeof(OpNewListMapper),
                                                       sizeof(OpNewMapMapper),
                                                       sizeof(OpContainerMapper),
                                                       sizeof(OpFormatMapper),
                                                       sizeof(OpEnumMapper),
                                                       sizeof(OpTypeTestMapper),
                                                       sizeof(OpTryBeginMapper),
                                                       sizeof(OpTryEndMapper),
                                                       sizeof(OpErrorMapper),
                                                       sizeof(OpNewClassMapper),
                                                       sizeof(OpMethodMapper),
                                                       sizeof(OpCallWithDefaultsMapper),
                                                       sizeof(OpGotoIfArgumentMapper),
                                                       sizeof(OpTupleMapper),
                                                       sizeof(OpVariantMapper),
                                                       sizeof(OpDeriveMapper),
                                                       sizeof(OpGeneratorMapper),
                                                       sizeof(OpConcatMapper),
                                                       sizeof(OpForRangeMapper),
                                                       sizeof(OpTypedBinaryMapper),
                                                       sizeof(OpTypedBinaryMapper),
                                                       sizeof(OpTypedBinaryConstantMapper),
                                                       sizeof(OpTypedBinaryConstantMapper),
                                                       sizeof(OpTypedUnaryMapper),
                                                       sizeof(OpTypedUnaryMapper),
                                                       sizeof(OpJumpIfNotMapper),
                                                       sizeof(OpJumpIfNotMapper),
                                                       sizeof(OpLocalVariableStoreMapper),
                                                       sizeof(OpIncrementLocalMapper)};

// Reads the instruction that starts at ip (T18). The code is a byte buffer, so an instruction is copied out
// with memcpy instead of being accessed through a pointer to the packed struct (whose misaligned fields would
// be undefined behavior).
template <typename T>
[[nodiscard]] T readInstruction(const ikibyte_t* ip)
{
    static_assert(std::is_trivially_copyable_v<T>);
    T instruction;
    std::memcpy(&instruction, ip, sizeof(T));
    return instruction;
}

// T38: one operand of an instruction, read where it is (at: the address of the operand). The interpreter loop reads
// its operands this way: copying the whole packed instruction out costs it a round trip through memory.
template <typename T>
[[nodiscard]] inline T readOperand(const ikibyte_t* at)
{
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    std::memcpy(&value, at, sizeof(T));
    return value;
}

} // namespace common
} // namespace core
} // namespace ikizama

// The operand `field` of the instruction of type Mapper that starts at ip.
#define IKIZAMA_OPERAND(Mapper, field, ip) \
    ::ikizama::core::common::readOperand<decltype(Mapper::_data::field)>((ip) + offsetof(Mapper::_data, field))

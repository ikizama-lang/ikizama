#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/chunkdisassembler.h>
#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/function.h>

#include <magic_enum/magic_enum.hpp>

#include <cassert>
#include <sstream>
#include <iomanip>

using namespace ikizama::core::common;

Variant ChunkDisassembler::visit(const Chunk& chunk)
{
    std::ostringstream s;

    ikisize_t lastLine = -1;

    constexpr int OP_NAME_SIZE = 20;

    auto advance_by = [](auto& it, int val) {
        std::advance(it, val - 1);
    };

    for (auto it = chunk.clbegin(); it != chunk.clend(); ++it) {
        s << std::right << std::setfill('0') << std::setw(6) << it.offset();

        if (lastLine != it.line()) {
            s << " " << std::right << std::setfill(' ') << std::setw(6) << it.line();
            lastLine = it.line();
        }
        else {
            s << " " << std::right << std::setfill(' ') << std::setw(6) << "|";
        }

        s << " ";

        auto op = *it.byte();

        if (OP_CODE_SIZE[op] + it.offset() > chunk.codeSize()) {
            s << stringFormat(
                     "[ERROR] Invalid operation at byte {0,number,#}: {1,number,#} bytes required by "
                     "operation {2}",
                     {it.offset(), OP_CODE_SIZE[op], magic_enum::enum_name(static_cast<OpCode>(op)).data()})
              << std::endl;
            return s.str();
        }

        switch (static_cast<OpCode>(op)) {
            case OpCode::Return: {
                auto mapper = readInstruction<OpReturnMapper>(it.byte());
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.op);
                advance_by(it, sizeof(OpReturnMapper));
                break;
            }
            case OpCode::Constant: {
                auto mapper = readInstruction<OpConstantMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: CONSTANT operation refers to "
                             "the invalid index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpConstantMapper));
                    return s.str();
                }

                s << std::left << std::setw(0) << mapper.data.index << " (" << chunk.constants()[mapper.data.index]
                  << ")";
                advance_by(it, sizeof(OpConstantMapper));
                break;
            }
            case OpCode::Unary: {
                auto mapper = readInstruction<OpUnaryMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper);
                advance_by(it, sizeof(OpUnaryMapper));
                break;
            }
            case OpCode::Binary: {
                auto mapper = readInstruction<OpBinaryMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper);
                advance_by(it, sizeof(OpBinaryMapper));
                break;
            }
            case OpCode::LocalVariable: {
                auto mapper = readInstruction<OpLocalVariableMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex;
                advance_by(it, sizeof(OpLocalVariableMapper));
                break;
            }
            case OpCode::LocalVariableSet: {
                auto mapper = readInstruction<OpLocalVariableSetMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex;
                advance_by(it, sizeof(OpLocalVariableSetMapper));
                break;
            }
            case OpCode::StackPop: {
                auto mapper = readInstruction<OpStackPopMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex;
                advance_by(it, sizeof(OpStackPopMapper));
                break;
            }
            case OpCode::CloseUpvalues: {
                auto mapper = readInstruction<OpCloseUpvaluesMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex;
                advance_by(it, sizeof(OpCloseUpvaluesMapper));
                break;
            }
            case OpCode::Goto: {
                auto mapper = readInstruction<OpGotoMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.pc;
                advance_by(it, sizeof(OpGotoMapper));
                break;
            }
            case OpCode::GotoIfFalse: {
                auto mapper = readInstruction<OpGotoIfFalseMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.pc;
                advance_by(it, sizeof(OpGotoIfFalseMapper));
                break;
            }
            case OpCode::GotoIfFalseNoPop: {
                auto mapper = readInstruction<OpGotoIfFalseNoPopMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.pc;
                advance_by(it, sizeof(OpGotoIfFalseNoPopMapper));
                break;
            }
            case OpCode::Call: {
                auto mapper = readInstruction<OpCallMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << "args " << std::setw(0) << mapper.data.argCount;
                advance_by(it, sizeof(OpCallMapper));
                break;
            }
            case OpCode::CallWithDefaults: {
                // T63: `args 3 defaults [1, 2]`, the parameters left to their default values.
                auto mapper = readInstruction<OpCallWithDefaultsMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << "args " << std::setw(0) << mapper.data.argCount << " defaults [";
                const auto mask = static_cast<std::uint32_t>(mapper.data.defaults);
                bool first = true;

                for (std::uint32_t bit = 0; bit < 32; ++bit) {
                    if (mask & (std::uint32_t{1} << bit)) {
                        s << (first ? "" : ", ") << bit;
                        first = false;
                    }
                }

                s << "]";
                advance_by(it, sizeof(OpCallWithDefaultsMapper));
                break;
            }
            case OpCode::GotoIfArgument: {
                auto mapper = readInstruction<OpGotoIfArgumentMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << "parameter " << std::setw(0) << mapper.data.parameter << " " << mapper.data.pc;
                advance_by(it, sizeof(OpGotoIfArgumentMapper));
                break;
            }
            case OpCode::Closure: {
                auto mapper = readInstruction<OpClosureMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: CLOSURE operation refers to "
                             "the invalid index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpClosureMapper));
                    return s.str();
                }

                s << std::left << std::setw(0) << mapper.data.index << " (" << chunk.constants()[mapper.data.index]
                  << ")";
                advance_by(it, sizeof(OpClosureMapper));
                break;
            }
            case OpCode::UpvalueVariable: {
                auto mapper = readInstruction<OpUpvalueVariableMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.upvalueIndex;
                advance_by(it, sizeof(OpUpvalueVariableMapper));
                break;
            }
            case OpCode::UpvalueVariableSet: {
                auto mapper = readInstruction<OpUpvalueVariableSetMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.upvalueIndex;
                advance_by(it, sizeof(OpUpvalueVariableSetMapper));
                break;
            }
            case OpCode::NewInstance: {
                auto mapper = readInstruction<OpNewInstanceMapper>(it.byte());
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.op);
                advance_by(it, sizeof(OpNewInstanceMapper));
                break;
            }
            case OpCode::NewClass: {
                auto mapper = readInstruction<OpNewClassMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: NEW CLASS operation refers to "
                             "the invalid index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpNewClassMapper));
                    return s.str();
                }

                s << std::left << std::setw(0) << mapper.data.index << " (" << chunk.constants()[mapper.data.index]
                  << ")";
                advance_by(it, sizeof(OpNewClassMapper));
                break;
            }
            case OpCode::Method: {
                auto mapper = readInstruction<OpMethodMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.index;
                advance_by(it, sizeof(OpMethodMapper));
                break;
            }
            case OpCode::GetField: {
                auto mapper = readInstruction<OpGetFieldMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.index;
                advance_by(it, sizeof(OpGetFieldMapper));
                break;
            }
            case OpCode::SetField: {
                auto mapper = readInstruction<OpSetFieldMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.index;
                advance_by(it, sizeof(OpSetFieldMapper));
                break;
            }
            case OpCode::BindMethod: {
                auto mapper = readInstruction<OpBindMethodMapper>(it.byte());
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.op);
                advance_by(it, sizeof(OpBindMethodMapper));
                break;
            }
            case OpCode::Concat: {
                auto mapper = readInstruction<OpConcatMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.count;
                advance_by(it, sizeof(OpConcatMapper));
                break;
            }
            case OpCode::ForRange: {
                auto mapper = readInstruction<OpForRangeMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex << " " << mapper.data.pc;
                advance_by(it, sizeof(OpForRangeMapper));
                break;
            }
            case OpCode::BinaryInt:
            case OpCode::BinaryReal: {
                auto mapper = readInstruction<OpTypedBinaryMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper);
                advance_by(it, sizeof(OpTypedBinaryMapper));
                break;
            }
            case OpCode::BinaryIntConstant:
            case OpCode::BinaryRealConstant: {
                auto mapper = readInstruction<OpTypedBinaryConstantMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper) << " " << mapper.data.index;

                if (mapper.data.index >= 0 && mapper.data.index < chunk.constantsSize()) {
                    s << " (" << chunk.constants()[mapper.data.index] << ")";
                }

                advance_by(it, sizeof(OpTypedBinaryConstantMapper));
                break;
            }
            case OpCode::UnaryInt:
            case OpCode::UnaryReal: {
                auto mapper = readInstruction<OpTypedUnaryMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper);
                advance_by(it, sizeof(OpTypedUnaryMapper));
                break;
            }
            case OpCode::JumpIfNotInt:
            case OpCode::JumpIfNotReal: {
                auto mapper = readInstruction<OpJumpIfNotMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.oper) << " " << mapper.data.pc;
                advance_by(it, sizeof(OpJumpIfNotMapper));
                break;
            }
            case OpCode::LocalVariableStore: {
                auto mapper = readInstruction<OpLocalVariableStoreMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex;
                advance_by(it, sizeof(OpLocalVariableStoreMapper));
                break;
            }
            case OpCode::IncrementLocal: {
                auto mapper = readInstruction<OpIncrementLocalMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.stackIndex << " " << mapper.data.amount;
                advance_by(it, sizeof(OpIncrementLocalMapper));
                break;
            }
            case OpCode::NewList: {
                auto mapper = readInstruction<OpNewListMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.count;
                advance_by(it, sizeof(OpNewListMapper));
                break;
            }
            case OpCode::NewMap: {
                auto mapper = readInstruction<OpNewMapMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.count;
                advance_by(it, sizeof(OpNewMapMapper));
                break;
            }
            case OpCode::Container: {
                auto mapper = readInstruction<OpContainerMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.operation);
                advance_by(it, sizeof(OpContainerMapper));
                break;
            }
            case OpCode::TypeTest: {
                auto mapper = readInstruction<OpTypeTestMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation) << " ";

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: TYPE TEST operation refers to the invalid "
                             "index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpTypeTestMapper));
                    return s.str();
                }

                s << std::left << std::setw(0) << mapper.data.index << " (" << chunk.constants()[mapper.data.index]
                  << ")";
                advance_by(it, sizeof(OpTypeTestMapper));
                break;
            }
            case OpCode::Derive: {
                // T34c: `Equals 2`: the operation, the number of fields.
                auto mapper = readInstruction<OpDeriveMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation) << " " << mapper.data.fields;
                advance_by(it, sizeof(OpDeriveMapper));
                break;
            }
            case OpCode::Generator: {
                // T43: `Yield 42` (where it goes when closed), `HasNext`.
                auto mapper = readInstruction<OpGeneratorMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation);

                if ((mapper.data.operation == GeneratorOperation::Yield && mapper.data.operand != 0) ||
                    mapper.data.operation == GeneratorOperation::ForNext) {
                    s << " " << mapper.data.operand;
                }

                advance_by(it, sizeof(OpGeneratorMapper));
                break;
            }
            case OpCode::Tuple: {
                // T62: `New 2`, `Get 0`.
                auto mapper = readInstruction<OpTupleMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation) << " " << mapper.data.operand;
                advance_by(it, sizeof(OpTupleMapper));
                break;
            }
            case OpCode::Enum: {
                auto mapper = readInstruction<OpEnumMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation) << " ";

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: ENUM operation refers to the invalid index "
                             "{1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpEnumMapper));
                    return s.str();
                }

                // The name of the enum only (the first line of the descriptor).
                const auto& constant = chunk.constants()[mapper.data.index];
                std::string name = "?";

                if (constant.p.data.type == ConstantType::IkiObject &&
                    constant.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
                    const auto& text = *constant.p.data.as.ikiObject->toRawStringPtr();
                    name = text.substr(0, text.find('\n'));
                }

                s << std::left << std::setw(0) << mapper.data.index << " (enum " << name << ")";
                advance_by(it, sizeof(OpEnumMapper));
                break;
            }
            case OpCode::Variant: {
                // T64: `New 1 3 (enum Shape)`: the variant, the descriptor.
                auto mapper = readInstruction<OpVariantMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << magic_enum::enum_name(mapper.data.operation) << " " << mapper.data.variant << " ";

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: VARIANT operation refers to the "
                             "invalid index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpVariantMapper));
                    return s.str();
                }

                const auto& constant = chunk.constants()[mapper.data.index];
                std::string name = "?";

                if (constant.p.data.type == ConstantType::IkiObject &&
                    constant.p.data.as.ikiObject->type() == IkiObjectType::RawString) {
                    const auto& text = *constant.p.data.as.ikiObject->toRawStringPtr();
                    name = text.substr(0, text.find('\n'));
                }

                s << std::left << std::setw(0) << mapper.data.index << " (enum " << name << ")";
                advance_by(it, sizeof(OpVariantMapper));
                break;
            }
            case OpCode::Format: {
                auto mapper = readInstruction<OpFormatMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);

                if (mapper.data.index >= chunk.constantsSize()) {
                    s << stringFormat(
                             "[ERROR] Invalid operation at byte {0,number,#}: FORMAT operation refers to the invalid "
                             "index {1,number,#}",
                             {it.offset(), mapper.data.index})
                      << std::endl;
                    advance_by(it, sizeof(OpFormatMapper));
                    return s.str();
                }

                s << std::left << std::setw(0) << mapper.data.index << " (" << chunk.constants()[mapper.data.index]
                  << ")";
                advance_by(it, sizeof(OpFormatMapper));
                break;
            }
            case OpCode::TryBegin: {
                auto mapper = readInstruction<OpTryBeginMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                s << std::left << std::setw(0) << mapper.data.pc;
                advance_by(it, sizeof(OpTryBeginMapper));
                break;
            }
            case OpCode::TryEnd: {
                auto mapper = readInstruction<OpTryEndMapper>(it.byte());
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.op);
                advance_by(it, sizeof(OpTryEndMapper));
                break;
            }
            case OpCode::Error: {
                auto mapper = readInstruction<OpErrorMapper>(it.byte());
                s << std::left << std::setw(OP_NAME_SIZE) << magic_enum::enum_name(mapper.data.op);
                // A byte out of range (a corrupted file): its number.
                const auto name = magic_enum::enum_name(mapper.data.operation);

                if (name.empty()) {
                    s << std::left << std::setw(0) << static_cast<int>(mapper.data.operation);
                }
                else {
                    s << std::left << std::setw(0) << name;
                }

                advance_by(it, sizeof(OpErrorMapper));
                break;
            }
            case OpCode::Pop: {
                auto mapper = readInstruction<OpPopMapper>(it.byte());
                s << std::left << std::setw(0) << magic_enum::enum_name(mapper.data.op);
                advance_by(it, sizeof(OpPopMapper));
                break;
            }
            default:
                assert(false);
        }

        s << std::endl;
    }

    const auto& functions = chunk.functions();

    if (functions.size() > 0) {
        s << std::endl;
    }

    for (const auto& function : functions) {
        s << "FUNCTION '" << function->name() << "':" << std::endl;
        s << ikizama::core::common::ChunkDisassembler().visit(function->chunk()).toString() << std::endl;
    }

    if (chunk.constantsAsStdVector().size() > 0) {
        s << "CONSTANTS:" << std::endl;
    }

    int i = 0;

    for (const auto& obj : chunk.constantsAsStdVector()) {
        s << std::right << std::setfill('0') << std::setw(6) << i << "  " << obj << std::endl;
        ++i;
    }

    return s.str();
}

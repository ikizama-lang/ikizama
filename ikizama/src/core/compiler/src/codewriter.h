#pragma once

// The instructions of the code that the compiler writes by hand (the collection functions, T44e; `assert`, T44f), with
// the accounting of the stack of the environment.

#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/environment.h>

namespace ikizama::core::compiler::detail {

using namespace ::ikizama::core::common;

class CodeWriter
{
public:
    CodeWriter(Chunk& chunk, Environment& env, ikisize_t line, Span span)
        : m_chunk(chunk)
        , m_env(env)
        , m_line(line)
        , m_span(span)
    {
    }

    [[nodiscard]] ikisize_t top() const
    {
        return m_env.stackSize() - 1;
    }
    [[nodiscard]] ikisize_t height() const
    {
        return m_env.stackSize();
    }
    // After a jump: the height of the code that follows.
    void setHeight(ikisize_t height)
    {
        if (height > m_env.stackSize()) {
            m_env.incStack(m_chunk, height - m_env.stackSize());
        }
        else if (height < m_env.stackSize()) {
            m_env.decStack(m_chunk, m_env.stackSize() - height);
        }
    }

    void local(ikisize_t slot)
    {
        OpLocalVariableWriter(m_chunk, m_line, slot).write();
        m_env.incStack(m_chunk);
    }
    // Leaves the value on the stack.
    void set(ikisize_t slot)
    {
        OpLocalVariableSetWriter(m_chunk, m_line, slot).write();
    }
    void constant(const Constant& value)
    {
        OpConstantWriter(m_chunk, m_line, value).write();
        m_env.incStack(m_chunk);
    }
    void integer(ikiint64_t value)
    {
        GarbageObjectsListType unused;
        constant(createConstant(value, unused));
    }
    void boolean(bool value)
    {
        GarbageObjectsListType unused;
        constant(createConstant(static_cast<ikibool_t>(value), unused));
    }
    void none()
    {
        constant(createConstant());
    }
    void container(ContainerOperation operation)
    {
        const auto [takes, leaves] = containerOperationEffect(operation);
        OpContainerWriter(m_chunk, m_line, operation).withSpan(m_span).write();
        m_env.decStack(m_chunk, static_cast<ikisize_t>(takes));
        m_env.incStack(m_chunk, static_cast<ikisize_t>(leaves));
    }
    // T43.
    void generator(GeneratorOperation operation)
    {
        const auto [takes, leaves] = generatorOperationEffect(operation);
        OpGeneratorWriter(m_chunk, m_line, operation).withSpan(m_span).write();
        m_env.decStack(m_chunk, static_cast<ikisize_t>(takes));
        m_env.incStack(m_chunk, static_cast<ikisize_t>(leaves));
    }
    // The function and its arguments are on the stack: the result replaces them.
    void call(ikisize_t arguments)
    {
        OpCallWriter(m_chunk, m_line, arguments).withSpan(m_span).write();
        m_env.decStack(m_chunk, arguments);
    }
    void binary(OpBinaryOperatorType operation)
    {
        OpBinaryWriter(m_chunk, m_line, operation).withSpan(m_span).write();
        m_env.decStack(m_chunk);
    }
    // T62: a tuple of the values on top of the stack.
    void tuple(ikisize_t count)
    {
        OpTupleWriter(m_chunk, m_line, TupleOperation::New, count).write();
        m_env.decStack(m_chunk, count);
        m_env.incStack(m_chunk);
    }
    void list()
    {
        OpNewListWriter(m_chunk, m_line, 0).write();
        m_env.incStack(m_chunk);
    }
    void map()
    {
        OpNewMapWriter(m_chunk, m_line, 0).write();
        m_env.incStack(m_chunk);
    }
    void negate()
    {
        OpUnaryWriter(m_chunk, m_line, OpUnaryOperatorType::Bang).write();
    }
    void pop()
    {
        OpPopWriter(m_chunk, m_line).write();
        m_env.decStack(m_chunk);
    }
    // The slots from `slot` up are removed.
    void popTo(ikisize_t slot)
    {
        if (slot < m_env.stackSize()) {
            OpStackPopWriter(m_chunk, m_line, slot).write();
            m_env.decStack(m_chunk, m_env.stackSize() - slot);
        }
    }
    // The value on top replaces everything from `slot` up.
    void result(ikisize_t slot)
    {
        set(slot);
        popTo(slot + 1);
    }
    // slot = slot + 1
    void increment(ikisize_t slot)
    {
        local(slot);
        integer(1);
        binary(OpBinaryOperatorType::Plus);
        set(slot);
        pop();
    }

    [[nodiscard]] ikisize_t here() const
    {
        return static_cast<ikisize_t>(m_chunk.codeSize());
    }
    void jump(ikisize_t target)
    {
        OpGotoWriter(m_chunk, m_line, target).write();
    }
    [[nodiscard]] ikisize_t jumpForward()
    {
        const auto pc = here();
        OpGotoWriter(m_chunk, m_line, 0).write();
        return pc;
    }
    // Pops the condition.
    [[nodiscard]] ikisize_t jumpIfFalse()
    {
        const auto pc = here();
        OpGotoIfFalseWriter(m_chunk, m_line, 0).write();
        m_env.decStack(m_chunk);
        return pc;
    }
    void landJump(ikisize_t pc)
    {
        OpGotoWriter(m_chunk, 0, here()).writeOnlyCodeAt(pc);
    }
    void landJumpIfFalse(ikisize_t pc)
    {
        OpGotoIfFalseWriter(m_chunk, 0, here()).writeOnlyCodeAt(pc);
    }

private:
    Chunk& m_chunk;
    Environment& m_env;
    ikisize_t m_line;
    Span m_span;
};

} // namespace ikizama::core::compiler::detail

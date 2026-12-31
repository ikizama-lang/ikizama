#pragma once

#include <ikizama/core/common/function.h>

#include <cstddef>
#include <exception>
#include <string>

namespace ikizama {
namespace core {
namespace common {

// Code that the virtual machine must not run: found by BytecodeVerifier. function is the function whose code is
// invalid (owned by the verified script), codeOffset the offset of the instruction in its code.
class BytecodeVerificationException : public std::exception
{
public:
    BytecodeVerificationException(const Function* function, std::size_t codeOffset, std::string message)
        : m_function(function)
        , m_codeOffset(codeOffset)
        , m_message(std::move(message))
        , m_what("invalid code in function '" + function->name() + "' at code offset " + std::to_string(codeOffset) +
                 ": " + m_message)
    {
    }

    [[nodiscard]] const char* what() const noexcept override
    {
        return m_what.c_str();
    }

    [[nodiscard]] const Function* function() const
    {
        return m_function;
    }

    [[nodiscard]] std::size_t codeOffset() const
    {
        return m_codeOffset;
    }

    // The problem, without function and position.
    [[nodiscard]] const std::string& message() const
    {
        return m_message;
    }

private:
    const Function* m_function;
    std::size_t m_codeOffset;
    std::string m_message;
    std::string m_what;
};

// Checks that the code of a script and of the functions nested in it is safe to run (T19): every instruction is
// valid and complete, jumps land on instructions, indexes of constants, locals and upvalues are in range,
// `Closure` refers to a function, the height of the stack is the same on every path to an instruction and never
// lower than what an instruction needs, the code ends with `Return`. The virtual machine relies on this and does
// not repeat the checks: run only verified code (the compiler output, or a file read by BytecodeReader).
//
// Not checked: the types of the values (an operator on values of the wrong type gives none, a call of a value that
// is not a function or with the wrong number of arguments is a runtime error).
class BytecodeVerifier
{
public:
    // Throws BytecodeVerificationException at the first problem.
    void verify(const Function& script) const;
    // T53: a function that is not a script (a function compiled for a frame by a debugger), and the ones inside it.
    void verifyFunction(const Function& function) const;
};

} // namespace common
} // namespace core
} // namespace ikizama

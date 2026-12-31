#pragma once

#include <ikizama/core/common/string.h>

#include <iostream>

namespace ikizama {
namespace core {
namespace common {

class Logger
{
public:
    static void debug(const RawString& message)
    {
        std::cout << "[D]: " << message << std::endl;
    }

    static void debug(const UnicodeString& message)
    {
        std::cout << "[D]: " << message << std::endl;
    }

    static void info(const RawString& message)
    {
        std::cout << "" << message << std::endl;
    }

    static void info(const UnicodeString& message)
    {
        std::cout << "" << message << std::endl;
    }

    static void warning(const RawString& message)
    {
        std::cout << "[W]: " << message << std::endl;
    }

    static void warning(const UnicodeString& message)
    {
        std::cout << "[W]: " << message << std::endl;
    }

    static void error(const RawString& message)
    {
        std::cout << "[E]: " << message << std::endl;
    }

    static void error(const UnicodeString& message)
    {
        std::cout << "[E]: " << message << std::endl;
    }

    static void critical(const RawString& message)
    {
        std::cout << "[C]: " << message << std::endl;
    }

    static void critical(const UnicodeString& message)
    {
        std::cout << "[C]: " << message << std::endl;
    }
};

} // namespace common
} // namespace core
} // namespace ikizama
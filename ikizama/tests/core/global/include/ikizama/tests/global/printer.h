#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/common/variant.h>

#include <gtest/gtest.h>
#include <magic_enum/magic_enum.hpp>

namespace testing::internal {

template <>
class UniversalPrinter<::ikizama::core::common::UnicodeString>
{
public:
    static void Print(const ::ikizama::core::common::UnicodeString& val, ::std::ostream* os);
};

template <>
class UniversalPrinter<::ikizama::core::common::Variant>
{
public:
    static void Print(const ::ikizama::core::common::Variant& val, ::std::ostream* os);
};

} // namespace testing::internal

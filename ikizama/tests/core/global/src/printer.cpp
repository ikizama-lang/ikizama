#include <ikizama/tests/global/printer.h>

using namespace ::testing::internal;

void testing::internal::UniversalPrinter<::ikizama::core::common::UnicodeString>::Print(
    const ::ikizama::core::common::UnicodeString& val, ::std::ostream* os)
{
    std::string str;
    val.toUTF8String(str);
    *os << str;
}

void testing::internal::UniversalPrinter<::ikizama::core::common::Variant>::Print(
    const ::ikizama::core::common::Variant& val, ::std::ostream* os)
{
    *os << val.toString();
}

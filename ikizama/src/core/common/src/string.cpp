#include <ikizama/core/common/string.h>

#include <string>
#include <ostream>

using namespace ::ikizama::core::common;

UnicodeString ikizama::core::common::stringFormat(const UnicodeString& str, const std::vector<UnicodeFormattable>& args)
{
    UErrorCode err = U_ZERO_ERROR;
    UParseError parseErr;
    UnicodeString result;

    icu::MessageFormat fmt(str, icu::Locale::getUS(), parseErr, err);

    if (!U_SUCCESS(err)) {
        return UnicodeString();
    }

    icu::FieldPosition pos = 0;
    result = fmt.format(args.data(), static_cast<int32_t>(args.size()), result, pos, err);

    if (U_SUCCESS(err)) {
        return result;
    }
    else {
        return UnicodeString();
    }
}

std::ostream& operator<<(std::ostream& os, const ikizama::core::common::UnicodeString& obj)
{
    std::string str;
    obj.toUTF8String(str);
    os << str;
    return os;
}

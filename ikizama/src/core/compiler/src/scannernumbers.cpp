// Scanner: the numbers (T89: also `0xff`, `0b1`, `0o7`, `1_000`).
#include <ikizama/core/compiler/scanner.h>
#include "scannersupport.h"

#include <charconv>
#include <cstdint>
#include <iterator>
#include <locale>
#include <sstream>
#include <algorithm>
#include <cstdlib>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// T89: the bases of the int literals with a prefix: the letter after the `0`, the names for the messages.
std::optional<int> baseOf(Char letter)
{
    switch (letter) {
        case 'x':
        case 'X':
            return 16;
        case 'b':
        case 'B':
            return 2;
        case 'o':
        case 'O':
            return 8;
        default:
            return std::nullopt;
    }
}

std::string basePrefix(int base)
{
    return base == 16 ? "0x" : base == 2 ? "0b" : "0o";
}

std::string baseName(int base)
{
    return base == 16 ? "hexadecimal" : base == 2 ? "binary" : "octal";
}

std::string baseDigits(int base)
{
    return base == 16 ? "`0` to `9` and `a` to `f`" : base == 2 ? "`0` and `1`" : "`0` to `7`";
}

bool isDigitOf(char c, int base)
{
    if (base == 16) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }

    return c >= '0' && c < '0' + base;
}

} // namespace

UnicodeString Scanner::writtenToken() const
{
    return UnicodeString(m_source, m_startPosition, offsetOf(1) - m_startPosition);
}

Scanner::RetValue Scanner::numberError(StatusType code, const UnicodeString& message, const UnicodeString& help)
{
    auto result = error(code, message, m_startPosition, m_startColumn, offsetOf(1));
    result.second->m_help = help;
    return recovered(std::move(result));
}

void Scanner::addNumber(const Variant& value)
{
    addToken(Token::TokenType::NUMBER, value);

    std::string written;
    writtenToken().toUTF8String(written);

    if (written != value.toString()) {
        m_tokens->back()->setWritten(std::move(written));
    }
}

Scanner::RetValue Scanner::addInteger(const std::string& digits, int base)
{
    ikiint64_t value = 0;
    const auto* const last = digits.data() + digits.size();

    if (const auto [end, ec] = std::from_chars(digits.data(), last, value, base); ec != std::errc{} || end != last) {
        // INT64_MIN cannot be written as a literal: -9223372036854775808 is the negation of a too large value.
        const std::string maximum = base == 16 ? "0x7fffffffffffffff" : "9223372036854775807";
        std::string help;
        std::uint64_t bits = 0;

        // T89: the 64 bits of a negative int, as other languages accept them.
        if (base != 10 && std::from_chars(digits.data(), last, bits, base).ec == std::errc{}) {
            constexpr std::uint64_t MINIMUM = std::uint64_t{1} << 63;
            const auto magnitude = bits == MINIMUM ? MINIMUM - 1 : ~bits + 1;
            char text[64];
            const auto textEnd = std::to_chars(std::begin(text), std::end(text), magnitude, base).ptr;
            help = "a literal is never negative: the int with these 64 bits is `-" + basePrefix(base) +
                   std::string(std::begin(text), textEnd) + (bits == MINIMUM ? " - 1`" : "`");
        }

        value = 0;

        if (auto result = numberError(StatusType::ERROR_INVALID_NUMBER,
                                      UnicodeString(u"integer literal ")
                                          .append(quoted(writtenToken()))
                                          .append(UnicodeString(u" does not fit in `int` (maximum "))
                                          .append(UnicodeString::fromUTF8(maximum + ")")),
                                      UnicodeString::fromUTF8(help));
            result.first != StatusType::OK) {
            return result;
        }
    }

    addNumber(value);
    toNextChar();
    return ok();
}

Scanner::RetValue Scanner::scanBasedNumber(int base)
{
    toNextChar();
    const auto prefix = quoted(writtenToken());
    std::string digits;
    std::optional<std::size_t> invalid;

    // The letters and the digits that follow are all of the literal: `0b102` is one wrong literal, not two tokens.
    while (const auto next = peekAlphaNumeric()) {
        const auto c = static_cast<char>(*next);

        if (!invalid && c != '_' && !isDigitOf(c, base)) {
            invalid = digits.size();
        }

        digits.push_back(c);
    }

    const auto name = UnicodeString::fromUTF8(baseName(base));
    const auto recover = [this](RetValue result) {
        if (result.first == StatusType::OK) {
            addNumber(ikiint64_t{0});
            toNextChar();
        }

        return result;
    };

    if (digits.find_first_not_of('_') == std::string::npos) {
        return recover(numberError(StatusType::ERROR_MISSING_DIGITS,
                                   UnicodeString(prefix).append(UnicodeString(u" without digits")),
                                   UnicodeString(u"write the ")
                                       .append(name)
                                       .append(UnicodeString(u" digits after the prefix: "))
                                       .append(UnicodeString::fromUTF8(baseDigits(base)))));
    }

    if (invalid) {
        const auto offset = static_cast<int32_t>(*invalid) + 2;
        auto result = error(StatusType::ERROR_INVALID_DIGIT,
                            UnicodeString(u"invalid digit ")
                                .append(quoted(UnicodeString(static_cast<Char>(digits[*invalid]))))
                                .append(UnicodeString(u" in the "))
                                .append(name)
                                .append(UnicodeString(u" literal "))
                                .append(quoted(writtenToken())),
                            m_startPosition + offset,
                            m_startColumn + offset,
                            m_startPosition + offset + 1);
        result.second->m_help = UnicodeString(u"the ")
                                    .append(name)
                                    .append(UnicodeString(u" digits are "))
                                    .append(UnicodeString::fromUTF8(baseDigits(base)));
        return recover(recovered(std::move(result)));
    }

    if (auto result = checkSeparators({digits}); result.first != StatusType::OK) {
        return result;
    }

    std::erase(digits, '_');
    return addInteger(digits, base);
}

Scanner::RetValue Scanner::checkSeparators(const std::vector<std::string>& groups)
{
    const bool misplaced = std::any_of(groups.begin(), groups.end(), [](const std::string& digits) {
        return digits.starts_with('_') || digits.ends_with('_') || digits.find("__") != std::string::npos;
    });

    if (!misplaced) {
        return ok();
    }

    return numberError(StatusType::ERROR_MISPLACED_SEPARATOR,
                       UnicodeString(u"misplaced `_` in the number ").append(quoted(writtenToken())),
                       u"a `_` separates two digits: `1_000_000`, `0xff_ff`");
}

Scanner::RetValue Scanner::scanNumber(const Char& c)
{
    // T62: after a `.` a number is the index of an element of a tuple: `t.0.1` is `t.0` then `.1`, never `t` `.` `0.1`.
    const bool element = !m_tokens->empty() && m_tokens->back()->type() == Token::TokenType::DOT;

    if (c == '0' && !element && hasNext()) {
        if (const auto base = baseOf(m_source.char32At(offsetOf(1)))) {
            return scanBasedNumber(*base);
        }
    }

    const auto scanDigits = [&](std::string digits) {
        while (lookDigit() || (!element && look('_'))) {
            toNextChar();
            digits.push_back(static_cast<char>(m_source.char32At(m_position)));
        }

        return digits;
    };
    auto digits = scanDigits(std::string(1, static_cast<char>(c)));

    // `1._5` is a real with a misplaced separator: no int has a member `_5`.
    if (!element && look('.') && (lookDigit(2) || (look('_', 2) && lookDigit(3)))) {
        toNextChar();
        auto decimals = scanDigits({});

        if (auto result = checkSeparators({digits, decimals}); result.first != StatusType::OK) {
            return result;
        }

        if (exponentFollows()) {
            return scanExponent(digits, decimals);
        }

        auto text = digits + "." + decimals;
        std::erase(text, '_');
        return addReal(text);
    }

    if (auto result = checkSeparators({digits}); result.first != StatusType::OK) {
        return result;
    }

    if (!element && exponentFollows()) {
        return scanExponent(digits, {});
    }

    if (digits.size() > 1 && digits.front() == '0') {
        const auto significant = digits.find_first_not_of("0_");
        const auto decimal = significant == std::string::npos ? std::string("0") : digits.substr(significant);
        const bool octal = !element && decimal != "0" && decimal.find_first_of("89") == std::string::npos;

        if (auto result = numberError(
                StatusType::ERROR_LEADING_ZEROS,
                UnicodeString(u"leading zeros in the integer literal ").append(quoted(writtenToken())),
                UnicodeString::fromUTF8("write `" + decimal + "`" +
                                        (octal ? ", or `0o" + decimal + "` for an octal number" : std::string())));
            result.first != StatusType::OK) {
            return result;
        }
    }

    std::erase(digits, '_');
    return addInteger(digits, 10);
}

bool Scanner::exponentFollows()
{
    return m_readsForeign && (look('e') || look('E')) &&
           (lookDigit(2) || ((look('+', 2) || look('-', 2)) && lookDigit(3)));
}

Scanner::RetValue Scanner::scanExponent(const std::string& digits, const std::string& decimals)
{
    toNextChar();
    std::string exponentText;

    while (lookDigit() || look('_') || (exponentText.empty() && (look('+') || look('-')))) {
        toNextChar();
        exponentText.push_back(static_cast<char>(m_source.char32At(m_position)));
    }

    std::erase(exponentText, '_');
    std::string significant = digits + decimals;
    std::erase(significant, '_');
    const auto point =
        static_cast<std::ptrdiff_t>(significant.size()) -
        static_cast<std::ptrdiff_t>(std::count_if(decimals.begin(), decimals.end(), [](char c) { return c != '_'; }));
    // More digits than a literal can have: far beyond the reals.
    const bool negative = exponentText.front() == '-';
    const auto exponent = exponentText.size() > 6 ? std::ptrdiff_t{999999}
                                                  : static_cast<std::ptrdiff_t>(std::abs(std::stol(exponentText)));
    const auto place = negative ? point - exponent : point + exponent;

    // The same number without exponent, when it is not too long to be read.
    constexpr std::ptrdiff_t LONGEST = 24;
    std::string real;

    if (place >= -LONGEST && place <= LONGEST) {
        auto whole = place > 0 ? significant.substr(0, static_cast<std::size_t>(place)) : std::string();
        auto fraction = place < static_cast<std::ptrdiff_t>(significant.size())
                            ? significant.substr(static_cast<std::size_t>(std::max<std::ptrdiff_t>(place, 0)))
                            : std::string();
        whole.append(static_cast<std::size_t>(std::max<std::ptrdiff_t>(place, 0)) - whole.size(), '0');
        fraction.insert(0, static_cast<std::size_t>(std::max<std::ptrdiff_t>(-place, 0)), '0');
        whole.erase(0, std::min(whole.find_first_not_of('0'), whole.size()));
        fraction.erase(fraction.find_last_not_of('0') + 1);

        for (auto i = static_cast<std::ptrdiff_t>(whole.size()) - 3; whole.size() > 4 && i > 0; i -= 3) {
            whole.insert(static_cast<std::size_t>(i), 1, '_');
        }

        real = (whole.empty() ? "0" : whole) + "." + (fraction.empty() ? "0" : fraction);
    }

    const Span span{m_startPosition, offsetOf(1), m_fileId};
    std::string written;
    writtenToken().toUTF8String(written);
    auto diagnostic = Diagnostic::error("E0016", "a number has no exponent: `" + written + "`");
    diagnostic.primary = Label::at(span, "the notation of other languages");

    if (real.empty()) {
        diagnostic.help.push_back("a text can have one: `\"" + written + "\".toReal()`");
        real = "0.0";
    }
    else {
        diagnostic.fixes.push_back(Fix{"write `" + real + "`", {FixEdit{span, real, written}}, Fix::Safety::Safe});
    }

    m_foreign.push_back(std::move(diagnostic));
    std::erase(real, '_');
    return addReal(real);
}

Scanner::RetValue Scanner::addReal(const std::string& text)
{
    // Independent of the global locale (std::stod would read "1.5" as 1 with a decimal comma locale).
    // std::from_chars is not used: Apple libc++ has no floating-point overload.
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    ikireal64_t value = 0;
    stream >> value;

    if (stream.fail() || stream.peek() != std::char_traits<char>::eof()) {
        if (auto result = numberError(StatusType::ERROR_INVALID_NUMBER,
                                      UnicodeString(u"real literal ")
                                          .append(quoted(writtenToken()))
                                          .append(UnicodeString(u" is out of range")),
                                      {});
            result.first != StatusType::OK) {
            return result;
        }

        value = 0;
    }

    addNumber(value);
    toNextChar();
    return ok();
}

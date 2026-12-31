// The `utf8` module of the standard library (T44a): code points, graphemes, normalization and the Japanese scripts;
// docs/stdlib.md.

#include "support.h"

#include <unicode/brkiter.h>
#include <unicode/normalizer2.h>
#include <unicode/translit.h>
#include <unicode/uchar.h>
#include <unicode/uscript.h>
#include <unicode/unistr.h>

#include <algorithm>
#include <memory>
#include <mutex>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

icu::UnicodeString toIcu(const RawString& text)
{
    return icu::UnicodeString::fromUTF8(text);
}

RawString fromIcu(const icu::UnicodeString& text)
{
    RawString out;
    text.toUTF8String(out);
    return out;
}

bool isCodePoint(ikiint64_t value)
{
    return value >= 0 && value <= 0x10FFFF && !(value >= 0xD800 && value <= 0xDFFF);
}

RawString encode(const char* function, ikiint64_t value)
{
    if (!isCodePoint(value)) {
        invalidArgument(std::string("utf8::") + function + ": " + std::to_string(value) +
                        " is not a code point (0 to 0x10FFFF, without the surrogates 0xD800 to 0xDFFF)");
    }

    return fromIcu(icu::UnicodeString(static_cast<UChar32>(value)));
}

// Whether every character of a non-empty text is of a script (with the script extensions: `ー` and `々` count).
bool allOfScript(const RawString& text, UScriptCode script)
{
    const auto unicode = toIcu(text);

    if (unicode.isEmpty()) {
        return false;
    }

    for (int32_t i = 0; i < unicode.length(); i = unicode.moveIndex32(i, 1)) {
        if (!uscript_hasScript(unicode.char32At(i), script)) {
            return false;
        }
    }

    return true;
}

// Hiragana <-> katakana: the letters with a counterpart (U+3041-U+3096 and the iteration marks ゝゞ, U+309D-U+309E) are
// 0x60 code points apart; the others are kept.
RawString shiftKana(const RawString& text, bool toKatakana)
{
    const auto unicode = toIcu(text);
    icu::UnicodeString out;

    for (int32_t i = 0; i < unicode.length(); i = unicode.moveIndex32(i, 1)) {
        auto c = unicode.char32At(i);

        if (toKatakana && ((c >= 0x3041 && c <= 0x3096) || c == 0x309D || c == 0x309E)) {
            c += 0x60;
        }
        else if (!toKatakana && ((c >= 0x30A1 && c <= 0x30F6) || c == 0x30FD || c == 0x30FE)) {
            c -= 0x60;
        }

        out.append(c);
    }

    return fromIcu(out);
}

const icu::Normalizer2& normalizer(const char* function)
{
    UErrorCode status = U_ZERO_ERROR;
    const icu::Normalizer2* result = nullptr;
    const std::string name = function;

    if (name == "nfc") {
        result = icu::Normalizer2::getNFCInstance(status);
    }
    else if (name == "nfd") {
        result = icu::Normalizer2::getNFDInstance(status);
    }
    else if (name == "nfkc") {
        result = icu::Normalizer2::getNFKCInstance(status);
    }
    else {
        result = icu::Normalizer2::getNFKDInstance(status);
    }

    if (U_FAILURE(status) || !result) {
        throw NativeError("E0508", std::string("utf8::") + function + ": the normalization data is missing");
    }

    return *result;
}

// A transliterator of ICU (the width forms), made once per thread.
RawString transliterate(const char* function, const char* id, const RawString& text)
{
    thread_local std::map<std::string, std::unique_ptr<icu::Transliterator>> transliterators;
    auto& transliterator = transliterators[id];

    if (!transliterator) {
        UErrorCode status = U_ZERO_ERROR;
        transliterator.reset(icu::Transliterator::createInstance(id, UTRANS_FORWARD, status));

        if (U_FAILURE(status) || !transliterator) {
            transliterators.erase(id);
            throw NativeError("E0508", std::string("utf8::") + function + ": the transliteration data is missing");
        }
    }

    auto unicode = toIcu(text);
    transliterator->transliterate(unicode);
    return fromIcu(unicode);
}

// T82: the columns of a character in a terminal: 2 for the wide ones (East Asian Width), 0 for what has no width of its
// own (marks, controls, joiners).
int columnsOf(UChar32 c)
{
    // The voiced marks of the half-width katakana take a column (ICU counts them as marks of the letter before).
    if (c == 0xAD || c == 0xFF9E || c == 0xFF9F) {
        return 1;
    }

    const auto invisible = U_GC_CC_MASK | U_GC_CF_MASK | U_GC_MN_MASK | U_GC_ME_MASK | U_GC_ZL_MASK | U_GC_ZP_MASK;

    if ((U_GET_GC_MASK(c) & invisible) != 0) {
        return 0;
    }

    const auto width = u_getIntPropertyValue(c, UCHAR_EAST_ASIAN_WIDTH);
    return width == U_EA_WIDE || width == U_EA_FULLWIDTH ? 2 : 1;
}

// A user-perceived character is drawn once, as wide as its widest part: an emoji made of several ones, a syllable of
// Hangul letters.
int columnsOf(const RawString& grapheme)
{
    const auto unicode = toIcu(grapheme);
    int columns = 0;
    int regional = 0;

    for (int32_t i = 0; i < unicode.length(); i = unicode.moveIndex32(i, 1)) {
        const auto c = unicode.char32At(i);

        if ((c == 0xFF9E || c == 0xFF9F) && i > 0) {
            ++columns;
            continue;
        }

        regional += u_hasBinaryProperty(c, UCHAR_REGIONAL_INDICATOR) ? 1 : 0;
        // U+FE0F asks for the drawing of the emoji; two regional indicators are a flag.
        columns = std::max(columns, c == 0xFE0F || regional == 2 ? 2 : columnsOf(c));
    }

    return columns;
}

// T82: the parts of a text by the rules of a language, without the ones that hold no text: spaces and punctuation among
// the words, the spaces between the sentences.
std::vector<RawString> segments(const std::string& function,
                                bool words,
                                const RawString& text,
                                const RawString& language)
{
    const auto locale = localeOf(function, language);
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<icu::BreakIterator> iterator(
        words ? icu::BreakIterator::createWordInstance(locale, status)
              : icu::BreakIterator::createSentenceInstance(locale, status));

    if (U_FAILURE(status) || !iterator) {
        throw NativeError("E0508", function + ": the data of the languages is missing");
    }

    const auto unicode = toIcu(text);
    iterator->setText(unicode);
    std::vector<RawString> result;
    auto start = iterator->first();

    for (auto end = iterator->next(); end != icu::BreakIterator::DONE; start = end, end = iterator->next()) {
        if (words && iterator->getRuleStatus() < UBRK_WORD_NONE_LIMIT) {
            continue;
        }

        icu::UnicodeString part(unicode, start, end - start);

        if (!part.trim().isEmpty()) {
            result.push_back(fromIcu(part));
        }
    }

    return result;
}

} // namespace

// `が` written as `か` + U+3099 is one grapheme.
std::vector<RawString> ikizama::core::stdlib::support::graphemesOf(const RawString& text)
{
    const auto unicode = toIcu(text);
    UErrorCode status = U_ZERO_ERROR;
    std::unique_ptr<icu::BreakIterator> iterator(
        icu::BreakIterator::createCharacterInstance(icu::Locale::getRoot(), status));

    if (U_FAILURE(status) || !iterator) {
        throw NativeError("E0508", "utf8: the grapheme data is missing");
    }

    iterator->setText(unicode);
    std::vector<RawString> result;
    auto start = iterator->first();

    for (auto end = iterator->next(); end != icu::BreakIterator::DONE; start = end, end = iterator->next()) {
        result.push_back(fromIcu(icu::UnicodeString(unicode, start, end - start)));
    }

    return result;
}

void ikizama::core::stdlib::support::addUtf8(NativeRegistry& registry)
{
    auto& utf8 = registry.module("utf8");
    utf8.add("byteLength", fn({STRING}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(asString(args[0]).size()));
    });
    utf8.add("codePoints", fn({STRING}, INT_LIST), [](NativeContext& context, Args args) {
        const auto unicode = toIcu(asString(args[0]));
        std::vector<Constant> items;

        for (int32_t i = 0; i < unicode.length(); i = unicode.moveIndex32(i, 1)) {
            items.push_back(scalar(static_cast<ikiint64_t>(unicode.char32At(i))));
        }

        return context.makeList(std::move(items));
    });
    utf8.add("fromCodePoint", fn({INT}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(encode("fromCodePoint", asInt(args[0])));
    });
    utf8.add("fromCodePoints", fn({INT_LIST}, STRING), [](NativeContext& context, Args args) {
        RawString out;

        for (const auto& item : asList(args[0])) {
            out += encode("fromCodePoints", asInt(item));

            if (out.size() > MAX_STRING_BYTES) {
                invalidArgument("utf8::fromCodePoints: the result would be longer than " +
                                std::to_string(MAX_STRING_BYTES) + " bytes");
            }
        }

        return context.makeString(std::move(out));
    });
    utf8.add("graphemes", fn({STRING}, STRING_LIST), [](NativeContext& context, Args args) {
        return makeStringList(context, graphemesOf(asString(args[0])));
    });
    utf8.add("graphemeCount", fn({STRING}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(graphemesOf(asString(args[0])).size()));
    });

    for (const char* form : {"nfc", "nfd", "nfkc", "nfkd"}) {
        utf8.add(form, fn({STRING}, STRING), [form](NativeContext& context, Args args) {
            UErrorCode status = U_ZERO_ERROR;
            const auto result = normalizer(form).normalize(toIcu(asString(args[0])), status);

            if (U_FAILURE(status)) {
                throw NativeError("E0508", std::string("utf8::") + form + ": the normalization failed");
            }

            return context.makeString(fromIcu(result));
        });
    }

    utf8.add("isHiragana", fn({STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(allOfScript(asString(args[0]), USCRIPT_HIRAGANA)));
    });
    utf8.add("isKatakana", fn({STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(allOfScript(asString(args[0]), USCRIPT_KATAKANA)));
    });
    utf8.add("isKanji", fn({STRING}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(allOfScript(asString(args[0]), USCRIPT_HAN)));
    });
    utf8.add("toKatakana", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(shiftKana(asString(args[0]), true));
    });
    utf8.add("toHiragana", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(shiftKana(asString(args[0]), false));
    });
    // ASCII <-> full-width forms (`A` <-> `Ａ`, space <-> U+3000), half-width <-> full-width katakana.
    utf8.add("toFullWidth", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(transliterate("toFullWidth", "Halfwidth-Fullwidth", asString(args[0])));
    });
    utf8.add("toHalfWidth", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(transliterate("toHalfWidth", "Fullwidth-Halfwidth", asString(args[0])));
    });

    utf8.add("displayWidth", fn({STRING}, INT), [](NativeContext&, Args args) {
        ikiint64_t columns = 0;

        for (const auto& grapheme : graphemesOf(asString(args[0]))) {
            columns += columnsOf(grapheme);
        }

        return scalar(columns);
    });
    // The marks above, below and through the edges of a letter have a combining class from 200 up: the accents of the
    // alphabets, not the marks that make another letter (the voiced kana, the vowels of the Indic scripts and of Thai).
    utf8.add("removeMarks", fn({STRING}, STRING), [](NativeContext& context, Args args) {
        UErrorCode status = U_ZERO_ERROR;
        const auto decomposed = normalizer("nfd").normalize(toIcu(asString(args[0])), status);
        icu::UnicodeString kept;

        for (int32_t i = 0; i < decomposed.length(); i = decomposed.moveIndex32(i, 1)) {
            const auto c = decomposed.char32At(i);

            if (u_getCombiningClass(c) < 200) {
                kept.append(c);
            }
        }

        const auto result = normalizer("nfc").normalize(kept, status);

        if (U_FAILURE(status)) {
            throw NativeError("E0508", "utf8::removeMarks: the normalization failed");
        }

        return context.makeString(fromIcu(result));
    });

    // T63: the names of the parameters.
    for (const auto& name : utf8.names()) {
        utf8.parameters(name, {"text"});
    }

    utf8.parameters("fromCodePoint", {"codePoint"}).parameters("fromCodePoints", {"codePoints"});

    for (const bool words : {true, false}) {
        const std::string name = words ? "words" : "sentences";
        utf8.add(name,
                 fn({STRING, STRING}, STRING_LIST),
                 [words, name](NativeContext& context, Args args) {
                     return makeStringList(context,
                                           segments("utf8::" + name, words, asString(args[0]), asString(args[1])));
                 },
                 {"text", {"language", Variant(RawString("en"))}});
    }
}

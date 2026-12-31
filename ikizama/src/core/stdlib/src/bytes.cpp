// The `bytes` module of the standard library (T65): docs/stdlib.md. The functions of the values of type `bytes`, also
// called as their methods (`data.slice(0, 4)`), and the ones that make bytes from other values.

#include "support.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/platform.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

std::string_view view(const Constant& c)
{
    return asString(c);
}

// A position from 0 to the length; else E0509, like the positions of the lists.
std::size_t position(const char* function, const char* what, ikiint64_t value, std::size_t size)
{
    if (value < 0 || static_cast<std::uint64_t>(value) > size) {
        throw NativeError("E0509",
                          std::string("bytes::") + function + ": the " + what + " " + std::to_string(value) +
                              " is outside of the bytes (length " + std::to_string(size) + ")");
    }

    return static_cast<std::size_t>(value);
}

Constant slice(NativeContext& context, const Constant& value, ikiint64_t start, ikiint64_t end)
{
    const auto bytes = view(value);
    const auto from = position("slice", "start", start, bytes.size());
    const auto to = position("slice", "end", end, bytes.size());

    if (from > to) {
        throw NativeError(
            "E0509", "bytes::slice: the start " + std::to_string(from) + " is after the end " + std::to_string(to));
    }

    return context.makeBytes(RawString(bytes.substr(from, to - from)));
}

// T82: the bytes of a number, from the least significant one, or from the most significant one with bigEndian.
std::uint64_t readBits(const char* function, std::string_view bytes, ikiint64_t start, std::size_t size, bool bigEndian)
{
    if (start < 0 || size > bytes.size() || static_cast<std::uint64_t>(start) > bytes.size() - size) {
        throw NativeError("E0509",
                          std::string("bytes::") + function + ": the " + std::to_string(size) +
                              " byte(s) from the position " + std::to_string(start) +
                              " are outside of the bytes (length " + std::to_string(bytes.size()) + ")");
    }

    std::uint64_t bits = 0;

    for (std::size_t i = 0; i < size; ++i) {
        const auto offset = static_cast<std::size_t>(start) + (bigEndian ? i : size - 1 - i);
        bits = (bits << 8) | static_cast<std::uint8_t>(bytes[offset]);
    }

    return bits;
}

RawString writeBits(std::uint64_t bits, std::size_t size, bool bigEndian)
{
    RawString bytes(size, '\0');

    for (std::size_t i = 0; i < size; ++i) {
        bytes[bigEndian ? size - 1 - i : i] = static_cast<char>((bits >> (i * 8)) & 0xFF);
    }

    return bytes;
}

std::size_t intSize(const char* function, ikiint64_t size)
{
    if (size != 1 && size != 2 && size != 4 && size != 8) {
        invalidArgument(std::string("bytes::") + function + ": the size of an int is 1, 2, 4 or 8 bytes, not " +
                        std::to_string(size));
    }

    return static_cast<std::size_t>(size);
}

std::size_t realSize(const char* function, ikiint64_t size)
{
    if (size != 4 && size != 8) {
        invalidArgument(std::string("bytes::") + function + ": the size of a real is 4 or 8 bytes, not " +
                        std::to_string(size));
    }

    return static_cast<std::size_t>(size);
}

// T82: the numbers in binary data (the fields of a file or of a message).
void addNumbers(NativeModule& module)
{
    const NativeParameter bigEndian{"bigEndian", Variant(false)};
    module.add("readInt",
               fn({BYTES, INT, INT, BOOL, BOOL}, INT),
               [](NativeContext&, Args args) {
                   const auto size = intSize("readInt", asInt(args[2]));
                   const auto bits = readBits("readInt", view(args[0]), asInt(args[1]), size, asBool(args[4]));

                   if (asBool(args[3])) {
                       // The sign bit moved to the top and back.
                       const auto shift = static_cast<int>(64 - size * 8);
                       return scalar(static_cast<ikiint64_t>(bits << shift) >> shift);
                   }

                   if (bits > static_cast<std::uint64_t>(std::numeric_limits<ikiint64_t>::max())) {
                       throw NativeError(
                           "E0501",
                           "integer overflow: bytes::readInt: " + std::to_string(bits) + " does not fit in `int`");
                   }

                   return scalar(static_cast<ikiint64_t>(bits));
               },
               {"data", "position", "size", {"signed", Variant(true)}, bigEndian});
    module.add("readReal",
               fn({BYTES, INT, INT, BOOL}, REAL),
               [](NativeContext&, Args args) {
                   const auto size = realSize("readReal", asInt(args[2]));
                   const auto bits = readBits("readReal", view(args[0]), asInt(args[1]), size, asBool(args[3]));
                   return scalar(size == 4
                                     ? static_cast<ikireal64_t>(std::bit_cast<float>(static_cast<std::uint32_t>(bits)))
                                     : std::bit_cast<ikireal64_t>(bits));
               },
               {"data", "position", {"size", Variant(ikiint64_t{8})}, bigEndian});
    module.add("fromInt",
               fn({INT, INT, BOOL}, BYTES),
               [](NativeContext& context, Args args) {
                   const auto value = asInt(args[0]);
                   const auto size = intSize("fromInt", asInt(args[1]));

                   // As a number with a sign or without: -128 to 255 in a byte.
                   if (size < 8) {
                       const auto half = ikiint64_t{1} << (size * 8 - 1);

                       if (value < -half || value >= 2 * half) {
                           invalidArgument("bytes::fromInt: " + std::to_string(value) + " does not fit in " +
                                           std::to_string(size) + " byte(s) (" + std::to_string(-half) + " to " +
                                           std::to_string(2 * half - 1) + ")");
                       }
                   }

                   return context.makeBytes(writeBits(static_cast<std::uint64_t>(value), size, asBool(args[2])));
               },
               {"value", "size", bigEndian});
    module.add("fromReal",
               fn({REAL, INT, BOOL}, BYTES),
               [](NativeContext& context, Args args) {
                   auto value = asReal(args[0]);
                   const auto size = realSize("fromReal", asInt(args[1]));

                   // One NaN: its sign depends on the processor.
                   if (std::isnan(value)) {
                       value = std::numeric_limits<ikireal64_t>::quiet_NaN();
                   }

                   if (size == 8) {
                       return context.makeBytes(writeBits(std::bit_cast<std::uint64_t>(value), size, asBool(args[2])));
                   }

                   const auto single = static_cast<float>(value);

                   if (std::isinf(single) && !std::isinf(value)) {
                       invalidArgument("bytes::fromReal: " + ikireal64_to_chars(value) + " does not fit in 4 bytes");
                   }

                   return context.makeBytes(writeBits(std::bit_cast<std::uint32_t>(single), size, asBool(args[2])));
               },
               {"value", {"size", Variant(ikiint64_t{8})}, bigEndian});
}

// T82: bytes that nobody can guess, from the system; in a deterministic run (T71) from its seed.
Constant randomBytes(NativeContext& context, Args args)
{
    const auto count = asInt(args[0]);

    if (count < 0 || static_cast<std::uint64_t>(count) > MAX_STRING_BYTES) {
        invalidArgument("bytes::random: the count " + std::to_string(count) + " is not between 0 and " +
                        std::to_string(MAX_STRING_BYTES));
    }

    RawString bytes(static_cast<std::size_t>(count), '\0');

    if (auto* determinism = context.determinism()) {
        for (std::size_t i = 0; i < bytes.size(); i += 8) {
            const auto part = writeBits(determinism->random(), 8, false);
            bytes.replace(i, std::min<std::size_t>(8, bytes.size() - i), part, 0, bytes.size() - i);
        }
    }
    else if (!bytes.empty() && !platform::randomBytes(bytes.data(), bytes.size())) {
        throw NativeError("E0508", "bytes::random: the system gives no random numbers");
    }

    return context.makeBytes(std::move(bytes));
}

// T82: how many parts or replacements (`none`: no limit), as in `strings`.
std::uint64_t limitOf(const char* function, const char* what, const Constant& value, ikiint64_t least)
{
    if (isNone(value)) {
        return std::numeric_limits<std::uint64_t>::max();
    }

    if (asInt(value) < least) {
        invalidArgument(std::string("bytes::") + function + ": the " + what + " " + std::to_string(asInt(value)) +
                        " is less than " + std::to_string(least));
    }

    return static_cast<std::uint64_t>(asInt(value));
}

} // namespace

void ikizama::core::stdlib::support::addBytes(NativeRegistry& registry)
{
    auto& module = registry.module("bytes");
    module.add("length", fn({BYTES}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(view(args[0]).size()));
    });
    // `b.slice(start)`, `b.slice(start, end)`: the bytes from start to end (excluded), like the slices of the lists.
    module.add("slice", fn({BYTES, INT}, BYTES), [](NativeContext& context, Args args) {
        return slice(context, args[0], asInt(args[1]), static_cast<ikiint64_t>(view(args[0]).size()));
    });
    module.add("slice", fn({BYTES, INT, INT}, BYTES), [](NativeContext& context, Args args) {
        return slice(context, args[0], asInt(args[1]), asInt(args[2]));
    });
    module.add("find",
               fn({BYTES, BYTES, INT}, INT),
               [](NativeContext&, Args args) {
                   const auto bytes = view(args[0]);
                   const auto from = position("find", "position", asInt(args[2]), bytes.size());
                   const auto found = bytes.find(view(args[1]), from);
                   return scalar(found == std::string_view::npos ? ikiint64_t{-1} : static_cast<ikiint64_t>(found));
               },
               {"data", "needle", {"from", Variant(ikiint64_t{0})}});
    // T82: as the functions of the strings with the same names.
    module.add("isEmpty",
               fn({BYTES}, BOOL),
               [](NativeContext&, Args args) { return scalar(static_cast<ikibool_t>(view(args[0]).empty())); },
               {"data"});
    module.add("findLast",
               fn({BYTES, BYTES}, INT),
               [](NativeContext&, Args args) {
                   const auto found = view(args[0]).rfind(view(args[1]));
                   return scalar(found == std::string_view::npos ? ikiint64_t{-1} : static_cast<ikiint64_t>(found));
               },
               {"data", "needle"});
    module.add("split",
               fn({BYTES, BYTES, OPTIONAL_INT}, Type::list(BYTES)),
               [](NativeContext& context, Args args) {
                   const auto bytes = view(args[0]);
                   const auto separator = view(args[1]);
                   const auto limit = limitOf("split", "limit", args[2], 1);

                   if (separator.empty()) {
                       invalidArgument("bytes::split: the separator is empty");
                   }

                   std::vector<Constant> parts;
                   std::size_t start = 0;

                   while (true) {
                       const auto found =
                           parts.size() + 1 < limit ? bytes.find(separator, start) : std::string_view::npos;
                       const bool last = found == std::string_view::npos;
                       parts.push_back(context.makeBytes(RawString(bytes.substr(start, last ? found : found - start))));

                       if (last) {
                           return context.makeList(std::move(parts));
                       }

                       start = found + separator.size();
                   }
               },
               {"data", "separator", {"limit", Variant()}});
    module.add("replace",
               fn({BYTES, BYTES, BYTES, OPTIONAL_INT}, BYTES),
               [](NativeContext& context, Args args) {
                   const auto bytes = view(args[0]);
                   const auto from = view(args[1]);
                   const auto to = view(args[2]);
                   auto left = limitOf("replace", "count", args[3], 0);

                   if (from.empty()) {
                       invalidArgument("bytes::replace: the bytes to replace are empty");
                   }

                   RawString result;
                   std::size_t start = 0;

                   while (true) {
                       const auto found = left > 0 ? bytes.find(from, start) : std::string_view::npos;

                       if (found == std::string_view::npos) {
                           break;
                       }

                       result.append(bytes.substr(start, found - start)).append(to);
                       start = found + from.size();
                       --left;

                       if (result.size() > MAX_STRING_BYTES) {
                           invalidArgument("bytes::replace: the result would be too long");
                       }
                   }

                   result.append(bytes.substr(start));
                   return context.makeBytes(std::move(result));
               },
               {"data", "old", "new", {"count", Variant()}});
    addNumbers(module);
    module.add("random", fn({INT}, BYTES), randomBytes, {"count"});
    module.add("contains", fn({BYTES, BYTES}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(view(args[0]).find(view(args[1])) != std::string_view::npos));
    });
    module.add("startsWith", fn({BYTES, BYTES}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(view(args[0]).starts_with(view(args[1]))));
    });
    module.add("endsWith", fn({BYTES, BYTES}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(view(args[0]).ends_with(view(args[1]))));
    });
    // The text of bytes in UTF-8: an error (E0517) at the first byte that is not UTF-8, or every such byte replaced by
    // U+FFFD.
    module.add("toText",
               fn({BYTES}, Type::unionOf({STRING, Type(VariableType::Error)})),
               [](NativeContext& context, Args args) {
                   const auto bytes = view(args[0]);

                   if (const auto invalid = invalidUtf8(bytes)) {
                       static constexpr char digits[] = "0123456789abcdef";
                       const auto byte = static_cast<std::uint8_t>(bytes[*invalid]);
                       return context.makeError("E0517",
                                                std::string("the bytes are not UTF-8: invalid byte 0x") +
                                                    digits[byte >> 4] + digits[byte & 0xF] + " at position " +
                                                    std::to_string(*invalid));
                   }

                   return context.makeString(RawString(bytes));
               });
    module.add("toTextLossy", fn({BYTES}, STRING), [](NativeContext& context, Args args) {
        return context.makeString(lossyUtf8(view(args[0])));
    });
    module.add("toList", fn({BYTES}, INT_LIST), [](NativeContext& context, Args args) {
        const auto bytes = view(args[0]);
        std::vector<Constant> items;
        items.reserve(bytes.size());

        for (const char c : bytes) {
            items.push_back(scalar(static_cast<ikiint64_t>(static_cast<std::uint8_t>(c))));
        }

        return context.makeList(std::move(items));
    });
    // `bytes::fromList([71, 73, 70])`: each int a byte, from 0 to 255.
    module.add("fromList", fn({INT_LIST}, BYTES), [](NativeContext& context, Args args) {
        const auto& items = asList(args[0]);
        RawString bytes;
        bytes.reserve(items.size());

        for (std::size_t i = 0; i < items.size(); ++i) {
            const auto value = asInt(items[i]);

            if (value < 0 || value > 255) {
                invalidArgument("bytes::fromList: the value " + std::to_string(value) + " at position " +
                                std::to_string(i) + " is not a byte (0 to 255)");
            }

            bytes += static_cast<char>(static_cast<std::uint8_t>(value));
        }

        return context.makeBytes(std::move(bytes));
    });
    // `bytes::join(parts, separator)`: the parts one after the other, with the separator between them.
    const auto join = [](NativeContext& context, const std::vector<Constant>& parts, std::string_view separator) {
        std::size_t size = 0;

        for (const auto& part : parts) {
            size += view(part).size() + separator.size();
        }

        if (size > MAX_STRING_BYTES) {
            invalidArgument("bytes::join: the result would be too long");
        }

        RawString bytes;
        bytes.reserve(size);

        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i > 0) {
                bytes += separator;
            }

            bytes += view(parts[i]);
        }

        return context.makeBytes(std::move(bytes));
    };
    module.add("join", fn({Type::list(BYTES)}, BYTES), [join](NativeContext& context, Args args) {
        return join(context, asList(args[0]), {});
    });
    module.add("join", fn({Type::list(BYTES), BYTES}, BYTES), [join](NativeContext& context, Args args) {
        return join(context, asList(args[0]), view(args[1]));
    });
    module.add("repeat", fn({BYTES, INT}, BYTES), [](NativeContext& context, Args args) {
        const auto bytes = view(args[0]);
        const auto count = asInt(args[1]);

        if (count < 0) {
            invalidArgument("bytes::repeat: the count " + std::to_string(count) + " is negative");
        }

        if (!bytes.empty() && static_cast<std::uint64_t>(count) > MAX_STRING_BYTES / bytes.size()) {
            invalidArgument("bytes::repeat: the result would be too long");
        }

        RawString result;
        result.reserve(bytes.size() * static_cast<std::size_t>(count));

        for (ikiint64_t i = 0; i < count; ++i) {
            result += bytes;
        }

        return context.makeBytes(std::move(result));
    });
    // T63: the names of the parameters.
    module.parameters("length", {"data"})
        .parameters("slice", {"data", "start"})
        .parameters("slice", {"data", "start", "end"})
        .parameters("contains", {"data", "part"})
        .parameters("startsWith", {"data", "part"})
        .parameters("endsWith", {"data", "part"})
        .parameters("toText", {"data"})
        .parameters("toTextLossy", {"data"})
        .parameters("toList", {"data"})
        .parameters("fromList", {"values"})
        .parameters("join", {"parts"})
        .parameters("join", {"parts", "separator"})
        .parameters("repeat", {"data", "count"});
}

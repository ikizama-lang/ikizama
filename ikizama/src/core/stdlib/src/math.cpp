// The `math` module of the standard library (T27, T41, T44a): docs/stdlib.md.

#include "random.h"
#include "support.h"

#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <numeric>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

void addRandom(NativeModule& math)
{
    auto& random = math.addClass("Random");
    random.constructor({INT},
                       [&random](NativeContext& context, Args args) {
                           return context.makeInstance(
                               random, std::make_shared<Xoshiro256>(static_cast<std::uint64_t>(asInt(args[0]))));
                       },
                       {"seed"});
    random.method("nextInt",
                  fn({INT, INT}, INT),
                  [](NativeContext&, Args args) {
                      const auto low = asInt(args[1]);
                      const auto high = asInt(args[2]);

                      if (low > high) {
                          invalidArgument("math::Random.nextInt: the lower bound " + std::to_string(low) +
                                          " is greater than the upper bound " + std::to_string(high));
                      }

                      auto& rng = generator(args[0]);
                      // The size of the range in unsigned arithmetic: 0 when it is every int (2^64 values).
                      const auto range = static_cast<std::uint64_t>(high) - static_cast<std::uint64_t>(low) + 1;
                      const auto offset = range == 0 ? rng.next() : rng.below(range);
                      return scalar(static_cast<ikiint64_t>(static_cast<std::uint64_t>(low) + offset));
                  },
                  {"low", "high"});
    random.method(
        "nextReal", fn({}, REAL), [](NativeContext&, Args args) { return scalar(generator(args[0]).nextReal()); });
    random.method("nextBool", fn({}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>((generator(args[0]).next() >> 63) != 0));
    });
    random.method("chance",
                  fn({REAL}, BOOL),
                  [](NativeContext&, Args args) {
                      const auto probability = asReal(args[1]);

                      if (!(probability >= 0.0 && probability <= 1.0)) {
                          invalidArgument("math::Random.chance: the probability " + ikireal64_to_chars(probability) +
                                          " is not between 0 and 1");
                      }

                      return scalar(static_cast<ikibool_t>(generator(args[0]).nextReal() < probability));
                  },
                  {"p"});
    random.method("permutation",
                  fn({INT}, INT_LIST),
                  [](NativeContext& context, Args args) {
                      const auto count = asInt(args[1]);

                      if (count < 0 || count > MAX_LIST_LENGTH) {
                          invalidArgument("math::Random.permutation: " + std::to_string(count) +
                                          " is not between 0 and " + std::to_string(MAX_LIST_LENGTH));
                      }

                      std::vector<ikiint64_t> values(static_cast<std::size_t>(count));

                      for (std::size_t i = 0; i < values.size(); ++i) {
                          values[i] = static_cast<ikiint64_t>(i);
                      }

                      // Fisher-Yates, from the end.
                      auto& rng = generator(args[0]);

                      for (auto i = values.size(); i > 1; --i) {
                          std::swap(values[i - 1], values[rng.below(i)]);
                      }

                      std::vector<Constant> items;
                      items.reserve(values.size());

                      for (const auto value : values) {
                          items.push_back(scalar(value));
                      }

                      return context.makeList(std::move(items));
                  },
                  {"n"});
    // T82. The normal distribution, by the polar method of Marsaglia (`log` of the C library: its last digit may
    // depend on the platform); its second value is dropped, so the state is only the one of the generator.
    random.method("nextGaussian",
                  fn({REAL, REAL}, REAL),
                  [](NativeContext&, Args args) {
                      const auto mean = asReal(args[1]);
                      const auto deviation = asReal(args[2]);

                      if (!(deviation >= 0.0)) {
                          invalidArgument("math::Random.nextGaussian: the deviation " + ikireal64_to_chars(deviation) +
                                          " is negative or not a number");
                      }

                      auto& rng = generator(args[0]);

                      while (true) {
                          const auto x = 2.0 * rng.nextReal() - 1.0;
                          const auto y = 2.0 * rng.nextReal() - 1.0;
                          const auto s = x * x + y * y;

                          if (s > 0.0 && s < 1.0) {
                              return scalar(mean + deviation * x * std::sqrt(-2.0 * std::log(s) / s));
                          }
                      }
                  },
                  {{"mean", Variant(ikireal64_t{0.0})}, {"deviation", Variant(ikireal64_t{1.0})}});
    const auto element = Type::typeParameter("T", "T");
    const auto items = Type::list(element);
    random.method("choice",
                  Type::genericFunction({element}, {items}, element),
                  [](NativeContext&, Args args) {
                      const auto& values = asList(args[1]);

                      if (values.empty()) {
                          invalidArgument("math::Random.choice: the list is empty");
                      }

                      return values[generator(args[0]).below(values.size())];
                  },
                  {"items"});
    random.method("shuffle",
                  Type::genericFunction({element}, {items}, NONE),
                  [](NativeContext&, Args args) {
                      // In place: the list keeps its own elements in another order (no write barrier, as for `sort`).
                      auto& values = static_cast<ListObject*>(args[1].p.data.as.ikiObject)->items();
                      auto& rng = generator(args[0]);

                      for (auto i = values.size(); i > 1; --i) {
                          std::swap(values[i - 1], values[rng.below(i)]);
                      }

                      return none();
                  },
                  {"items"});
    random.method("sample",
                  Type::genericFunction({element}, {items, INT}, items),
                  [](NativeContext& context, Args args) {
                      auto values = asList(args[1]);
                      const auto count = asInt(args[2]);

                      if (count < 0 || static_cast<std::uint64_t>(count) > values.size()) {
                          invalidArgument("math::Random.sample: the count " + std::to_string(count) +
                                          " is not between 0 and " + std::to_string(values.size()) +
                                          ", the length of the list");
                      }

                      // The first steps of a shuffle, from the start.
                      auto& rng = generator(args[0]);
                      const auto size = static_cast<std::size_t>(count);

                      for (std::size_t i = 0; i < size; ++i) {
                          std::swap(values[i], values[i + rng.below(values.size() - i)]);
                      }

                      values.erase(values.begin() + static_cast<std::ptrdiff_t>(size), values.end());
                      return context.makeList(std::move(values));
                  },
                  {"items", "count"});
}

// T82: the number with `digits` decimals nearest to x, halves away from zero as `round`; decided on the exact decimal
// digits of x (the real written 0.15 is 0.1499999...: 0.1), so the result is the same on every platform.
ikireal64_t roundTo(ikireal64_t x, ikiint64_t digits)
{
    // No double has more than 1074 decimals, nor more than 309 digits before the point.
    if (!std::isfinite(x) || digits > 1074 || (digits >= 0 && std::fabs(x) >= 0x1.0p52)) {
        return x;
    }

    if (digits < -309) {
        return 0.0;
    }

    char buffer[1500];
    const auto [end, error] =
        std::to_chars(buffer, buffer + sizeof(buffer), std::fabs(x), std::chars_format::fixed, 1074);
    std::string text(buffer, end);
    const auto point = text.find('.');
    text.erase(point, 1);
    // The digit that decides, after the ones that stay.
    const auto cut = static_cast<std::ptrdiff_t>(point) + static_cast<std::ptrdiff_t>(digits);

    if (cut < 0) {
        return 0.0;
    }

    const auto position = static_cast<std::size_t>(cut);
    const bool up = position < text.size() && text[position] >= '5';
    text = "0" + text.substr(0, position);

    for (auto i = text.size(); up && i > 0; --i) {
        if (text[i - 1] != '9') {
            ++text[i - 1];
            break;
        }

        text[i - 1] = '0';
    }

    bool outOfRange = false;
    const auto value = parseNumber(text + "e" + std::to_string(-digits), outOfRange);
    const auto magnitude = value ? *value : std::numeric_limits<ikireal64_t>::infinity();
    return magnitude == 0.0 ? 0.0 : std::copysign(magnitude, x);
}

// T82: the greatest common divisor of the magnitudes (the smallest int has no positive counterpart).
std::uint64_t magnitudeOf(ikiint64_t value)
{
    return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value) : static_cast<std::uint64_t>(value);
}

[[noreturn]] void overflowOf(const std::string& name, ikiint64_t a, ikiint64_t b)
{
    throw NativeError("E0501",
                      "integer overflow: math::" + name + "(" + std::to_string(a) + ", " + std::to_string(b) +
                          ") does not fit in `int`");
}

constexpr std::uint64_t MAX_MAGNITUDE = std::numeric_limits<ikiint64_t>::max();

// A function of a real, an error out of its domain.
void addReal(NativeModule& math, const RawString& name, ikireal64_t (*function)(ikireal64_t))
{
    math.add(
        name, fn({REAL}, REAL), [function](NativeContext&, Args args) { return scalar(function(asReal(args[0]))); });
}

void addRealInDomain(NativeModule& math,
                     const RawString& name,
                     ikireal64_t (*function)(ikireal64_t),
                     bool (*inDomain)(ikireal64_t),
                     const std::string& domain)
{
    math.add(name, fn({REAL}, REAL), [=](NativeContext&, Args args) {
        const auto value = asReal(args[0]);

        if (!inDomain(value)) {
            invalidArgument("math::" + name + "(" + ikireal64_to_chars(value) + "): the argument must be " + domain);
        }

        return scalar(function(value));
    });
}

} // namespace

namespace {

bool compare(const Constant& a, const Constant& b, OpBinaryOperatorType op)
{
    GarbageObjectsListType unused;
    Constant result = createConstant();
    RawString error;
    constantoperation::binaryOperator(result, a, b, op, unused, error);
    return result.p.data.type == ConstantType::IkiBool && result.p.data.as.ikiBool;
}

} // namespace

bool ikizama::core::stdlib::support::less(const Constant& a, const Constant& b)
{
    return compare(a, b, OpBinaryOperatorType::Less);
}

bool ikizama::core::stdlib::support::lessOrEqual(const Constant& a, const Constant& b)
{
    return compare(a, b, OpBinaryOperatorType::LessEqual);
}

void ikizama::core::stdlib::support::addMath(NativeRegistry& registry)
{
    auto& math = registry.module("math");
    const NativeImplementation absInt = [](NativeContext&, Args args) {
        const auto value = asInt(args[0]);

        if (value == std::numeric_limits<ikiint64_t>::min()) {
            throw NativeError("E0501", "integer overflow: abs(" + std::to_string(value) + ") does not fit in `int`");
        }

        return scalar(value < 0 ? -value : value);
    };
    const NativeImplementation absReal = [](NativeContext&, Args args) {
        return scalar(std::fabs(asReal(args[0])));
    };
    math.add("abs", fn({INT}, INT), absInt);
    math.add("abs", fn({REAL}, REAL), absReal);
    math.add("min", fn({INT, INT}, INT), [](NativeContext&, Args args) {
        return scalar(std::min(asInt(args[0]), asInt(args[1])));
    });
    math.add("min", fn({REAL, REAL}, REAL), [](NativeContext&, Args args) {
        return constantoperation::isNaN(args[1]) ? args[1] : scalar(std::min(asReal(args[0]), asReal(args[1])));
    });
    math.add("max", fn({INT, INT}, INT), [](NativeContext&, Args args) {
        return scalar(std::max(asInt(args[0]), asInt(args[1])));
    });
    math.add("max", fn({REAL, REAL}, REAL), [](NativeContext&, Args args) {
        return constantoperation::isNaN(args[1]) ? args[1] : scalar(std::max(asReal(args[0]), asReal(args[1])));
    });
    // T44a: a value kept between two bounds.
    math.add("clamp", fn({INT, INT, INT}, INT), [](NativeContext&, Args args) {
        const auto low = asInt(args[1]);
        const auto high = asInt(args[2]);

        if (low > high) {
            invalidArgument("math::clamp: the lower bound " + std::to_string(low) +
                            " is greater than the upper bound " + std::to_string(high));
        }

        return scalar(std::clamp(asInt(args[0]), low, high));
    });
    math.add("clamp", fn({REAL, REAL, REAL}, REAL), [](NativeContext&, Args args) {
        const auto low = asReal(args[1]);
        const auto high = asReal(args[2]);

        if (!(low <= high)) {
            invalidArgument("math::clamp: the lower bound " + ikireal64_to_chars(low) +
                            " is not less than or equal to the upper bound " + ikireal64_to_chars(high));
        }

        return scalar(std::clamp(asReal(args[0]), low, high));
    });
    math.add("sqrt", fn({REAL}, REAL), [](NativeContext&, Args args) {
        const auto value = asReal(args[0]);

        if (value < 0.0) {
            invalidArgument("math::sqrt of a negative number (" + ikireal64_to_chars(value) + ")");
        }

        return scalar(std::sqrt(value));
    });
    math.add("floor", fn({REAL}, REAL), [](NativeContext&, Args args) { return scalar(std::floor(asReal(args[0]))); });
    math.add("ceil", fn({REAL}, REAL), [](NativeContext&, Args args) { return scalar(std::ceil(asReal(args[0]))); });
    // T41: powers and the explicit conversions between int and real (decisions of the user).
    const NativeImplementation powInt = [](NativeContext&, Args args) {
        const auto base = asInt(args[0]);
        const auto exponent = asInt(args[1]);

        if (exponent < 0) {
            invalidArgument("math::pow of an int with a negative exponent (" + std::to_string(exponent) +
                            "): use the overload of real");
        }

        const auto overflow = [&] {
            return NativeError("E0501",
                               "integer overflow: math::pow(" + std::to_string(base) + ", " + std::to_string(exponent) +
                                   ") does not fit in `int`");
        };
        // Square and multiply, every step checked.
        ikiint64_t result = 1;
        ikiint64_t factor = base;

        for (auto e = exponent; e > 0; e >>= 1) {
            if (e & 1) {
                const auto product = constantoperation::checked::multiply(result, factor);

                if (!product) {
                    throw overflow();
                }

                result = *product;
            }

            if (e > 1) {
                const auto square = constantoperation::checked::multiply(factor, factor);

                if (!square) {
                    throw overflow();
                }

                factor = *square;
            }
        }

        return scalar(result);
    };
    const NativeImplementation powReal = [](NativeContext&, Args args) {
        return scalar(std::pow(asReal(args[0]), asReal(args[1])));
    };
    math.add("pow", fn({INT, INT}, INT), powInt);
    math.add("pow", fn({REAL, REAL}, REAL), powReal);

    // T33b: the generic overloads, for a `T` of a generic function (`<T : ordered>`, `<T : numeric>`); the types are
    // erased, so the value says which one it is. The overloads above stay for the programs compiled before them.
    const auto ordered = Type::typeParameter("T", "T", TypeConstraint::Ordered);
    const auto numeric = Type::typeParameter("T", "T", TypeConstraint::Numeric);
    // T34c: through the context, which calls the `compare` of the instances of a class.
    math.add(
        "min", Type::genericFunction({ordered}, {ordered, ordered}, ordered), [](NativeContext& context, Args args) {
            return constantoperation::isNaN(args[1]) || context.lessThan(args[1], args[0]) ? args[1] : args[0];
        });
    math.add(
        "max", Type::genericFunction({ordered}, {ordered, ordered}, ordered), [](NativeContext& context, Args args) {
            return constantoperation::isNaN(args[1]) || context.lessThan(args[0], args[1]) ? args[1] : args[0];
        });
    math.add("clamp",
             Type::genericFunction({ordered}, {ordered, ordered, ordered}, ordered),
             [](NativeContext& context, Args args) {
                 const auto& low = args[1];
                 const auto& high = args[2];
                 // A NaN bound is not ordered (lessOrEqual); the instances of a class by their `compare`.
                 const bool objects = low.p.data.type == ConstantType::IkiObject &&
                                      low.p.data.as.ikiObject->type() != IkiObjectType::RawString;
                 if (objects ? context.lessThan(high, low) : !lessOrEqual(low, high)) {
                     invalidArgument("math::clamp: the lower bound " + context.printableValue(low).toString() +
                                     " is not less than or equal to the upper bound " +
                                     context.printableValue(high).toString());
                 }

                 return context.lessThan(args[0], low) ? low : context.lessThan(high, args[0]) ? high : args[0];
             });
    math.add("abs",
             Type::genericFunction({numeric}, {numeric}, numeric),
             [absInt, absReal](NativeContext& context, Args args) {
                 return isInt(args[0]) ? absInt(context, args) : absReal(context, args);
             });
    math.add("pow",
             Type::genericFunction({numeric}, {numeric, numeric}, numeric),
             [powInt, powReal](NativeContext& context, Args args) {
                 return isInt(args[0]) ? powInt(context, args) : powReal(context, args);
             });
    math.add("toReal", fn({INT}, REAL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikireal64_t>(asInt(args[0])));
    });
    // A real that is not a number, or out of the range of int, has no int.
    const auto toInt = [](ikireal64_t value, ikireal64_t rounded, const char* name) {
        // 2^63 is exactly representable; every double below it fits in int64.
        if (std::isnan(rounded) || rounded < -9223372036854775808.0 || rounded >= 9223372036854775808.0) {
            invalidArgument(std::string("math::") + name + "(" + ikireal64_to_chars(value) + ") does not fit in `int`");
        }

        return scalar(static_cast<ikiint64_t>(rounded));
    };
    math.add("trunc", fn({REAL}, INT), [toInt](NativeContext&, Args args) {
        const auto value = asReal(args[0]);
        return toInt(value, std::trunc(value), "trunc");
    });
    math.add("round", fn({REAL}, INT), [toInt](NativeContext&, Args args) {
        const auto value = asReal(args[0]);
        return toInt(value, std::round(value), "round");
    });

    // T44a: trigonometry (radians), exponentials and logarithms.
    addReal(math, "sin", [](ikireal64_t x) { return std::sin(x); });
    addReal(math, "cos", [](ikireal64_t x) { return std::cos(x); });
    addReal(math, "tan", [](ikireal64_t x) { return std::tan(x); });
    addRealInDomain(
        math,
        "asin",
        [](ikireal64_t x) { return std::asin(x); },
        [](ikireal64_t x) { return x >= -1.0 && x <= 1.0; },
        "between -1 and 1");
    addRealInDomain(
        math,
        "acos",
        [](ikireal64_t x) { return std::acos(x); },
        [](ikireal64_t x) { return x >= -1.0 && x <= 1.0; },
        "between -1 and 1");
    addReal(math, "atan", [](ikireal64_t x) { return std::atan(x); });
    math.add("atan2", fn({REAL, REAL}, REAL), [](NativeContext&, Args args) {
        return scalar(std::atan2(asReal(args[0]), asReal(args[1])));
    });
    math.add("hypot", fn({REAL, REAL}, REAL), [](NativeContext&, Args args) {
        return scalar(std::hypot(asReal(args[0]), asReal(args[1])));
    });
    addReal(math, "exp", [](ikireal64_t x) { return std::exp(x); });
    const auto positive = [](ikireal64_t x) {
        return x > 0.0;
    };
    addRealInDomain(math, "log", [](ikireal64_t x) { return std::log(x); }, positive, "greater than 0");
    addRealInDomain(math, "log2", [](ikireal64_t x) { return std::log2(x); }, positive, "greater than 0");
    addRealInDomain(math, "log10", [](ikireal64_t x) { return std::log10(x); }, positive, "greater than 0");
    math.add("isNaN", fn({REAL}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(std::isnan(asReal(args[0]))));
    });
    math.add("isInfinite", fn({REAL}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(std::isinf(asReal(args[0]))));
    });

    // T82.
    const NativeImplementation signInt = [](NativeContext&, Args args) {
        const auto x = asInt(args[0]);
        return scalar(static_cast<ikiint64_t>(x > 0 ? 1 : x < 0 ? -1 : 0));
    };
    const NativeImplementation signReal = [](NativeContext&, Args args) {
        const auto x = asReal(args[0]);
        return scalar(static_cast<ikireal64_t>(std::isnan(x) ? x : x > 0.0 ? 1.0 : x < 0.0 ? -1.0 : 0.0));
    };
    math.add("sign", fn({INT}, INT), signInt);
    math.add("sign", fn({REAL}, REAL), signReal);
    math.add("sign",
             Type::genericFunction({numeric}, {numeric}, numeric),
             [signInt, signReal](NativeContext& context, Args args) {
                 return isInt(args[0]) ? signInt(context, args) : signReal(context, args);
             });

    // Towards minus infinity, where `/` goes towards zero and `%` has the sign of the dividend.
    for (const bool quotient : {true, false}) {
        const auto name = quotient ? "floorDiv" : "floorMod";
        math.add(name,
                 fn({INT, INT}, INT),
                 [quotient, name](NativeContext&, Args args) {
                     const auto a = asInt(args[0]);
                     const auto b = asInt(args[1]);

                     if (b == 0) {
                         throw NativeError("E0500", "division by zero");
                     }

                     if (b == -1) {
                         if (!quotient) {
                             return scalar(ikiint64_t{0});
                         }

                         if (a == std::numeric_limits<ikiint64_t>::min()) {
                             overflowOf(name, a, b);
                         }

                         return scalar(-a);
                     }

                     const auto rest = a % b;
                     const bool adjust = rest != 0 && (rest < 0) != (b < 0);
                     return scalar(quotient ? a / b - (adjust ? 1 : 0) : rest + (adjust ? b : 0));
                 },
                 {"a", "b"});
    }

    math.add("gcd",
             fn({INT, INT}, INT),
             [](NativeContext&, Args args) {
                 const auto result = std::gcd(magnitudeOf(asInt(args[0])), magnitudeOf(asInt(args[1])));

                 if (result > MAX_MAGNITUDE) {
                     overflowOf("gcd", asInt(args[0]), asInt(args[1]));
                 }

                 return scalar(static_cast<ikiint64_t>(result));
             },
             {"a", "b"});
    math.add("lcm",
             fn({INT, INT}, INT),
             [](NativeContext&, Args args) {
                 const auto a = magnitudeOf(asInt(args[0]));
                 const auto b = magnitudeOf(asInt(args[1]));

                 if (a == 0 || b == 0) {
                     return scalar(ikiint64_t{0});
                 }

                 const auto part = a / std::gcd(a, b);

                 if (part > MAX_MAGNITUDE / b) {
                     overflowOf("lcm", asInt(args[0]), asInt(args[1]));
                 }

                 return scalar(static_cast<ikiint64_t>(part * b));
             },
             {"a", "b"});
    math.add("roundTo",
             fn({REAL, INT}, REAL),
             [](NativeContext&, Args args) { return scalar(roundTo(asReal(args[0]), asInt(args[1]))); },
             {"x", "digits"});
    math.add("isClose",
             fn({REAL, REAL, REAL}, BOOL),
             [](NativeContext&, Args args) {
                 const auto a = asReal(args[0]);
                 const auto b = asReal(args[1]);
                 const auto tolerance = asReal(args[2]);

                 if (!(tolerance >= 0.0)) {
                     invalidArgument("math::isClose: the tolerance " + ikireal64_to_chars(tolerance) +
                                     " is negative or not a number");
                 }

                 const bool close = std::isfinite(a) && std::isfinite(b)
                                        ? std::fabs(a - b) <= tolerance * std::max({1.0, std::fabs(a), std::fabs(b)})
                                        : a == b;
                 return scalar(static_cast<ikibool_t>(close));
             },
             {"a", "b", {"tolerance", Variant(ikireal64_t{1e-9})}});
    math.add(
        "lerp",
        fn({REAL, REAL, REAL}, REAL),
        [](NativeContext&, Args args) { return scalar(std::lerp(asReal(args[0]), asReal(args[1]), asReal(args[2]))); },
        {"a", "b", "t"});
    addReal(math, "cbrt", [](ikireal64_t x) {
        // Exact for the cubes: some C libraries are one digit off (27.0).
        const auto root = std::cbrt(x);
        const auto whole = std::round(root);
        return whole * whole * whole == x ? whole : root;
    });
    addReal(math, "sinh", [](ikireal64_t x) { return std::sinh(x); });
    addReal(math, "cosh", [](ikireal64_t x) { return std::cosh(x); });
    addReal(math, "tanh", [](ikireal64_t x) { return std::tanh(x); });
    addReal(math, "asinh", [](ikireal64_t x) { return std::asinh(x); });
    addRealInDomain(
        math,
        "acosh",
        [](ikireal64_t x) { return std::acosh(x); },
        [](ikireal64_t x) { return x >= 1.0; },
        "at least 1");
    addRealInDomain(
        math,
        "atanh",
        [](ikireal64_t x) { return std::atanh(x); },
        [](ikireal64_t x) { return x > -1.0 && x < 1.0; },
        "between -1 and 1, both excluded");
    math.add(
        "log",
        fn({REAL, REAL}, REAL),
        [](NativeContext&, Args args) {
            const auto x = asReal(args[0]);
            const auto base = asReal(args[1]);

            if (!(x > 0.0)) {
                invalidArgument("math::log(" + ikireal64_to_chars(x) + "): the argument must be greater than 0");
            }

            if (!(base > 0.0) || base == 1.0) {
                invalidArgument("math::log: the base " + ikireal64_to_chars(base) +
                                " must be greater than 0 and not 1");
            }

            // Exact for the powers of 2 and of 10.
            return scalar(base == 2.0 ? std::log2(x) : base == 10.0 ? std::log10(x) : std::log(x) / std::log(base));
        },
        {"x", "base"});
    addReal(math, "toDegrees", [](ikireal64_t x) { return x * (180.0 / std::numbers::pi); });
    addReal(math, "toRadians", [](ikireal64_t x) { return x * (std::numbers::pi / 180.0); });
    math.add("isFinite", fn({REAL}, BOOL), [](NativeContext&, Args args) {
        return scalar(static_cast<ikibool_t>(std::isfinite(asReal(args[0]))));
    });
    // The 64 bits of an int.
    math.add("bitCount", fn({INT}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(std::popcount(static_cast<std::uint64_t>(asInt(args[0])))));
    });
    math.add("leadingZeros", fn({INT}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(std::countl_zero(static_cast<std::uint64_t>(asInt(args[0])))));
    });
    math.add("trailingZeros", fn({INT}, INT), [](NativeContext&, Args args) {
        return scalar(static_cast<ikiint64_t>(std::countr_zero(static_cast<std::uint64_t>(asInt(args[0])))));
    });

    math.constant("NAN", std::numeric_limits<ikireal64_t>::quiet_NaN());
    math.constant("MAX_REAL", std::numeric_limits<ikireal64_t>::max());
    math.constant("EPSILON", std::numeric_limits<ikireal64_t>::epsilon());
    math.constant("PI", std::numbers::pi);
    math.constant("TAU", 2.0 * std::numbers::pi);
    math.constant("E", std::numbers::e);
    math.constant("INFINITY", std::numeric_limits<ikireal64_t>::infinity());
    math.constant("MAX_INT", std::numeric_limits<ikiint64_t>::max());
    math.constant("MIN_INT", std::numeric_limits<ikiint64_t>::min());

    // T63: the names of the parameters: `x` for the functions of one number.
    for (const auto& name : math.names()) {
        const auto overloads = math.overloads(name);

        if (std::any_of(overloads.begin(), overloads.end(), [](const NativeFunction* f) {
                return f->type.parameters().size() == 1;
            })) {
            math.parameters(name, {"x"});
        }
    }

    math.parameters("min", {"a", "b"})
        .parameters("max", {"a", "b"})
        .parameters("pow", {"base", "exponent"})
        .parameters("atan2", {"y", "x"})
        .parameters("hypot", {"x", "y"})
        .parameters("clamp", {"x", "low", "high"});

    addRandom(math);
}

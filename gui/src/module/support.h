#pragma once

// U10: what the files of the module ui share (internal): the types of the signatures, the constants of the values and
// the declaration of the properties of a class of the host with their metadata (DU15).
#include <ikizama/embed.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::module {

using ::ikizama::core::common::Constant;
using ::ikizama::core::common::ConstantType;
using ::ikizama::core::common::createConstant;
using ::ikizama::core::common::GarbageObjectsListType;
using ::ikizama::core::common::hostData;
using ::ikizama::core::common::NativeClass;
using ::ikizama::core::common::NativeContext;
using ::ikizama::core::common::NativeEnum;
using ::ikizama::core::common::NativeError;
using ::ikizama::core::common::NativeImplementation;
using ::ikizama::core::common::NativeModule;
using ::ikizama::core::common::NativeParameter;
using ::ikizama::core::common::PropertyMetadata;
using ::ikizama::core::common::PropertyTracking;
using ::ikizama::core::common::RawString;
using ::ikizama::core::common::Type;
using ::ikizama::core::common::TypeConstraint;
using ::ikizama::core::common::VariableType;
using ::ikizama::core::common::Variant;

using Args = std::span<const Constant>;

inline const Type NONE{VariableType::None};
inline const Type BOOL{VariableType::Bool};
inline const Type INT{VariableType::Int};
inline const Type REAL{VariableType::Real};
inline const Type STRING{VariableType::String};

// `T?`.
inline Type optional(const Type& type)
{
    return Type::unionOf({type, NONE});
}

inline Type fn(std::vector<Type> parameters, const Type& returnType)
{
    return Type::function(std::move(parameters), returnType);
}

inline bool isNone(const Constant& c)
{
    return c.p.data.type == ConstantType::IkiNone;
}

inline Constant none()
{
    return createConstant();
}

// Scalar values own no object: the list is never used.
inline Constant boolean(bool value)
{
    GarbageObjectsListType unused;
    return createConstant(static_cast<ikibool_t>(value), unused);
}

inline Constant integer(std::int64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(static_cast<ikiint64_t>(value), unused);
}

inline Constant real(double value)
{
    GarbageObjectsListType unused;
    return createConstant(static_cast<ikireal64_t>(value), unused);
}

inline std::int64_t asInt(const Constant& c)
{
    return c.p.data.as.ikiInt64;
}

inline bool asBool(const Constant& c)
{
    return c.p.data.as.ikiBool;
}

inline double asReal(const Constant& c)
{
    return c.p.data.as.ikiReal64;
}

// A real for a geometry: finite, else the error E0505.
float asFinite(const Constant& c, const char* what);

inline const RawString& asString(const Constant& c)
{
    return *c.p.data.as.ikiObject->toRawStringPtr();
}

const std::vector<Constant>& asList(const Constant& c);

// E0505: an argument outside of the values a function accepts.
[[noreturn]] void invalidArgument(const std::string& message);

// The metadata of a property (DU15), written compactly where the properties are declared.
struct Meta
{
    const char* group = "";
    std::optional<Variant> defaultValue;
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::optional<double> step;
    const char* editor = "";

    [[nodiscard]] PropertyMetadata metadata() const
    {
        return {group, defaultValue, minimum, maximum, step, editor};
    }
};

// The value of a host instance of type T (the data of the instance, for the value classes such as ui::Color).
template <typename T>
T& valueOf(const Constant& c)
{
    return *hostData<T>(c);
}

} // namespace ikizama::gui::module

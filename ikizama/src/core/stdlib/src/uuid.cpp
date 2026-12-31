// The `uuid` module of the standard library (T83): docs/stdlib.md. The identifiers of RFC 9562 as an immutable class of
// values, `uuid::Uuid`, and a function for each version that a program can make. The bits are in common/uuid.h.

#include "random.h"
#include "support.h"

#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/uuid.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// The code of the `error` of a text, or of bytes, that are not a UUID.
constexpr const char* INVALID_UUID = "E0530";

// The namespaces of the RFC (section 6.6), by the values of `uuid::Namespace`.
constexpr std::uint64_t NAMESPACE_LOW = 0x80b400c04fd430c8;
constexpr std::array<Uuid, 4> NAMESPACES{{{0x6ba7b8109dad11d1, NAMESPACE_LOW},
                                          {0x6ba7b8119dad11d1, NAMESPACE_LOW},
                                          {0x6ba7b8129dad11d1, NAMESPACE_LOW},
                                          {0x6ba7b8149dad11d1, NAMESPACE_LOW}}};

// The versions made from the time remember the last one, to give a greater one: shared by all the virtual machines of the
// process, so that two of them never give the same.
struct TimeUuids
{
    std::mutex mutex;
    UnixTimeUuids unixTime;
    GregorianTimeUuids gregorianTime;
};

TimeUuids& timeUuids()
{
    static TimeUuids uuids;
    return uuids;
}

// Calls make with the state of the process, or with the one of a deterministic run (T71).
template <typename Make>
Uuid makeFromTime(NativeContext& context, const Make& make)
{
    if (auto* determinism = context.determinism()) {
        return make(determinism->unixTimeUuids, determinism->gregorianTimeUuids);
    }

    auto& uuids = timeUuids();
    const std::lock_guard lock(uuids.mutex);
    return make(uuids.unixTime, uuids.gregorianTime);
}

// 64 bits from the system, or from the seed of a deterministic run.
std::uint64_t systemRandom(NativeContext& context)
{
    if (auto* determinism = context.determinism()) {
        return determinism->random();
    }

    std::uint64_t bits = 0;

    if (!platform::randomBytes(&bits, sizeof(bits))) {
        throw NativeError("E0508", "uuid: the system gives no random numbers");
    }

    return bits;
}

// The numbers of the `math::Random` given, or the ones of the system.
RandomBits randomOf(NativeContext& context, const Constant& random)
{
    if (isNone(random)) {
        return [&context] {
            return systemRandom(context);
        };
    }

    return [&rng = generator(random)] {
        return rng.next();
    };
}

const Uuid& uuidOf(const Constant& c)
{
    return *hostData<Uuid>(c);
}

Constant makeUuid(NativeContext& context, const NativeClass& klass, const Uuid& uuid)
{
    return context.makeInstance(klass, std::make_shared<Uuid>(uuid));
}

void addValue(NativeClass& klass)
{
    klass
        .method("equals",
                fn({klass.type()}, BOOL),
                [](NativeContext&, Args args) { return scalar(uuidOf(args[0]) == uuidOf(args[1])); },
                {"other"})
        .method("compare",
                fn({klass.type()}, INT),
                [](NativeContext&, Args args) {
                    const auto order = uuidOf(args[0]) <=> uuidOf(args[1]);
                    return scalar(ikiint64_t{order < 0 ? -1 : order > 0 ? 1 : 0});
                },
                {"other"})
        .method("hash",
                fn({}, INT),
                [](NativeContext&, Args args) {
                    // Both halves count: the ones of version 7 made together differ only in the second, the ones of
                    // version 1 only in the first.
                    const auto& uuid = uuidOf(args[0]);
                    return scalar(static_cast<ikiint64_t>(uuid.high * 0x9E3779B97F4A7C15ULL ^ uuid.low));
                })
        .method("toString",
                fn({}, STRING),
                [](NativeContext& context, Args args) { return context.makeString(uuidText(uuidOf(args[0]))); })
        .method("toBytes", fn({}, BYTES), [](NativeContext& context, Args args) {
            return context.makeBytes(uuidBytes(uuidOf(args[0])));
        });
    klass.implements(TypeConstraint::Ordered).implements(TypeConstraint::Key).implements(TypeConstraint::Printable);
    klass.document("compare", "-1, 0 or 1: whether its bytes are before, the same as or after the ones of `other`.");
    klass.document("toString", "Its text in lower case: `f81d4fae-7dec-11d0-a765-00a0c91e6bf6`.");
    klass.document("toBytes", "Its 16 bytes.");
    klass.immutable();
}

void addProperties(NativeClass& klass, const Type& variant)
{
    const auto optionalInt = Type::unionOf({INT, NONE});
    klass.property(
        "version",
        optionalInt,
        [](NativeContext&, Args args) {
            const auto version = uuidVersion(uuidOf(args[0]));
            return version ? scalar(ikiint64_t{*version}) : none();
        },
        {},
        "How it was made: 4 at random, 7 from the time, 5 from a name...; `none` when its variant is not `Rfc`.");
    klass.property(
        "variant",
        variant,
        [](NativeContext&, Args args) { return scalar(static_cast<ikiint64_t>(uuidVariant(uuidOf(args[0])))); },
        {},
        "Who defines its bits: `uuid::Variant::Rfc` for the ones made today.");
    klass.property(
        "timestamp",
        optionalInt,
        [](NativeContext&, Args args) {
            const auto timestamp = uuidTimestamp(uuidOf(args[0]));
            return timestamp ? scalar(ikiint64_t{*timestamp}) : none();
        },
        {},
        "When it was made, in milliseconds since 1970, for the versions 1, 6 and 7; `none` for the others.");
}

void addReading(NativeClass& klass)
{
    const auto parse = [&klass](NativeContext& context, Args args) {
        const auto& text = asString(args[0]);
        const auto uuid = parseUuid(text);
        return uuid ? makeUuid(context, klass, *uuid)
                    : context.makeError(
                          INVALID_UUID,
                          quote(text) + " is not a UUID: expected the form f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
    };
    klass.staticFunction("parse", fn({STRING}, orError(klass.type())), parse, {"text"});
    // T82: `#[derive(json)]` (compilerjson.cpp).
    klass.staticFunction("$fromJson", fn({STRING}, orError(klass.type())), parse);
    klass.staticFunction(
        "fromBytes",
        fn({BYTES}, orError(klass.type())),
        [&klass](NativeContext& context, Args args) {
            const auto& bytes = asString(args[0]);
            const auto uuid = uuidFromBytes(bytes);
            return uuid ? makeUuid(context, klass, *uuid)
                        : context.makeError(INVALID_UUID, "a UUID has 16 bytes, not " + std::to_string(bytes.size()));
        },
        {"data"});
    klass.staticFunction(
        "nil", fn({}, klass.type()), [&klass](NativeContext& context, Args) { return makeUuid(context, klass, {}); });
    klass.staticFunction("max", fn({}, klass.type()), [&klass](NativeContext& context, Args) {
        return makeUuid(context, klass, {~std::uint64_t{0}, ~std::uint64_t{0}});
    });
    klass.document("parse",
                   "The UUID written in a text, in upper or lower case, also without hyphens, as `{...}` or as "
                   "`urn:uuid:...`; or the `error` E0530.");
    klass.document("fromBytes", "The UUID of 16 bytes, or the `error` E0530 when they are not 16.");
    klass.document("nil", "The UUID with every bit 0, for \"no UUID\".");
    klass.document("max", "The UUID with every bit 1, after every other one.");
}

void addRandomVersions(NativeModule& module, const NativeClass& klass)
{
    // By its name: a registry may have `uuid` without `math`.
    const auto random = Type::unionOf({Type::classType("math::Random", "math::Random"), NONE});
    module.add("v4",
               fn({random}, klass.type()),
               [&klass](NativeContext& context, Args args) {
                   return makeUuid(context, klass, randomUuid(randomOf(context, args[0])));
               },
               {{"random", Variant()}});
    module.add(
        "v7",
        fn({random}, klass.type()),
        [&klass](NativeContext& context, Args args) {
            const auto now = std::chrono::floor<std::chrono::milliseconds>(systemTime(context).time_since_epoch());
            const auto random = randomOf(context, args[0]);
            return makeUuid(context, klass, makeFromTime(context, [&](UnixTimeUuids& uuids, GregorianTimeUuids&) {
                                return uuids.next(now.count(), random);
                            }));
        },
        {{"random", Variant()}});
    module.document(
        "v4",
        "A new random UUID, which nobody can guess; from the numbers of `random`, when given, the same ones "
        "for the same seed.");
    module.document("v7",
                    "A new UUID that starts with the time, each one greater than the one before: the keys of a "
                    "database. The rest is random, from the numbers of `random` when given.");
}

void addNameVersions(NativeModule& module, const NativeClass& klass)
{
    const auto& space = module.addEnum("Namespace", {"Dns", "Url", "Oid", "X500"});
    module.document("Namespace",
                    "The namespaces of the RFC for `uuid::v5`: the names are domains (`Dns`), URLs (`Url`), ISO object "
                    "identifiers (`Oid`) or X.500 names (`X500`).");
    const std::pair<const char*, Uuid (*)(const Uuid&, std::string_view)> versions[] = {{"v3", nameUuidMd5},
                                                                                        {"v5", nameUuidSha1}};

    for (const auto& [name, make] : versions) {
        for (const auto& type : {STRING, BYTES}) {
            module.add(name,
                       fn({klass.type(), type}, klass.type()),
                       [&klass, make = make](NativeContext& context, Args args) {
                           return makeUuid(context, klass, make(uuidOf(args[0]), asString(args[1])));
                       },
                       {"space", "name"});
            module.add(name,
                       fn({space.type(), type}, klass.type()),
                       [&klass, make = make](NativeContext& context, Args args) {
                           const auto& spaceUuid = NAMESPACES.at(static_cast<std::size_t>(asInt(args[0])));
                           return makeUuid(context, klass, make(spaceUuid, asString(args[1])));
                       },
                       {"space", "name"});
        }
    }

    module.document("v3", "The UUID of a name with MD5, for the systems that ask for it; else `uuid::v5`.");
    module.document("v5",
                    "The UUID of a name in a namespace (one of the RFC, or any UUID): always the same one for the same "
                    "name.");
}

void addGregorianVersions(NativeModule& module, const NativeClass& klass)
{
    using Make = Uuid (GregorianTimeUuids::*)(std::int64_t, const RandomBits&);
    const std::pair<const char*, Make> versions[] = {{"v1", &GregorianTimeUuids::version1},
                                                     {"v6", &GregorianTimeUuids::version6}};

    for (const auto& [name, make] : versions) {
        module.add(name, fn({}, klass.type()), [&klass, make = make](NativeContext& context, Args) {
            const auto now = systemTime(context).time_since_epoch();
            const auto random = randomOf(context, none());
            return makeUuid(context, klass, makeFromTime(context, [&](UnixTimeUuids&, GregorianTimeUuids& uuids) {
                                return (uuids.*make)(now.count(), random);
                            }));
        });
    }

    module.document(
        "v1",
        "A new UUID from the time and a node, a random number that is the same for the whole run (never the "
        "address of the network card): for the systems that ask for it, else `uuid::v7`.");
    module.document("v6", "As `uuid::v1`, with the bits of the time in order: they are sorted by time.");
}

} // namespace

void ikizama::core::stdlib::support::addUuid(NativeRegistry& registry)
{
    auto& module = registry.module("uuid");
    // In the order of UuidVariant.
    const auto& variant = module.addEnum("Variant", {"Ncs", "Rfc", "Microsoft", "Future"});
    module.document(
        "Variant",
        "Who defines the bits of a UUID: RFC 9562 (`Rfc`), the old systems of Apollo (`Ncs`) and Microsoft, "
        "nobody yet (`Future`).");
    auto& klass = module.addClass("Uuid");
    module.document(
        "Uuid",
        "A UUID (RFC 9562), 16 bytes that identify something without asking anyone: made by `uuid::v4()` and "
        "the other versions, read by `uuid::Uuid::parse`.");
    addValue(klass);
    addProperties(klass, variant.type());
    addReading(klass);
    addRandomVersions(module, klass);
    addNameVersions(module, klass);
    addGregorianVersions(module, klass);
}

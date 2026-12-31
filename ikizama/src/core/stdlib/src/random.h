#pragma once

// The generator behind math::Random (T44a), shared with the functions of the other modules that take one (T83: the UUIDs).

#include "support.h"

#include <ikizama/core/common/random.h>

namespace ikizama {
namespace core {
namespace stdlib {
namespace support {

using ::ikizama::core::common::Xoshiro256;

// The generator of an instance of math::Random.
inline Xoshiro256& generator(const Constant& instance)
{
    return *::ikizama::core::common::hostData<Xoshiro256>(instance);
}

} // namespace support
} // namespace stdlib
} // namespace core
} // namespace ikizama

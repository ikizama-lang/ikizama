#pragma once

#include <ikizama/core/common/variant.h>

namespace ikizama {
namespace core {
namespace common {

class Chunk;

class ChunkVisitor
{
public:
    virtual ~ChunkVisitor() = default;

    virtual ::ikizama::core::common::Variant visit(const ::ikizama::core::common::Chunk& chunk) = 0;
};

} // namespace common
} // namespace core
} // namespace ikizama

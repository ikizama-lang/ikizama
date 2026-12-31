#pragma once

#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/chunkvisitor.h>

namespace ikizama {
namespace core {
namespace common {

class ChunkDisassembler : public ChunkVisitor
{
public:
    virtual ~ChunkDisassembler() = default;

    [[nodiscard]] ::ikizama::core::common::Variant visit(const ::ikizama::core::common::Chunk& chunk) override;
};

} // namespace common
} // namespace core
} // namespace ikizama

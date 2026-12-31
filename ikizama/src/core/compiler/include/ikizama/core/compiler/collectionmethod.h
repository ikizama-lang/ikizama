#pragma once

namespace ikizama {
namespace core {
namespace compiler {

// T44e: a method of a container written by the compiler as a loop in the code of the caller (the functions it takes
// are called by ordinary calls), or as several operations of the Container instruction.
enum class CollectionMethod {
    None,
    Sort,
    Sorted,
    SortBy,
    SortedBy,
    Reversed,
    Slice,
    Map,
    Filter,
    Reduce,
    Any,
    All,
    Count,
    Find,
    FindIndex,
    Sum,
    SortedKeys,
    // T43: the methods of the generators (the Generator instruction; `toList()` a loop).
    HasNext,
    Next,
    Close,
    GeneratorMap,
    GeneratorFilter,
    Take,
    GeneratorToList,
    // T82.
    GeneratorDrop,
    GeneratorTakeWhile,
    IsEmpty,
    Windowed,
    TakeWhile,
    DropWhile,
    RemoveIf,
    FlatMap,
    Distinct,
    DistinctBy,
    GroupBy,
    Partition,
    MinBy,
    MaxBy,
    SumBy,
    ToSet,
    GetOrNone,
    MapValues,
    FilterEntries
};

} // namespace compiler
} // namespace core
} // namespace ikizama

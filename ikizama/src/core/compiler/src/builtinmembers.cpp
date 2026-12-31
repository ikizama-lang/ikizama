// The members of the types of the language: the containers (T35a, T44e), the enums, the errors.
#include <ikizama/core/compiler/semanticmodel.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::vector<ContainerMethod> ikizama::core::compiler::containerMethods(const Type& container)
{
    using Op = ContainerOperation;
    using C = CollectionMethod;
    const Type none(VariableType::None);
    const Type integer(VariableType::Int);
    const Type boolean(VariableType::Bool);
    const Type text(VariableType::String);
    // T44e: the collection functions of the lists, deques and sets (only, below, for the ones a set has).
    const auto collectionFunctions = [&](const Type& t) {
        const auto u = Type::typeParameter("U", "U");
        const auto k = Type::typeParameter("K", "K", TypeConstraint::Ordered);
        const auto predicate = Type::function({t}, boolean);
        const auto compare = Type::function({t, t}, integer);
        const bool isSet = container.kind() == VariableType::Set;
        std::vector<ContainerMethod> methods{
            {"sorted", Op::Sort, Type::function({compare}, Type::list(t)), {"compare"}, C::Sorted, {"ascending"}},
            {"sortedBy",
             Op::SortByKeys,
             Type::genericFunction({k}, {Type::function({t}, k)}, Type::list(t)),
             {"key"},
             C::SortedBy}};
        if (!isSet) {
            methods.push_back({"reverse", Op::Reverse, Type::function({}, none)});
            methods.push_back({"reversed", Op::Reverse, Type::function({}, container), {}, C::Reversed});
        }

        methods.insert(
            methods.end(),
            {{"map",
              Op::Push,
              Type::genericFunction({u}, {Type::function({t}, u)}, Type::list(u)),
              {"transform"},
              C::Map},
             {"filter", Op::Push, Type::function({predicate}, container), {"predicate"}, C::Filter},
             {"reduce",
              Op::Push,
              Type::genericFunction({u}, {u, Type::function({u, t}, u)}, u),
              {"initial", "combine"},
              C::Reduce},
             {"any", Op::KeyAt, Type::function({predicate}, boolean), {"predicate"}, C::Any},
             {"all", Op::KeyAt, Type::function({predicate}, boolean), {"predicate"}, C::All},
             {"count", Op::KeyAt, Type::function({predicate}, integer), {"predicate"}, C::Count},
             {"find", Op::KeyAt, Type::function({predicate}, Type::unionOf({t, none})), {"predicate"}, C::Find}});
        if (!isSet) {
            methods.push_back(
                {"findIndex", Op::KeyAt, Type::function({predicate}, integer), {"predicate"}, C::FindIndex});
        }

        methods.insert(methods.end(),
                       {{"min", Op::Min, Type::function({}, t)},
                        {"max", Op::Max, Type::function({}, t)},
                        {"sum", Op::Sum, Type::function({}, t), {}, C::Sum},
                        {"join", Op::Join, Type::function({text}, text), {"separator"}}});
        if (!isSet) {
            methods.push_back({"counts", Op::Counts, Type::function({}, Type::map(t, integer))});
        }

        // T82.
        const auto key = Type::typeParameter("K", "K", TypeConstraint::Key);
        const auto number = Type::typeParameter("N", "N", TypeConstraint::Numeric);
        const auto list = Type::list(t);
        methods.insert(
            methods.end(),
            {{"first", Op::First, Type::function({}, Type::unionOf({t, none}))},
             {"last", Op::Last, Type::function({}, Type::unionOf({t, none}))},
             {"take", Op::Take, Type::function({integer}, list), {"count"}},
             {"drop", Op::Drop, Type::function({integer}, list), {"count"}},
             {"takeWhile", Op::Take, Type::function({predicate}, list), {"predicate"}, C::TakeWhile},
             {"dropWhile", Op::Drop, Type::function({predicate}, list), {"predicate"}, C::DropWhile},
             {"removeIf", Op::RemovePositions, Type::function({predicate}, integer), {"predicate"}, C::RemoveIf},
             {"flatMap",
              Op::AddAll,
              Type::genericFunction({u}, {Type::function({t}, Type::list(u))}, Type::list(u)),
              {"transform"},
              C::FlatMap},
             {"groupBy",
              Op::GroupAdd,
              Type::genericFunction({key}, {Type::function({t}, key)}, Type::map(key, list)),
              {"key"},
              C::GroupBy},
             {"partition",
              Op::Push,
              Type::function({predicate}, Type::tuple({list, list})),
              {"predicate"},
              C::Partition},
             {"minBy", Op::MinBy, Type::genericFunction({k}, {Type::function({t}, k)}, t), {"key"}, C::MinBy},
             {"maxBy", Op::MaxBy, Type::genericFunction({k}, {Type::function({t}, k)}, t), {"key"}, C::MaxBy},
             {"sumBy",
              Op::Sum,
              Type::genericFunction({number}, {Type::function({t}, number)}, number),
              {"value"},
              C::SumBy},
             {"average", Op::Average, Type::function({}, Type(VariableType::Real))}});

        if (!isSet) {
            methods.insert(
                methods.end(),
                {{"pushAll", Op::AddAll, Type::function({list}, none), {"values"}},
                 {"remove", Op::Remove, Type::function({t}, boolean), {"value"}},
                 {"distinct", Op::ToSet, Type::function({}, list), {}, C::Distinct},
                 {"distinctBy",
                  Op::Add,
                  Type::genericFunction({key}, {Type::function({t}, key)}, list),
                  {"key"},
                  C::DistinctBy},
                 {"toSet", Op::ToSet, Type::function({}, Type::sequence(VariableType::Set, t)), {}, C::ToSet}});
        }

        return methods;
    };
    // T82: what every container has.
    const std::vector<ContainerMethod> common{{"isEmpty", Op::Length, Type::function({}, boolean), {}, C::IsEmpty},
                                              {"copy", Op::Copy, Type::function({}, container)}};
    const auto with = [&common](std::vector<ContainerMethod> methods, std::vector<ContainerMethod> more) {
        methods.insert(methods.end(), common.begin(), common.end());
        methods.insert(methods.end(), more.begin(), more.end());
        return methods;
    };

    switch (container.kind()) {
        case VariableType::List: {
            const auto& t = container.element();
            const auto k = Type::typeParameter("K", "K", TypeConstraint::Ordered);
            const auto compare = Type::function({t, t}, integer);
            const auto u = Type::typeParameter("U", "U");
            const auto lists = Type::list(container);
            std::vector<ContainerMethod> ofPairsAndLists;

            // T82: only where the elements are lists, or pairs with a key first.
            if (t.kind() == VariableType::List) {
                ofPairsAndLists.push_back({"flatten", Op::Flatten, Type::function({}, t)});
            }

            if (t.isTuple() && t.elements().size() == 2) {
                ofPairsAndLists.push_back(
                    {"toMap", Op::ToMap, Type::function({}, Type::map(t.elements()[0], t.elements()[1]))});
            }

            auto more = collectionFunctions(t);
            more.insert(more.end(), ofPairsAndLists.begin(), ofPairsAndLists.end());
            return with({{"length", Op::Length, Type::function({}, integer)},
                         {"push", Op::Push, Type::function({t}, none), {"value"}},
                         {"pop", Op::Pop, Type::function({}, t)},
                         {"insert", Op::Insert, Type::function({integer, t}, none), {"index", "value"}},
                         {"removeAt", Op::RemoveAt, Type::function({integer}, t), {"index"}},
                         {"contains", Op::Contains, Type::function({t}, boolean), {"value"}},
                         {"indexOf", Op::IndexOf, Type::function({t}, integer), {"value"}},
                         {"clear", Op::Clear, Type::function({}, none)},
                         // T44e.
                         {"sort", Op::Sort, Type::function({compare}, none), {"compare"}, C::Sort, {"ascending"}},
                         {"sortBy",
                          Op::SortByKeys,
                          Type::genericFunction({k}, {Type::function({t}, k)}, none),
                          {"key"},
                          C::SortBy},
                         {"slice",
                          Op::Slice,
                          Type::function({integer, integer}, container),
                          {"start", "end"},
                          C::Slice,
                          {nullptr, "length()"}},
                         // T82.
                         {"lastIndexOf", Op::LastIndexOf, Type::function({t}, integer), {"value"}},
                         {"binarySearch", Op::BinarySearch, Type::function({t}, integer), {"value"}},
                         {"insertionIndex", Op::InsertionIndex, Type::function({t}, integer), {"value"}},
                         {"fill", Op::Fill, Type::function({t}, none), {"value"}},
                         {"swap", Op::Swap, Type::function({integer, integer}, none), {"i", "j"}},
                         {"zip",
                          Op::Zip,
                          Type::genericFunction({u}, {Type::list(u)}, Type::list(Type::tuple({t, u}))),
                          {"other"}},
                         {"chunked", Op::Chunked, Type::function({integer}, lists), {"size"}},
                         {"windowed",
                          Op::Windowed,
                          Type::function({integer, integer}, lists),
                          {"size", "step"},
                          C::Windowed,
                          {nullptr, "1"}}},
                        more);
        }
        case VariableType::Map: {
            const auto& k = container.key();
            const auto& v = container.value();
            // T82.
            const auto u = Type::typeParameter("U", "U");
            const auto predicate = Type::function({k, v}, boolean);
            return with(
                {{"length", Op::Length, Type::function({}, integer)},
                 {"contains", Op::Contains, Type::function({k}, boolean), {"key"}},
                 {"get", Op::Get, Type::function({k, v}, v), {"key", "default"}},
                 // T35: the defaultdict of Python.
                 {"getOrInsert", Op::GetOrInsert, Type::function({k, v}, v), {"key", "default"}},
                 {"remove", Op::Remove, Type::function({k}, boolean), {"key"}},
                 {"keys", Op::Keys, Type::function({}, Type::list(k))},
                 {"values", Op::Values, Type::function({}, Type::list(v))},
                 {"clear", Op::Clear, Type::function({}, none)},
                 // T44e.
                 {"sortedKeys", Op::Keys, Type::function({}, Type::list(k)), {}, C::SortedKeys},
                 {"items", Op::Items, Type::function({}, Type::list(Type::tuple({k, v})))}},
                {{"getOrNone", Op::Get, Type::function({k}, Type::unionOf({v, none})), {"key"}, C::GetOrNone},
                 {"mapValues",
                  Op::IndexSet,
                  Type::genericFunction({u}, {Type::function({v}, u)}, Type::map(k, u)),
                  {"transform"},
                  C::MapValues},
                 {"filter", Op::IndexSet, Type::function({predicate}, container), {"predicate"}, C::FilterEntries},
                 {"removeIf", Op::RemovePositions, Type::function({predicate}, integer), {"predicate"}, C::RemoveIf},
                 {"setAll", Op::AddAll, Type::function({container}, none), {"other"}}});
        }
        case VariableType::Set: {
            // T35.
            const auto& t = container.element();
            return with(
                {{"length", Op::Length, Type::function({}, integer)},
                 {"contains", Op::Contains, Type::function({t}, boolean), {"value"}},
                 {"add", Op::Add, Type::function({t}, boolean), {"value"}},
                 {"remove", Op::Remove, Type::function({t}, boolean), {"value"}},
                 {"union", Op::Union, Type::function({container}, container), {"other"}},
                 {"intersection", Op::Intersection, Type::function({container}, container), {"other"}},
                 {"difference", Op::Difference, Type::function({container}, container), {"other"}},
                 {"toList", Op::ToList, Type::function({}, Type::list(t))},
                 {"clear", Op::Clear, Type::function({}, none)},
                 // T82.
                 {"addAll", Op::AddAll, Type::function({Type::list(t)}, none), {"values"}},
                 {"symmetricDifference", Op::SymmetricDifference, Type::function({container}, container), {"other"}},
                 {"isSubsetOf", Op::IsSubset, Type::function({container}, boolean), {"other"}},
                 {"isDisjoint", Op::IsDisjoint, Type::function({container}, boolean), {"other"}}},
                collectionFunctions(t));
        }
        case VariableType::Deque: {
            const auto& t = container.element();
            return with({{"length", Op::Length, Type::function({}, integer)},
                         {"push", Op::Push, Type::function({t}, none), {"value"}},
                         {"pop", Op::Pop, Type::function({}, t)},
                         {"pushFront", Op::PushFront, Type::function({t}, none), {"value"}},
                         {"popFront", Op::PopFront, Type::function({}, t)},
                         // T82.
                         {"peek", Op::Peek, Type::function({}, t)},
                         {"peekFront", Op::PeekFront, Type::function({}, t)},
                         {"toList", Op::ToList, Type::function({}, Type::list(t))},
                         {"contains", Op::Contains, Type::function({t}, boolean), {"value"}},
                         {"clear", Op::Clear, Type::function({}, none)}},
                        collectionFunctions(t));
        }
        case VariableType::Generator: {
            // T43: the operations of the Generator instruction (the container operation is not used).
            const auto& t = container.element();
            const auto u = Type::typeParameter("U", "U");
            const auto predicate = Type::function({t}, boolean);
            return {
                {"hasNext", Op::Length, Type::function({}, boolean), {}, C::HasNext},
                {"next", Op::Length, Type::function({}, t), {}, C::Next},
                {"close", Op::Length, Type::function({}, none), {}, C::Close},
                {"map",
                 Op::Length,
                 Type::genericFunction({u}, {Type::function({t}, u)}, Type::generator(u)),
                 {"transform"},
                 C::GeneratorMap},
                {"filter",
                 Op::Length,
                 Type::function({Type::function({t}, boolean)}, Type::generator(t)),
                 {"predicate"},
                 C::GeneratorFilter},
                {"take", Op::Length, Type::function({integer}, Type::generator(t)), {"count"}, C::Take},
                {"toList", Op::Length, Type::function({}, Type::list(t)), {}, C::GeneratorToList},
                // T82.
                {"drop", Op::Length, Type::function({integer}, Type::generator(t)), {"count"}, C::GeneratorDrop},
                {"takeWhile",
                 Op::Length,
                 Type::function({predicate}, Type::generator(t)),
                 {"predicate"},
                 C::GeneratorTakeWhile},
                {"reduce",
                 Op::Length,
                 Type::genericFunction({u}, {u, Type::function({u, t}, u)}, u),
                 {"initial", "combine"},
                 C::Reduce},
                {"any", Op::Length, Type::function({predicate}, boolean), {"predicate"}, C::Any},
                {"all", Op::Length, Type::function({predicate}, boolean), {"predicate"}, C::All},
                {"count", Op::Length, Type::function({predicate}, integer), {"predicate"}, C::Count},
                {"find", Op::Length, Type::function({predicate}, Type::unionOf({t, none})), {"predicate"}, C::Find}};
        }
        case VariableType::Heap: {
            const auto& t = container.element();
            return with({{"length", Op::Length, Type::function({}, integer)},
                         {"push", Op::Push, Type::function({t}, none), {"value"}},
                         {"pop", Op::Pop, Type::function({}, t)},
                         {"peek", Op::Peek, Type::function({}, t)},
                         {"toList", Op::ToList, Type::function({}, Type::list(t))},
                         {"clear", Op::Clear, Type::function({}, none)}},
                        {});
        }
        default:
            return {};
    }
}

std::vector<EnumMethod> ikizama::core::compiler::enumMethods(const Type& type)
{
    if (!type.isEnum()) {
        return {};
    }

    const Type integer(VariableType::Int);
    const Type text(VariableType::String);
    return {{"toInt", EnumOperation::ToInt, Type::function({}, integer)},
            {"name", EnumOperation::Name, Type::function({}, text)},
            {"toString", EnumOperation::QualifiedName, Type::function({}, text)}};
}

std::vector<ErrorField> ikizama::core::compiler::errorFields()
{
    return {{"message", ErrorOperation::Message}, {"code", ErrorOperation::Code}, {"trace", ErrorOperation::Trace}};
}

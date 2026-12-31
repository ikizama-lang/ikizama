#pragma once

namespace ikizama {
namespace core {
namespace common {
namespace utils {

template <class T>
constexpr bool checkPtrs(T a, T b)
{
    return (a.get() && b.get() && *a.get() == *b.get()) || (a.get() == b.get());
}

template <class T>
constexpr bool checkPtrsContainers(T a, T b)
{
    if (!a && !b) {
        return true;
    }

    if (!a || !b) {
        return false;
    }

    if (!a.get() && !b.get()) {
        return true;
    }

    if (a->size() != b->size()) {
        return false;
    }

    auto itA = a->begin();
    auto itB = b->begin();

    for (; itA != a->end() && itB != b->end(); ++itA, ++itB) {
        if (!checkPtrs(*itA, *itB)) {
            return false;
        }
    }

    return true;
}

template <class T>
constexpr bool checkPtrsContainersOfPairs(T a, T b)
{
    if (!a && !b) {
        return true;
    }

    if (!a || !b) {
        return false;
    }

    if (!a.get() && !b.get()) {
        return true;
    }

    if (a->size() != b->size()) {
        return false;
    }

    auto itA = a->begin();
    auto itB = b->begin();

    for (; itA != a->end() && itB != b->end(); ++itA, ++itB) {
        if (!checkPtrs(itA->first, itB->first) || !checkPtrs(itA->second, itB->second)) {
            return false;
        }
    }

    return true;
}

template <class T>
constexpr bool checkPtrsContainersOfPairs0(T a, T b)
{
    if (!a && !b) {
        return true;
    }

    if (!a || !b) {
        return false;
    }

    if (!a.get() && !b.get()) {
        return true;
    }

    if (a->size() != b->size()) {
        return false;
    }

    auto itA = a->begin();
    auto itB = b->begin();

    for (; itA != a->end() && itB != b->end(); ++itA, ++itB) {
        if (!checkPtrs(itA->first, itB->first) || itA->second != itB->second) {
            return false;
        }
    }

    return true;
}

} // namespace utils
} // namespace common
} // namespace core
} // namespace ikizama

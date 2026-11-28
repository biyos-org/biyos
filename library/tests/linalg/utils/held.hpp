#pragma once

#include <span>
#include <vector>

namespace biyos::test
{

template <typename T> std::vector<T> held(std::span<const T> items)
{
    return {items.begin(), items.end()};
}

}

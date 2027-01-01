#pragma once

#include <cstddef>
#include <vector>

namespace biyos
{

template <typename T> void renew(std::vector<T> &items, std::size_t count)
{
    if (count > items.capacity())
    {
        std::vector<T>().swap(items);
    }
    items.assign(count, T{});
}

}

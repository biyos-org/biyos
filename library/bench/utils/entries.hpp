#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"

#include <limits>
#include <utility>
#include <vector>

namespace biyos::bench
{

constexpr Index kLargest = (std::numeric_limits<Index>::max)();

struct Entry
{
    Index row;
    Index column;
    Real value;
};

std::pair<Index, Index> place_of(const Entry &entry) noexcept;

linalg::Matrix assembled(Index size, std::vector<Entry> entries);

}

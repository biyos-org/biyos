#pragma once

#include "core/numbers.hpp"
#include "model/expressions/callbacks.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::differences
{

struct Read
{
    Offset entry;
    Index row;
    Index column;
};

struct Group
{
    std::vector<Index> columns;
    std::vector<Read> reads;
};

struct Grouping
{
    std::vector<Group> groups;
    Index longest;
};

Grouping jacobian_groups(std::span<const IndexPair> pairs, std::size_t rows, std::size_t columns);
Grouping hessian_groups(std::span<const IndexPair> pairs, std::size_t size);

}

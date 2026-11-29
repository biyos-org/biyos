#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <vector>

namespace biyos::test
{

struct Exact
{
    std::vector<std::vector<Index>> below;
    std::vector<Index> parent;
    std::vector<Index> rows;
    std::vector<Index> columns;
};

Exact exact_of(const linalg::Pattern &pattern, const linalg::Permutation &permutation);
Offset entries_of(const Exact &exact);
Offset flops_of(const Exact &exact);
std::vector<Index> fundamental_of(const Exact &exact);
std::vector<Index> rows_outside(const Exact &exact, Index start, Index stop);

}

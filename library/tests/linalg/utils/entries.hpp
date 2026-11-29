#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/permutation.hpp"

#include <vector>

namespace biyos::test
{

struct Entry
{
    Index row;
    Index column;
    Real value;
};

void relabel(std::vector<Entry> &entries, const linalg::Permutation &permutation);
linalg::Matrix assemble(Index n, std::vector<Entry> entries);
linalg::Block dense_of(const linalg::Matrix &matrix);
linalg::Block front_of(Index n, const std::vector<Entry> &entries);

}

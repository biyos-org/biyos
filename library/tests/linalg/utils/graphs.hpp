#pragma once

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <cstdint>
#include <span>

namespace biyos::test
{

struct Link
{
    Index row;
    Index column;
};

linalg::Pattern linked(Index size, std::span<const Link> links);
linalg::Pattern grid(Index side);
linalg::Pattern arrow(Index size);
linalg::Pattern scattered(std::uint64_t seed, Index size, Index links);
Offset filled(const linalg::Pattern &pattern, const linalg::Permutation &permutation);
linalg::quotient::Graph loaded(const linalg::Pattern &pattern, Index dense);

}

#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"

#include <array>
#include <cstddef>

namespace biyos
{

constexpr std::size_t kDegree = 2;

struct Monomial
{
    Real coefficient;
    bool fits;
    std::array<Index, kDegree> variables;
    std::size_t degree;
    Offset compound;
    std::size_t n_compounds;
};

Monomial monomial_of(const Graph &graph, Offset product, Real factor);

}

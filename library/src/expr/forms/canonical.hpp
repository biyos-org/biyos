#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/uses.hpp"

#include <span>
#include <vector>

namespace biyos
{

constexpr Offset kNoRemainder = -1;

struct Parts
{
    Real constant;
    std::vector<LinearTerm> linear;
    std::vector<QuadraticTerm> quadratic;
    Offset remainder;
};

std::vector<Parts> split(Graph &graph, const Uses &uses, std::span<const Offset> nodes);

}

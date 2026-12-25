#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <span>
#include <vector>

namespace biyos::relax
{

struct Factor
{
    Offset node;
    Index times;
};

struct Link
{
    Index left;
    Index right;
};

struct Chain
{
    std::vector<Real> constants;
    std::vector<Factor> factors;
    std::vector<Link> links;
};

Chain chain_of(const Graph &graph, Offset product);

void enclose(const Chain &chain,
             std::span<const Interval> nodes,
             std::span<Interval> operands) noexcept;

}

#pragma once

#include "core/numbers.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{

struct Seed
{
    Offset root;
    Interval weight;
};

std::size_t gradient_space(const Graph &graph) noexcept;
bool enclose_gradient(const Graph &graph,
                      std::span<const Interval> nodes,
                      const std::vector<bool> &defined,
                      std::span<const Seed> seeds,
                      std::span<Interval> adjoints,
                      std::span<Interval> workspace);

}

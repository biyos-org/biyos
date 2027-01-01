#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/columns/counts.hpp"
#include "linalg/symbolic/fronts.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <vector>

namespace biyos::linalg::symbolic
{

constexpr Real kSlack = 0.2;

struct Settings
{
    Costs costs{};
    Real slack = kSlack;
};

struct Tree
{
    Permutation permutation;
    std::vector<Index> parent;
    Counts counts;
    std::vector<Node> nodes;
    Fronts fronts;
    Sources sources;
    std::vector<Offset> flops;
    Statistics statistics;
    Costs costs;
    Real slack;
};

Tree analyse(const Pattern &pattern,
             const Permutation &permutation,
             const Settings &settings,
             Timing timing);
Work work_of(const Pattern &pattern, const Permutation &permutation, const Settings &settings);

}

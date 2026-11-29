#include "linalg/factor/lapack.hpp"

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/parts.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Real kExact = 0.0;

symbolic::Statistics dense_statistics(Index n)
{
    std::vector<Index> counts(to_size(n));
    std::iota(counts.rbegin(), counts.rend(), 1);
    if (n == 0)
    {
        return symbolic::statistics_of({}, counts, 0);
    }
    const std::array nodes{
        symbolic::Node{.start = 0, .stop = n, .front = n, .parent = symbolic::kRoot}};
    return symbolic::statistics_of(nodes, counts, 0);
}

bool all_finite(std::span<const Real> values) noexcept
{
    return std::ranges::all_of(values, [](Real value) { return std::isfinite(value); });
}

}

LinearSolver::Capabilities Lapack::capabilities() const noexcept
{
    return {.inertia = true,
            .threads = false,
            .reentrant = true,
            .repeatable = true,
            .invariant = false,
            .quasidefinite = false,
            .inexact = false,
            .parallel_solve = false,
            .sparse_side = false,
            .schur = false,
            .bordering = false,
            .rank_update = false,
            .partial_refactor = false,
            .null_basis = false,
            .mixed_precision = false,
            .gpu = false,
            .out_of_core = false,
            .low_rank = false};
}

void Lapack::do_analyse(const Pattern &pattern, const Hints &, Report &report, Timing)
{
    const Index n = pattern.size();
    pattern_ = pattern;
    dense_ = Block(n, n);
    ldl_ = ldl_for(n);
    work_ = workspace_for(n);
    order_.assign(to_size(n), 0);
    report.statistics = dense_statistics(n);
}

void Lapack::do_factor(std::span<const Real> values, Report &report, Timing timing)
{
    scatter(values);
    linalg::factor(dense_, ldl_, work_, timing);
    pivot_order(ldl_, order_);
    count(report);
}

void Lapack::do_solve(Part part, Tile<Real> panel, Timing timing)
{
    switch (part)
    {
    case Part::All:
        linalg::solve(ldl_, panel, timing);
        return;
    case Part::Lower:
        forward(ldl_, panel, timing);
        return;
    case Part::Diagonal:
        divide(ldl_, panel, timing);
        return;
    case Part::Upper:
        backward(ldl_, panel, timing);
        return;
    case Part::DiagonalUpper:
        divide(ldl_, panel, timing);
        backward(ldl_, panel, timing);
        return;
    }
}

bool Lapack::do_improve()
{
    return false;
}

void Lapack::scatter(std::span<const Real> values)
{
    const std::span<const Offset> starts = pattern_.starts();
    const std::span<const Index> rows = pattern_.rows();
    for (Index j = 0; j < pattern_.size(); ++j)
    {
        for (Offset p = starts[to_size(j)]; p < starts[to_size(j) + 1]; ++p)
        {
            dense_.at(rows[to_size(p)], j) = values[to_size(p)];
        }
    }
}

void Lapack::count(Report &report)
{
    if (!finite())
    {
        report.claim = Report::Claim::None;
        return;
    }
    report.inertia = inertia_of(ldl_, kExact, report.zeros);
    for (Index &zero : report.zeros)
    {
        zero = order_[to_size(zero)];
    }
    std::ranges::sort(report.zeros);
    report.rank = report.inertia.rank();
    report.claim = Report::Claim::Exact;
}

bool Lapack::finite() const noexcept
{
    return std::isfinite(ldl_.norm) && all_finite(ldl_.factors.values()) &&
           all_finite(ldl_.subdiagonal);
}

}

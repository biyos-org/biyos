#include "linalg/factor/lapack.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/dense/ldl.hpp"
#include "linalg/dense/parts.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/statistics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::linalg
{

namespace
{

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

}

Lapack::Lapack(std::unique_ptr<Scaling> scaling, Real small)
    : scaling_(std::move(scaling)), small_(small)
{
}

LinearSolver::Capabilities Lapack::capabilities() const noexcept
{
    return {.inertia = true,
            .certified = false,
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
            .low_rank = false,
            .partial = true};
}

void Lapack::do_analyse(const Pattern &pattern, const Hints &hints, Report &report, Timing)
{
    const Index n = pattern.size();
    pattern_ = pattern;
    hinted_ = !hints.scale.empty();
    scale_.reset(n);
    std::ranges::copy(hints.scale, scale_.d.begin());
    pivot_scale_.assign(to_size(n), 1.0);
    references_.assign(to_size(n), 0.0);
    floors_.assign(to_size(n), 0.0);
    if (!hinted_)
    {
        scaling_->prepare(n, pattern.entries());
    }
    dense_ = Block(n, n);
    ldl_ = ldl_for(n);
    work_ = workspace_for(n);
    order_.assign(to_size(n), 0);
    report.statistics = dense_statistics(n);
}

void Lapack::do_factor(std::span<const Real> values,
                       Report &report,
                       Timing timing,
                       const Deadline *)
{
    rescale(values, timing);
    scatter(values);
    linalg::factor(dense_, ldl_, work_, timing);
    pivot_order(ldl_, order_);
    count(values, report);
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

void Lapack::rescale(std::span<const Real> values, Timing timing)
{
    if (hinted_)
    {
        return;
    }
    scaling_->scale(pattern_, values, scale_, timing);
}

void Lapack::count(std::span<const Real> values, Report &report)
{
    if (!finite())
    {
        report.claim = Report::Claim::None;
        return;
    }
    column_largest(pattern_, values, scale_.d, Pairing::Paired, references_);
    for (std::size_t k = 0; k < pivot_scale_.size(); ++k)
    {
        const std::size_t column = to_size(order_[k]);
        pivot_scale_[k] = scale_.d[column];
        floors_[k] = Tolerances::pivot_floor(small_, references_[column]);
    }
    const Pivots pivots{.floors = floors_, .scale = pivot_scale_};
    report.inertia = inertia_of(ldl_, pivots, report.zeros);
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

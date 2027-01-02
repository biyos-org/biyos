#include "linalg/factor/multifrontal.hpp"

#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/census.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/solve/cut.hpp"
#include "linalg/numeric/solve/substitution.hpp"
#include "linalg/numeric/solve/sweep.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/shelves/shelves.hpp"
#include "linalg/sparse/norms.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Real kRaise = 10.0;

Real largest_u()
{
    return std::get<DoubleRule>(row_of(option_table(), Option::PivotThresholdU).rule).upper;
}

numeric::Extent padded(const numeric::Extent &extent, Real slack, Index front) noexcept
{
    const Offset held = symbolic::share_of(extent.held, slack);
    return {.front = front, .held = symbolic::saturated_sum(extent.held, held)};
}

}

Multifrontal::Multifrontal(Bricks bricks,
                           const Pivoting::Settings &settings,
                           const symbolic::Settings &symbolic,
                           const Threads &threads,
                           int seed)
    : bricks_(std::move(bricks)), settings_(settings), symbolic_(symbolic), shelves_(threads),
      norms_(threads.pool, threads.count), seed_(seed)
{
}

LinearSolver::Capabilities Multifrontal::capabilities() const noexcept
{
    const Pivoting::Capabilities pivoting = bricks_.pivoting->capabilities();
    const Kernel::Capabilities kernel = bricks_.kernel->capabilities();
    return {.inertia = true,
            .certified = pivoting.certified && kernel.certified,
            .threads = true,
            .reentrant = true,
            .repeatable = true,
            .invariant = kernel.invariant,
            .quasidefinite = pivoting.perturbs,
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

void Multifrontal::remember() noexcept
{
    if (climb_)
    {
        climb_->remember();
    }
}

void Multifrontal::recall() noexcept
{
    if (climb_)
    {
        climb_->recall();
    }
}

const numeric::Store &Multifrontal::factors() const noexcept
{
    return shelves_.store();
}

std::span<const Real> Multifrontal::scale() const noexcept
{
    return scale_.d;
}

void Multifrontal::do_analyse(const Pattern &pattern,
                              const Hints &hints,
                              Report &report,
                              Timing timing)
{
    const Index n = pattern.size();
    pattern_ = pattern;
    signs_.assign(hints.signs.begin(), hints.signs.end());
    hinted_ = !hints.scale.empty();
    scale_.reset(n);
    std::ranges::copy(hints.scale, scale_.d.begin());
    references_.assign(to_size(n), 0.0);
    norms_.prepare(n, pattern.entries());
    tree_.emplace(symbolic::analyse(pattern, order_of(pattern, hints, timing), symbolic_, timing));
    children_.emplace(symbolic::parents_of(tree_->nodes));
    cut_.emplace(tree_->nodes, *children_);
    entries_ = numeric::Entries(pattern, *tree_);
    if (!hinted_)
    {
        bricks_.scaling->prepare(n, pattern.entries());
    }
    shelves_.analyse(*tree_, *bricks_.pivoting);
    if (hints.refined)
    {
        climb_.emplace().prepare(pattern_, *tree_, seed_);
    }
    else
    {
        climb_.reset();
    }
    census_.reserve(n, to_index(tree_->nodes.size()));
    const numeric::Extent extent = work_.place(tree_->nodes, *cut_);
    width_ = 1;
    work_.reserve(n, padded(extent, tree_->slack, shelves_.front()), width_);
    report.statistics = tree_->statistics;
}

void Multifrontal::do_factor(std::span<const Real> values,
                             Report &report,
                             Timing timing,
                             const Deadline *deadline)
{
    rescale(values, timing);
    norms_.measure(pattern_, values, scale_.d, Pairing::Paired, references_);
    Job job{.tree = *tree_,
            .children = *children_,
            .entries = entries_,
            .input = {.values = values,
                      .scale = scale_.d,
                      .signs = signs_,
                      .references = references_,
                      .settings = settings_},
            .kernel = *bricks_.kernel,
            .deadline = deadline};
    numeric::Substitution solves = substitution();
    if (climb_)
    {
        climb_->run({.shelves = shelves_,
                     .job = job,
                     .matrix = Symmetric(pattern_, values),
                     .substitution = solves,
                     .timing = timing});
    }
    else
    {
        shelves_.eliminate(job, timing);
    }
    numeric::fill(report, shelves_.tally(), shelves_.store());
    report.statistics = statistics_of(report.claim);
    if (report.claim != Report::Claim::None)
    {
        solves.fit(width_, timing.stream);
    }
}

void Multifrontal::do_solve(Part part, Tile<Real> block, Timing timing)
{
    numeric::Substitution solves = substitution();
    if (block.columns() > width_)
    {
        solves.fit(block.columns(), timing.stream);
        width_ = block.columns();
    }
    if (climb_ && part == Part::All)
    {
        climb_->solve(pattern_, block, target(), solves, timing);
        return;
    }
    solves.run(part, block, timing);
}

numeric::Substitution Multifrontal::substitution() noexcept
{
    const numeric::Factors factors{.store = shelves_.store(), .cut = *cut_};
    return {factors, *bricks_.kernel, scale_.d, work_};
}

bool Multifrontal::do_improve()
{
    if (!bricks_.pivoting->capabilities().delays)
    {
        return false;
    }
    const Real next = (std::min)(kRaise * settings_.u, largest_u());
    if (!(next > settings_.u))
    {
        return false;
    }
    settings_.u = next;
    return true;
}

Permutation Multifrontal::order_of(const Pattern &pattern, const Hints &hints, Timing timing)
{
    if (!hints.order.empty())
    {
        return Permutation(std::vector<Index>(hints.order.begin(), hints.order.end()));
    }
    bricks_.ordering->prepare(pattern.size(), pattern.entries());
    return bricks_.ordering->order(pattern, {.signs = hints.signs, .pairs = hints.pairs}, timing);
}

symbolic::Statistics Multifrontal::statistics_of(Report::Claim claim)
{
    if (claim == Report::Claim::None)
    {
        return tree_->statistics;
    }
    return census_.take(*tree_, shelves_.store(), shelves_.peak());
}

void Multifrontal::rescale(std::span<const Real> values, Timing timing)
{
    if (hinted_)
    {
        return;
    }
    bricks_.scaling->scale(pattern_, values, scale_, timing);
}

}

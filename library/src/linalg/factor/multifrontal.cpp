#include "linalg/factor/multifrontal.hpp"

#include "core/events/event.hpp"
#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/options/table.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/census.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/solve/sweep.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/shelves/shelves.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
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

void describe(Event &event, const numeric::Room &room)
{
    event.module = "linalg";
    event.text = "factor storage regrown";
    event.fields = {Field{.name = "values", .value = text_of(room.values)},
                    Field{.name = "rows", .value = text_of(room.rows)},
                    Field{.name = "stack", .value = text_of(room.stack)},
                    Field{.name = "held", .value = text_of(room.held)},
                    Field{.name = "front", .value = text_of(room.front)}};
}

struct Regrowth
{
    numeric::Extent extent;
    Index columns;
};

void describe(Event &event, const Regrowth &regrowth)
{
    event.module = "linalg";
    event.text = "solve workspace regrown";
    event.fields = {Field{.name = "front", .value = text_of(regrowth.extent.front)},
                    Field{.name = "held", .value = text_of(regrowth.extent.held)},
                    Field{.name = "columns", .value = text_of(regrowth.columns)}};
}

template <typename Size> void announce(Stream stream, const Size &size) noexcept
{
    const auto fill = [&](Event &event) { describe(event, size); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
}

numeric::Extent padded(const numeric::Extent &extent, Real slack, Index front) noexcept
{
    const Offset held = symbolic::share_of(extent.held, slack);
    return {.front = front, .held = symbolic::saturated_sum(extent.held, held)};
}

void multiply(Tile<Real> block, std::span<const Real> scale)
{
    for (Index c = 0; c < block.columns(); ++c)
    {
        const std::span<Real> column = block.column(c);
        for (std::size_t i = 0; i < column.size(); ++i)
        {
            column[i] *= scale[i];
        }
    }
}

}

Multifrontal::Multifrontal(Bricks bricks,
                           const Pivoting::Settings &settings,
                           const symbolic::Settings &symbolic,
                           const Threads &threads)
    : bricks_(std::move(bricks)), settings_(settings), symbolic_(symbolic), shelves_(threads)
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
    tree_.emplace(symbolic::analyse(pattern, order_of(pattern, hints, timing), symbolic_, timing));
    children_.emplace(symbolic::parents_of(tree_->nodes));
    entries_ = numeric::Entries(pattern, *tree_);
    if (!hinted_)
    {
        bricks_.scaling->prepare(n, pattern.entries());
    }
    shelves_.analyse(*tree_, *bricks_.pivoting);
    census_.reserve(n, to_index(tree_->nodes.size()));
    const numeric::Extent extent = numeric::extent_of(tree_->nodes, *children_);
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
    column_largest(pattern_, values, scale_.d, references_);
    const Timer timer(timing.stream, timing.tree, "linalg", "fronts");
    const Job job{.tree = *tree_,
                  .children = *children_,
                  .entries = entries_,
                  .input = {.values = values,
                            .scale = scale_.d,
                            .signs = signs_,
                            .references = references_,
                            .settings = settings_},
                  .kernel = *bricks_.kernel,
                  .deadline = deadline};
    while (!shelves_.run(job))
    {
        announce(timing.stream, shelves_.grow());
    }
    numeric::fill(report, shelves_.tally(), shelves_.store());
    report.statistics = statistics_of(report.claim);
    if (report.claim != Report::Claim::None)
    {
        widen(width_, timing.stream);
    }
}

void Multifrontal::do_solve(Part part, Tile<Real> block, Timing timing)
{
    if (block.columns() > width_)
    {
        widen(block.columns(), timing.stream);
    }
    const numeric::Factors factors{.tree = *tree_,
                                   .children = *children_,
                                   .store = shelves_.store()};
    numeric::Sweep sweep(factors, *bricks_.kernel, work_);
    switch (part)
    {
    case Part::All:
        lower(sweep, block, timing);
        sweep.divide(block, timing);
        upper(sweep, block, timing);
        return;
    case Part::Lower:
        lower(sweep, block, timing);
        return;
    case Part::Diagonal:
        sweep.divide(block, timing);
        return;
    case Part::Upper:
        upper(sweep, block, timing);
        return;
    case Part::DiagonalUpper:
        sweep.divide(block, timing);
        upper(sweep, block, timing);
        return;
    }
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

void Multifrontal::lower(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing)
{
    multiply(block, scale_.d);
    sweep.forward(block, timing);
}

void Multifrontal::upper(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing)
{
    sweep.backward(block, timing);
    multiply(block, scale_.d);
}

void Multifrontal::widen(Index width, Stream stream)
{
    const numeric::Extent extent = numeric::extent_of(shelves_.store(), *children_);
    if (work_.grow(extent, width))
    {
        announce(stream, Regrowth{.extent = extent, .columns = width});
    }
    width_ = width;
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

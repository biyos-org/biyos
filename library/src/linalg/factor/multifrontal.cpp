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
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/census.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/sweep.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/numeric/work.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/utils/saturated.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr Real kRaise = 10.0;
constexpr Offset kWhole = (std::numeric_limits<Offset>::max)();

std::vector<Index> parents_of(std::span<const symbolic::Node> nodes)
{
    std::vector<Index> parent(nodes.size());
    for (std::size_t s = 0; s < nodes.size(); ++s)
    {
        parent[s] = nodes[s].parent;
    }
    return parent;
}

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
                    Field{.name = "front", .value = text_of(room.front)}};
}

void describe(Event &event, const numeric::Extent &extent)
{
    event.module = "linalg";
    event.text = "solve workspace regrown";
    event.fields = {Field{.name = "front", .value = text_of(extent.front)},
                    Field{.name = "held", .value = text_of(extent.held)}};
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
                           const symbolic::Settings &symbolic)
    : bricks_(std::move(bricks)), settings_(settings), symbolic_(symbolic)
{
}

LinearSolver::Capabilities Multifrontal::capabilities() const noexcept
{
    return {.inertia = true,
            .threads = false,
            .reentrant = true,
            .repeatable = true,
            .invariant = bricks_.kernel->capabilities().invariant,
            .quasidefinite = bricks_.pivoting->capabilities().perturbs,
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
    return store_;
}

std::span<const Real> Multifrontal::scale() const noexcept
{
    return scale_;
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
    scale_.assign(to_size(n), 1.0);
    std::ranges::copy(hints.scale, scale_.begin());
    tree_.emplace(symbolic::analyse(pattern, order_of(pattern, hints, timing), symbolic_, timing));
    children_.emplace(parents_of(tree_->nodes));
    entries_ = numeric::Entries(pattern, *tree_);
    if (!hinted_)
    {
        bricks_.scaling->prepare(n, pattern.entries());
    }
    split_ = numeric::Split(tree_->nodes, kWhole);
    budget_ = numeric::budgets_of(*tree_, split_).back();
    reserve(budget_.room());
    const numeric::Extent extent = numeric::extent_of(tree_->nodes, *children_);
    work_.reserve(n, padded(extent, tree_->slack, budget_.room().front), kPanel);
    report.statistics = tree_->statistics;
}

void Multifrontal::do_factor(std::span<const Real> values, Report &report, Timing timing)
{
    rescale(values, timing);
    const Timer timer(timing.stream, timing.tree, "linalg", "fronts");
    numeric::Outcome outcome = pass(values);
    while (!outcome.fits)
    {
        budget_.grow(outcome.need, outcome.node);
        reserve(budget_.room());
        announce(timing.stream, budget_.room());
        outcome = pass(values);
    }
    numeric::fill(report, outcome.tally, store_);
    report.statistics = statistics_of(report.claim);
    if (report.claim != Report::Claim::None)
    {
        widen(timing.stream);
    }
}

void Multifrontal::do_solve(Part part, Tile<Real> block, Timing timing)
{
    const numeric::Factors factors{.tree = *tree_, .children = *children_, .store = store_};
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
    return bricks_.ordering->order(pattern, hints.pairs, timing);
}

void Multifrontal::reserve(const numeric::Room &room)
{
    const Index n = pattern_.size();
    const Index nodes = to_index(tree_->nodes.size());
    const numeric::Shelf shelf{.room = room, .base = 0};
    store_.reserve(std::span(&shelf, 1), n, nodes);
    stack_.reserve(room.stack);
    scratch_.reserve(room.front);
    census_.reserve(n, nodes);
    bricks_.pivoting->prepare(room.front);
}

numeric::Outcome Multifrontal::pass(std::span<const Real> values)
{
    const numeric::Plan plan{.tree = *tree_,
                             .children = *children_,
                             .entries = entries_,
                             .split = split_};
    const numeric::Input input{.values = values,
                               .scale = scale_,
                               .signs = signs_,
                               .settings = settings_};
    const numeric::Tools tools{.kernel = *bricks_.kernel,
                               .pivoting = *bricks_.pivoting,
                               .store = store_,
                               .stacks = std::span(&stack_, 1),
                               .scratch = scratch_};
    return numeric::Pass(plan, input, tools, split_.top()).run(budget_.room());
}

symbolic::Statistics Multifrontal::statistics_of(Report::Claim claim)
{
    if (claim == Report::Claim::None)
    {
        return tree_->statistics;
    }
    return census_.take(*tree_, store_, stack_.peak());
}

void Multifrontal::lower(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing)
{
    multiply(block, scale_);
    sweep.forward(block, timing);
}

void Multifrontal::upper(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing)
{
    sweep.backward(block, timing);
    multiply(block, scale_);
}

void Multifrontal::widen(Stream stream)
{
    const numeric::Extent extent = numeric::extent_of(store_, *children_);
    if (work_.grow(extent, kPanel))
    {
        announce(stream, extent);
    }
}

void Multifrontal::rescale(std::span<const Real> values, Timing timing)
{
    if (hinted_)
    {
        return;
    }
    const Scale scale = bricks_.scaling->scale(pattern_, values, timing);
    std::ranges::copy(scale.d, scale_.begin());
}

}

#include "linalg/factor/multifrontal.hpp"

#include "core/env/error.hpp"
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
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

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

void announce(Stream stream, const numeric::Room &room) noexcept
{
    const auto fill = [&](Event &event) { describe(event, room); };
    stream.emit(EventKind::Message, EventLevel::Info, fill);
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
            .partial = false};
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
    budget_ = numeric::Budget(*tree_);
    reserve(budget_.room());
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
}

void Multifrontal::do_solve(Part, Tile<Real>, Timing)
{
    throw Error(ErrorKind::Unsupported, "solve", "the multifrontal factor has no solve yet");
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
    store_.reserve(room, n, nodes);
    stack_.reserve(room.stack);
    scratch_.reserve(room.front);
    census_.reserve(n, nodes);
    bricks_.pivoting->prepare(room.front);
}

numeric::Outcome Multifrontal::pass(std::span<const Real> values)
{
    const numeric::Plan plan{.tree = *tree_, .children = *children_, .entries = entries_};
    const numeric::Input input{.values = values,
                               .scale = scale_,
                               .signs = signs_,
                               .settings = settings_};
    const numeric::Tools tools{.kernel = *bricks_.kernel,
                               .pivoting = *bricks_.pivoting,
                               .store = store_,
                               .stack = stack_,
                               .scratch = scratch_};
    return numeric::Pass(plan, input, tools).run(budget_.room());
}

symbolic::Statistics Multifrontal::statistics_of(Report::Claim claim)
{
    if (claim == Report::Claim::None)
    {
        return tree_->statistics;
    }
    return census_.take(*tree_, store_, stack_.peak());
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

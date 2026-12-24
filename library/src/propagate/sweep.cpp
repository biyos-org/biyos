#include "propagate/sweep.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/analysis/narrowing/arithmetic.hpp"
#include "expr/analysis/narrowing/narrowing.hpp"
#include "expr/analysis/narrowing/powers.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "propagate/columns.hpp"
#include "propagate/rows.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

namespace biyos::propagate
{

namespace
{

constexpr Real kSquare = 2.0;

bool same(Interval a, Interval b) noexcept
{
    return identical(a.lower(), b.lower()) && identical(a.upper(), b.upper());
}

std::size_t arity_of(const Graph &graph) noexcept
{
    std::size_t widest = 0;
    for (Offset node = 0; node < graph.size(); ++node)
    {
        widest = (std::max)(widest, graph.children(node).size());
    }
    return widest;
}

Interval enclosure(Real constant,
                   std::span<const Real> weights,
                   std::span<const Interval> values) noexcept
{
    Interval total = Interval::point(constant);
    for (std::size_t k = 0; k < weights.size(); ++k)
    {
        total = total + Interval::point(weights[k]) * values[k];
    }
    return total;
}

Interval term_of(const QuadraticTerm &term, std::span<const Interval> columns) noexcept
{
    const Interval row = columns[to_size(term.row)];
    if (term.row == term.column)
    {
        return power(row, Interval::point(kSquare));
    }
    return row * columns[to_size(term.column)];
}

}

Sweep::Sweep(const Model &model, const Rows &rows, const Tolerances &tolerances)
    : model_(model), rows_(rows), tolerances_(tolerances), graph_(model.graph()),
      bands_(to_size(model.n_variables())), sides_(rows.all().size(), Interval::entire()),
      columns_(to_size(model.n_variables()), Interval::entire()),
      nodes_(to_size(graph_.size()), Interval::entire()),
      narrowing_(narrowing_space(graph_), Interval::entire()),
      values_(rows.widest(), Interval::entire()), suffixes_(rows.widest(), Interval::entire()),
      weights_(rows.widest()), saved_(arity_of(graph_), Interval::entire()),
      held_(to_size(graph_.size())), queued_(rows.all().size(), 1), next_(rows.all().size(), 0),
      bounds_{.lower = std::vector<Real>(bands_.size()), .upper = std::vector<Real>(bands_.size())},
      marks_{.lower = std::vector<Real>(bands_.size()), .upper = std::vector<Real>(bands_.size())}
{
    heap_.reserve(to_size(graph_.size()));
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        bands_[to_size(j)] = band_of(model.tolerance_of(Family::Variable, j));
    }
}

std::optional<Proof> Sweep::start(const Bounds &box)
{
    const std::optional<Proof> proof = load_columns(box);
    return proof ? proof : load_sides();
}

std::optional<Proof> Sweep::load_columns(const Bounds &box)
{
    for (Index j = 0; j < model_.n_variables(); ++j)
    {
        const auto k = to_size(j);
        const Variable column{
            .kind = model_.variable(j).kind,
            .lower = box.lower[k],
            .upper = box.upper[k],
        };
        bounds_.lower[k] = column.lower;
        bounds_.upper[k] = column.upper;
        marks_.lower[k] = mark_of(column.kind, column.lower, tolerances_);
        marks_.upper[k] = mark_of(column.kind, column.upper, tolerances_);
        columns_[k] = interval_of(column, bands_[k], tolerances_);
        if (columns_[k].is_empty())
        {
            return Proof{.family = Family::Variable, .index = j};
        }
    }
    return std::nullopt;
}

std::optional<Proof> Sweep::load_sides()
{
    const std::span<const Row> rows = rows_.all();
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        const Index i = rows[r].constraint;
        const Constraint &constraint = model_.constraint(i);
        const Band own = band_of(model_.tolerance_of(Family::Constraint, i));
        const auto [lower, upper] = tolerances_.accepted(constraint.lower, constraint.upper, own);
        sides_[r] = Interval(lower, upper);
        if (sides_[r].is_empty())
        {
            return Proof{.family = Family::Constraint, .index = i};
        }
    }
    return std::nullopt;
}

Step Sweep::run()
{
    Step step;
    enclose(graph_, columns_, tolerances_, nodes_);
    std::ranges::fill(held_, 0);
    for (std::size_t r = 0; r < queued_.size(); ++r)
    {
        if (queued_[r] != 0)
        {
            narrow(to_index(r), step);
        }
        if (step.proof)
        {
            return step;
        }
    }
    drain();
    step.proof = commit(step);
    std::swap(queued_, next_);
    std::ranges::fill(next_, 0);
    return step;
}

void Sweep::finish(const Bounds &box) const
{
    std::ranges::copy(bounds_.lower, box.lower.begin());
    std::ranges::copy(bounds_.upper, box.upper.begin());
}

std::size_t Sweep::gather(const Row &row)
{
    const Index f = row.function;
    std::size_t k = 0;
    for (const LinearTerm &term : model_.linear_terms(f, f + 1))
    {
        values_[k] = columns_[to_size(term.variable)];
        weights_[k++] = term.coefficient;
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(f, f + 1))
    {
        values_[k] = term_of(term, columns_);
        weights_[k++] = term.coefficient;
    }
    if (row.root != kNoRoot)
    {
        values_[k] = nodes_[to_size(row.root)];
        weights_[k++] = 1.0;
    }
    return k;
}

void Sweep::scatter(const Row &row)
{
    const Index f = row.function;
    std::size_t k = 0;
    for (const LinearTerm &term : model_.linear_terms(f, f + 1))
    {
        Interval &column = columns_[to_size(term.variable)];
        column = meet(column, values_[k++]);
    }
    for (const QuadraticTerm &term : model_.quadratic_terms(f, f + 1))
    {
        if (term.row == term.column)
        {
            narrow_square(term, values_[k++]);
        }
        else
        {
            narrow_product(term, values_[k++]);
        }
    }
    if (row.root != kNoRoot && !same(values_[k], nodes_[to_size(row.root)]))
    {
        nodes_[to_size(row.root)] = values_[k];
        push(row.root);
    }
}

void Sweep::narrow(Index position, Step &step)
{
    const Row &row = rows_.all()[to_size(position)];
    const std::size_t size = gather(row);
    const Real constant = model_.constant(row.function);
    const std::span<const Real> weights = std::span<const Real>(weights_).first(size);
    const narrowing::Terms terms{.values = std::span(values_).first(size),
                                 .suffixes = std::span(suffixes_).first(size)};
    const Interval total = enclosure(constant, weights, terms.values);
    const Interval met = meet(total, sides_[to_size(position)]);
    if (met.is_empty())
    {
        step.proof = Proof{.family = Family::Constraint, .index = row.constraint};
        return;
    }
    if (same(met, total))
    {
        return;
    }
    ++step.rows;
    narrowing::sum(met, constant, weights, terms);
    if (size > 0 && values_[0].is_empty())
    {
        step.proof = Proof{.family = Family::Constraint, .index = row.constraint};
        return;
    }
    scatter(row);
}

void Sweep::narrow_square(const QuadraticTerm &term, Interval square)
{
    Interval &column = columns_[to_size(term.row)];
    column = meet(column, narrowing::constant_power(square, kSquare, column));
}

void Sweep::narrow_product(const QuadraticTerm &term, Interval product)
{
    Interval &row = columns_[to_size(term.row)];
    Interval &column = columns_[to_size(term.column)];
    std::array factors{row, column};
    std::array suffixes{Interval::entire(), Interval::entire()};
    narrowing::product(product, 1.0, {.values = factors, .suffixes = suffixes});
    row = meet(row, factors[0]);
    column = meet(column, factors[1]);
}

void Sweep::drain()
{
    while (!heap_.empty())
    {
        std::ranges::pop_heap(heap_);
        const Offset node = heap_.back();
        heap_.pop_back();
        if (graph_.op(node) == Operator::Variable)
        {
            Interval &column = columns_[to_size(graph_.variable(node))];
            column = meet(column, nodes_[to_size(node)]);
            continue;
        }
        const std::span<const Offset> children = graph_.children(node);
        for (std::size_t k = 0; k < children.size(); ++k)
        {
            saved_[k] = nodes_[to_size(children[k])];
        }
        narrow_children(graph_, node, tolerances_, nodes_, narrowing_);
        for (std::size_t k = 0; k < children.size(); ++k)
        {
            if (!same(saved_[k], nodes_[to_size(children[k])]))
            {
                push(children[k]);
            }
        }
    }
}

void Sweep::push(Offset node)
{
    if (held_[to_size(node)] == 0)
    {
        held_[to_size(node)] = 1;
        heap_.push_back(node);
        std::ranges::push_heap(heap_);
    }
}

std::optional<Proof> Sweep::commit(Step &step)
{
    for (Index j = 0; j < model_.n_variables(); ++j)
    {
        const VariableKind kind = model_.variable(j).kind;
        Interval &column = columns_[to_size(j)];
        column = snapped(kind, column, tolerances_);
        if (column.is_empty())
        {
            return Proof{.family = Family::Variable, .index = j};
        }
        if (!tightens(kind))
        {
            continue;
        }
        const bool raised = tighten_lower(j, bound_of(kind, column.lower()));
        const bool dropped = tighten_upper(j, bound_of(kind, column.upper()));
        step.moved += static_cast<Index>(raised) + static_cast<Index>(dropped);
        if (raised || dropped)
        {
            requeue(j);
        }
    }
    return std::nullopt;
}

void Sweep::requeue(Index column)
{
    for (const Index row : rows_.of(column))
    {
        next_[to_size(row)] = 1;
    }
}

bool Sweep::tighten_lower(Index column, Real end)
{
    const auto k = to_size(column);
    if (tolerances_.satisfies_upper(end, marks_.lower[k], bands_[k]))
    {
        return false;
    }
    marks_.lower[k] = end;
    bounds_.lower[k] = end;
    return true;
}

bool Sweep::tighten_upper(Index column, Real end)
{
    const auto k = to_size(column);
    if (tolerances_.satisfies_lower(end, marks_.upper[k], bands_[k]))
    {
        return false;
    }
    marks_.upper[k] = end;
    bounds_.upper[k] = end;
    return true;
}

}

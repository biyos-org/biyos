#include "propagate/rows.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/sparsity/reach.hpp"
#include "expr/tape/plan.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <utility>
#include <vector>

namespace biyos::propagate
{

namespace
{

constexpr Index kNoRow = -1;

std::vector<Row> rows_of(const Model &model)
{
    const std::vector<bool> covered = covered_functions(model);
    std::vector<Row> rows;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Constraint &constraint = model.constraint(i);
        const Index function = constraint.function;
        if (!is_free(constraint) && !covered[to_size(function)])
        {
            const Offset root = model.roots(function, function + 1).front();
            rows.push_back(Row{.constraint = i, .function = function, .root = root});
        }
    }
    return rows;
}

std::size_t parts_of(const Model &model, const Row &row)
{
    const std::size_t linear = model.linear_terms(row.function, row.function + 1).size();
    const std::size_t quadratic = model.quadratic_terms(row.function, row.function + 1).size();
    return linear + quadratic + (row.root == kNoRoot ? 0 : 1);
}

Pattern pattern_of(const Graph &graph, std::span<const Row> rows)
{
    std::vector<Offset> roots;
    for (const Row &row : rows)
    {
        if (row.root != kNoRoot)
        {
            roots.push_back(row.root);
        }
    }
    const std::vector<Offset> positions(to_size(graph.size()), kUnset);
    return reach_of(graph, positions, roots).pattern;
}

template <typename Take> void take_terms(const Model &model, Index function, Take take)
{
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        take(term.variable);
    }
    for (const QuadraticTerm &term : model.quadratic_terms(function, function + 1))
    {
        take(term.row);
        take(term.column);
    }
}

template <typename Take>
void take_links(const Model &model, std::span<const Row> rows, const Pattern &pattern, Take take)
{
    const std::span<const Index> reached(pattern.variables);
    std::vector<Index> last(to_size(model.n_variables()), kNoRow);
    std::size_t root = 0;
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        const Index row = to_index(r);
        const auto once = [&](Index column)
        {
            if (std::exchange(last[to_size(column)], row) != row)
            {
                take(column, row);
            }
        };
        take_terms(model, rows[r].function, once);
        if (rows[r].root != kNoRoot)
        {
            std::ranges::for_each(slice(reached, pattern.starts, root++), once);
        }
    }
}

}

Rows::Rows(const Model &model) : rows_(rows_of(model)), starts_(to_size(model.n_variables()) + 1, 0)
{
    const Pattern pattern = pattern_of(model.graph(), rows_);
    const auto count = [this](Index j, Index) { ++starts_[to_size(j) + 1]; };
    take_links(model, rows_, pattern, count);
    std::partial_sum(starts_.begin(), starts_.end(), starts_.begin());
    std::vector<Offset> next(starts_.begin(), starts_.end() - 1);
    readers_.resize(to_size(starts_.back()));
    const auto put = [&](Index j, Index row) { readers_[to_size(next[to_size(j)]++)] = row; };
    take_links(model, rows_, pattern, put);
    for (const Row &row : rows_)
    {
        widest_ = (std::max)(widest_, parts_of(model, row));
    }
}

std::span<const Row> Rows::all() const noexcept
{
    return rows_;
}

std::span<const Index> Rows::of(Index column) const noexcept
{
    const auto first = to_size(starts_[to_size(column)]);
    const auto last = to_size(starts_[to_size(column) + 1]);
    return std::span<const Index>(readers_).subspan(first, last - first);
}

std::size_t Rows::widest() const noexcept
{
    return widest_;
}

}

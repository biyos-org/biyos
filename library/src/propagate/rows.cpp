#include "propagate/rows.hpp"

#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "expr/sparsity/reach.hpp"
#include "expr/tape/plan.hpp"
#include "model/model.hpp"
#include "model/utils/linear.hpp"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

namespace biyos::propagate
{

namespace
{

struct Link
{
    Index column;
    Index row;

    auto operator<=>(const Link &) const = default;
};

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

void add_terms(const Model &model, std::span<const Row> rows, std::vector<Link> &links)
{
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        const Index function = rows[r].function;
        for (const LinearTerm &term : model.linear_terms(function, function + 1))
        {
            links.push_back(Link{.column = term.variable, .row = to_index(r)});
        }
        for (const QuadraticTerm &term : model.quadratic_terms(function, function + 1))
        {
            links.push_back(Link{.column = term.row, .row = to_index(r)});
            links.push_back(Link{.column = term.column, .row = to_index(r)});
        }
    }
}

void add_readers(const Model &model, std::span<const Row> rows, std::vector<Link> &links)
{
    std::vector<Index> readers;
    std::vector<Offset> roots;
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        if (rows[r].root != kNoRoot)
        {
            readers.push_back(to_index(r));
            roots.push_back(rows[r].root);
        }
    }
    const std::vector<Offset> positions(to_size(model.graph().size()), kUnset);
    const Pattern pattern = reach_of(model.graph(), positions, roots).pattern;
    const std::span<const Index> columns(pattern.variables);
    for (std::size_t r = 0; r < readers.size(); ++r)
    {
        for (const Index column : slice(columns, pattern.starts, r))
        {
            links.push_back(Link{.column = column, .row = readers[r]});
        }
    }
}

}

Rows::Rows(const Model &model) : rows_(rows_of(model))
{
    std::vector<Link> links;
    add_terms(model, rows_, links);
    add_readers(model, rows_, links);
    std::ranges::sort(links);
    const auto repeated = std::ranges::unique(links);
    links.erase(repeated.begin(), repeated.end());
    starts_.assign(to_size(model.n_variables()) + 1, 0);
    readers_.reserve(links.size());
    for (const Link &link : links)
    {
        ++starts_[to_size(link.column) + 1];
        readers_.push_back(link.row);
    }
    std::partial_sum(starts_.begin(), starts_.end(), starts_.begin());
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

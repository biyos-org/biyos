#include "propagate/rows.hpp"

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/parents.hpp"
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

struct Rooted
{
    std::vector<Offset> starts;
    std::vector<Index> rows;
};

std::vector<Row> rows_of(const Model &model)
{
    const std::vector<bool> covered = covered_functions(model);
    std::vector<Row> rows;
    for (Index i = 0; i < model.n_constraints(); ++i)
    {
        const Index function = model.constraint(i).function;
        if (!covered[to_size(function)])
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

Rooted rooted_of(const Graph &graph, std::span<const Row> rows)
{
    Rooted rooted{.starts = std::vector<Offset>(to_size(graph.size()) + 1, 0),
                  .rows = std::vector<Index>(rows.size())};
    for (const Row &row : rows)
    {
        if (row.root != kNoRoot)
        {
            ++rooted.starts[to_size(row.root) + 1];
        }
    }
    std::partial_sum(rooted.starts.begin(), rooted.starts.end(), rooted.starts.begin());
    std::vector<Offset> next(rooted.starts.begin(), rooted.starts.end() - 1);
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        if (rows[r].root != kNoRoot)
        {
            rooted.rows[to_size(next[to_size(rows[r].root)]++)] = to_index(r);
        }
    }
    return rooted;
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

void add_links(const Rooted &rooted, Offset node, Index column, std::vector<Link> &links)
{
    const auto first = to_size(rooted.starts[to_size(node)]);
    const auto last = to_size(rooted.starts[to_size(node) + 1]);
    for (std::size_t k = first; k < last; ++k)
    {
        links.push_back(Link{.column = column, .row = rooted.rows[k]});
    }
}

void add_readers(const Model &model, std::span<const Row> rows, std::vector<Link> &links)
{
    const Graph &graph = model.graph();
    const Parents parents(graph);
    const Rooted rooted = rooted_of(graph, rows);
    std::vector<Index> seen(to_size(graph.size()), -1);
    std::vector<Offset> stack;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Offset start = graph.node_of(j);
        if (start < 0)
        {
            continue;
        }
        seen[to_size(start)] = j;
        stack.push_back(start);
        while (!stack.empty())
        {
            const Offset node = stack.back();
            stack.pop_back();
            add_links(rooted, node, j, links);
            for (const Offset parent : parents.of(node))
            {
                if (seen[to_size(parent)] != j)
                {
                    seen[to_size(parent)] = j;
                    stack.push_back(parent);
                }
            }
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

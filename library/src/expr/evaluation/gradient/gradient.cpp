#include "expr/evaluation/gradient/gradient.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/evaluation/gradient/partials.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace biyos
{

namespace
{

constexpr Interval kNone{0.0, 0.0};
constexpr std::array kPieces{Operator::Sum,
                             Operator::Max,
                             Operator::Min,
                             Operator::PiecewiseLinear,
                             Operator::If};

struct Sweep
{
    const Graph &graph;
    std::span<const Interval> nodes;
    std::span<Interval> adjoints;
    std::span<Interval> workspace;
};

[[noreturn]] void refuse(const std::string &object, const std::string &reason)
{
    throw Error(ErrorKind::InvalidArgument, object, reason);
}

void check_nodes(const char *object, std::size_t size, Offset n)
{
    if (to_offset(size) != n)
    {
        refuse(object, "size " + text_of(to_offset(size)) + ", not the node count " + text_of(n));
    }
}

void check_workspace(std::size_t size, std::size_t needed)
{
    if (size < needed)
    {
        refuse("workspace",
               "size " + text_of(to_offset(size)) + ", below " + text_of(to_offset(needed)));
    }
}

void check_seeds(std::span<const Seed> seeds, Offset n)
{
    for (const Seed &seed : seeds)
    {
        if (seed.root < 0 || seed.root >= n)
        {
            refuse("root", text_of(seed.root) + " is not below the node count " + text_of(n));
        }
    }
}

bool is_none(Interval value) noexcept
{
    return is_zero(value.lower()) && is_zero(value.upper());
}

bool is_finite(Interval value) noexcept
{
    return std::isfinite(value.lower()) && std::isfinite(value.upper());
}

bool add(Interval &adjoint, Interval contribution) noexcept
{
    adjoint = adjoint.is_empty() ? contribution : adjoint + contribution;
    return is_finite(adjoint);
}

bool sow(const Sweep &sweep, const std::vector<bool> &defined, std::span<const Seed> seeds) noexcept
{
    std::ranges::fill(sweep.adjoints, Interval::empty());
    for (const Seed &seed : seeds)
    {
        const std::size_t root = to_size(seed.root);
        const bool enclosed = is_none(seed.weight) || add(sweep.adjoints[root], seed.weight);
        if (!defined[root] || !enclosed)
        {
            return false;
        }
    }
    return true;
}

bool has_pieces(Operator op)
{
    return is_condition(op) || std::ranges::find(kPieces, op) != kPieces.end();
}

bool spread(const Sweep &sweep, Offset node)
{
    const Interval adjoint = sweep.adjoints[to_size(node)];
    const std::span<const Offset> children = sweep.graph.children(node);
    const std::span<Interval> partials = sweep.workspace.first(children.size());
    partials_over(sweep.graph, node, sweep.nodes, partials);
    const bool pieces = has_pieces(sweep.graph.op(node));
    bool enclosed = true;
    for (std::size_t k = 0; enclosed && k < children.size(); ++k)
    {
        const Interval partial = partials[k];
        const bool fixed = sweep.graph.op(children[k]) == Operator::Constant;
        const bool flat = pieces && is_none(partial);
        Interval &child = sweep.adjoints[to_size(children[k])];
        enclosed = fixed || flat || (is_finite(partial) && add(child, adjoint * partial));
    }
    return enclosed;
}

bool visit(const Sweep &sweep, Offset node)
{
    Interval &adjoint = sweep.adjoints[to_size(node)];
    if (adjoint.is_empty())
    {
        adjoint = kNone;
        return true;
    }
    return !sweep.nodes[to_size(node)].is_empty() && spread(sweep, node);
}

}

std::size_t gradient_space(const Graph &graph) noexcept
{
    std::size_t widest = 0;
    for (Offset node = 0; node < graph.size(); ++node)
    {
        widest = (std::max)(widest, graph.children(node).size());
    }
    return widest;
}

bool enclose_gradient(const Graph &graph,
                      std::span<const Interval> nodes,
                      const std::vector<bool> &defined,
                      std::span<const Seed> seeds,
                      std::span<Interval> adjoints,
                      std::span<Interval> workspace)
{
    check_nodes("nodes", nodes.size(), graph.size());
    check_nodes("defined", defined.size(), graph.size());
    check_nodes("adjoints", adjoints.size(), graph.size());
    check_workspace(workspace.size(), gradient_space(graph));
    check_seeds(seeds, graph.size());
    const Sweep sweep{
        .graph = graph,
        .nodes = nodes,
        .adjoints = adjoints,
        .workspace = workspace,
    };
    bool enclosed = sow(sweep, defined, seeds);
    for (Offset node = graph.size() - 1; enclosed && node >= 0; --node)
    {
        enclosed = visit(sweep, node);
    }
    return enclosed;
}

}

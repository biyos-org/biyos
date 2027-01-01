#include "solver/nlp/build/extents.hpp"

#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/curvature/domain.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/enclosure.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/compact.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

using ipm::Extent;
using Intervals = std::vector<Interval>;

constexpr Interval kAbove{0.0, kInfinity};
constexpr Interval kBelow{-kInfinity, 0.0};
constexpr Index kNoVariable = -1;
constexpr Index kSeveral = -2;
constexpr int kHalvings = 60;

struct Edge
{
    Offset node;
    Offset argument;
    Index variable = kNoVariable;
    Interval domain = Interval::entire();
};

struct Ends
{
    std::vector<Real> own;
    std::vector<Real> most;
};

struct Box
{
    Ends lower;
    Ends upper;
};

struct Hold
{
    Edge edge;
    Interval start;
};

Interval branch(Interval value, const Tolerances &tolerances) noexcept
{
    if (tolerances.satisfies_lower(value.lower(), 0.0))
    {
        return kAbove;
    }
    return tolerances.satisfies_upper(value.upper(), 0.0) ? kBelow : Interval::entire();
}

Interval base_of(Interval base, Real exponent, const Tolerances &tolerances) noexcept
{
    const Interval domain = outline_of(Operator::ConstantPower, exponent).domain().closure;
    return exponent < 0.0 ? meet(domain, branch(base, tolerances)) : domain;
}

bool has_edge(const Graph &graph, Offset node) noexcept
{
    const Operator op = graph.op(node);
    if (op == Operator::Division || op == Operator::Power)
    {
        return true;
    }
    const Real constant = graph.constant(node);
    const Interval domain = outline_of(op, constant).domain().closure;
    return (op == Operator::ConstantPower && constant < 0.0) || bounded(domain.lower()) ||
           bounded(domain.upper());
}

Offset argument_of(const Graph &graph, Offset node) noexcept
{
    const std::span<const Offset> children = graph.children(node);
    return graph.op(node) == Operator::Division ? children[1] : children[0];
}

Interval domain_at(const Graph &graph,
                   std::span<const Interval> nodes,
                   Offset node,
                   const Tolerances &tolerances) noexcept
{
    const Operator op = graph.op(node);
    const Real constant = graph.constant(node);
    const Interval argument = nodes[to_size(argument_of(graph, node))];
    if (op == Operator::Division)
    {
        return branch(argument, tolerances);
    }
    if (op == Operator::ConstantPower)
    {
        return base_of(argument, constant, tolerances);
    }
    if (op == Operator::Power)
    {
        const Interval exponent = nodes[to_size(graph.children(node)[1])];
        return is_point(exponent) ? base_of(argument, exponent.lower(), tolerances) : kAbove;
    }
    return outline_of(op, constant).domain().closure;
}

Box box_of(const ipm::Bounds &bounds, std::size_t count, const Tolerances &tolerances)
{
    Box box;
    for (std::size_t j = 0; j < count; ++j)
    {
        const auto [low, high] = std::minmax(bounds.lower[j], bounds.upper[j]);
        const auto [lower, upper] = tolerances.accepted(low, high, bounds.own[j]);
        const bool fixed = pinned(low, high);
        box.lower.own.push_back(low);
        box.lower.most.push_back(fixed ? low : lower);
        box.upper.own.push_back(high);
        box.upper.most.push_back(fixed ? high : upper);
    }
    return box;
}

Intervals enclosed(const Graph &graph,
                   std::span<const Real> lower,
                   std::span<const Real> upper,
                   const Tolerances &tolerances)
{
    Intervals box;
    for (std::size_t j = 0; j < lower.size(); ++j)
    {
        box.emplace_back(lower[j], upper[j]);
    }
    Intervals nodes(to_size(graph.size()), Interval::entire());
    enclose(graph, box, tolerances, nodes);
    return nodes;
}

std::vector<bool> read_from(const Graph &graph,
                            std::span<const Offset> roots,
                            std::span<const Interval> nodes)
{
    std::vector<bool> read(nodes.size());
    for (const Offset root : roots)
    {
        read[to_size(root)] = true;
    }
    for (Offset node = graph.size(); node-- > 0;)
    {
        const std::span<const Offset> children = graph.children(node);
        const bool branches = graph.op(node) == Operator::If;
        for (std::size_t k = 0; read[to_size(node)] && k < children.size(); ++k)
        {
            if (!branches || k == 0 || skips(nodes[to_size(children[0])], 3 - k))
            {
                read[to_size(children[k])] = true;
            }
        }
    }
    return read;
}

Index joined(Index a, Index b) noexcept
{
    if (a == kNoVariable || a == b)
    {
        return b;
    }
    return b == kNoVariable ? a : kSeveral;
}

std::vector<Index> variables_of(const Graph &graph, const Box &box)
{
    std::vector<Index> variables(to_size(graph.size()), kNoVariable);
    for (Offset node = 0; node < graph.size(); ++node)
    {
        Index &own = variables[to_size(node)];
        if (graph.op(node) == Operator::Variable)
        {
            const Index variable = graph.variable(node);
            const std::size_t at = to_size(variable);
            own = pinned(box.lower.own[at], box.upper.own[at]) ? kNoVariable : variable;
        }
        for (const Offset child : graph.children(node))
        {
            own = joined(own, variables[to_size(child)]);
        }
    }
    return variables;
}

std::vector<Edge> edges_of(const Graph &graph, std::span<const Offset> roots, const Box &box)
{
    std::vector<Edge> edges;
    for (Offset node = 0; node < graph.size(); ++node)
    {
        if (has_edge(graph, node))
        {
            edges.push_back({.node = node, .argument = argument_of(graph, node)});
        }
    }
    if (edges.empty())
    {
        return edges;
    }
    const std::vector<bool> reached = live(graph, roots);
    const std::vector<Index> variables = variables_of(graph, box);
    for (Edge &edge : edges)
    {
        edge.variable = variables[to_size(edge.argument)];
    }
    const auto idle = [&reached](const Edge &edge)
    { return edge.variable < 0 || !reached[to_size(edge.node)]; };
    std::erase_if(edges, idle);
    return edges;
}

void settle(const Graph &graph,
            std::span<const Offset> roots,
            const Box &box,
            const Tolerances &tolerances,
            std::vector<Edge> &edges)
{
    const Intervals own = enclosed(graph, box.lower.own, box.upper.own, tolerances);
    const Intervals wide = enclosed(graph, box.lower.most, box.upper.most, tolerances);
    const std::vector<bool> read = read_from(graph, roots, wide);
    const auto skipped = [&read](const Edge &edge) { return !read[to_size(edge.node)]; };
    std::erase_if(edges, skipped);
    for (Edge &edge : edges)
    {
        edge.domain = domain_at(graph, own, edge.node, tolerances);
    }
}

class Trace
{
  public:
    Trace(const Graph &graph, std::span<const Edge> edges, const Tolerances &tolerances);

    void evaluate(std::span<const Real> x) noexcept;
    Interval at(const Edge &edge) const noexcept { return values_[to_size(edge.argument)]; }

  private:
    const Graph &graph_;
    const Tolerances &tolerances_;
    std::vector<Offset> nodes_;
    Intervals values_;
};

Trace::Trace(const Graph &graph, std::span<const Edge> edges, const Tolerances &tolerances)
    : graph_(graph), tolerances_(tolerances), values_(to_size(graph.size()), Interval::entire())
{
    std::vector<Offset> arguments;
    for (const Edge &edge : edges)
    {
        arguments.push_back(edge.argument);
    }
    const std::vector<bool> marks = live(graph, arguments);
    for (Offset node = 0; node < graph.size(); ++node)
    {
        if (marks[to_size(node)])
        {
            nodes_.push_back(node);
        }
    }
}

void Trace::evaluate(std::span<const Real> x) noexcept
{
    for (const Offset node : nodes_)
    {
        values_[to_size(node)] = graph_.op(node) == Operator::Variable
                                     ? Interval::point(x[to_size(graph_.variable(node))])
                                     : enclosure_at(graph_, node, values_, tolerances_);
    }
}

bool starts_inside(const Hold &hold, const Tolerances &tolerances) noexcept
{
    const Interval domain = hold.edge.domain;
    return tolerances.satisfies_lower(hold.start.lower(), domain.lower()) &&
           tolerances.satisfies_upper(hold.start.upper(), domain.upper());
}

bool has_room(const Hold &hold) noexcept
{
    const Interval domain = hold.edge.domain;
    return hold.start.lower() > domain.lower() && hold.start.upper() < domain.upper();
}

bool leaves(const Hold &hold, Interval value) noexcept
{
    const Interval domain = hold.edge.domain;
    return value.lower() < (std::min)(hold.start.lower(), domain.lower()) ||
           value.upper() > (std::max)(hold.start.upper(), domain.upper());
}

std::vector<Hold> holds_of(Trace &trace,
                           std::span<const Edge> edges,
                           const Ends &ends,
                           const Tolerances &tolerances)
{
    std::vector<Hold> starts;
    trace.evaluate(ends.own);
    for (const Edge &edge : edges)
    {
        starts.push_back({.edge = edge, .start = trace.at(edge)});
    }
    std::vector<Hold> holds;
    trace.evaluate(ends.most);
    for (const Hold &hold : starts)
    {
        if (starts_inside(hold, tolerances) && leaves(hold, trace.at(hold.edge)))
        {
            holds.push_back(hold);
        }
    }
    return holds;
}

Ends rooms_of(std::span<const Hold> holds, const Ends &ends)
{
    Ends rooms{.own = ends.own, .most = ends.own};
    for (const Hold &hold : holds)
    {
        const std::size_t at = to_size(hold.edge.variable);
        rooms.most[at] = ends.most[at];
    }
    for (const Hold &hold : holds)
    {
        const std::size_t at = to_size(hold.edge.variable);
        rooms.most[at] = has_room(hold) ? rooms.most[at] : rooms.own[at];
    }
    return rooms;
}

void halve(Trace &trace, std::span<const Hold> holds, Ends &rooms, std::vector<Real> &middle)
{
    for (std::size_t j = 0; j < middle.size(); ++j)
    {
        middle[j] = rooms.own[j] + 0.5 * (rooms.most[j] - rooms.own[j]);
    }
    trace.evaluate(middle);
    std::vector<bool> left(middle.size());
    for (const Hold &hold : holds)
    {
        const std::size_t at = to_size(hold.edge.variable);
        left[at] = left[at] || leaves(hold, trace.at(hold.edge));
    }
    for (std::size_t j = 0; j < middle.size(); ++j)
    {
        (left[j] ? rooms.most : rooms.own)[j] = middle[j];
    }
}

std::vector<Real> limits_of(Trace &trace,
                            std::span<const Edge> edges,
                            const Ends &ends,
                            Real unlimited,
                            const Tolerances &tolerances)
{
    std::vector<Real> limits(ends.own.size(), unlimited);
    const std::vector<Hold> holds = holds_of(trace, edges, ends, tolerances);
    Ends rooms = rooms_of(holds, ends);
    const bool open = std::ranges::any_of(holds, has_room);
    for (int k = 0; open && k < kHalvings; ++k)
    {
        std::vector<Real> middle(limits.size());
        halve(trace, holds, rooms, middle);
    }
    for (const Hold &hold : holds)
    {
        const std::size_t at = to_size(hold.edge.variable);
        limits[at] = rooms.own[at];
    }
    return limits;
}

std::vector<Offset> roots_of(const Model &model, std::span<const Index> functions)
{
    std::vector<Offset> roots;
    for (const Index function : functions)
    {
        const Offset root = model.roots(function, function + 1).front();
        if (root != kNoRoot)
        {
            roots.push_back(root);
        }
    }
    return roots;
}

}

std::vector<Extent> extents_of(const Model &model,
                               std::span<const Index> functions,
                               const ipm::Bounds &bounds,
                               const Tolerances &tolerances)
{
    std::vector<Extent> extents(bounds.lower.size());
    const Graph &graph = model.graph();
    const Box box = box_of(bounds, to_size(model.n_variables()), tolerances);
    const std::vector<Offset> roots = roots_of(model, functions);
    std::vector<Edge> edges = edges_of(graph, roots, box);
    if (edges.empty())
    {
        return extents;
    }
    settle(graph, roots, box, tolerances, edges);
    Trace trace(graph, edges, tolerances);
    const std::vector<Real> lower = limits_of(trace, edges, box.lower, -kInfinity, tolerances);
    const std::vector<Real> upper = limits_of(trace, edges, box.upper, kInfinity, tolerances);
    for (std::size_t j = 0; j < lower.size(); ++j)
    {
        extents[j] = {.lower = lower[j], .upper = upper[j]};
    }
    return extents;
}

}

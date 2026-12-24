#include "expr/analysis/curvature/curvature.hpp"

#include "core/env/error.hpp"
#include "core/memory/slice.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"
#include "expr/analysis/curvature/arithmetic.hpp"
#include "expr/analysis/curvature/exponents.hpp"
#include "expr/analysis/curvature/logic.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/segments.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/points.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos
{

namespace
{

[[noreturn]] void refuse(std::string object, std::string reason)
{
    throw Error(ErrorKind::InvalidArgument, std::move(object), std::move(reason));
}

Offset n_children(const Graph &graph, Offset node) noexcept
{
    return to_offset(graph.children(node).size());
}

std::vector<Offset> starts_of(const Graph &graph)
{
    std::vector<Offset> starts(to_size(graph.size()) + 1, 0);
    for (Offset node = 0; node < graph.size(); ++node)
    {
        starts[to_size(node) + 1] = starts[to_size(node)] + n_children(graph, node);
    }
    return starts;
}

Curvature unary(const Profile &profile, std::span<Argument> arguments) noexcept
{
    arguments[0] = profile.argument;
    return profile.curvature;
}

PiecewiseLinear piecewise_linear_of(const Graph &graph, Offset node) noexcept
{
    return graph.points().piecewise_linear(graph.piecewise_linear(node));
}

Interval enclosure_of(std::span<const Interval> nodes, Offset node) noexcept
{
    return nodes[to_size(node)];
}

Curvature outer_of(const Graph &graph,
                   const Operands &operands,
                   Offset node,
                   std::span<Argument> arguments) noexcept
{
    switch (graph.op(node))
    {
    case Operator::Constant:
    case Operator::Variable:
        return Curvature::Affine;
    case Operator::Sum:
        return sum_curvature(graph.coefficients(node), arguments);
    case Operator::Product:
        return product_curvature(graph.constant(node), operands, arguments);
    case Operator::Division:
        return quotient_curvature(operands[0], operands[1], arguments);
    case Operator::Negation:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::Erf:
    {
        const Outline outline = outline_of(graph.op(node), graph.constant(node));
        return unary(outline.profile(operands[0]), arguments);
    }
    case Operator::ConstantPower:
        return unary(power_bend(operands[0], graph.constant(node)), arguments);
    case Operator::Power:
        return power_curvature(operands[0], operands[1], arguments);
    case Operator::Max:
        return largest_curvature(operands, arguments);
    case Operator::Min:
        return smallest_curvature(operands, arguments);
    case Operator::SignPower:
        return unary(sign_bend(operands[0], graph.constant(node)), arguments);
    case Operator::PiecewiseLinear:
        return unary(segments(piecewise_linear_of(graph, node), operands[0]), arguments);
    case Operator::Atan2:
        return angle_curvature(operands[0], operands[1], arguments);
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
        return condition_curvature(enclosure_of(operands.nodes, node), arguments);
    case Operator::If:
        return branch_curvature(operands[0], arguments);
    }
    return Curvature::Unknown;
}

bool fits(Curvature child, const Argument &argument) noexcept
{
    const bool below = !argument.cut_below || is_concave(child);
    return below && (!argument.cut_above || is_convex(child));
}

bool keeps_convex(Curvature child, Monotonicity monotonicity) noexcept
{
    const bool rising = rises(monotonicity) && is_convex(child);
    return child == Curvature::Affine || rising || (falls(monotonicity) && is_concave(child));
}

bool keeps_concave(Curvature child, Monotonicity monotonicity) noexcept
{
    const bool rising = rises(monotonicity) && is_concave(child);
    return child == Curvature::Affine || rising || (falls(monotonicity) && is_convex(child));
}

}

Shapes::Shapes(const Graph &graph)
    : starts_(starts_of(graph)), curvatures_(to_size(graph.size()), Curvature::Unknown),
      arguments_(to_size(starts_.back()))
{
}

void Shapes::classify(const Graph &graph, std::span<const Interval> nodes)
{
    check(graph, nodes);
    for (Offset node = 0; node < graph.size(); ++node)
    {
        curvatures_[to_size(node)] = shape_of(graph, nodes, node);
    }
}

Curvature Shapes::curvature(Offset node) const noexcept
{
    return curvatures_[to_size(node)];
}

Monotonicity Shapes::monotonicity(Offset node, std::size_t position) const noexcept
{
    return arguments_[to_size(starts_[to_size(node)]) + position].monotonicity;
}

void Shapes::check(const Graph &graph, std::span<const Interval> nodes) const
{
    const auto held = to_offset(curvatures_.size());
    if (held != graph.size())
    {
        refuse("graph", "size " + text_of(graph.size()) + ", not " + text_of(held));
    }
    for (Offset node = 0; node < graph.size(); ++node)
    {
        const Offset n = n_children(graph, node);
        const Offset kept = starts_[to_size(node) + 1] - starts_[to_size(node)];
        if (n != kept)
        {
            const std::string children = n_text(n, "child", "children");
            refuse("graph",
                   "node " + text_of(node) + " has " + children + ", not " + text_of(kept));
        }
    }
    const auto entries = to_offset(nodes.size());
    if (entries != graph.size())
    {
        const std::string n = text_of(graph.size());
        refuse("nodes", "size " + text_of(entries) + ", not the node count " + n);
    }
}

std::span<Argument> Shapes::arguments_of(Offset node) noexcept
{
    return slice(std::span(arguments_), starts_, to_size(node));
}

Curvature Shapes::shape_of(const Graph &graph,
                           std::span<const Interval> nodes,
                           Offset node) noexcept
{
    const std::span<Argument> arguments = arguments_of(node);
    const Operands operands{.children = graph.children(node), .nodes = nodes};
    if (nodes[to_size(node)].is_empty() || any_empty(operands))
    {
        std::ranges::fill(arguments, Argument{});
        return Curvature::Unknown;
    }
    const Curvature outer = outer_of(graph, operands, node, arguments);
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        if (is_point(operands[k]))
        {
            arguments[k].monotonicity = Monotonicity::Constant;
        }
    }
    return composed(outer, operands.children, arguments);
}

Curvature Shapes::composed(Curvature outer,
                           std::span<const Offset> children,
                           std::span<const Argument> arguments) const noexcept
{
    bool convex = is_convex(outer);
    bool concave = is_concave(outer);
    for (std::size_t k = 0; k < children.size(); ++k)
    {
        const Curvature child = curvatures_[to_size(children[k])];
        const bool kept = fits(child, arguments[k]);
        convex = convex && kept && keeps_convex(child, arguments[k].monotonicity);
        concave = concave && kept && keeps_concave(child, arguments[k].monotonicity);
    }
    return curvature_of(convex, concave);
}

}

#include "expr/analysis/intervals/enclosure.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/text/text.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/logic.hpp"
#include "expr/analysis/intervals/piecewise.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "expr/analysis/intervals/unary.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <cstddef>
#include <span>
#include <string>
#include <utility>

namespace biyos
{

namespace
{

struct Pass
{
    const Graph &graph;
    std::span<const Interval> box;
    const Tolerances &tolerances;
    std::span<const Interval> nodes;
    Reading reading;
};

[[noreturn]] void refuse(std::string object, std::string reason)
{
    throw Error(ErrorKind::InvalidArgument, std::move(object), std::move(reason));
}

void check_pass(const Graph &graph, std::span<const Interval> box, std::span<const Interval> nodes)
{
    const auto entries = to_offset(nodes.size());
    if (entries != graph.size())
    {
        const std::string n = text_of(graph.size());
        refuse("nodes", "size " + text_of(entries) + ", not the node count " + n);
    }
    const auto covered = to_offset(box.size());
    for (Offset node = 0; node < graph.size(); ++node)
    {
        if (graph.op(node) == Operator::Variable && graph.variable(node) >= covered)
        {
            const std::string variable = text_of(graph.variable(node));
            refuse("box", "size " + text_of(covered) + " does not cover variable " + variable);
        }
    }
}

Interval first(const Pass &pass, Offset node) noexcept
{
    return pass.nodes[to_size(pass.graph.children(node)[0])];
}

Interval second(const Pass &pass, Offset node) noexcept
{
    return pass.nodes[to_size(pass.graph.children(node)[1])];
}

Interval constant_of(const Pass &pass, Offset node) noexcept
{
    return read(pass.graph.constant(node), pass.reading);
}

Interval variable_of(const Pass &pass, Offset node) noexcept
{
    return pass.box[to_size(pass.graph.variable(node))];
}

Interval sum_of(const Pass &pass, Offset node) noexcept
{
    const std::span<const Offset> terms = pass.graph.children(node);
    const std::span<const Real> weights = pass.graph.coefficients(node);
    Interval total = constant_of(pass, node);
    for (std::size_t k = 0; k < terms.size(); ++k)
    {
        total = total + scaled(pass.nodes[to_size(terms[k])], weights[k], pass.reading);
    }
    return total;
}

Interval product_of(const Pass &pass, Offset node) noexcept
{
    const std::span<const Offset> factors = pass.graph.children(node);
    Interval total = scaled(first(pass, node), pass.graph.constant(node), pass.reading);
    for (const Offset factor : factors.subspan(1))
    {
        total = total * pass.nodes[to_size(factor)];
    }
    return total;
}

Interval largest(const Pass &pass, Offset node) noexcept
{
    const std::span<const Offset> operands = pass.graph.children(node);
    Interval best = pass.nodes[to_size(operands[0])];
    for (const Offset operand : operands.subspan(1))
    {
        best = maximum(best, pass.nodes[to_size(operand)]);
    }
    return best;
}

Interval smallest(const Pass &pass, Offset node) noexcept
{
    const std::span<const Offset> operands = pass.graph.children(node);
    Interval best = pass.nodes[to_size(operands[0])];
    for (const Offset operand : operands.subspan(1))
    {
        best = minimum(best, pass.nodes[to_size(operand)]);
    }
    return best;
}

Interval piecewise_of(const Pass &pass, Offset node) noexcept
{
    if (pass.reading == Reading::Typed)
    {
        return Interval::entire();
    }
    return piecewise(pass.graph.points().piecewise_linear(pass.graph.piecewise_linear(node)),
                     first(pass, node));
}

Interval compared(const Pass &pass, Offset node, Comparison compare) noexcept
{
    return compare(pass.tolerances, first(pass, node), second(pass, node));
}

Interval branches_of(const Pass &pass, Offset node) noexcept
{
    const std::span<const Offset> children = pass.graph.children(node);
    return taken(first(pass, node), second(pass, node), pass.nodes[to_size(children[2])]);
}

Interval enclosure(const Pass &pass, Offset node) noexcept
{
    switch (pass.graph.op(node))
    {
    case Operator::Constant:
        return constant_of(pass, node);
    case Operator::Variable:
        return variable_of(pass, node);
    case Operator::Sum:
        return sum_of(pass, node);
    case Operator::Product:
        return product_of(pass, node);
    case Operator::Division:
        return first(pass, node) / second(pass, node);
    case Operator::Power:
        return power(first(pass, node), second(pass, node));
    case Operator::Max:
        return largest(pass, node);
    case Operator::Min:
        return smallest(pass, node);
    case Operator::Negation:
    case Operator::ConstantPower:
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
    case Operator::SignPower:
    case Operator::Erf:
        return image_of(pass.graph.op(node), constant_of(pass, node), first(pass, node));
    case Operator::PiecewiseLinear:
        return piecewise_of(pass, node);
    case Operator::Atan2:
        return atan2(first(pass, node), second(pass, node));
    case Operator::LessEqual:
        return compared(pass, node, less_equal);
    case Operator::GreaterEqual:
        return compared(pass, node, greater_equal);
    case Operator::Equal:
        return compared(pass, node, equal);
    case Operator::Less:
        return compared(pass, node, less);
    case Operator::Greater:
        return compared(pass, node, greater);
    case Operator::NotEqual:
        return compared(pass, node, not_equal);
    case Operator::And:
        return smallest(pass, node);
    case Operator::Or:
        return largest(pass, node);
    case Operator::Not:
        return complement(first(pass, node));
    case Operator::If:
        return branches_of(pass, node);
    }
    return Interval::entire();
}

}

Interval enclosure_at(const Graph &graph,
                      Offset node,
                      std::span<const Interval> nodes,
                      const Tolerances &tolerances) noexcept
{
    return enclosure({.graph = graph,
                      .box = {},
                      .tolerances = tolerances,
                      .nodes = nodes,
                      .reading = Reading::Exact},
                     node);
}

void enclose(const Graph &graph,
             std::span<const Interval> box,
             const Tolerances &tolerances,
             std::span<Interval> nodes,
             Reading reading)
{
    check_pass(graph, box, nodes);
    const Pass pass{.graph = graph,
                    .box = box,
                    .tolerances = tolerances,
                    .nodes = nodes,
                    .reading = reading};
    for (Offset node = 0; node < graph.size(); ++node)
    {
        nodes[to_size(node)] = enclosure(pass, node);
    }
}

}

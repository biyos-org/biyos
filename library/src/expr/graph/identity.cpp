#include "expr/graph/identity.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

namespace biyos
{

namespace
{

constexpr Real kUnit = 1.0;

bool holds_unit(const Graph &graph, Offset node) noexcept
{
    return identical(graph.constant(node), kUnit);
}

}

bool is_identity(const Graph &graph, Offset node) noexcept
{
    const Operator op = graph.op(node);
    if (op == Operator::Power)
    {
        const Offset exponent = graph.children(node).back();
        return graph.op(exponent) == Operator::Constant && holds_unit(graph, exponent);
    }
    const bool constant = op == Operator::ConstantPower || op == Operator::SignPower;
    return constant && holds_unit(graph, node);
}

Offset unwrapped(const Graph &graph, Offset node) noexcept
{
    while (is_identity(graph, node))
    {
        node = graph.children(node).front();
    }
    return node;
}

}

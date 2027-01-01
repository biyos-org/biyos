#pragma once

#include "core/numbers.hpp"
#include "core/numeric/zero.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/identity.hpp"
#include "expr/graph/node.hpp"

#include <concepts>

namespace biyos
{

inline bool is_product(const Graph &graph, Offset node) noexcept
{
    const Operator op = graph.op(node);
    if (op == Operator::Sum)
    {
        return graph.children(node).size() == 1 && is_zero(graph.constant(node));
    }
    return op == Operator::Product || op == Operator::Negation;
}

inline Real coefficient_of(const Graph &graph, Offset product) noexcept
{
    const Operator op = graph.op(product);
    if (op == Operator::Sum)
    {
        return graph.coefficients(product).front();
    }
    return op == Operator::Negation ? -1.0 : graph.constant(product);
}

template <std::invocable<Real> Scale, std::invocable<Offset> Take>
void visit_factors(const Graph &graph, Offset product, Scale scale, Take take)
{
    scale(coefficient_of(graph, product));
    for (const Offset child : graph.children(product))
    {
        const Offset factor = unwrapped(graph, child);
        if (graph.op(factor) == Operator::Constant)
        {
            scale(graph.constant(factor));
            continue;
        }
        take(factor);
    }
}

}

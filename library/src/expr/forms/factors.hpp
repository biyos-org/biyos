#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/identity.hpp"
#include "expr/graph/node.hpp"

#include <concepts>

namespace biyos
{

template <std::invocable<Real> Scale, std::invocable<Offset> Take>
void visit_factors(const Graph &graph, Offset product, Scale scale, Take take)
{
    scale(graph.constant(product));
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

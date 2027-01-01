#pragma once

#include "core/numbers.hpp"
#include "expr/forms/canonical.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/uses.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::test
{

inline Offset product(Graph &graph, Real coefficient, const std::vector<Offset> &factors)
{
    return graph.add(Operator::Product, coefficient, factors);
}

inline Offset sum(Graph &graph,
                  Real constant,
                  const std::vector<Offset> &terms,
                  const std::vector<Real> &weights)
{
    return graph.add_sum(constant, terms, weights);
}

inline Parts parts_of(Graph &graph, Offset node)
{
    const Uses uses(graph);
    return split(graph, uses, std::span(&node, 1)).front();
}

inline void expect_linear(const Parts &parts, const std::vector<LinearTerm> &wanted)
{
    ASSERT_EQ(parts.linear.size(), wanted.size());
    for (std::size_t k = 0; k < wanted.size(); ++k)
    {
        EXPECT_EQ(parts.linear[k].variable, wanted[k].variable);
        EXPECT_DOUBLE_EQ(parts.linear[k].coefficient, wanted[k].coefficient);
    }
}

inline void expect_quadratic(const Parts &parts, const std::vector<QuadraticTerm> &wanted)
{
    ASSERT_EQ(parts.quadratic.size(), wanted.size());
    for (std::size_t k = 0; k < wanted.size(); ++k)
    {
        EXPECT_EQ(parts.quadratic[k].row, wanted[k].row);
        EXPECT_EQ(parts.quadratic[k].column, wanted[k].column);
        EXPECT_DOUBLE_EQ(parts.quadratic[k].coefficient, wanted[k].coefficient);
    }
}

inline void expect_whole(const Parts &parts, Offset node)
{
    EXPECT_EQ(parts.remainder, node);
    EXPECT_DOUBLE_EQ(parts.constant, 0.0);
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_TRUE(parts.quadratic.empty());
}

inline void expect_term(Graph &graph, Offset node, const QuadraticTerm &wanted)
{
    const Offset size = graph.size();
    const Parts parts = parts_of(graph, node);
    expect_quadratic(parts, {wanted});
    EXPECT_DOUBLE_EQ(parts.constant, 0.0);
    EXPECT_TRUE(parts.linear.empty());
    EXPECT_EQ(parts.remainder, kNoRemainder);
    EXPECT_EQ(graph.size(), size);
}

}

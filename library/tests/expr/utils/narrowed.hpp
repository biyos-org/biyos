#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <gtest/gtest.h>

#include <span>
#include <string>
#include <vector>

namespace biyos::test
{

struct Bracket
{
    Operator op;
    Real x;
    Real lower;
    Real exponent = 1.0;
};

std::string name_of(Operator op);
std::vector<Interval> narrowed(const Graph &graph,
                               std::vector<Interval> nodes,
                               const Tolerances &tolerances);
std::vector<Interval> narrowed_children(const Graph &graph,
                                        Interval node,
                                        const std::vector<Interval> &children,
                                        const Tolerances &tolerances);
std::vector<Interval> narrowed_children(Operator op,
                                        Interval node,
                                        const std::vector<Interval> &children);
Interval narrowed_child(Operator op, Interval node, Interval child, Real exponent = 1.0);
void expect_held(std::span<const Bracket> brackets);
testing::AssertionResult fits(Interval found, Real lower, Real upper);

}

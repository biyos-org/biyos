#include "bound.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "ipm/form/problem.hpp"
#include "refusal.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <span>
#include <string>

namespace
{

using biyos::ErrorKind;
using biyos::Real;
using biyos::ipm::Bounds;
using biyos::solver::nlp::Bound;
using biyos::test::failure;
using biyos::test::Harness;
using biyos::test::kPrices;
using biyos::test::kVertex;
using biyos::test::lp;

class NodeTest : public ::testing::Test
{
  protected:
    void expect_refused(const Bound::Node &node, const std::string &message)
    {
        Bound bound = harness.bound(harness.proved());
        const auto estimate = [&] { static_cast<void>(bound.estimate(node, harness.timing)); };
        const auto infeasible = [&] { static_cast<void>(bound.infeasible(node, harness.timing)); };
        EXPECT_EQ(failure(estimate, ErrorKind::Internal), message);
        EXPECT_EQ(failure(infeasible, ErrorKind::Internal), message);
    }

    Harness harness{lp()};
    Bounds box = harness.problem.variable_bounds();
};

TEST_F(NodeTest, Box)
{
    const std::string message = "internal error: bound: box of length 1 where 2 are needed";
    const Bounds below{.lower = box.lower.first(1), .upper = box.upper, .own = box.own};
    const Bounds above{.lower = box.lower, .upper = box.upper.first(1), .own = box.own};
    const Bounds loose{.lower = box.lower, .upper = box.upper, .own = box.own.first(1)};
    expect_refused({.box = below, .x = kVertex, .rows = kPrices}, message);
    expect_refused({.box = above, .x = kVertex, .rows = kPrices}, message);
    expect_refused({.box = loose, .x = kVertex, .rows = kPrices}, message);
}

TEST_F(NodeTest, Point)
{
    expect_refused({.box = box, .x = std::span(kVertex).first(1), .rows = kPrices},
                   "internal error: bound: point of length 1 where 2 are needed");
}

TEST_F(NodeTest, Multipliers)
{
    expect_refused({.box = box, .x = kVertex, .rows = std::span(kPrices).first(1)},
                   "internal error: bound: multipliers of length 1 where 2 are needed");
}

TEST_F(NodeTest, Proofs)
{
    static_cast<void>(harness.proved());
    const auto build = [&]
    {
        static_cast<void>(
            harness.bound({.objective = true, .rows = std::span(harness.sides).first(1)}));
    };
    EXPECT_EQ(failure(build, ErrorKind::Internal),
              "internal error: bound: proofs of length 1 where 2 are needed");
}

}

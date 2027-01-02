#include "linalg/quotient/estimates.hpp"

#include "core/numbers.hpp"
#include "linalg/quotient/graph.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Index;
using biyos::linalg::quotient::Estimates;
using biyos::linalg::quotient::kNone;

constexpr Index kNode = 1;

Estimates started(Index degree)
{
    Estimates estimates;
    estimates.prepare(3);
    estimates.start(kNode, degree);
    return estimates;
}

}

TEST(EstimateTest, Start)
{
    const Estimates estimates = started(4);
    EXPECT_EQ(estimates.least(kNode), 4);
    EXPECT_EQ(estimates.most(kNode), 4);
    EXPECT_EQ(estimates.pending(kNode), kNone);
    EXPECT_FALSE(estimates.ragged(kNode));
    EXPECT_FALSE(estimates.covered(kNode));
}

TEST(EstimateTest, Touch)
{
    Estimates estimates = started(6);
    estimates.touch(kNode, {.element = 0, .pivots = 2, .beside = 3, .most = 20});
    EXPECT_EQ(estimates.least(kNode), 4);
    EXPECT_EQ(estimates.most(kNode), 9);
    EXPECT_EQ(estimates.pending(kNode), 0);
    EXPECT_TRUE(estimates.covered(kNode));
    estimates.touch(kNode, {.element = 2, .pivots = 1, .beside = 5, .most = 12});
    EXPECT_EQ(estimates.least(kNode), 5);
    EXPECT_EQ(estimates.most(kNode), 12);
    EXPECT_EQ(estimates.pending(kNode), 2);
    EXPECT_TRUE(estimates.waits(kNode, 2));
    EXPECT_FALSE(estimates.waits(kNode, 0));
}

TEST(EstimateTest, Key)
{
    Estimates estimates = started(6);
    EXPECT_EQ(estimates.key(kNode), 6);
    estimates.touch(kNode, {.element = 0, .pivots = 2, .beside = 3, .most = 20});
    EXPECT_EQ(estimates.key(kNode), 4);
    estimates.release(kNode);
    EXPECT_EQ(estimates.key(kNode), 9);
}

TEST(EstimateTest, Ragged)
{
    Estimates estimates = started(6);
    estimates.touch(kNode, {.element = 0, .pivots = 1, .beside = 1, .most = 20});
    EXPECT_FALSE(estimates.ragged(kNode));
    estimates.touch(kNode, {.element = 2, .pivots = 1, .beside = 1, .most = 20});
    EXPECT_TRUE(estimates.ragged(kNode));
    estimates.read(kNode);
    EXPECT_FALSE(estimates.ragged(kNode));
    EXPECT_EQ(estimates.pending(kNode), 2);
    estimates.release(kNode);
    EXPECT_EQ(estimates.pending(kNode), kNone);
    estimates.touch(kNode, {.element = 0, .pivots = 1, .beside = 1, .most = 20});
    EXPECT_FALSE(estimates.ragged(kNode));
}

TEST(EstimateTest, Narrow)
{
    Estimates estimates = started(6);
    estimates.touch(kNode, {.element = 0, .pivots = 1, .beside = 4, .most = 20});
    estimates.narrow(kNode, 7, 8);
    EXPECT_EQ(estimates.least(kNode), 7);
    EXPECT_EQ(estimates.most(kNode), 8);
    estimates.narrow(kNode, 6, 9);
    EXPECT_EQ(estimates.least(kNode), 7);
    EXPECT_EQ(estimates.most(kNode), 8);
}

TEST(EstimateTest, Lower)
{
    Estimates estimates = started(6);
    estimates.touch(kNode, {.element = 0, .pivots = 1, .beside = 4, .most = 20});
    estimates.lower(kNode, 2);
    EXPECT_EQ(estimates.least(kNode), 3);
    EXPECT_EQ(estimates.most(kNode), 8);
}

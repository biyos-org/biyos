#include "builders.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/timer.hpp"
#include "fixture.hpp"
#include "model/compare/compare.hpp"
#include "model/model.hpp"
#include "relax/extended/layout.hpp"
#include "relax/extended/relaxation.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using biyos::difference;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::TimingTree;
using biyos::relax::block_of;
using biyos::relax::Relaxation;
using biyos::relax::relaxation_of;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_row;
using biyos::test::kCross;
using biyos::test::plane;
using biyos::test::product;
using biyos::test::shifted;
using biyos::test::SolverFixture;

constexpr const char *kPastTwo =
    "function 0: the relaxation cannot hold an expression past degree two";

class RelaxationTest : public SolverFixture
{
  protected:
    Relaxation relaxed(const Model &user)
    {
        return relaxation_of(user, env_->registry(), lookup_, timing());
    }

    std::int64_t entered(std::string_view name)
    {
        std::int64_t count = 0;
        for (const TimingTree::Node &node : tree_.nodes())
        {
            count += node.name == name ? node.count : 0;
        }
        return count;
    }
};

Model crossed()
{
    Model user = plane();
    add_row(user, add_function(user, {}, kCross), 0.5, 0.5);
    return user;
}

Model cubic()
{
    Model user = plane();
    const Offset x = shifted(user, 0);
    add_row(user, add_expression(user, product(user, {x, x, x}), kCross), -kInfinity, 1.0);
    return user;
}

}

TEST_F(RelaxationTest, Timers)
{
    const std::array<Real, 2> lower{0.0, 0.0};
    const std::array<Real, 2> upper{1.0, 1.0};
    Relaxation relaxation = relaxed(crossed());
    EXPECT_EQ(entered("build"), 1);
    EXPECT_EQ(entered("update"), 0);
    relaxation.update(lower, upper, timing());
    relaxation.update(lower, upper, timing());
    EXPECT_EQ(entered("build"), 1);
    EXPECT_EQ(entered("update"), 2);
}

TEST_F(RelaxationTest, UserBounds)
{
    const Model user = crossed();
    Relaxation relaxation = relaxed(user);
    const Model first = relaxation.model();
    EXPECT_EQ(first.variable(2).lower, -1.0);
    EXPECT_EQ(first.variable(2).upper, 1.0);
    relaxation.update(std::array{-1.0, -1.0}, std::array{1.0, 1.0}, timing());
    EXPECT_EQ(difference(relaxation.model(), first), "");
}

TEST_F(RelaxationTest, Moved)
{
    Relaxation source = relaxed(crossed());
    Relaxation relaxation = std::move(source);
    relaxation.update(std::array{0.0, 0.0}, std::array{1.0, 1.0}, timing());
    EXPECT_EQ(relaxation.model().variable(2).lower, 0.0);
    const Index row = block_of(relaxation.layout().products.front()).below[0];
    EXPECT_EQ(relaxation.model().constraint(row).lower, 0.0);
}

TEST_F(RelaxationTest, Refused)
{
    const Model user = cubic();
    try
    {
        relaxed(user);
        FAIL();
    }
    catch (const Error &error)
    {
        EXPECT_EQ(error.kind(), ErrorKind::Unsupported);
        EXPECT_EQ(error.object() + ": " + error.message(), kPastTwo);
    }
    EXPECT_EQ(difference(user, cubic()), "");
}

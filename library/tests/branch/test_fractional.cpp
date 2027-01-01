#include "branch/rule.hpp"
#include "core/bricks/registry.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "model/kinds.hpp"
#include "model/model.hpp"
#include "solver/bricks.hpp"
#include "tree/domain.hpp"
#include "tree/store.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace
{

using biyos::Band;
using biyos::Env;
using biyos::hull;
using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::Variable;
using biyos::VariableKind;
using biyos::branch::BranchingRule;
using biyos::branch::Split;
using biyos::branch::Subject;
using biyos::test::failure;
using biyos::tree::Box;
using biyos::tree::Branch;
using biyos::tree::Change;
using biyos::tree::Node;
using biyos::tree::Side;
using biyos::tree::State;

using Point = std::optional<std::span<const Real>>;

constexpr Real kDense = 36028797018963968.0;
constexpr Node kNode{.id = 7,
                     .bound = 1.5,
                     .proven = 1.5,
                     .estimate = 2.5,
                     .parent = 3,
                     .depth = 4,
                     .start = 0,
                     .count = 0,
                     .live = 0,
                     .state = State::Open};

Variable integer(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Integer, .lower = lower, .upper = upper};
}

Variable binary() noexcept
{
    return {.kind = VariableKind::Binary, .lower = 0.0, .upper = 1.0};
}

Variable continuous(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Continuous, .lower = lower, .upper = upper};
}

bool same(const Change &change, const Change &expected) noexcept
{
    return change.column == expected.column && change.side == expected.side &&
           identical(change.value, expected.value);
}

class BranchTest : public testing::Test
{
  protected:
    BranchTest() : tolerances_(Lookup(env_.options()))
    {
        biyos::solver::add_bricks(env_.registry(), env_.pool());
        rule_ = env_.registry().select<BranchingRule>(Lookup(env_.options()));
    }

    void add(std::span<const Variable> variables)
    {
        model_.add_variables(variables);
        for (const Variable &variable : variables)
        {
            lower_.push_back(variable.lower);
            upper_.push_back(variable.upper);
        }
    }

    Split split(Point point)
    {
        const Box box(lower_, upper_);
        return split(box, point);
    }

    Split split(const Box &box, Point point)
    {
        const Subject subject{.node = kNode,
                              .box = box,
                              .point = point,
                              .model = model_,
                              .tolerances = tolerances_};
        return rule_->split(subject, Timing{env_.stream(), timing_});
    }

    void expect_halves(Split split,
                       Index column,
                       Real below,
                       Real above,
                       Side first = Side::Upper) const
    {
        ASSERT_EQ(split.size(), 2U);
        const Change down{.column = column, .side = Side::Upper, .value = below};
        const Change up{.column = column, .side = Side::Lower, .value = above};
        const std::array expected =
            first == Side::Upper ? std::array{down, up} : std::array{up, down};
        for (std::size_t child = 0; child < split.size(); ++child)
        {
            const Branch &branch = split[child];
            ASSERT_EQ(branch.changes.size(), 1U);
            EXPECT_TRUE(same(branch.changes[0], expected[child]));
            EXPECT_TRUE(identical(branch.estimate, kNode.estimate));
        }
    }

    bool hulls(std::span<const Change> changes) const
    {
        Box box(lower_, upper_);
        box.check(changes);
        box.reserve(changes.size());
        box.apply(changes);
        for (Index column = 0; column < model_.n_variables(); ++column)
        {
            const std::size_t at = static_cast<std::size_t>(column);
            const Real lower = box.lower()[at];
            const Real upper = box.upper()[at];
            const auto rounded =
                hull(model_.variable(column).kind, lower, upper, Band{}, tolerances_);
            if (!rounded || !identical(rounded->lower, lower) || !identical(rounded->upper, upper))
            {
                return false;
            }
        }
        return true;
    }

    Env env_;
    Tolerances tolerances_;
    std::unique_ptr<BranchingRule> rule_;
    Model model_;
    std::vector<Real> lower_;
    std::vector<Real> upper_;
    TimingTree timing_;
};

}

TEST_F(BranchTest, MostFractional)
{
    const std::array variables{integer(0.0, 10.0),
                               integer(0.0, 10.0),
                               integer(0.0, 10.0),
                               integer(0.0, 10.0)};
    add(variables);
    const std::array point{1.1, 2.6, 3.45, 4.0};
    expect_halves(split(point), 2, 3.0, 4.0);
}

TEST_F(BranchTest, Ties)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0), integer(0.0, 10.0)};
    add(variables);
    const std::array point{0.2, 1.5, 2.5};
    expect_halves(split(point), 1, 1.0, 2.0);
}

TEST_F(BranchTest, Nearest)
{
    const std::array variables{integer(0.0, 10.0)};
    add(variables);
    const std::array lower{2.4};
    expect_halves(split(lower), 0, 2.0, 3.0, Side::Upper);
    const std::array upper{2.6};
    expect_halves(split(upper), 0, 2.0, 3.0, Side::Lower);
    const std::array middle{2.5};
    expect_halves(split(middle), 0, 2.0, 3.0, Side::Upper);
}

TEST_F(BranchTest, Integral)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0), binary()};
    add(variables);
    const std::array point{1.0, 2.0 + 1e-7, 1.0};
    expect_halves(split(point), 1, 2.0, 3.0);
}

TEST_F(BranchTest, Fixed)
{
    const std::array variables{integer(2.0, 2.0), integer(-1.0, -1.0), continuous(0.0, 1.0)};
    add(variables);
    const std::array point{2.0, -1.0, 0.5};
    EXPECT_TRUE(split(point).empty());
}

TEST_F(BranchTest, Clamped)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0)};
    add(variables);
    const std::array point{-0.3, 10.4};
    expect_halves(split(point), 0, 0.0, 1.0);
}

TEST_F(BranchTest, Side)
{
    const std::array variables{integer(0.0, 10.0)};
    add(variables);
    const std::array point{10.0};
    expect_halves(split(point), 0, 9.0, 10.0, Side::Lower);
}

TEST_F(BranchTest, DenseSide)
{
    const std::array variables{integer(kDense, kDense + 8.0)};
    add(variables);
    const std::array point{kDense + 8.0};
    const Split children = split(point);
    expect_halves(children, 0, kDense, kDense + 8.0, Side::Lower);
    for (const Branch &branch : children)
    {
        EXPECT_TRUE(hulls(branch.changes));
    }
}

TEST_F(BranchTest, Hulls)
{
    const std::array variables{binary(), integer(-3.0, 8.0), integer(0.0, kInfinity)};
    add(variables);
    const std::array point{0.7, -1.5, 0.9};
    const Split children = split(point);
    expect_halves(children, 1, -2.0, -1.0);
    for (const Branch &branch : children)
    {
        EXPECT_TRUE(hulls(branch.changes));
    }
}

TEST_F(BranchTest, Widest)
{
    const std::array variables{integer(0.0, 4.0),
                               integer(-3.0, 10.0),
                               integer(0.0, kInfinity),
                               continuous(-100.0, 100.0),
                               binary()};
    add(variables);
    const Split children = split(std::nullopt);
    expect_halves(children, 1, 3.0, 4.0);
    for (const Branch &branch : children)
    {
        EXPECT_TRUE(hulls(branch.changes));
    }
}

TEST_F(BranchTest, WidestEven)
{
    const std::array variables{integer(0.0, 4.0), binary()};
    add(variables);
    expect_halves(split(std::nullopt), 0, 2.0, 3.0);
}

TEST_F(BranchTest, WidestTies)
{
    const std::array variables{binary(), integer(0.0, 4.0), integer(2.0, 6.0)};
    add(variables);
    expect_halves(split(std::nullopt), 1, 2.0, 3.0);
}

TEST_F(BranchTest, WidestDense)
{
    const std::array variables{binary(), integer(0.0, kDense)};
    add(variables);
    const Split children = split(std::nullopt);
    expect_halves(children, 1, kDense / 2.0, kDense / 2.0 + 4.0);
    for (const Branch &branch : children)
    {
        EXPECT_TRUE(hulls(branch.changes));
    }
}

TEST_F(BranchTest, Infinite)
{
    const std::array variables{integer(0.0, kInfinity),
                               integer(-kInfinity, 3.0),
                               continuous(0.0, 1.0),
                               integer(2.0, 2.0)};
    add(variables);
    EXPECT_TRUE(split(std::nullopt).empty());
}

TEST_F(BranchTest, Continuous)
{
    const std::array variables{continuous(0.0, 1.0), integer(0.0, 10.0)};
    add(variables);
    const std::array point{0.5, 4.1};
    expect_halves(split(point), 1, 4.0, 5.0);
    const std::array integral{0.5, 4.0};
    expect_halves(split(integral), 1, 4.0, 5.0);
}

TEST_F(BranchTest, Narrowed)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0)};
    add(variables);
    Box box(lower_, upper_);
    const std::array changes{Change{.column = 1, .side = Side::Upper, .value = 2.0}};
    box.check(changes);
    box.reserve(changes.size());
    box.apply(changes);
    expect_halves(split(box, std::nullopt), 0, 5.0, 6.0);
}

TEST_F(BranchTest, Timed)
{
    const std::array variables{integer(0.0, 10.0)};
    add(variables);
    const std::array point{0.5};
    static_cast<void>(split(point));
    const auto nodes = timing_.nodes();
    ASSERT_FALSE(nodes.empty());
    EXPECT_EQ(nodes.back().name, "split");
    EXPECT_EQ(nodes.back().count, 1);
}

TEST_F(BranchTest, Mismatch)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0)};
    add(variables);
    const std::array point{0.5};
    EXPECT_EQ(failure([&] { static_cast<void>(split(point)); }),
              "internal error: branching rule: point of length 1 for 2 columns");
    const std::array bounds{0.0};
    const Box box(bounds, bounds);
    EXPECT_EQ(failure([&] { static_cast<void>(split(box, std::nullopt)); }),
              "internal error: branching rule: box of length 1 for 2 columns");
}

TEST_F(BranchTest, NonFinite)
{
    const std::array variables{integer(0.0, 10.0), integer(0.0, 10.0)};
    add(variables);
    for (const Real value : {std::numeric_limits<Real>::quiet_NaN(), kInfinity})
    {
        const std::array point{2.5, value};
        EXPECT_EQ(failure([&] { static_cast<void>(split(point)); }),
                  "internal error: branching rule: point not finite at column 1");
    }
}

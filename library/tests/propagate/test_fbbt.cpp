#include "biyos/biyos.h"
#include "core/env/error.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "fixture.hpp"
#include "model/model.hpp"
#include "propagate/fbbt.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string_view>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Family;
using biyos::Index;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Model;
using biyos::Offset;
using biyos::Real;
using biyos::Variable;
using biyos::VariableKind;
using biyos::propagate::Tightening;
using biyos::test::add_expression;
using biyos::test::add_function;
using biyos::test::add_row;
using biyos::test::Box;
using biyos::test::box_of;
using biyos::test::continuous;
using biyos::test::FbbtTest;
using biyos::test::field_of;
using biyos::test::integer;
using biyos::test::Quadratic;

constexpr Real kNear = 1e-5;
constexpr Real kInside = 0.9;
constexpr Real kCoarse = 1e16;
constexpr int kPasses = 8;
constexpr Real kNaN = std::numeric_limits<Real>::quiet_NaN();

Index sum_of(Model &model, Real x, Real y)
{
    return add_function(model,
                        0.0,
                        {{.variable = 0, .coefficient = x}, {.variable = 1, .coefficient = y}},
                        {});
}

Model pair(const Variable &x, const Variable &y)
{
    Model model;
    model.add_variables(std::array{x, y});
    return model;
}

Model halving()
{
    Model model = pair(continuous(-1.0, 1.0), continuous(-1.0, 1.0));
    add_row(model, sum_of(model, 1.0, -1.0), 0.0, 0.0);
    add_row(model, sum_of(model, 1.0, -2.0), 0.0, 0.0);
    return model;
}

Model chain()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0),
                                   continuous(-kInfinity, kInfinity),
                                   continuous(-kInfinity, kInfinity)});
    for (Index j = 0; j < 2; ++j)
    {
        const Index row = add_function(
            model,
            0.0,
            {{.variable = j, .coefficient = -1.0}, {.variable = j + 1, .coefficient = 1.0}},
            {});
        add_row(model, row, 1.0, 1.0);
    }
    return model;
}

Model single(const Variable &x, Real lower, Real upper)
{
    Model model;
    model.add_variables(std::array{x});
    add_row(model,
            add_function(model, 0.0, {{.variable = 0, .coefficient = 1.0}}, {}),
            lower,
            upper);
    return model;
}

void name(Model &model, Family family, Index index, std::string_view name)
{
    model.set_names(family, std::array{index}, std::array{name});
}

Quadratic square_of(Index column)
{
    return {{.row = column, .column = column, .coefficient = 1.0}};
}

Model unary(int op, Real lower, Real upper, Real side_lower, Real side_upper)
{
    Model model;
    model.add_variables(std::array{continuous(lower, upper)});
    const std::array x{model.add_variable_node(0)};
    add_row(model, add_expression(model, model.add_node(op, x, {}), {}), side_lower, side_upper);
    return model;
}

bool within(Real value, Real lower, Real upper)
{
    return lower - kNear <= value && value <= upper + kNear;
}

class IntegerTest : public FbbtTest
{
  protected:
    Real raised_to(Real side)
    {
        const Model model = single(integer(0.0, 10.0), side, kInfinity);
        Box box = box_of(model);
        EXPECT_FALSE(tighten(model, box).empty);
        EXPECT_EQ(box.upper[0], 10.0);
        return box.lower[0];
    }
};

TEST_F(FbbtTest, Halving)
{
    const Model model = halving();
    for (int passes = 1; passes <= kPasses; ++passes)
    {
        set_passes(passes);
        Box box = box_of(model);
        const Tightening result = tighten(model, box);
        EXPECT_FALSE(result.empty);
        EXPECT_EQ(result.passes, passes);
        const Real half = std::ldexp(1.0, 1 - passes);
        EXPECT_NEAR(box.upper[0], half, kNear) << passes;
        EXPECT_NEAR(box.lower[0], -half, kNear) << passes;
        EXPECT_NEAR(box.upper[1], half / 2, kNear) << passes;
        EXPECT_NEAR(box.lower[1], -half / 2, kNear) << passes;
    }
}

TEST_F(FbbtTest, Cap)
{
    const Model model = halving();
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, kPasses);
    ASSERT_EQ(iterations_.size(), static_cast<std::size_t>(kPasses));
    EXPECT_EQ(field_of(iterations_.back(), "pass"), "8");
    EXPECT_NE(field_of(iterations_.back(), "moved"), "0");
    EXPECT_LE(box.lower[0], 0.0);
    EXPECT_GE(box.upper[0], 0.0);
}

TEST_F(FbbtTest, Stopped)
{
    const Model model = halving();
    set_passes(1);
    Box once = box_of(model);
    tighten(model, once);
    set_passes(kPasses);
    const Deadline deadline(Lookup(env_.options()), env_.clock(), env_.interrupt());
    const auto stop = [this](const Event &) { env_.interrupt().request(); };
    env_.events().add_hook(EventKind::Iteration, EventLevel::Info, stop);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box, &deadline).passes, 1);
    EXPECT_EQ(box.lower, once.lower);
    EXPECT_EQ(box.upper, once.upper);
    EXPECT_EQ(tighten(model, box, &deadline).passes, 0);
    EXPECT_EQ(box.lower, once.lower);
    EXPECT_EQ(box.upper, once.upper);
}

TEST_F(FbbtTest, Chain)
{
    const Model model = chain();
    Box box = box_of(model);
    const Tightening result = tighten(model, box);
    EXPECT_FALSE(result.empty);
    EXPECT_EQ(result.passes, 2);
    EXPECT_NEAR(box.lower[1], 1.0, kNear);
    EXPECT_NEAR(box.upper[1], 2.0, kNear);
    EXPECT_NEAR(box.lower[2], 2.0, kNear);
    EXPECT_NEAR(box.upper[2], 3.0, kNear);
    ASSERT_EQ(iterations_.size(), 2U);
    EXPECT_EQ(iterations_[0].module, "propagate");
    EXPECT_EQ(field_of(iterations_[0], "pass"), "1");
    EXPECT_EQ(field_of(iterations_[0], "moved"), "4");
    EXPECT_EQ(field_of(iterations_[0], "rows"), "2");
    EXPECT_EQ(field_of(iterations_[1], "moved"), "0");
    EXPECT_TRUE(messages_.empty());
}

TEST_F(FbbtTest, Timed)
{
    const Model model = chain();
    Box box = box_of(model);
    tighten(model, box);
    const auto named = [](const biyos::TimingTree::Node &node) { return node.name == "fbbt"; };
    EXPECT_TRUE(std::ranges::any_of(tree_.nodes(), named));
}

TEST_F(FbbtTest, Infeasible)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    add_row(model, sum_of(model, 1.0, 1.0), 3.0, kInfinity);
    Box box = box_of(model);
    const Tightening result = tighten(model, box);
    EXPECT_TRUE(result.empty);
    EXPECT_EQ(result.passes, 1);
    EXPECT_EQ(box.upper, (std::vector{1.0, 1.0}));
    ASSERT_EQ(messages_.size(), 1U);
    EXPECT_EQ(messages_[0].module, "propagate");
    EXPECT_EQ(messages_[0].text, "constraint 0 proves the box empty");
    EXPECT_EQ(field_of(messages_[0], "family"), "constraint");
    EXPECT_EQ(field_of(messages_[0], "index"), "0");
}

TEST_F(FbbtTest, KeptBox)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    add_row(model, sum_of(model, 1.0, 1.0), 1.0, kInfinity);
    add_row(model, sum_of(model, 1.0, 0.0), -kInfinity, 0.25);
    add_row(model, sum_of(model, 0.0, 1.0), -kInfinity, 0.25);
    Box box = box_of(model);
    const Tightening result = tighten(model, box);
    EXPECT_TRUE(result.empty);
    EXPECT_EQ(result.passes, 2);
    EXPECT_EQ(field_of(iterations_.at(0), "moved"), "2");
    EXPECT_EQ(box.lower, (std::vector{0.0, 0.0}));
    EXPECT_EQ(box.upper, (std::vector{1.0, 1.0}));
}

TEST_F(FbbtTest, Crossing)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    add_row(model, sum_of(model, 1.0, 1.0), 2.0000039, kInfinity);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    for (std::size_t j = 0; j < 2; ++j)
    {
        EXPECT_EQ(box.upper[j], 1.0);
        EXPECT_GT(box.lower[j], 1.0);
        EXPECT_TRUE(tolerances().satisfies_upper(box.lower[j], 1.0));
    }
}

TEST_F(FbbtTest, RoundedTotal)
{
    Model model;
    model.add_variables(std::vector<Variable>(3, continuous(0.0, 0.1)));
    const Index row = add_function(model,
                                   kCoarse,
                                   {{.variable = 0, .coefficient = 1.0},
                                    {.variable = 1, .coefficient = 1.0},
                                    {.variable = 2, .coefficient = 1.0}},
                                   {});
    add_row(model, row, kCoarse + 6.0, kInfinity);
    model.set_tolerances(Family::Constraint,
                         std::array<Index, 1>{0},
                         std::array{0.0},
                         std::array{0.0});
    Box box = box_of(model);
    EXPECT_TRUE(tighten(model, box).empty);
    ASSERT_EQ(messages_.size(), 1U);
    EXPECT_EQ(messages_[0].text, "constraint 0 proves the box empty");
}

TEST_F(FbbtTest, CrossedColumn)
{
    const Model model = single(continuous(0.0, 1.0), 0.0, 1.0);
    Box box{.lower = {2.0}, .upper = {1.0}};
    const Tightening result = tighten(model, box);
    EXPECT_TRUE(result.empty);
    EXPECT_EQ(result.passes, 0);
    EXPECT_EQ(messages_.at(0).text, "variable 0 proves the box empty");
    EXPECT_EQ(field_of(messages_.at(0), "family"), "variable");
    EXPECT_TRUE(iterations_.empty());
}

TEST_F(FbbtTest, NamedRow)
{
    Model model = single(continuous(0.0, 1.0), 0.0, 1.0);
    add_row(model, 0, 2.0, 3.0);
    name(model, Family::Constraint, 1, "demand");
    Box box = box_of(model);
    EXPECT_TRUE(tighten(model, box).empty);
    ASSERT_EQ(messages_.size(), 1U);
    EXPECT_EQ(messages_[0].text, "constraint 'demand' proves the box empty");
    EXPECT_EQ(field_of(messages_[0], "family"), "constraint");
    EXPECT_EQ(field_of(messages_[0], "index"), "1");
}

TEST_F(FbbtTest, NamedColumn)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    name(model, Family::Variable, 1, "stock");
    Box box{.lower = {0.0, 2.0}, .upper = {1.0, 1.0}};
    EXPECT_TRUE(tighten(model, box).empty);
    ASSERT_EQ(messages_.size(), 1U);
    EXPECT_EQ(messages_[0].text, "variable 'stock' proves the box empty");
    EXPECT_EQ(field_of(messages_[0], "family"), "variable");
    EXPECT_EQ(field_of(messages_[0], "index"), "1");
}

TEST_F(FbbtTest, CrossedRow)
{
    const Model model = single(continuous(0.0, 1.0), 2.0, 1.0);
    Box box = box_of(model);
    const Tightening result = tighten(model, box);
    EXPECT_TRUE(result.empty);
    EXPECT_EQ(result.passes, 0);
}

TEST_F(IntegerTest, Side)
{
    const Real inttol = biyos::Lookup(env_.options()).get_double(biyos::Option::IntTol);
    const Real allowance = tolerances().allowance(2.0, {});
    ASSERT_LT(allowance, inttol / 2);
    EXPECT_EQ(raised_to(2.0 + allowance / 2), 2.0);
    EXPECT_EQ(raised_to(2.0 + inttol / 2), 3.0);
    EXPECT_EQ(raised_to(2.5), 3.0);
}

TEST_F(IntegerTest, NearBound)
{
    const Real half = tolerances().allowance(2.0, {}) / 2;
    for (const Real shift : {half, -half})
    {
        const Model model = single(integer(2.0 + shift, 5.0 - shift), -kInfinity, kInfinity);
        Box box = box_of(model);
        EXPECT_EQ(tighten(model, box).passes, 1);
        EXPECT_EQ(box.lower[0], 2.0 + shift);
        EXPECT_EQ(box.upper[0], 5.0 - shift);
    }
}

TEST_F(IntegerTest, GivenEnds)
{
    const Real gap = Lookup(env_.options()).get_double(biyos::Option::IntTol) / 2;
    ASSERT_LT(tolerances().allowance(3.0, {}), gap);
    const Model model = single(integer(2.0 - gap, 3.0 + gap), 2.0, 3.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_EQ(field_of(iterations_.at(0), "moved"), "2");
    EXPECT_EQ(box.lower[0], 2.0);
    EXPECT_EQ(box.upper[0], 3.0);
}

TEST_F(IntegerTest, FractionalBounds)
{
    const Model model = single(integer(0.5, 3.7), -kInfinity, kInfinity);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, 2);
    EXPECT_DOUBLE_EQ(box.lower[0], 1.0);
    EXPECT_DOUBLE_EQ(box.upper[0], 3.0);
}

TEST_F(IntegerTest, NegativeZero)
{
    const Model model = single(integer(-5.0, 5.0), -0.5, 0.5);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_EQ(box.lower[0], 0.0);
    EXPECT_FALSE(std::signbit(box.lower[0]));
    EXPECT_EQ(box.upper[0], 0.0);
    EXPECT_FALSE(std::signbit(box.upper[0]));
}

TEST_F(IntegerTest, FirstPass)
{
    Model model = pair(integer(0.5, 3.7), continuous(0.0, 10.0));
    add_row(model, sum_of(model, -1.0, 1.0), 0.0, 0.0);
    set_passes(1);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_NEAR(box.lower[1], 1.0, kNear);
    EXPECT_NEAR(box.upper[1], 3.0, kNear);
}

TEST_F(IntegerTest, NoInteger)
{
    const Model model = single(integer(0.3, 0.6), -kInfinity, kInfinity);
    Box box = box_of(model);
    const Tightening result = tighten(model, box);
    EXPECT_TRUE(result.empty);
    EXPECT_EQ(result.passes, 0);
    EXPECT_TRUE(iterations_.empty());
}

TEST_F(FbbtTest, FreeRow)
{
    Model model = pair(continuous(-kInfinity, kInfinity), continuous(0.0, 1.0));
    add_row(model, sum_of(model, 1.0, 1.0), -kInfinity, kInfinity);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, 1);
    EXPECT_EQ(field_of(iterations_.at(0), "rows"), "0");
    EXPECT_EQ(box.lower[0], -kInfinity);
}

TEST_F(FbbtTest, FreeLogarithm)
{
    const Model model = unary(BIYOS_OP_LOG, -2.0, -1.0, -kInfinity, kInfinity);
    Box box = box_of(model);
    const Tightening tightening = tighten(model, box);
    EXPECT_FALSE(tightening.empty);
    EXPECT_EQ(tightening.passes, 1);
    EXPECT_EQ(box.lower[0], -2.0);
    EXPECT_EQ(box.upper[0], -1.0);
}

TEST_F(FbbtTest, TwoUnbounded)
{
    Model model = pair(continuous(-kInfinity, kInfinity), continuous(-kInfinity, kInfinity));
    add_row(model, sum_of(model, 1.0, 1.0), -kInfinity, 1.0);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, 1);
    EXPECT_EQ(box.upper[0], kInfinity);
    EXPECT_EQ(box.upper[1], kInfinity);
}

TEST_F(FbbtTest, OneUnbounded)
{
    Model model = pair(continuous(0.0, 1.0), continuous(-kInfinity, kInfinity));
    add_row(model, sum_of(model, 1.0, 1.0), 1.0, 1.0);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_NEAR(box.lower[1], 0.0, kNear);
    EXPECT_NEAR(box.upper[1], 1.0, kNear);
}

TEST_F(FbbtTest, EmptyRow)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    add_row(model, add_function(model, 0.0, {}, {}), -1.0, 1.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    add_row(model, add_function(model, 0.0, {}, {}), 1.0, 2.0);
    box = box_of(model);
    EXPECT_TRUE(tighten(model, box).empty);
}

TEST_F(FbbtTest, IdleRows)
{
    Model model = pair(continuous(0.0, 1.0), continuous(0.0, 1.0));
    add_row(model, sum_of(model, 1.0, 1.0), -0.5, 1.5);
    add_row(model, sum_of(model, 1.0, -1.0), 0.25, kInfinity);
    add_row(model, sum_of(model, -1.0, 1.0), -2.0, kInfinity);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, 2);
    EXPECT_NEAR(box.lower[0], 0.25, kNear);
    EXPECT_NEAR(box.upper[1], 0.75, kNear);
    EXPECT_EQ(field_of(iterations_.at(0), "moved"), "2");
    EXPECT_EQ(field_of(iterations_.at(0), "rows"), "1");
}

TEST_F(FbbtTest, Constant)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0)});
    const Index row = add_function(model, 1.0, {{.variable = 0, .coefficient = 1.0}}, {});
    add_row(model, row, -kInfinity, 1.5);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_NEAR(box.upper[0], 0.5, kNear);
}

TEST_F(FbbtTest, EmptiedColumn)
{
    const Variable free = continuous(-kInfinity, kInfinity);
    Model model;
    model.add_variables(std::array{continuous(0.0, 2.0), free, free});
    const Index parabola = add_function(model,
                                        0.0,
                                        {{.variable = 0, .coefficient = 1.0}},
                                        {{.row = 0, .column = 0, .coefficient = -1.0}});
    const Index plane = add_function(model,
                                     0.0,
                                     {{.variable = 0, .coefficient = 1.0},
                                      {.variable = 1, .coefficient = 1.0},
                                      {.variable = 2, .coefficient = 1.0}},
                                     {});
    add_row(model, parabola, 1.5, 1.5);
    add_row(model, plane, -kInfinity, 1.0);
    Box box = box_of(model);
    EXPECT_TRUE(tighten(model, box).empty);
    ASSERT_EQ(messages_.size(), 1U);
    EXPECT_EQ(messages_[0].text, "constraint 1 proves the box empty");
}

TEST_F(FbbtTest, Fixed)
{
    Model model = pair(continuous(2.0, 2.0), continuous(-10.0, 10.0));
    add_row(model, sum_of(model, 1.0, 1.0), 3.0, 3.0);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_EQ(box.lower[0], 2.0);
    EXPECT_EQ(box.upper[0], 2.0);
    EXPECT_NEAR(box.lower[1], 1.0, kNear);
    EXPECT_NEAR(box.upper[1], 1.0, kNear);
}

TEST_F(FbbtTest, Twice)
{
    Model model;
    model.add_variables(std::array{continuous(-3.0, 3.0)});
    const Index row = add_function(model,
                                   0.0,
                                   {{.variable = 0, .coefficient = 1.0}},
                                   {{.row = 0, .column = 0, .coefficient = 1.0}});
    add_row(model, row, 0.0, 0.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_TRUE(within(-1.0, box.lower[0], box.upper[0]));
    EXPECT_TRUE(within(0.0, box.lower[0], box.upper[0]));
    EXPECT_LT(box.upper[0], 3.0);
}

TEST_F(FbbtTest, Square)
{
    Model model;
    model.add_variables(std::array{continuous(-10.0, 10.0)});
    add_row(model, add_function(model, 0.0, {}, square_of(0)), -kInfinity, 4.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_NEAR(box.lower[0], -2.0, kNear);
    EXPECT_NEAR(box.upper[0], 2.0, kNear);
}

TEST_F(FbbtTest, SquareSign)
{
    Model model = pair(continuous(-10.0, 10.0), continuous(-1000.0, 1000.0));
    const Index row = add_function(model, 0.0, {{.variable = 1, .coefficient = 1.0}}, square_of(0));
    add_row(model, row, -kInfinity, 4.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_NEAR(box.upper[1], 4.0, kNear);
}

TEST_F(FbbtTest, Logarithm)
{
    const Model model = unary(BIYOS_OP_LOG, -5.0, 5.0, 0.0, kInfinity);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_NEAR(box.lower[0], 1.0, kNear);
    EXPECT_LE(box.lower[0], 1.0);
}

TEST_F(FbbtTest, Root)
{
    const Model model = unary(BIYOS_OP_SQRT, -5.0, 10.0, -kInfinity, 2.0);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_NEAR(box.upper[0], 4.0, kNear);
    EXPECT_TRUE(within(0.0, box.lower[0], box.upper[0]));
}

TEST_F(FbbtTest, NegativeZero)
{
    Model model;
    model.add_variables(std::array{continuous(-5.0, 5.0)});
    const std::array x{model.add_variable_node(0)};
    const std::array negative{model.add_node(BIYOS_OP_NEG, x, {})};
    const Offset root = model.add_node(BIYOS_OP_SQRT, negative, {});
    add_row(model, add_expression(model, root, {}), -kInfinity, 2.0);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_NEAR(box.lower[0], -4.0, kNear);
    EXPECT_EQ(box.upper[0], 0.0);
    EXPECT_FALSE(std::signbit(box.upper[0]));
}

TEST_F(FbbtTest, Division)
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 2.0)});
    const Offset one = model.add_node(BIYOS_OP_CONST, {}, std::array{1.0});
    const std::array children{one, model.add_variable_node(0)};
    add_row(model,
            add_expression(model, model.add_node(BIYOS_OP_DIV, children, {}), {}),
            1.0,
            kInfinity);
    Box box = box_of(model);
    EXPECT_FALSE(tighten(model, box).empty);
    EXPECT_TRUE(within(0.5, box.lower[0], box.upper[0]));
    EXPECT_NEAR(box.upper[0], 1.0, kNear);
}

TEST_F(FbbtTest, SemiColumn)
{
    const Variable semi{.kind = VariableKind::SemiContinuous, .lower = 2.0, .upper = 5.0};
    Model model = pair(semi, continuous(-10.0, 10.0));
    add_row(model, sum_of(model, 1.0, 1.0), 0.0, 0.0);
    add_row(model, sum_of(model, 1.0, 0.0), -kInfinity, 3.0);
    Box box = box_of(model);
    tighten(model, box);
    EXPECT_EQ(box.lower[0], 2.0);
    EXPECT_EQ(box.upper[0], 5.0);
    EXPECT_NEAR(box.lower[1], -3.0, kNear);
    EXPECT_NEAR(box.upper[1], 0.0, kNear);
}

TEST_F(FbbtTest, SubAllowance)
{
    const Model model = single(continuous(0.0, 1.0), 1.5e-6, 1.0 - 1.5e-6);
    Box box = box_of(model);
    EXPECT_EQ(tighten(model, box).passes, 1);
    EXPECT_EQ(field_of(iterations_.at(0), "moved"), "0");
    EXPECT_EQ(box.lower[0], 0.0);
    EXPECT_EQ(box.upper[0], 1.0);
}

TEST_F(FbbtTest, WidenedColumns)
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0),
                                   continuous(1000.0, 1001.0),
                                   continuous(-kInfinity, kInfinity)});
    const Index row = add_function(model,
                                   0.0,
                                   {{.variable = 0, .coefficient = 1000.0},
                                    {.variable = 1, .coefficient = -1.0},
                                    {.variable = 2, .coefficient = 1.0}},
                                   {});
    add_row(model, row, 0.0, 0.0);
    Box box = box_of(model);
    tighten(model, box);
    const biyos::Tolerances tolerances = this->tolerances();
    const Real x = 1.0 + kInside * tolerances.allowance(1.0, {});
    const Real w = 1000.0 - kInside * tolerances.allowance(1000.0, {});
    const Real z = w - 1000.0 * x;
    EXPECT_TRUE(tolerances.satisfies_lower(z, box.lower[2], {})) << z << " below " << box.lower[2];
}

TEST_F(FbbtTest, NaNBound)
{
    const Model model = single(continuous(0.0, 1.0), 0.0, 1.0);
    Box box{.lower = {kNaN}, .upper = {1.0}};
    EXPECT_THROW(tighten(model, box), biyos::Error);
}

TEST_F(FbbtTest, WrongSize)
{
    const Model model = single(continuous(0.0, 1.0), 0.0, 1.0);
    Box box{.lower = {0.0, 0.0}, .upper = {1.0, 1.0}};
    EXPECT_THROW(tighten(model, box), biyos::Error);
}

TEST_F(FbbtTest, NoVariables)
{
    const Model model;
    Box box;
    const Tightening result = tighten(model, box);
    EXPECT_FALSE(result.empty);
    EXPECT_EQ(result.passes, 1);
}

}

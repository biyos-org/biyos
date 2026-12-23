#include "biyos/biyos.h"
#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::solver::Point;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::Window;

constexpr Real kFar = 1e300;
constexpr Real kHuge = 1e10;
const Window kQpWindow{.lower = {-3.0, -3.0}, .upper = {3.0, 3.0}};
const Window kCubeWindow{.lower = {1.0, 0.0}, .upper = {2.0, 1.0}};
const Window kExpWindow{.lower = {0.5, -2.0}, .upper = {2.5, 2.0}};

Model cube()
{
    Model model;
    model.add_variables(std::array{continuous(1.0, 2.0), continuous(0.0, 1.0)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 1, .coefficient = 1.0}});
    const std::array x{model.add_variable_node(0)};
    const std::array cubed{model.add_node(BIYOS_OP_CPOW, x, std::array{3.0})};
    model.attach_expressions(std::array<Index, 1>{0}, cubed);
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model kink()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 1.0), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    const std::array w{model.add_variable_node(1)};
    const std::array squared{model.add_node(BIYOS_OP_CPOW, w, std::array{2.0})};
    const std::array root{model.add_node(BIYOS_OP_SQRT, squared, {})};
    model.attach_expressions(std::array<Index, 1>{0}, root);
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model distant()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 2.0 * kFar)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 2},
                        {{.variable = 0, .coefficient = 1.0}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = kFar, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

void expect_tight(Harness &harness, const Window &window, bool proved)
{
    const Point point = harness.solve();
    const Estimate estimate = harness.estimate(point.x, point.rows);
    const Real objective = harness.problem.objective(point.x);
    EXPECT_EQ(estimate.proved, proved);
    EXPECT_LE(estimate.value, harness.brute(window));
    EXPECT_LE(objective - estimate.value, harness.shortfall(point) + harness.gap(objective));
}

TEST(NonlinearTest, Quadratic)
{
    Harness harness(biyos::test::qp());
    expect_tight(harness, kQpWindow, true);
}

TEST(NonlinearTest, Exponential)
{
    Harness harness(biyos::test::exponential());
    expect_tight(harness, kExpWindow, false);
}

TEST(NonlinearTest, Outside)
{
    Harness harness(cube());
    const std::array x{-2.0, 0.5};
    const Estimate estimate = harness.estimate(x, {});
    EXPECT_FALSE(estimate.proved);
    EXPECT_LE(estimate.value, harness.brute(kCubeWindow));
}

TEST(NonlinearTest, Clamped)
{
    Harness harness(biyos::test::qp(), Region::Exact);
    const std::array rows{0.0};
    const Estimate outside = harness.estimate(std::array{4.0, -5.0}, rows);
    const Estimate corner = harness.estimate(std::array{3.0, -3.0}, rows);
    EXPECT_TRUE(outside.proved);
    EXPECT_TRUE(identical(outside.value, corner.value));
}

TEST(NonlinearTest, Undefined)
{
    Harness harness(kink());
    const std::array x{0.5, 0.0};
    EXPECT_EQ(harness.estimate(x, {}).value, -kInfinity);
}

TEST(NonlinearTest, Overflow)
{
    Harness harness(distant());
    const std::array x{kFar};
    const std::array rows{kHuge};
    EXPECT_EQ(harness.estimate(x, rows).value, -kInfinity);
}

}

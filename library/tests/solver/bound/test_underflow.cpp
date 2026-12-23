#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::LinearTerm;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::Variable;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::continuous;
using biyos::test::Harness;

constexpr Real kPrice = -0x1p900;
constexpr Real kTiny = 0x1p-500;
constexpr Real kSmall = 0x1p-476;
constexpr Real kFaint = -0x1.ap-600;
constexpr Real kLong = 0x1p300;
constexpr std::array kPrices{-1.0, -1e10, -1e300};

struct Row
{
    std::vector<LinearTerm> linear;
    std::vector<QuadraticTerm> quadratic;
    Real upper;
};

std::vector<Variable> fixed(std::span<const Real> x)
{
    std::vector<Variable> variables;
    for (const Real at : x)
    {
        variables.push_back(continuous(at, at));
    }
    return variables;
}

Model limited(std::span<const Variable> variables, const Row &row)
{
    const auto linear = static_cast<Offset>(row.linear.size());
    const auto quadratic = static_cast<Offset>(row.quadratic.size());
    Model model;
    model.add_variables(variables);
    model.add_functions(std::array{0.0, 0.0}, std::array<Offset, 3>{0, 0, linear}, row.linear);
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, quadratic},
                              row.quadratic);
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kInfinity, .upper = row.upper}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

void expect_feasible(Model model, std::span<const Real> x, Real price)
{
    SCOPED_TRACE(price);
    Harness harness(std::move(model), Region::Exact);
    const std::array rows{price};
    const Estimate estimate = harness.estimate(x, rows);
    EXPECT_TRUE(estimate.proved);
    EXPECT_TRUE(std::isfinite(estimate.value));
    EXPECT_LE(estimate.value, 0.0);
    EXPECT_FALSE(harness.infeasible(x, rows));
}

TEST(UnderflowTest, Linear)
{
    const std::array x{0x1.04p-301, 0x1.f8p-302, 0x1.f8p-302};
    const Row row{.linear = {{.variable = 0, .coefficient = 0x1p-774},
                             {.variable = 1, .coefficient = -0x1p-774},
                             {.variable = 2, .coefficient = -0x1p-774}},
                  .quadratic = {},
                  .upper = 0.0};
    for (const Real price : kPrices)
    {
        expect_feasible(limited(fixed(x), row), x, price);
    }
}

TEST(UnderflowTest, Quadratic)
{
    const std::array x{0x1.bee5591638e7p+499, 0x1.4f2c02d0aaad4p+501};
    const Row row{.linear = {},
                  .quadratic = {{.row = 0, .column = 0, .coefficient = 0x1.20000000012p-537},
                                {.row = 0, .column = 1, .coefficient = -0x1.8p-538},
                                {.row = 1, .column = 1, .coefficient = 0x1p-540}},
                  .upper = 0x1.b6d436ef16741p+422};
    expect_feasible(limited(fixed(x), row), x, -0x1p-540);
}

TEST(UnderflowTest, Product)
{
    const std::array x{1.0, kSmall, kSmall, kSmall};
    const Row row{.linear = {},
                  .quadratic = {{.row = 0, .column = 1, .coefficient = kFaint},
                                {.row = 0, .column = 2, .coefficient = kFaint},
                                {.row = 0, .column = 3, .coefficient = kFaint}},
                  .upper = -0x1p-1074};
    expect_feasible(limited(fixed(x), row), x, kPrice);
}

TEST(UnderflowTest, Column)
{
    const std::array x{kSmall, kSmall, kSmall, 0x1p20};
    const Row row{.linear = {},
                  .quadratic = {{.row = 0, .column = 3, .coefficient = kFaint},
                                {.row = 1, .column = 3, .coefficient = kFaint},
                                {.row = 2, .column = 3, .coefficient = kFaint}},
                  .upper = -0x1p-1054};
    expect_feasible(limited(fixed(x), row), x, kPrice);
}

TEST(UnderflowTest, Slope)
{
    const Row row{.linear = {},
                  .quadratic = {{.row = 0, .column = 1, .coefficient = -0x1p-600}},
                  .upper = -0x1p-800};
    const Variable open = continuous(0.0, kLong);
    const Variable closed = continuous(kTiny, kTiny);
    expect_feasible(limited(std::array{open, closed}, row), std::array{0.0, kTiny}, kPrice);
    expect_feasible(limited(std::array{closed, open}, row), std::array{kTiny, 0.0}, kPrice);
}

}

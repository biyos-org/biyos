#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "programs.hpp"
#include "setting.hpp"
#include "simplex/dual/costs.hpp"
#include "simplex/form/form.hpp"
#include "simplex/form/scale.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace
{

using biyos::Real;
using biyos::to_index;
using biyos::basis::Status;
using biyos::simplex::Form;
using biyos::simplex::dual::Costs;
using biyos::test::at_least;
using biyos::test::form_of;
using biyos::test::kPositive;
using biyos::test::Program;
using biyos::test::Setting;

constexpr Real kDual = 1e-6;

const Program kLine{
    .variables = {{.cost = 3.0, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = -2.0, .range = kPositive, .column = {{0, 1e5}}}},
    .rows = {{.range = at_least(1.0)}},
};

}

TEST(CostTest, Shifted)
{
    const Setting setting;
    const Form form = form_of(kLine);
    Costs costs(form, setting.tolerances);
    EXPECT_EQ(costs.cost(0), 3.0);
    EXPECT_EQ(costs.cost(2), 0.0);
    EXPECT_EQ(costs.shift(0, 0.25 * kDual), 0.0);
    EXPECT_EQ(costs.shift(2, -0.5 * kDual), 0.0);
    EXPECT_EQ(costs.cost(0), 3.0 + 0.25 * kDual);
    EXPECT_EQ(costs.cost(2), -0.5 * kDual);
    EXPECT_EQ(costs.shifts()[1], 0.0);
    costs.restore();
    EXPECT_EQ(costs.cost(0), 3.0);
    EXPECT_EQ(costs.cost(2), 0.0);
}

TEST(CostTest, Clamped)
{
    const Setting setting;
    const Form form = form_of(kLine);
    Costs costs(form, setting.tolerances);
    EXPECT_NEAR(costs.shift(1, 3.0 * kDual), -2.0 * kDual, 1e-20);
    EXPECT_EQ(costs.shifts()[1], kDual);
    EXPECT_NEAR(costs.shift(1, -3.0 * kDual), kDual, 1e-20);
    EXPECT_EQ(costs.shifts()[1], -kDual);
}

TEST(CostTest, Room)
{
    const Setting setting;
    const Form form = form_of(kLine);
    Costs costs(form, setting.tolerances);
    for (const Status side : {Status::Lower, Status::Upper, Status::Zero})
    {
        EXPECT_EQ(costs.room(0, side), kDual);
    }
    costs.shift(0, 0.75 * kDual);
    EXPECT_NEAR(costs.room(0, Status::Lower), 0.25 * kDual, 1e-20);
    EXPECT_NEAR(costs.room(0, Status::Upper), 1.75 * kDual, 1e-20);
    EXPECT_NEAR(costs.room(0, Status::Zero), 0.25 * kDual, 1e-20);
    EXPECT_EQ(costs.room(0, Status::Basic), 0.0);
}

TEST(CostTest, Scaled)
{
    const Setting setting;
    Form form = form_of(kLine);
    scale(form, setting.timing);
    ASSERT_FALSE(std::ranges::all_of(form.exponents, [](int power) { return power == 0; }));
    const Costs costs(form, setting.tolerances);
    std::vector<Real> allowances;
    for (std::size_t j = 0; j < form.bounds.lower.size(); ++j)
    {
        allowances.push_back(costs.allowance(to_index(j)));
    }
    unscale_dual(form, allowances);
    EXPECT_EQ(allowances, std::vector<Real>(3, kDual));
}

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

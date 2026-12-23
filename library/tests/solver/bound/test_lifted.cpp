#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "relax/convexity.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace
{

using biyos::Complement;
using biyos::Constraint;
using biyos::identical;
using biyos::kInfinity;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::to_size;
using biyos::relax::Sides;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Region;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::kBoth;

constexpr std::array kPoint{0.25, 0.5};
constexpr std::array kPrice{1.25};
constexpr Real kStray = 5.0;

Model shared()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, 2.0), continuous(0.0, 2.0)});
    model.add_functions(std::array{0.0, 0.0, 0.0, 0.0},
                        std::array<Offset, 5>{0, 2, 4, 5, 6},
                        {{.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 2.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0},
                         {.variable = 0, .coefficient = 1.0},
                         {.variable = 1, .coefficient = 1.0}});
    model.add_constraints(std::array{Constraint{.function = 1, .lower = 1.0, .upper = kInfinity}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model complemented()
{
    Model model = shared();
    model.add_complements(
        std::array{Complement{.function = 2, .lower = 0.0, .upper = kInfinity, .multiplier = 3}});
    return model;
}

std::vector<Real> padded(std::span<const Real> values, std::size_t size)
{
    std::vector<Real> longer(values.begin(), values.end());
    longer.resize(size, kStray);
    return longer;
}

TEST(LiftedTest, Relaxed)
{
    Harness plain(shared(), Region::Exact);
    Harness lifted(complemented(), Region::Exact);
    const auto variables = to_size(lifted.problem.shape().variables);
    const auto rows = to_size(lifted.problem.shape().rows);
    ASSERT_GT(variables, kPoint.size());
    ASSERT_GT(rows, kPrice.size());
    const std::vector<Sides> sides(rows, kBoth);
    const biyos::solver::nlp::Proved proved{.objective = true,
                                            .rows = std::span(sides).first(kPrice.size())};
    const Estimate expected = plain.estimate(kPoint, kPrice);
    const Estimate found = lifted.estimate(proved, padded(kPoint, variables), padded(kPrice, rows));
    EXPECT_TRUE(expected.proved);
    EXPECT_TRUE(found.proved);
    EXPECT_TRUE(identical(found.value, expected.value));
    EXPECT_EQ(found.dropped.columns, 0);
}

TEST(LiftedTest, Short)
{
    Harness lifted(complemented(), Region::Exact);
    const auto variables = to_size(lifted.problem.shape().variables);
    const auto rows = to_size(lifted.problem.shape().rows);
    const Estimate longer = lifted.estimate(padded(kPoint, variables), padded(kPrice, rows));
    const Estimate shorter = lifted.estimate(kPoint, kPrice);
    EXPECT_TRUE(shorter.proved);
    EXPECT_TRUE(identical(shorter.value, longer.value));
}

}

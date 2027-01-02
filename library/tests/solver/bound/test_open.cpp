#include "bound.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "model/model.hpp"
#include "models.hpp"
#include "solver/nlp/bound.hpp"
#include "solver/result.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::kInfinity;
using biyos::kLargest;
using biyos::Model;
using biyos::ObjectiveSense;
using biyos::Offset;
using biyos::Real;
using biyos::Tolerances;
using biyos::solver::Point;
using biyos::solver::nlp::Bound;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Openings;
using biyos::solver::nlp::Region;
using biyos::test::chain;
using biyos::test::continuous;
using biyos::test::Harness;
using biyos::test::kLinks;

constexpr Real kSlope = -1e-9;
constexpr Real kFar = 1e12;
constexpr int kLeast = -12;
constexpr int kMost = 6;
constexpr std::array kOrigin{0.0};
constexpr std::array kZeros{0.0, 0.0, 0.0};

struct Lever
{
    Real cost;
    Real slope;
    Real price;
};

constexpr std::array kLevers{Lever{.cost = 100.0, .slope = 0.0, .price = 0.0},
                             Lever{.cost = 0.0, .slope = 1e4, .price = -1.0},
                             Lever{.cost = 0.0, .slope = 0.0, .price = -1e4}};

Model levered(const Lever &lever)
{
    Model model;
    model.add_variables(std::array{continuous(-1.0, 1.0), continuous(-kInfinity, kInfinity)});
    model.add_functions(
        std::array{0.0, 0.0},
        std::array<Offset, 3>{0, 1, 2},
        {{.variable = 0, .coefficient = lever.cost}, {.variable = 0, .coefficient = lever.slope}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 1, .column = 1, .coefficient = 1.0}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model descent()
{
    Model model;
    model.add_variables(std::array{continuous(0.0, kInfinity)});
    model.add_functions(
        std::array{0.0, 0.0},
        std::array<Offset, 3>{0, 1, 2},
        {{.variable = 0, .coefficient = kSlope}, {.variable = 0, .coefficient = 1.0}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kInfinity, .upper = kFar}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model resting()
{
    const biyos::Variable open = continuous(-kInfinity, kInfinity);
    Model model;
    model.add_variables(std::array{continuous(1.0, 2.0), open, open});
    model.add_functions(std::array{0.0},
                        std::array<Offset, 2>{0, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{0},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 1, .column = 1, .coefficient = 1.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

Model arched()
{
    Model model;
    model.add_variables(std::array{continuous(1.0, 2.0), continuous(-kInfinity, kInfinity)});
    model.add_functions(std::array{0.0, 0.0},
                        std::array<Offset, 3>{0, 1, 1},
                        {{.variable = 0, .coefficient = 1.0}});
    model.add_quadratic_terms(std::array<Index, 1>{1},
                              std::array<Offset, 2>{0, 1},
                              {{.row = 1, .column = 1, .coefficient = 1.0}});
    model.add_constraints(
        std::array{biyos::Constraint{.function = 1, .lower = -kInfinity, .upper = 1.0}});
    biyos::test::add_objective(model, 0, ObjectiveSense::Minimize);
    return model;
}

bool passes(const Lever &lever, Real open, const Tolerances &tolerances)
{
    const std::array rows{lever.price};
    const Real gradient = (std::max)(std::abs(lever.cost), open);
    const biyos::stopping::Record record =
        biyos::stopping::stationarity_record(open, gradient, rows);
    return biyos::stopping::stationarity_of(record, tolerances).verdict ==
           biyos::stopping::Verdict::Passed;
}

biyos::Variable sided(Real sign)
{
    return sign > 0.0 ? continuous(0.0, kInfinity) : continuous(-kInfinity, 0.0);
}

std::vector<Index> columns_of(const Openings &openings)
{
    std::vector<Index> columns;
    for (const auto &opening : openings.columns)
    {
        columns.push_back(opening.column);
    }
    return columns;
}

TEST(OpenTest, Shifted)
{
    Harness harness(biyos::test::exponential());
    const Point point = harness.solve();
    const std::array shifted{point.rows[0] + 1.0, point.rows[1]};
    const Estimate estimate = harness.estimate(point.x, shifted);
    EXPECT_TRUE(estimate.proved);
    EXPECT_EQ(estimate.value, -kInfinity);
    EXPECT_GT(estimate.dropped.columns, 0);
    EXPECT_TRUE(harness.estimate(harness.proved(false), point.x, shifted).proved);
    EXPECT_TRUE(std::isfinite(harness.estimate(point.x, point.rows).value));
}

TEST(OpenTest, Scale)
{
    for (const Lever &lever : kLevers)
    {
        SCOPED_TRACE(lever.cost + lever.slope + lever.price);
        Harness harness(levered(lever));
        const std::array rows{lever.price};
        int passed = 0;
        for (int power = kLeast; power <= kMost; ++power)
        {
            const Real open = std::pow(10.0, power);
            const std::array x{0.0, open / 2.0};
            const bool expected = passes(lever, open, harness.tolerances);
            const Estimate estimate = harness.estimate(x, rows);
            EXPECT_EQ(std::isfinite(estimate.value), expected);
            EXPECT_EQ(estimate.proved, !expected);
            EXPECT_EQ(estimate.dropped.columns, 1);
            passed += expected ? 1 : 0;
        }
        EXPECT_GT(passed, 0);
        EXPECT_LT(passed, kMost - kLeast + 1);
    }
}

TEST(OpenTest, Dropped)
{
    Harness harness(descent(), Region::Exact);
    const Estimate estimate = harness.estimate(kOrigin, std::array{0.0});
    EXPECT_FALSE(estimate.proved);
    EXPECT_EQ(estimate.dropped.columns, 1);
    EXPECT_TRUE(identical(estimate.dropped.residual, -kSlope));
}

TEST(OpenTest, Closed)
{
    Harness harness(descent(), Region::Exact);
    const Real price = 2.0 * kSlope;
    const Estimate estimate = harness.estimate(kOrigin, std::array{price});
    EXPECT_TRUE(estimate.proved);
    EXPECT_EQ(estimate.dropped.columns, 0);
    EXPECT_LT(estimate.value, price * kFar);
}

TEST(OpenTest, Resting)
{
    Harness harness(resting(), Region::Exact);
    const Estimate estimate = harness.estimate(std::array{1.0, 0.0, 0.0}, {});
    EXPECT_TRUE(estimate.proved);
    EXPECT_EQ(estimate.dropped.columns, 0);
    EXPECT_LE(estimate.value, 1.0);
    EXPECT_GE(estimate.value, 1.0 - harness.gap(1.0));
}

TEST(OpenTest, Uncertain)
{
    Harness harness(chain(1.0, continuous(-kInfinity, kInfinity)), Region::Exact);
    const Estimate estimate = harness.estimate(kZeros, kLinks);
    EXPECT_FALSE(estimate.proved);
    EXPECT_EQ(estimate.dropped.columns, 3);
    EXPECT_EQ(estimate.dropped.residual, 0.0);
    EXPECT_TRUE(std::isfinite(estimate.value));
}

TEST(OpenTest, Free)
{
    Harness harness(arched(), Region::Exact);
    for (const Real height : {1e-10, 1.0})
    {
        SCOPED_TRACE(height);
        const Estimate estimate = harness.estimate(std::array{1.0, height}, std::array{-1.0});
        EXPECT_TRUE(estimate.proved);
        EXPECT_EQ(estimate.dropped.columns, 0);
        EXPECT_LE(estimate.value, 1.0);
        EXPECT_GE(estimate.value, 1.0 - harness.gap(1.0));
    }
}

TEST(OpenTest, Excess)
{
    for (const Real sign : {1.0, -1.0})
    {
        Harness harness(chain(1.0, sided(sign)));
        Bound bound = harness.bound(harness.proved(false));
        const std::array rows{sign, sign};
        const std::optional<Openings> found =
            bound.openings(harness.node(kZeros, rows), 0.0, {}, harness.timing);
        ASSERT_TRUE(found);
        ASSERT_EQ(columns_of(*found), (std::vector<Index>{0, 1}));
        EXPECT_TRUE(std::ranges::equal(found->rows, rows));
        const std::array moved{sign + found->columns[0].excess, sign + found->columns[1].excess};
        EXPECT_LT(sign * moved[0], 0.0);
        EXPECT_GT(sign * moved[0], -harness.gap(1.0));
        const std::optional<Openings> after =
            bound.openings(harness.node(kZeros, moved), 0.0, {}, harness.timing);
        ASSERT_TRUE(after);
        EXPECT_EQ(columns_of(*after), (std::vector<Index>{2}));
        const std::optional<Openings> held =
            bound.openings(harness.node(kZeros, moved), 0.0, found->columns, harness.timing);
        ASSERT_TRUE(held);
        EXPECT_EQ(columns_of(*held), (std::vector<Index>{0, 1, 2}));
        EXPECT_EQ(held->open, 1);
        EXPECT_EQ(held->columns[0].excess, 0.0);
        EXPECT_TRUE(identical(held->columns[2].excess, after->columns[0].excess));
    }
}

TEST(OpenTest, Unproved)
{
    Harness harness(chain(1.0, sided(1.0)));
    Bound bound = harness.bound(harness.proved(false));
    harness.sides.front() = {.lower = false, .upper = true};
    const std::array rows{1.0, 1.0};
    const std::optional<Openings> found =
        bound.openings(harness.node(kZeros, rows), 0.0, {}, harness.timing);
    ASSERT_TRUE(found);
    EXPECT_TRUE(std::ranges::equal(found->rows, std::array{0.0, 1.0}));
    EXPECT_EQ(columns_of(*found), (std::vector<Index>{1}));
}

TEST(OpenTest, Nothing)
{
    Harness harness(chain(1.0, continuous(-1.0, 1.0)));
    Bound bound = harness.bound(harness.proved(false));
    const std::optional<Openings> found =
        bound.openings(harness.node(kZeros, kLinks), 0.0, {}, harness.timing);
    ASSERT_TRUE(found);
    EXPECT_TRUE(found->columns.empty());
}

TEST(OpenTest, Hopeless)
{
    Harness free(chain(1.0, continuous(-kInfinity, kInfinity)));
    Bound loose = free.bound(free.proved(false));
    EXPECT_FALSE(loose.openings(free.node(kZeros, kLinks), 0.0, {}, free.timing));
    Harness half(chain(1.0, sided(1.0)));
    Bound bound = half.bound(half.proved(false));
    EXPECT_FALSE(
        bound.openings(half.node(kZeros, std::array{kLargest, kLargest}), 0.0, {}, half.timing));
}

}
